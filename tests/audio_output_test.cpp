// The sound goes on when Android's audio output changes (runtime/src/platform_android_audio.cpp), on a made-up AAudio
// whose streams end for good when the output changes, as Android's do:
//   g++ -std=c++20 -O2 -pthread -D__ANDROID__ -Itests/fake_aaudio -Iruntime/include -Iruntime/src tests/audio_output_test.cpp
//       runtime/src/platform_android_audio.cpp -o /tmp/audio_output_test && /tmp/audio_output_test
#include <aaudio/AAudio.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

#include "platform.h"

using namespace std::chrono_literals;

namespace nx {
void log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    std::printf("  ");
    std::vprintf(fmt, a);
    std::printf("\n");
    va_end(a);
}
namespace plat {
uint64_t monotonic_ns() { return uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()); }
bool headless() { return false; }
}  // namespace plat
}  // namespace nx

// ---- the made-up AAudio -------------------------------------------------------------------------------------------
struct AAudioStreamBuilder {
    AAudioStream_dataCallback data = nullptr;
    AAudioStream_errorCallback error = nullptr;
};
struct AAudioStream {
    AAudioStreamBuilder with;
    std::atomic<bool> running{false}, gone{false}, stuck{false}, closing{false};
    std::thread puller;
};
static std::mutex g_streams;
static AAudioStream* g_now = nullptr;  // the open one
static std::atomic<int> g_open{0}, g_opened{0}, g_mistakes{0};
static std::atomic<bool> g_no_output{false};
static std::atomic<uint64_t> g_heard{0};  // frames with sound in them that reached a device
static thread_local bool t_in_callback = false;

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** b) { return *b = new AAudioStreamBuilder, AAUDIO_OK; }
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder*, int32_t) {}
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder* b, AAudioStream_dataCallback f, void*) { b->data = f; }
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder* b, AAudioStream_errorCallback f, void*) { b->error = f; }
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder* b) { return delete b, AAUDIO_OK; }
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder* b, AAudioStream** out) {
    if (g_no_output) return AAUDIO_ERROR_UNAVAILABLE;
    auto* s = new AAudioStream;
    s->with = *b;
    s->puller = std::thread([s] {
        t_in_callback = true;
        int16_t pcm[240 * 2];
        while (!s->closing) {
            std::this_thread::sleep_for(5ms);
            if (!s->running || s->gone || s->stuck) continue;
            s->with.data(s, nullptr, pcm, 240);
            for (int k = 0; k < 240; k++) g_heard += pcm[2 * k] != 0;
        }
    });
    if (++g_open > 1) g_mistakes++, std::printf("two streams at once\n");
    g_opened++;
    std::lock_guard lk(g_streams);
    *out = g_now = s;
    return AAUDIO_OK;
}
aaudio_result_t AAudioStream_requestStart(AAudioStream* s) {
    if (s->gone) return AAUDIO_ERROR_DISCONNECTED;
    return s->running = true, AAUDIO_OK;
}
aaudio_result_t AAudioStream_requestPause(AAudioStream* s) { return s->running = false, AAUDIO_OK; }
aaudio_result_t AAudioStream_close(AAudioStream* s) {  // waits for the callback, like the real one
    if (t_in_callback) g_mistakes++, std::printf("closed from a callback\n");
    {
        std::lock_guard lk(g_streams);
        if (g_now == s) g_now = nullptr;
    }
    s->closing = true;
    s->puller.join();
    g_open--;
    delete s;
    return AAUDIO_OK;
}
aaudio_stream_state_t AAudioStream_getState(AAudioStream* s) {
    return s->gone ? AAUDIO_STREAM_STATE_DISCONNECTED : AAUDIO_STREAM_STATE_STARTED;
}
aaudio_result_t AAudioStream_getTimestamp(AAudioStream*, int32_t, int64_t*, int64_t*) { return AAUDIO_ERROR_UNAVAILABLE; }
int32_t AAudioStream_getFramesPerBurst(AAudioStream*) { return 240; }
int32_t AAudioStream_getBufferSizeInFrames(AAudioStream*) { return 480; }
int32_t AAudioStream_getBufferCapacityInFrames(AAudioStream*) { return 960; }
int32_t AAudioStream_getPerformanceMode(AAudioStream*) { return AAUDIO_PERFORMANCE_MODE_LOW_LATENCY; }

