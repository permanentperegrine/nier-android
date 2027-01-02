#include <aaudio/AAudio.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <nx/runtime.h>

#include "diagnostics.h"
#include "platform.h"

// Android audio out: AAudio (split from platform_android.cpp).
namespace nx::plat {

// ---- audio: AAudio (callback pulls from a queue of submitted buffers) ------------------------------------------

namespace {
// The game's buffers are copied into a ring at submit and played from there. Each is handed back (done) when the
// device's read position reaches its end minus the A/V delay: with no delay, when it has played (as before); with a
// delay of D, D earlier, so the game queues D more sound ahead and what it mixes reaches the speaker D later, while
// its own audio clock keeps real time (audio_set_delay_ms, set from the frame rate: nvn_queue.cpp).
constexpr uint64_t kRingFrames = 1 << 16;  // ~1.4 s of 48 kHz stereo s16
struct Pending {
    uint64_t end;  // ring position (frames) after its last frame
    void* ctx;
};
std::mutex g_audio;
std::vector<uint32_t> g_ring(kRingFrames);  // one stereo s16 frame per element
uint64_t g_written = 0, g_read = 0;         // frames, since the game started
uint64_t g_device = 0;                      // frames the callback gave this stream (silence included): AAudio's count
std::atomic<uint64_t> g_latency_ns{0};      // audio_latency_ns
std::deque<Pending> g_pending;
std::atomic<uint32_t> g_delay_frames{0};
std::atomic<uint64_t> g_occ_min{~uint64_t(0)}, g_occ_max{0};
std::atomic<uint64_t> g_truncations{0}, g_pending_max{0};
std::atomic<uint64_t> g_latency_ok{0}, g_latency_early{0};
AudioDone g_done = nullptr;
// The open stream; none while the output changes (keep_stream). The device's callback may wait for a lock that the
// caller of audio_submit holds, and stopping or closing a stream may wait for its callback. So the callbacks never take
// g_stream_lock, audio_submit only tries it, and a stream is closed without it.
std::mutex g_stream_lock;
AAudioStream* g_stream = nullptr;
bool g_paused = false;                         // audio_pause; under g_stream_lock
std::atomic<bool> g_stream_paused{false};  // and there is a stream that was told so: keep_stream plays to nowhere
std::atomic<bool> g_opened{false};             // audio_open had a device: keep_stream looks after it from then on
std::atomic<AAudioStream*> g_lost{nullptr};    // a stream that reported an error or did not start
std::atomic<uint64_t> g_last_pull{0};          // when the device last asked for sound (or was started)
std::mutex g_wake_lock;
std::condition_variable g_wake;                // g_lost was set
// Per ~2 s, logged from the callback: how the device pulls (callbacks, frames per call) and how often the game's
// buffers ran out (underruns: silence played, and the game's buffers come back late, its clock stalls).
struct CbStats {
    uint64_t from_ns = 0, calls = 0, frames = 0, underruns = 0, silent_frames = 0, max_gap_ns = 0, last_ns = 0;
    int32_t min_frames = 1 << 30, max_frames = 0;
} g_cb;

void cb_stats(int32_t frames, size_t missing_bytes) {
    CbStats& s = g_cb;
    const uint64_t now = monotonic_ns();
    if (!s.from_ns) s.from_ns = now;
    if (s.last_ns) s.max_gap_ns = std::max(s.max_gap_ns, now - s.last_ns);
    s.last_ns = now;
    s.calls++, s.frames += uint64_t(frames);
    s.min_frames = std::min(s.min_frames, frames), s.max_frames = std::max(s.max_frames, frames);
    if (missing_bytes) s.underruns++, s.silent_frames += missing_bytes / 4;
    if (now - s.from_ns < 2'000'000'000ull) return;
    if (s.underruns || std::getenv("NX_AUDIO_STATS"))
        nx::log("audio: device pulled %llu times in %.1f s (%d..%d frames, longest %.1f ms apart); %llu underruns, "
                "%.0f ms of silence", (unsigned long long)s.calls, double(now - s.from_ns) / 1e9, s.min_frames,
                s.max_frames, double(s.max_gap_ns) / 1e6, (unsigned long long)s.underruns,
                double(s.silent_frames) / 48.0);
    s = {};
    s.from_ns = s.last_ns = now;
}

// The next `frames` of the ring (silence once it is empty), and the game's buffers that are due handed back.
void pull(void* out, int32_t frames) {
#if NX_DIAGNOSTICS_ON
    const uint64_t diag_start = monotonic_ns();
#endif
    auto* dst = static_cast<uint32_t*>(out);
    size_t missing = 0;
    uint64_t occupancy_now = 0, pending_now = 0;
    std::vector<void*> finished;
    {
        std::lock_guard lk(g_audio);
        const uint64_t occupancy = g_written - g_read;
        occupancy_now = occupancy;
        g_occ_min.store(std::min(g_occ_min.load(std::memory_order_relaxed), occupancy), std::memory_order_relaxed);
        g_occ_max.store(std::max(g_occ_max.load(std::memory_order_relaxed), occupancy), std::memory_order_relaxed);
        const uint64_t n = std::min<uint64_t>(uint64_t(frames), occupancy);
        for (uint64_t k = 0; k < n; k++) dst[k] = g_ring[(g_read + k) % kRingFrames];
        g_read += n;
        g_device += uint64_t(frames);
        missing = size_t(frames) - size_t(n);
        if (missing) std::memset(dst + n, 0, missing * 4);  // underrun: silence
        const uint64_t due = g_read + g_delay_frames.load(std::memory_order_relaxed);
        while (!g_pending.empty() && g_pending.front().end <= due) {
            finished.push_back(g_pending.front().ctx);
            g_pending.pop_front();
        }
        pending_now = g_pending.size();
    }
    cb_stats(frames, missing * 4);
    for (void* c : finished) g_done(c);
#if NX_DIAGNOSTICS_ON
    diag::audio_callback(diag_start, monotonic_ns(), frames, uint64_t(missing), occupancy_now, pending_now);
#endif
}

aaudio_data_callback_result_t audio_cb(AAudioStream*, void*, void* out, int32_t frames) {
    g_last_pull.store(monotonic_ns(), std::memory_order_relaxed);
    pull(out, frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void lose(AAudioStream* s) {
    {
        std::lock_guard lk(g_wake_lock);
        g_lost.store(s);
    }
    g_wake.notify_one();
}

// Android disconnects a stream for good when the output changes: headphones plugged in or out, Bluetooth connected or
// gone. A stream may not be closed from its own callback: keep_stream does it.
void error_cb(AAudioStream* s, void*, aaudio_result_t) { lose(s); }

// Opens a stream on the current output and, unless the app is in the background, starts it.
bool open_stream() {
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, 48000);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(b, audio_cb, nullptr);
    AAudioStreamBuilder_setErrorCallback(b, error_cb, nullptr);
    AAudioStream* s = nullptr;
    const bool opened = AAudioStreamBuilder_openStream(b, &s) == AAUDIO_OK && s;
    AAudioStreamBuilder_delete(b);
    if (!opened) return false;
    {
        std::lock_guard lk(g_audio);
        g_device = 0;
    }
    g_latency_ns.store(0, std::memory_order_relaxed);  // another output, another latency
    g_last_pull.store(monotonic_ns(), std::memory_order_relaxed);
    bool ok = true;
    {
        std::lock_guard lk(g_stream_lock);
        if (!g_paused) ok = AAudioStream_requestStart(s) == AAUDIO_OK;
        if (ok) g_stream = s;
    }
    if (ok)
        nx::log("audio: AAudio stream: %d frames per burst, buffer %d of %d frames, performance mode %d",
                int(AAudioStream_getFramesPerBurst(s)), int(AAudioStream_getBufferSizeInFrames(s)),
                int(AAudioStream_getBufferCapacityInFrames(s)), int(AAudioStream_getPerformanceMode(s)));
    else
        AAudioStream_close(s);
    return ok;
}

// Why the stream has to be replaced, or null.
const char* stream_trouble() {
    std::lock_guard lk(g_stream_lock);
    if (!g_stream) return nullptr;
    AAudioStream* lost = g_lost.load();
    if (lost == g_stream) return "Android disconnected it";
    if (lost) g_lost.compare_exchange_strong(lost, nullptr);  // one that is closed already
    if (AAudioStream_getState(g_stream) == AAUDIO_STREAM_STATE_DISCONNECTED) return "it is disconnected";
    // In case a device reports nothing. Bluetooth may take a while to start.
    if (!g_paused && int64_t(monotonic_ns() - g_last_pull.load(std::memory_order_relaxed)) > 4'000'000'000ll)
        return "it asked for no sound for 4 s";
    return nullptr;
}

// Replaces the stream when the output changes. All of the game's sound, films included, goes through it. While there
// is no stream the game's buffers are played to nowhere in real time, so that the game and its films do not wait.
void keep_stream() {
    using namespace std::chrono_literals;
    for (;;) {
        const char* why = nullptr;
        auto next = std::chrono::steady_clock::now();
        while (!(why = stream_trouble())) {
            bool paused;
            {
                std::lock_guard lk(g_stream_lock);
                paused = g_paused;
            }
            // In the background the game goes on, and so must its sound, to nowhere: FMOD takes an output that stands still for
            // broken and opens another one every second, none of which it gives up. Each then had a part in the mix for good.
            if (paused && g_stream_paused.load()) {
                int16_t nowhere[480 * 2];
                pull(nowhere, 480);
                next = std::max(next + 10ms, std::chrono::steady_clock::now() - 50ms);
                std::this_thread::sleep_until(next);
                continue;
            }
            std::unique_lock lk(g_wake_lock);
            g_wake.wait_for(lk, 250ms, [] { return g_lost.load() != nullptr; });
        }
        const uint64_t from = monotonic_ns();
        AAudioStream* old;
        {
            std::lock_guard lk(g_stream_lock);
            old = std::exchange(g_stream, nullptr);
        }
        std::this_thread::sleep_for(10ms);  // the callback that reported it may still be returning
        AAudioStream_close(old);
        g_lost.store(nullptr);
        nx::log("audio: the stream is gone (%s): opening another", why);
        for (uint32_t tries = 1; !open_stream(); tries++) {
            if (tries == 1) nx::log("audio: no output now: trying again twice a second");
            auto next = std::chrono::steady_clock::now();
            for (int k = 0; k < 50; k++) {
                int16_t nowhere[480 * 2];
                bool paused;
                {
                    std::lock_guard lk(g_stream_lock);
                    paused = g_paused;
                }
                if (!paused) pull(nowhere, 480);
                std::this_thread::sleep_until(next += 10ms);
            }
        }
        nx::log("audio: the sound is back after %.0f ms", double(monotonic_ns() - from) / 1e6);
    }
}
}  // namespace

bool audio_open(AudioDone done) {
    g_done = done;
    // NX_MUTE=1 (and headless test runs): no device, the callers pace themselves with a timer (as on Windows and macOS).
    if (headless() || std::getenv("NX_MUTE")) return false;
    if (!open_stream()) return false;
    g_opened.store(true);
    std::thread(keep_stream).detach();
    return true;
}

void audio_pause(bool paused) {
    std::lock_guard lk(g_stream_lock);
    g_paused = paused;
    if (!paused) g_stream_paused.store(false);
    if (!g_stream) return;  // open_stream starts it, or not
    if (paused) {
        AAudioStream_requestPause(g_stream);
        g_stream_paused.store(true);
        return;
    }
    g_last_pull.store(monotonic_ns(), std::memory_order_relaxed);
    // The output may have changed while the app was in the background.
    if (AAudioStream_requestStart(g_stream) != AAUDIO_OK) lose(g_stream);
}

// When the buffer starting at ring position `start` reaches the speaker: AAudio's last timestamp (a frame the device
// presented and when) moved by the frames between, the ring's queue ahead of it and the device's own buffer included.
// Every 8th buffer, smoothed (A/V sync, nvn_queue.cpp).
static void measure_latency(uint64_t start, uint64_t read, uint64_t device) {
    static uint32_t n = 0;
    if (n++ % 8) return;
    int64_t pos = 0, at = 0;
    std::unique_lock lk(g_stream_lock, std::try_to_lock);  // never waits: see g_stream_lock
    if (!lk || !g_stream || AAudioStream_getTimestamp(g_stream, CLOCK_MONOTONIC, &pos, &at) != AAUDIO_OK || at <= 0) {
        g_latency_early.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    lk.unlock();
    const int64_t frame = int64_t(device + (start - read));  // the device's index of the buffer's first frame
    const int64_t when = at + (frame - pos) * 1000000000ll / 48000;
    const int64_t now = int64_t(monotonic_ns());
    if (when <= now || when - now > 2000000000ll) {
        g_latency_early.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint64_t l = uint64_t(when - now), old = g_latency_ns.load(std::memory_order_relaxed);
    g_latency_ns.store(old ? old + (int64_t(l) - int64_t(old)) / 8 : l, std::memory_order_relaxed);
    g_latency_ok.fetch_add(1, std::memory_order_relaxed);
}

bool audio_submit(const void* data, size_t bytes, void* ctx) {
    if (!g_opened.load(std::memory_order_relaxed)) return false;
    uint64_t start, read, device;
#if NX_DIAGNOSTICS_ON
    uint64_t diag_pending = 0;
    bool diag_truncated = false;
#endif
    {
        std::lock_guard lk(g_audio);
        start = g_written, read = g_read, device = g_device;
        const uint64_t want = bytes / 4;
        const uint64_t n = std::min<uint64_t>(want, kRingFrames - (g_written - g_read));  // never more than a full ring
        if (n < want) g_truncations.fetch_add(1, std::memory_order_relaxed);
        const auto* src = static_cast<const uint8_t*>(data);
        for (uint64_t k = 0; k < n; k++) std::memcpy(&g_ring[(g_written + k) % kRingFrames], src + 4 * k, 4);
        g_written += n;
        g_pending.push_back({g_written, ctx});
        g_pending_max.store(std::max(g_pending_max.load(std::memory_order_relaxed), uint64_t(g_pending.size())),
                            std::memory_order_relaxed);
#if NX_DIAGNOSTICS_ON
        diag_pending = g_pending.size();
        diag_truncated = n < want;
#endif
    }
    measure_latency(start, read, device);
#if NX_DIAGNOSTICS_ON
    diag::audio_submit(diag_pending, diag_truncated);
#endif
    return true;
}

uint64_t audio_latency_ns() { return g_latency_ns.load(std::memory_order_relaxed); }

AudioDiagnostics audio_diagnostics() {
    const uint64_t mn = g_occ_min.load(std::memory_order_relaxed);
    return {mn == ~uint64_t(0) ? 0 : mn,
            g_occ_max.load(std::memory_order_relaxed),
            g_truncations.load(std::memory_order_relaxed),
            g_pending_max.load(std::memory_order_relaxed),
            g_latency_ok.load(std::memory_order_relaxed),
            g_latency_early.load(std::memory_order_relaxed)};
}

void audio_set_delay_ms(uint32_t ms) { g_delay_frames.store(std::min<uint32_t>(ms, 500) * 48, std::memory_order_relaxed); }

uint32_t audio_queued() {
    std::lock_guard lk(g_audio);
    return uint32_t(g_pending.size());
}

}  // namespace nx::plat
