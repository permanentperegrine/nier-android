#include "nvn_frame_rows.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "nvn_live_settings.h"
#include "nvn_vk.h"
#include "platform.h"

namespace nx::nvn {

std::array<std::atomic<uint64_t>, size_t(RowSum::kCount)> g_row_sums{};

namespace {

constexpr uint64_t kMost = 12000;       // 200 s: with these rows the end of the log still fits into an export (3 MB)
constexpr uint64_t kLeastDraws = 200;   // fewer: a menu or a loading screen
constexpr const char* kColumns =
    "frame,at_ms,took_ms,replay_ms,replay_cpu_ms,interrupted,gpu_wait_ms,queue_ms,present_ms,gpu_ms,gpu_shadow,gpu_depth,gpu_scene,"
    "gpu_effects,gpu_outside,gpu_mhz,cpu_mid_mhz,cpu_big_mhz,draws,drawn_depth,drawn_scene,drawn_shadow,left_depth,left_scene,left_shadow,"
    "tests,appeared,came_in,show_all,more_tests,upload_kb,inline_kb,join_ms,textures,texture_kb,pipelines,pipeline_ms,pipeline_waits,pipeline_wait_ms,"
    "reads,read_kb,game_ms,game_wait_ms,game_present_wait_ms,game_pace_ms,x,y,z,look_x,look_y,look_z";

struct Row {
    uint64_t serial = 0, frame = 0, begin = 0, took = 0, fence_ns = 0, encode_ns = 0, gpu_ns = 0;
    std::array<uint64_t, size_t(RowSum::kCount)> sums{};
    RowReplay replay;
    RowHidden hidden;
    RowPasses passes;
    int gpu_mhz = 0, cpu_mhz[2] = {};
    float eye[3] = {}, look[3] = {};
    bool over = false, retired = false;
};

std::atomic<float> g_eye[3], g_look[3];
std::atomic<int> g_gpu_mhz{0};
std::atomic<bool> g_on{false};

// The replaying thread's, under the GPU lock.
std::deque<Row> g_open;  // begun, and not yet both over and retired
Row g_retiring;          // its GPU times
uint64_t g_first = 0, g_taken = 0;
bool g_ended = false;

std::mutex& g_lock = *new std::mutex;
std::vector<std::string> g_lines;  // under the lock

std::string line(const Row& r) {
    const auto ms = [](uint64_t ns) { return double(ns) / 1e6; };
    const auto kb = [](uint64_t bytes) { return (unsigned long long)(bytes / 1000); };
    const auto sum = [&](RowSum s) { return r.sums[size_t(s)]; };
    char b[640];
    std::snprintf(b, sizeof b,
        "f,%llu,%.0f,%.1f,%.1f,%.1f,%llu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%llu,%llu,%.1f,"
        "%llu,%llu,%llu,%.1f,%llu,%.1f,%llu,%llu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.2f,%.2f,%.2f",
        (unsigned long long)r.frame, ms(r.begin - g_first), ms(r.took), ms(r.replay.replay_ns), ms(r.replay.cpu_ns),
        (unsigned long long)r.replay.interrupted, ms(r.fence_ns), ms(r.encode_ns), ms(sum(RowSum::PresentNs)), ms(r.gpu_ns),
        double(r.passes.shadow), double(r.passes.depth), double(r.passes.scene), double(r.passes.effects), double(r.passes.outside),
        r.gpu_mhz, r.cpu_mhz[0], r.cpu_mhz[1], (unsigned long long)r.replay.draws, r.hidden.drawn[0], r.hidden.drawn[1], r.hidden.drawn[2],
        r.hidden.left_out[0], r.hidden.left_out[1], r.hidden.left_out[2], r.hidden.tests, r.hidden.appeared, r.hidden.came_in,
        int(r.hidden.show_all), int(r.hidden.more_tests), kb(r.replay.upload_bytes), kb(sum(RowSum::InlineBytes)), ms(sum(RowSum::JoinNs)),
        (unsigned long long)sum(RowSum::Textures), kb(sum(RowSum::TextureBytes)), (unsigned long long)sum(RowSum::Pipelines),
        ms(sum(RowSum::PipelineNs)), (unsigned long long)sum(RowSum::PipelineWaits), ms(sum(RowSum::PipelineWaitNs)),
        (unsigned long long)sum(RowSum::Reads), kb(sum(RowSum::ReadBytes)), ms(sum(RowSum::GameNs)), ms(sum(RowSum::GameWaitNs)),
        ms(sum(RowSum::GamePresentWaitNs)), ms(sum(RowSum::GamePaceNs)),
        double(r.eye[0]), double(r.eye[1]), double(r.eye[2]), double(r.look[0]), double(r.look[1]), double(r.look[2]));
    return b;
}

// Reads the GPU's clock and writes the lines, so that the replay waits for neither. As long as the test is on.
void helper() {
    static std::atomic<bool> running{false};
    if (running.exchange(true)) return;
    std::thread([] {
        for (int idle = 0; idle < 40;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            const bool on = g_on.load(std::memory_order_relaxed);
            if (on) g_gpu_mhz.store(plat::gpu_clock(), std::memory_order_relaxed);
            idle = on ? 0 : idle + 1;
            std::vector<std::string> lines;
            {
                std::lock_guard lk(g_lock);
                if (g_lines.size() < 8 && on) continue;
                lines.swap(g_lines);
            }
            std::string text;  // log() takes 2 KB at a time
            for (const std::string& l : lines) {
                if (text.size() + l.size() > 1900) log("%s", text.c_str()), text.clear();
                text += (text.empty() ? "" : "\n") + l;
            }
            if (!text.empty()) log("%s", text.c_str());
        }
        running = false;
    }).detach();
}

void flush(bool all) {
    while (!g_open.empty() && (all || (g_open.front().over && (g_open.front().retired || g_open.size() > 8)))) {
        const Row r = g_open.front();
        g_open.pop_front();
        if (!r.over || r.replay.draws < kLeastDraws || r.took > 1'000'000'000) continue;
        if (!g_taken) g_first = r.begin;
        g_taken++;
        std::string l = line(r);
        std::lock_guard lk(g_lock);
        g_lines.push_back(std::move(l));
    }
}

}  // namespace

void row_camera(const float eye[3], const float look[3]) {
    for (int k = 0; k < 3; k++) g_eye[k].store(eye[k], std::memory_order_relaxed), g_look[k].store(look[k], std::memory_order_relaxed);
}

void rows_begin(uint64_t serial) {
    static bool was = false;
    static std::array<uint64_t, size_t(RowSum::kCount)> before{};
    static uint64_t fence = 0, encode = 0;
    const bool wanted = live(Live::Test) == 4;
    if (wanted && !was) {
        g_open.clear(), g_taken = 0, g_ended = false;
        log("frame rows: one for each frame of play, about %llu at most", (unsigned long long)kMost);
        log("f,%s", kColumns);
    }
    const bool on = wanted && g_taken < kMost;
    if (!on && g_on) {
        flush(true);
        if (wanted) g_ended = true, log("frame rows: that was the last");
    }
    was = wanted;
    g_on = on;
    if (!on) return;
    helper();
    const uint64_t now = plat::monotonic_ns();
    const FrameTimes t = frame_times();
    if (!g_open.empty() && !g_open.back().over) {
        Row& r = g_open.back();
        r.over = true, r.took = now - r.begin, r.fence_ns = t.fence_ns - fence, r.encode_ns = t.encode_ns - encode;
        for (size_t k = 0; k < before.size(); k++) r.sums[k] = g_row_sums[k].load(std::memory_order_relaxed) - before[k];
    }
    flush(false);
    for (size_t k = 0; k < before.size(); k++) before[k] = g_row_sums[k].load(std::memory_order_relaxed);
    fence = t.fence_ns, encode = t.encode_ns;
    Row r;
    r.serial = serial, r.frame = g_frame.load(), r.begin = now;
    r.gpu_mhz = g_gpu_mhz.load(std::memory_order_relaxed);
    for (int k = 0; k < 2; k++) r.cpu_mhz[k] = plat::cpu_clock(k + 1);
    for (int k = 0; k < 3; k++) r.eye[k] = g_eye[k].load(std::memory_order_relaxed), r.look[k] = g_look[k].load(std::memory_order_relaxed);
    g_open.push_back(r);
}

void rows_replayed(const RowReplay& r) {
    if (g_on && !g_open.empty()) g_open.back().replay = r;
}
void rows_hidden(const RowHidden& h) {
    if (g_on && !g_open.empty()) g_open.back().hidden = h;
}
void rows_gpu(uint64_t ns) { g_retiring.gpu_ns = ns; }
void rows_passes(const RowPasses& p) { g_retiring.passes = p; }
void rows_retired(uint64_t serial) {
    const Row times = std::exchange(g_retiring, Row{});
    if (!g_on) return;
    for (Row& r : g_open)
        if (r.serial == serial) r.gpu_ns = times.gpu_ns, r.passes = times.passes, r.retired = true;
}
bool rows_ended() { return std::exchange(g_ended, false); }

}  // namespace nx::nvn
