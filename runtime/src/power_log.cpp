// The battery's power next to the frame rate (Android; the Java side samples it once a second, GameActivity.java), so
// that settings can be compared by what they cost: a line every 10 s, with the frames shown meanwhile and the threads
// that used the most CPU time. NX_PERF_TEST adds the power to its averages (nvn_perf_test.cpp).
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#if defined(__linux__)
#include <dirent.h>
#include <unistd.h>
#endif

#include <nx/runtime.h>

#include "platform.h"

namespace nx::plat {

namespace {

std::atomic<uint64_t> g_samples{0};
std::atomic<uint32_t> g_milliwatts{0};
std::atomic<uint32_t> g_clocks[3]{};  // MHz, the slowest kind of core first

#if defined(__linux__)
// The process's threads by CPU time since the last call, in percent of one core, the busiest first.
std::string busiest_threads(double seconds) {
    struct Use {
        std::string name;
        uint64_t ticks = 0;
    };
    static std::map<int, uint64_t> before;
    std::map<int, uint64_t> now;
    std::map<std::string, uint64_t> by_name;  // helpers of one name together
    uint64_t all = 0;
    DIR* d = opendir("/proc/self/task");
    if (!d) return {};
    while (const dirent* e = readdir(d)) {
        const int tid = std::atoi(e->d_name);
        if (tid <= 0) continue;
        char path[64], text[512];
        std::snprintf(path, sizeof path, "/proc/self/task/%d/stat", tid);
        FILE* f = std::fopen(path, "r");
        if (!f) continue;
        text[std::fread(text, 1, sizeof text - 1, f)] = 0;
        std::fclose(f);
        const char *open = std::strchr(text, '('), *close = std::strrchr(text, ')');
        unsigned long user = 0, system = 0;
        if (!open || !close || std::sscanf(close + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &user, &system) != 2)
            continue;
        now[tid] = user + system;
        const auto it = before.find(tid);
        const uint64_t used = now[tid] - std::min<uint64_t>(now[tid], it == before.end() ? 0 : it->second);
        if (used) by_name[std::string(open + 1, close)] += used, all += used;
    }
    closedir(d);
    const bool first = before.empty();
    before.swap(now);
    if (first || seconds <= 0) return {};
    const double percent = 100.0 / (double(sysconf(_SC_CLK_TCK)) * seconds);
    std::vector<std::pair<uint64_t, std::string>> v;
    for (const auto& [name, ticks] : by_name) v.push_back({ticks, name});
    std::sort(v.rbegin(), v.rend());
    char b[64];
    std::snprintf(b, sizeof b, "; CPU %.0f%% of a core:", double(all) * percent);
    std::string s = b;
    for (size_t k = 0; k < v.size() && k < 10; k++) {
        std::snprintf(b, sizeof b, "%s %s %.0f%%", k ? "," : "", v[k].second.c_str(), double(v[k].first) * percent);
        s += b;
    }
    return s;
}

// The clocks: one core of each kind (their highest clocks differ), in MHz. Read once a second, so it is a sample only.
struct Clock {
    int cpu = 0;
    long most = 0, least = 0;  // what the system allows
    double sum = 0;
    int n = 0;
};
long read_khz(int cpu, const char* what) {
    char path[96];
    std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/%s", cpu, what);
    long v = 0;
    if (FILE* f = std::fopen(path, "r")) {
        if (std::fscanf(f, "%ld", &v) != 1) v = 0;
        std::fclose(f);
    }
    return v;
}
std::vector<Clock>& clocks() {
    static std::vector<Clock> all = [] {
        std::vector<Clock> v;
        for (int cpu = 0; cpu < 32; cpu++) {
            const long most = read_khz(cpu, "cpuinfo_max_freq");
            if (most && (v.empty() || v.back().most != most)) v.push_back({cpu, most});
        }
        return v;
    }();
    return all;
}
void sample_clocks() {
    int k = 0;
    for (Clock& c : clocks()) {
        const long now = read_khz(c.cpu, "scaling_cur_freq");
        if (now) c.sum += double(now) / 1000, c.n++;
        if (k < 3) g_clocks[k++].store(uint32_t(now / 1000), std::memory_order_relaxed);
    }
}
std::string clocks_now() {
    std::string s;
    for (const Clock& c : clocks()) {
        char b[96];
        std::snprintf(b, sizeof b, "%scpu%d %ld, allowed %ld to %ld", s.empty() ? "" : "; ", c.cpu, read_khz(c.cpu, "scaling_cur_freq") / 1000,
                      read_khz(c.cpu, "scaling_min_freq") / 1000, read_khz(c.cpu, "scaling_max_freq") / 1000);
        s += b;
    }
    return s;
}
std::string clocks_text() {
    std::string s;
    for (Clock& c : clocks()) {
        char b[96];
        std::snprintf(b, sizeof b, "%s cpu%d %.0f of %ld (least allowed %ld)", s.empty() ? "; MHz:" : ",", c.cpu, c.n ? c.sum / c.n : 0.0,
                      read_khz(c.cpu, "scaling_max_freq") / 1000, read_khz(c.cpu, "scaling_min_freq") / 1000);
        s += b, c.sum = 0, c.n = 0;
    }
    return s;
}
#else
std::string busiest_threads(double) { return {}; }
void sample_clocks() {}
std::string clocks_now() { return {}; }
std::string clocks_text() { return {}; }
#endif

}  // namespace

// From one thread. Devices give the current in microamperes, a few in milliamperes, and disagree on its sign.
void battery_sample(int64_t current, int millivolts, int percent, int tenths_celsius, bool plugged) {
    int64_t ua = current < 0 ? -current : current;
    if (ua < 20'000) ua *= 1000;  // no device plays on under 20 mA
    const double watts = double(ua) / 1e6 * double(millivolts) / 1e3;
    if (current == INT64_MIN || millivolts <= 0 || watts <= 0 || watts > 100) return;
    sample_clocks();
    if (!plugged) g_milliwatts.store(uint32_t(watts * 1000), std::memory_order_relaxed), g_samples.fetch_add(1, std::memory_order_release);
    static uint64_t from = 0, frames = 0;
    static double sum = 0;
    static int n = 0;
    const uint64_t now = monotonic_ns();
    if (!from) {
        from = now, frames = g_frame.load(), busiest_threads(0);
        return;
    }
    sum += watts, n++;
    if (now - from < 10'000'000'000ull) return;
    const double s = double(now - from) / 1e9;
    log("power: %.1f W from the battery%s, %.1f fps, battery %d%%, %.1f C%s%s", sum / n,
        plugged ? " (plugged in: not what the game uses)" : "", double(g_frame.load() - frames) / s, percent,
        tenths_celsius / 10.0, busiest_threads(s).c_str(), clocks_text().c_str());
    from = now, frames = g_frame.load(), sum = 0, n = 0;
}

// The last sample in watts and how many there have been; none while the device is plugged in.
double battery_watts(uint64_t& samples) {
    samples = g_samples.load(std::memory_order_acquire);
    return double(g_milliwatts.load(std::memory_order_relaxed)) / 1000.0;
}

void log_clocks(const char* prefix) {
    if (const std::string s = clocks_now(); !s.empty()) log("%s: MHz now: %s", prefix, s.c_str());
}

int cpu_clock(int kind) { return kind >= 0 && kind < 3 ? int(g_clocks[kind].load(std::memory_order_relaxed)) : 0; }

}  // namespace nx::plat