// The output changes: the stream is dead, and Android tells it from a thread of its own (`tell`), or not.
static void change_output(bool tell) {
    std::lock_guard lk(g_streams);
    if (!g_now) return;
    g_now->gone = true;
    if (!tell) return;
    std::thread([s = g_now] {
        t_in_callback = true;
        if (s->with.error) s->with.error(s, nullptr, AAUDIO_ERROR_DISCONNECTED);
    }).join();
}

// ---- the game: 5 ms blocks, at most 8 on their way, submitted under the lock their return needs (hle_audio.cpp) ----
static std::mutex g_game;
static std::vector<int> g_free;
static int16_t g_blocks[8][240 * 2];
static std::atomic<uint64_t> g_returned{0};
static std::atomic<bool> g_quit{false};

static void done(void* ctx) {
    std::lock_guard lk(g_game);
    g_free.push_back(int((static_cast<int16_t*>(ctx) - g_blocks[0]) / (240 * 2)));
    g_returned++;
}
static void game() {
    while (!g_quit) {
        {
            std::lock_guard lk(g_game);
            while (!g_free.empty()) {
                const int k = g_free.back();
                g_free.pop_back();
                nx::plat::audio_submit(g_blocks[k], sizeof g_blocks[k], g_blocks[k]);
            }
        }
        std::this_thread::sleep_for(1ms);
    }
}

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}
// Whether sound reaches a device, and the game gets its blocks back, during the next 300 ms.
static bool heard() {
    const uint64_t h = g_heard;
    std::this_thread::sleep_for(300ms);
    return g_heard - h > 4800;
}
static bool returned() {
    const uint64_t r = g_returned;
    std::this_thread::sleep_for(300ms);
    return g_returned - r > 20;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::thread([] {  // a deadlock must not hang the test run
        std::this_thread::sleep_for(40s);
        std::printf("FAILED: stuck\n");
        std::_Exit(1);
    }).detach();
    for (int k = 0; k < 8; k++) {
        g_free.push_back(k);
        for (auto& v : g_blocks[k]) v = 1000;
    }
    check(nx::plat::audio_open(done), "the output opens");
    std::thread player(game);
    check(heard(), "sound at the start");

    change_output(true);
    std::this_thread::sleep_for(200ms);
    check(heard() && g_opened == 2, "headphones plugged in: the sound goes on, on a new stream");
    change_output(true);
    std::this_thread::sleep_for(200ms);
    check(heard() && g_opened == 3, "headphones unplugged: the same");

    change_output(false);
    std::this_thread::sleep_for(500ms);
    check(heard(), "a change that Android did not report");

    g_no_output = true;
    change_output(true);
    std::this_thread::sleep_for(100ms);
    check(returned() && returned() && returned(), "no output for a while: the game still gets its blocks back");
    g_no_output = false;
    std::this_thread::sleep_for(700ms);
    check(heard(), "the output is there again: so is the sound");

    nx::plat::audio_pause(true);
    std::this_thread::sleep_for(50ms);
    change_output(true);
    std::this_thread::sleep_for(300ms);
    check(!heard() && returned(), "a change in the background: silent, and the game still gets its blocks back");
    nx::plat::audio_pause(false);
    check(heard(), "back in the app: the sound is there");

    for (int k = 0; k < 100; k++) {
        change_output(k % 7 != 0);
        if (k % 9 == 0) nx::plat::audio_pause(true), nx::plat::audio_pause(false);
        std::this_thread::sleep_for(std::chrono::milliseconds(k % 23));
    }
    std::this_thread::sleep_for(500ms);
    check(heard(), "after a hundred changes in a row");

    {
        std::lock_guard lk(g_streams);
        if (g_now) g_now->stuck = true;
    }
    std::this_thread::sleep_for(4500ms);
    check(heard(), "a stream that stops asking for sound is replaced");
    check(g_open == 1 && g_mistakes == 0, "one stream at a time, none closed from a callback");

    g_quit = true;
    player.join();
    std::printf(g_failed ? "%d failed\n" : "audio output: ok\n", g_failed);
    std::_Exit(g_failed ? 1 : 0);  // keep_stream runs for as long as the app
}
