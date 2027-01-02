#include "nvn_live_settings.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <mutex>

namespace nx::nvn {

namespace {

constexpr int kCount = int(Live::kCount);

int whole(const char* s) { return std::atoi(s); }
int one(const char* s) { return s[0] == '1'; }

struct Switch {
    const char* name;
    int unset;                  // without the variable
    int (*read)(const char*);
};
// In the order of Live.
constexpr Switch kSwitches[] = {
    {"NX_PERF_TEST", 0, [](const char* s) { return s[0] >= '1' && s[0] <= '4' ? s[0] - '0' : 0; }},
    {"NX_SKIP_HIDDEN", 0, [](const char* s) { return s[0] == '1' || s[0] == '2' ? s[0] - '0' : 0; }},
    {"NX_CLEARS_V2", 0, one},
    {"NX_KEEP_UPLOADS", 0, [](const char* s) { return s[0] == '1' || s[0] == '2' ? s[0] - '0' : 0; }},
    {"NX_LATE_RESULTS", 0, one},
    {"NX_EARLY_SUBMIT", 0, [](const char* s) { return std::clamp(whole(s), 0, 3); }},
    {"NX_PASS_TRIM", 0, one},
    {"NX_HANG_DIAGNOSIS", 0, whole},
    {"NX_HOLD_FPS", 0, [](const char* s) { return s[0] == '2' && !s[1] ? 2 : int(whole(s) > 0); }},
    {"NX_SHADOWS", 1, [](const char* s) { return s[0] == '0' || s[0] == '2' ? s[0] - '0' : 1; }},
    {"NX_MAP_RATE", 60, [](const char* s) { return std::clamp(whole(s), 5, 60); }},
    {"NX_NIER_MIN_SCALE", 6000, [](const char* s) { return int(std::clamp(std::atof(s), 0.3, 1.0) * 10000 + 0.5); }},
    {"NX_FPS_CAP", 0, [](const char* s) { return std::max(whole(s), 0); }},
    {"NX_DISABLE_BLOOM", 0, [](const char* s) { return int(s[0] == '1' || std::strcmp(s, "true") == 0); }},
    {"NX_HIDE_MINIMAP", 1, one},
    {"NX_SHOW_FPS", 0, one},
    {"NX_UPSCALE", 0, [](const char* s) { return s[0] >= '1' && s[0] <= '3' ? s[0] - '0' : 0; }},
    {"NX_DIRECT_LOOKUPS", 1, [](const char* s) { return s[0] == '0' || s[0] == '2' ? s[0] - '0' : 1; }},
    {"NX_LEAN_RESULTS", 1, [](const char* s) { return s[0] == '0' || s[0] == '2' || s[0] == '3' ? s[0] - '0' : 1; }},
    {"NX_LEAN_RECORDING", 1, [](const char* s) { return int(s[0] != '0'); }},
    {"NX_LEAN_CALLS", 1, [](const char* s) { return int(s[0] != '0'); }},
    {"NX_STILL_LIGHT", 1, [](const char* s) { return int(s[0] != '0'); }},
    {"NX_QUICK_WAKE", 0, [](const char* s) { return int(s[0] == '1'); }},
    {"NX_FAR_DETAIL", 0, one},
    {"NX_SHOW_LESS", 0, one},
    {"NX_EVEN_PACING", 0, one},
    {"NX_DPAD", 0, one},
    {"NX_FRAME_GEN", 0, one},
    {"NX_PASS_BARRIER_NARROW", 0, one},
    {"NX_AWAY_PAUSE", 1, [](const char* s) { return int(s[0] != '0'); }},
};
static_assert(std::size(kSwitches) == size_t(kCount));

struct Values {
    std::atomic<int> now[kCount], asked[kCount];
    std::mutex lock;  // asking and taking
    Values() {
        for (int k = 0; k < kCount; k++) {
            const char* e = std::getenv(kSwitches[k].name);
            now[k] = asked[k] = e ? kSwitches[k].read(e) : kSwitches[k].unset;
        }
    }
};
Values& values() {
    static Values& v = *new Values;
    return v;
}

}  // namespace

int live(Live k) { return values().now[int(k)].load(std::memory_order_relaxed); }
bool live_thirty() { return live(Live::FpsCap) <= 30 && live(Live::Test) != 2; }
int live_asked(Live k) { return values().asked[int(k)].load(std::memory_order_relaxed); }

LiveAnswer live_ask(const std::string& name, const std::string& value) {
    const auto* s = std::find_if(std::begin(kSwitches), std::end(kSwitches), [&](const Switch& x) { return name == x.name; });
    if (s == std::end(kSwitches)) return LiveAnswer::Restart;
    Values& v = values();
    const int k = int(s - kSwitches), to = s->read(value.c_str());
    std::lock_guard lk(v.lock);
    v.asked[k] = to;
    return LiveAnswer::Taken;
}

std::string live_text() {
    std::string s;
    for (int k = 1; k < kCount; k++) s += (k > 1 ? " " : "") + std::string(kSwitches[k].name + 3) + "=" + std::to_string(live(Live(k)));
    return s;
}

std::vector<LiveChange> live_take() {
    Values& v = values();
    std::vector<LiveChange> out;
    std::lock_guard lk(v.lock);
    for (int k = 0; k < kCount; k++) {
        const int from = v.now[k], to = v.asked[k];
        if (from == to) continue;
        v.now[k] = to;
        out.push_back({Live(k), kSwitches[k].name, from, to});
    }
    return out;
}

}  // namespace nx::nvn
