#pragma once
// The NX_* switches that can change while the game runs (NieR's menu on the back button, GameMenu.java). Each starts as the
// environment has it; a new value is only asked for with live_ask, from any thread, and taken by the replay between two
// submits (live_take, perf_begin_submit in nvn_perf_test.cpp), so that a submit is replayed with one value throughout.
#include <string>
#include <vector>

namespace nx::nvn {

enum class Live : int {
    Test,         // NX_PERF_TEST, 0: none
    SkipHidden,   // NX_SKIP_HIDDEN
    Clears,       // NX_CLEARS_V2
    KeepUploads,  // NX_KEEP_UPLOADS
    LateResults,  // NX_LATE_RESULTS
    EarlyParts,   // NX_EARLY_SUBMIT
    PassTrim,     // NX_PASS_TRIM
    HangDiagnosis,  // NX_HANG_DIAGNOSIS: 0 off, 1 the passes are noted, 2 and cut (nvn_gpu_trail.cpp)
    HoldFps,      // NX_HOLD_FPS: 1 lowered when needed, 2 always at the floor
    Shadows,      // NX_SHADOWS
    MapRate,      // NX_MAP_RATE
    MinScale,     // NX_NIER_MIN_SCALE, in ten thousandths
    FpsCap,       // NX_FPS_CAP; 0: not set
    NoBloom,      // NX_DISABLE_BLOOM
    HideMinimap,  // NX_HIDE_MINIMAP
    ShowFps,      // NX_SHOW_FPS
    Upscale,      // NX_UPSCALE
    Lookups,      // NX_DIRECT_LOOKUPS
    LeanResults,  // NX_LEAN_RESULTS
    LeanRecording,  // NX_LEAN_RECORDING
    LeanCalls,    // NX_LEAN_CALLS
    StillLight,   // NX_STILL_LIGHT
    QuickWake,    // NX_QUICK_WAKE
    FarDetail,    // NX_FAR_DETAIL
    ShowLess,     // NX_SHOW_LESS
    EvenPacing,   // NX_EVEN_PACING
    Dpad,         // NX_DPAD (games/nier/dpad.h)
    FrameGen,     // NX_FRAME_GEN
    LessWaiting,  // NX_PASS_BARRIER_NARROW
    AwayPause,    // NX_AWAY_PAUSE
    kCount
};

int live(Live k);  // from any thread; the environment is read with the first call

enum class LiveAnswer { Taken, Restart };  // Restart: not one of these
LiveAnswer live_ask(const std::string& name, const std::string& value);
bool live_thirty();  // the game is to run in its own 30 fps mode: NX_FPS_CAP up to 30 or not set, and no power test, which paces 60
int live_asked(Live k);  // what it will be after the next live_take

struct LiveChange {
    Live which;
    const char* name;
    int from, to;
};
std::string live_text();  // what is on, without the test: "SKIP_HIDDEN=1 ..."
std::vector<LiveChange> live_take();  // what was asked for since the last call is on from now

}  // namespace nx::nvn
