// The lines of the general test for each frame (nvn_frame_rows.h), with stand-ins for what it asks of the runtime:
//   g++ -std=c++20 -Iruntime/include -Iruntime/src -Iruntime/src/nvn <Vulkan headers> tests/frame_rows_test.cpp runtime/src/nvn/nvn_frame_rows.cpp runtime/src/nvn/nvn_live_settings.cpp
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "nvn_frame_rows.h"
#include "nvn_live_settings.h"
#include "nvn_vk.h"
#include "platform.h"

static uint64_t g_now = 1'000'000'000;
static std::mutex g_text_lock;
static std::string g_text;
static size_t g_longest = 0;
static int g_failed = 0;

namespace nx {
std::atomic<uint64_t> g_frame{0};
void log(const char* fmt, ...) {
    char b[2048];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    std::lock_guard lk(g_text_lock);
    g_longest = std::max(g_longest, size_t(n)), g_text += b, g_text += '\n';
}
namespace plat {
uint64_t monotonic_ns() { return g_now; }
int gpu_clock() { return 680; }
int cpu_clock(int k) { return 1000 * (k + 1); }
}  // namespace plat
namespace nvn {
FrameTimes& frame_times() {
    static FrameTimes t;
    return t;
}
}  // namespace nvn
}  // namespace nx

using namespace nx::nvn;

static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}
static std::vector<std::string> split(const std::string& s, char at) {
    std::vector<std::string> out;
    std::stringstream in(s);
    for (std::string x; std::getline(in, x, at);) out.push_back(x);
    return out;
}

int main() {
    uint64_t serial = 0;
    const auto frame = [&](uint64_t ms, uint64_t draws) {
        nx::g_frame++;
        rows_begin(++serial);
        rows_replayed({draws, 9'000'000, 8'000'000, 2, 5'000'000});
        row_add(RowSum::Textures, serial == 3 ? 7 : 0);
        frame_times().fence_ns += 1'000'000;
        if (serial > 2) rows_gpu(serial * 1'000'000), rows_passes({}), rows_retired(serial - 2);  // two frames late, as in play
        g_now += ms * 1'000'000;
    };
    for (int k = 0; k < 5; k++) frame(16, 1000);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    check(g_text.empty(), "nothing without the test");
    serial = 0;
    live_ask("NX_PERF_TEST", "4"), live_take();
    for (int k = 0; k < 12500; k++) frame(k == 2 ? 25 : 16, k == 5 ? 10 : 1000);
    check(rows_ended() && !rows_ended(), "says once that it ended");
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    std::lock_guard lk(g_text_lock);
    std::vector<std::vector<std::string>> rows;
    size_t columns = 0;
    bool same = true;
    for (const std::string& l : split(g_text, '\n')) {
        if (!l.starts_with("f,")) continue;
        const auto v = split(l, ',');
        if (!columns) columns = v.size();
        else rows.push_back(v), same &= v.size() == columns;
    }
    check(rows.size() >= 12000 && rows.size() <= 12008, "about as many as it says");
    check(same, "as many values as columns in every line");
    check(g_longest < 2048, "no line of the log cut off");
    if (rows.size() > 6) {
        check(rows[2][3] == "25.0" && rows[1][3] == "16.0", "the time until the next one began");
        check(rows[2][7] == "1.0" && rows[2][10] == "5.0", "its own waits, and the GPU's time that came two frames later");
        check(rows[2][33] == "7" && rows[1][33] == "0", "what was counted while it ran");
        check(std::stoi(rows[5][1]) == std::stoi(rows[4][1]) + 2, "a frame with hardly any draws is left out");
    }
    std::printf("%zu bytes a line\n", g_text.size() / 12000);
    return g_failed != 0;
}
