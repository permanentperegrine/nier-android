#include "achievement_record.h"

#if !defined(NX_PUBLIC)

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nx/runtime.h>

#include "achievement_save.h"
#include "achievement_scan.h"
#include "gear_use.h"
#include "item_use.h"
#include "live_scan.h"
#include "platform.h"

namespace nier::achievements {

namespace {

using namespace nx;
using live::read_memory;

constexpr const char* kFile = "nier-achievements.txt";
constexpr long kMostFile = 1 << 20;
constexpr int kNumbers = 47;

// Offsets in update 1.0.3.
constexpr uint64_t kUnlock = 0x9a6ad8;    // unlock(object, user, number): what all the others end in
constexpr uint64_t kAsk = 0x9a6be8;       // whether it is unlocked, with the same arguments
constexpr uint64_t kPlain = 0x857490;     // unlock(number)
constexpr uint64_t kCounted = 0x857590;   // one more of what is counted for (number)
constexpr uint64_t kObject = 0x12c5060;   // where the object's address is
constexpr uint64_t kData = 0x12b5d10;     // where the address of the player's data is
constexpr uint64_t kBefore = 0xc;         // the block that a save holds starts this much before it
constexpr uint64_t kSkip = 0x12b8670;     // where the address of a word is with which, when negative, nothing is unlocked
constexpr uint64_t kCounters = 0x304f0;   // 8 bytes in the player's data; the fish caught follow after 0x10

const LoadedModule* g_main = nullptr;
uint64_t g_unlock = 0, g_ask = 0, g_plain = 0, g_counted = 0;

struct Event {
    char what;  // u: unlock, p: plain, c: counted
    uint32_t number;
    uint64_t frame, from, result;
};
std::mutex g_lock;
std::vector<Event> g_events;
std::map<std::pair<char, uint32_t>, uint32_t> g_times;

std::atomic<bool> g_want{false}, g_asked{false};
uint8_t g_answers[kNumbers];  // written before g_asked is
std::atomic<uint64_t> g_seen{0}, g_said{0}, g_proven{0};  // a bit for each number

template <class T>
T get(uint64_t a) {
    T v{};
    if (a >= 0x10000) read_memory(a, &v, sizeof v);
    return v;
}

void note(char what, uint32_t number, uint64_t from, uint64_t result) {
    std::lock_guard lk(g_lock);
    // The game may report the same one again and again: the first times, then ever more rarely.
    const uint32_t n = ++g_times[{what, number}];
    if ((n > 4 && (n & (n - 1))) || g_events.size() >= 200) return;
    g_events.push_back({what, number, g_frame.load(), from, result});
}

void unlock_hook(CPU& c) {
    const uint32_t number = uint32_t(c.x[2]);
    const uint64_t from = c.x[30];
    call(c, g_unlock);
    if (number < uint32_t(kNumbers)) g_seen.fetch_or(uint64_t(1) << number);
    note('u', number, from, uint32_t(c.x[0]));
}
void plain_hook(CPU& c) {
    note('p', uint32_t(c.x[0]), c.x[30], 0);
    call(c, g_plain);
}
void counted_hook(CPU& c) {
    note('c', uint32_t(c.x[0]), c.x[30], 0);
    call(c, g_counted);
}

class Out {
public:
    Out() : file_(plat::fopen_utf8(plat::data_root() + "/../Download/" + kFile, "ab")) {
        if (file_ && std::fseek(file_, 0, SEEK_END) == 0 && std::ftell(file_) > kMostFile) std::fclose(file_), file_ = nullptr;
    }
    ~Out() {
        if (file_) std::fclose(file_);
    }
    Out(const Out&) = delete;
    Out& operator=(const Out&) = delete;
    __attribute__((format(printf, 2, 3))) void line(const char* fmt, ...) {
        if (!file_) return;
        va_list args;
        va_start(args, fmt);
        std::vfprintf(file_, fmt, args);
        va_end(args);
        std::fputc('\n', file_);
    }

private:
    FILE* file_;
};

std::string where(uint64_t a) {
    char s[40];
    const bool in = g_main && a - g_main->base < g_main->size;
    std::snprintf(s, sizeof s, in ? "main+%llx" : "%llx", (unsigned long long)(in ? a - g_main->base : a));
    return s;
}

// The object that the game's calls go on to: 0 when this version of the game has none.
uint64_t platform_object() {
    const uint64_t object = get<uint64_t>(get<uint64_t>(g_main->base + kObject));
    return object ? get<uint64_t>(object + 0x50) : 0;
}

int kinds_of_fish(uint64_t data) {
    const uint32_t fish[2] = {get<uint32_t>(data + kCounters + 0x10), get<uint32_t>(data + kCounters + 0x14)};
    return __builtin_popcount(fish[0]) + __builtin_popcount(fish[1] & 0xffe00000u);
}

std::string counters() {
    uint8_t b[8] = {};
    const uint64_t data = get<uint64_t>(g_main->base + kData);
    if (!data || !read_memory(data + kCounters, b, sizeof b)) return "not known";
    std::string s;
    for (uint8_t v : b) s += (s.empty() ? "" : " ") + std::to_string(v);
    return s + ", kinds of fish " + std::to_string(kinds_of_fish(data));
}

// Every place in the code that unlocks one: whether the listener misses any, and where the story's are.
void report_sites(Out& out) {
    std::vector<uint32_t> text(g_main->info->text_size / 4);
    const uint64_t base = g_main->base + g_main->info->text, m = g_main->base;
    if (!read_memory(base, text.data(), text.size() * 4)) return;
    // The first instruction of these is the listener's jump by now, which is no matter here.
    const auto sites = find_sites(base, text.data(), text.size(), {{m + kUnlock, 2}, {m + kPlain, 0}, {m + kCounted, 0}, {m + kAsk, 2}});
    for (const Site& s : sites) out.line("site %s calls %s number %d", where(s.at).c_str(), where(s.to).c_str(), s.number);
    // Also as addresses in the tables: scripts may reach them that way.
    const uint64_t from = (m + g_main->info->ro + 7) & ~uint64_t(7), to = m + g_main->info->data + g_main->info->data_size;
    std::vector<uint64_t> data((to - from) / 8);
    read_memory(from, data.data(), data.size() * 8);
    for (size_t k = 0; k < data.size(); k++)
        for (uint64_t f : {kUnlock, kAsk, kPlain, kCounted, uint64_t(0x8576b0)})
            if (data[k] == m + f) out.line("table %s has %s", where(from + k * 8).c_str(), where(data[k]).c_str());
    out.line("sites: %zu", sites.size());
}

// The save as the game has it, and what it proves; the marks of the story when they changed, to learn which mean what.
void look_at_save(std::vector<std::string>& say, std::vector<std::string>& last_marks) {
    const uint64_t data = get<uint64_t>(g_main->base + kData);
    std::vector<uint8_t> save(kSaveSize);
    if (!data || !read_memory(data - kBefore, save.data(), save.size())) return;
    uint32_t pods = 0;
    for (uint32_t k = 0; k < 3; k++) pods |= uint32_t(use::has_pod(k)) << k;
    const uint64_t is = proven(save.data(), save.size(), pods);
    const std::string frame = "frame " + std::to_string(g_frame.load());
    std::string s;
    for (int k = 0; k < kNumbers; k++) s += is >> k & 1 ? '1' : '0';
    say.push_back(frame + ": the save proves: " + s);
    g_proven.fetch_or(is);
    auto marks = story_marks(save.data(), save.size());
    if (marks == last_marks) return;
    s.clear();
    for (const std::string& m : marks)
        if (!std::binary_search(last_marks.begin(), last_marks.end(), m)) s += " +" + m;
    for (const std::string& m : last_marks)
        if (!std::binary_search(marks.begin(), marks.end(), m)) s += " -" + m;
    say.push_back(frame + ": marks of the story:" + s);
    last_marks = std::move(marks);
}

// A number that changes when the game has loaded or written a save: of the story's text, which it makes anew only then.
uint64_t text_sum() {
    const uint64_t data = get<uint64_t>(g_main->base + kData);
    std::vector<uint64_t> w(0x30480 / 8);
    if (!data || !read_memory(data - kBefore + 0x7c, w.data(), w.size() * 8)) return 0;
    uint64_t sum = 0;
    for (uint64_t v : w) sum = (sum ^ v) * 0x100000001b3ull;
    return sum;
}

void keep_state(size_t seen, int unlocked) {
    if (FILE* f = plat::fopen_utf8(plat::data_root() + "/achievement_state.txt", "wb")) std::fprintf(f, "%zu %d", seen, unlocked), std::fclose(f);
}

void run() {
    plat::set_thread_name("nier-achieve");
    while (!use::watched() || !use::player_present()) plat::sleep_ns(1'000'000'000ll);
    plat::sleep_ns(5'000'000'000ll);
    {
        Out out;
        const std::time_t now = std::time(nullptr);
        char date[32] = {};
        std::tm tm{};
        localtime_r(&now, &tm);
        std::strftime(date, sizeof date, "%F %T", &tm);
        out.line("\n=== achievements: %s, frame %llu, hooks %d %d %d", date, (unsigned long long)g_frame.load(), g_unlock != 0, g_plain != 0, g_counted != 0);
        const uint64_t p = platform_object(), table = p ? get<uint64_t>(p) : 0;
        out.line("goes on to: %s, table %s, unlock %s, ask %s; the word that stops it: %d", where(p).c_str(), where(table).c_str(),
                 where(table ? get<uint64_t>(table + 0x18) : 0).c_str(), where(table ? get<uint64_t>(table + 0x20) : 0).c_str(),
                 get<int32_t>(get<uint64_t>(g_main->base + kSkip)));
        report_sites(out);
    }
    g_want = true;
    std::map<uint32_t, bool> seen;
    std::string last_answers, last_counters;
    int unlocked = -1;
    bool away = false;
    // The save is looked at only a while after it was loaded or written: what is earned in play comes from the listener, and must
    // not be taken for something earned earlier.
    int look = 4;
    uint64_t last_sum = 0;
    std::vector<std::string> last_marks;
    for (unsigned turn = 0;; turn++) {
        plat::sleep_ns(500'000'000ll);
        std::vector<Event> events;
        {
            std::lock_guard lk(g_lock);
            events.swap(g_events);
        }
        const bool present = use::player_present();
        if (!present) away = true;
        // After a menu or a load the answers may be another save's; after an unlock they may have changed.
        if (present && (away || !events.empty())) away = false, g_want = true;
        std::vector<std::string> say;
        for (const Event& e : events) {
            char b[160];
            std::snprintf(b, sizeof b, "frame %llu: %s %u from %s, returned %llx", (unsigned long long)e.frame,
                          e.what == 'u' ? "unlock" : e.what == 'p' ? "asked to unlock" : "counted for", e.number, where(e.from).c_str(), (unsigned long long)e.result);
            say.push_back(b);
            if (e.what == 'u' && e.number < uint32_t(kNumbers)) seen[e.number] = true;
        }
        if (g_asked.exchange(false)) {
            std::string s;
            unlocked = 0;
            for (uint8_t a : g_answers) s += a ? '1' : '0', unlocked += a != 0;
            if (s != last_answers) last_answers = s, say.push_back("frame " + std::to_string(g_frame.load()) + ": unlocked says the game: " + s);
        }
        if (present)
            if (const std::string s = counters(); s != last_counters) last_counters = s, say.push_back("frame " + std::to_string(g_frame.load()) + ": counters " + s);
        if (use::loading()) look = 4;
        if (present && turn % 8 == 0)
            if (const uint64_t sum = text_sum(); sum != last_sum) last_sum = sum, look = 4;
        if (present && look > 0 && --look == 0) look_at_save(say, last_marks);
        if (say.empty()) continue;
        Out out;
        for (const std::string& s : say) out.line("%s", s.c_str());
        keep_state(seen.size(), unlocked);
    }
}

}  // namespace

void tick(CPU& c) {
    if (!g_want.load(std::memory_order_relaxed) || g_asked.load() || !use::player_present()) return;
    const uint64_t object = ld<uint64_t>(g_main->base + kObject);
    if (!object) return;
    g_want = false;
    uint64_t said = 0;
    for (int k = 0; k < kNumbers; k++) {
        c.x[0] = object, c.x[1] = 0, c.x[2] = uint64_t(k);
        call(c, g_main->base + kAsk);
        g_answers[k] = uint32_t(c.x[0]) != 0;
        said |= uint64_t(g_answers[k]) << k;
    }
    g_said = said;
    g_asked = true;
}

bool state(State& s) {
    if (!g_main) return false;
    // The answers first: what is unlocked in between is then in both, and counts as new.
    s.said = g_said.load() | g_proven.load(), s.seen = g_seen.load();
    std::fill(std::begin(s.counts), std::end(s.counts), -1);
    const uint64_t data = use::player_present() ? get<uint64_t>(g_main->base + kData) : 0;
    uint8_t b[8] = {};
    if (!data || !read_memory(data + kCounters, b, sizeof b)) return true;
    std::copy(std::begin(b), std::end(b), s.counts);
    s.counts[8] = kinds_of_fish(data);
    return true;
}

std::vector<uint64_t> behind() {
    if (!g_main) return {};
    const uint64_t p = platform_object(), table = p ? get<uint64_t>(p) : 0;
    if (!table) return {};
    return {get<uint64_t>(table + 0x18), get<uint64_t>(table + 0x20)};
}

void install() {
    g_main = module_at(find_symbol("nnMain"));
    if (!g_main) return;
    const auto is = [](uint64_t at, std::initializer_list<uint32_t> words) {
        if (g_main->info->text_size < at + 4 * words.size()) return false;
        for (uint32_t w : words) {
            if (ld<uint32_t>(g_main->base + at) != w) return false;
            at += 4;
        }
        return true;
    };
    if (!is(kUnlock, {0xa9bd7bfd, 0xa90157f6, 0x910003fd, 0xa9024ff4, 0xf9400008, 0xb4000388}) ||
        !is(kAsk, {0xa9bd7bfd, 0xa90157f6, 0x910003fd, 0xa9024ff4, 0xf9400016, 0xb4000236}) ||
        !is(kPlain, {0xa9be7bfd, 0xa9014ff4, 0x910003fd, 0xd0005374, 0xf9403a94}) || !is(kCounted, {0xa9be7bfd, 0xa9014ff4, 0x910003fd, 0xd0005374, 0xf9403a94}))
        return g_main = nullptr, log("achievements: the game's code is not as expected: nothing is recorded");
    g_unlock = hook_function(g_main->base + kUnlock, unlock_hook);
    g_plain = hook_function(g_main->base + kPlain, plain_hook);
    g_counted = hook_function(g_main->base + kCounted, counted_hook);
    log("achievements: listening, hooks %d %d %d", g_unlock != 0, g_plain != 0, g_counted != 0);
    std::thread(run).detach();
}

}  // namespace nier::achievements

#endif
