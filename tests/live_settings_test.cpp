// The switches that change while the game runs (nvn_live_settings.h).
#include <cstdio>
#include <cstdlib>

#include "nvn/nvn_live_settings.h"

using namespace nx::nvn;

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

int main() {
#if defined(_WIN32)
    _putenv_s("NX_FPS_CAP", "60"), _putenv_s("NX_SKIP_HIDDEN", "2"), _putenv_s("NX_NIER_MIN_SCALE", "0.8333");
#else
    setenv("NX_FPS_CAP", "60", 1), setenv("NX_SKIP_HIDDEN", "2", 1), setenv("NX_NIER_MIN_SCALE", "0.8333", 1);
#endif
    check(live(Live::SkipHidden) == 2 && live(Live::MinScale) == 8333, "the environment's");
    check(live(Live::Shadows) == 1 && live(Live::HangDiagnosis) == 0 && live(Live::MapRate) == 60 && live(Live::Test) == 0, "unset ones");
    check(live_text().starts_with("SKIP_HIDDEN=2 CLEARS_V2=0 ") && live_text().find("PERF_TEST") == std::string::npos, "as text, without the test");
    check(live_take().empty(), "nothing asked for");
    check(live_ask("NX_PERF_TEST", "3") == LiveAnswer::Taken, "the flicker test");
    check(live(Live::Test) == 0 && live_asked(Live::Test) == 3, "not before it is taken");
    auto c = live_take();
    check(c.size() == 1 && c[0].which == Live::Test && c[0].from == 0 && c[0].to == 3 && live(Live::Test) == 3, "taken");
    check(live_take().empty(), "only once");
    live_ask("NX_SHADOWS", "0"), live_ask("NX_SHADOWS", "1");
    check(live_take().empty(), "there and back is no change");
    check(live(Live::Upscale) == 0 && live_ask("NX_UPSCALE", "2") == LiveAnswer::Taken && live_take().size() == 1 && live(Live::Upscale) == 2, "the upscaling");
    check(live_ask("NX_UPSCALE", "3") == LiveAnswer::Taken && live_take().size() == 1 && live(Live::Upscale) == 3, "the upscaling in one pass");
    check(live(Live::HoldFps) == 0 && live_ask("NX_HOLD_FPS", "2") == LiveAnswer::Taken && live_take().size() == 1 && live(Live::HoldFps) == 2, "the 3D resolution's floor");
    check(live(Live::Lookups) == 1 && live(Live::LeanResults) == 1, "on without the variable");
    check(live_ask("NX_DIRECT_LOOKUPS", "0") == LiveAnswer::Taken && live_take().size() == 1 && live(Live::Lookups) == 0, "the shaders as translated");
    check(live(Live::FarDetail) == 0 && live_ask("NX_FAR_DETAIL", "1") == LiveAnswer::Taken && live_take().size() == 1 && live(Live::FarDetail) == 1, "distant objects");
    live_ask("NX_HOLD_FPS", "75"), live_take();
    check(live(Live::HoldFps) == 1, "an older value of it");
    check(live_ask("NX_REPLAY_THREAD", "1") == LiveAnswer::Restart, "not one of them");
    check(!live_thirty() && live_ask("NX_FPS_CAP", "30") == LiveAnswer::Taken && !live_thirty(), "60 fps until it is taken");
    check(live_take().size() == 1 && live_thirty(), "30 fps, a mode of the game, during play");
    check(live_ask("NX_PERF_TEST", "2") == LiveAnswer::Taken && live_take().size() == 1 && !live_thirty(), "the power test paces 60, from 30 too");
    live_ask("NX_PERF_TEST", "0"), live_take();
    check(live_thirty() && live_ask("NX_FPS_CAP", "40") == LiveAnswer::Taken && live_take().size() == 1 && !live_thirty(), "and out of 30");
    std::puts("ok");
}
