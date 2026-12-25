// The second screen's view of the running game (SecondScreen.java, GameActivity.java): the player's items, live, and
// recordings for finding the rest (the map, the quests) in a text file, Download/nier-probe.txt. One thread, started
// by the panel; it only reads the game's memory (live_scan.h), so nothing here can change the game.
#if defined(__ANDROID__)

#include <jni.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nx/runtime.h>

#include "import/nier_shaders.h"
#include "kernel.h"
#include "live_scan.h"
#include "platform.h"

namespace nx {

namespace {

using namespace nier::live;

enum Command { kFindItems = 1, kRecordScreen = 2, kRecordWalk = 3 };

std::mutex g_lock;  // everything below
std::condition_variable g_wake;
std::deque<int> g_commands;
std::string g_status;               // what the thread is doing, for the panel ("": nothing)
std::vector<Slot> g_items;          // the player's table
uint32_t g_money = 0;
bool g_found = false;
std::map<uint32_t, std::string> g_names;
float g_player[3] = {};
bool g_player_known = false;

void status(const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::lock_guard lk(g_lock);
    g_status = buf;
}

const LoadedModule* main_module() {
    static const LoadedModule* m = module_at(find_symbol("nnMain"));
    return m;
}

Module module_ranges() {
    Module r;
    const LoadedModule* m = main_module();
    const ModuleInfo& i = *m->info;
    r.text = {m->base + i.text, m->base + i.text + i.text_size};
    r.ro = {m->base + i.ro, m->base + i.ro + i.ro_size};
    r.data = {m->base + i.data, m->base + std::max(i.data + i.data_size, i.bss + i.bss_size)};
    r.all = {kModuleBase, kModuleBase + 0x40000000ull};
    return r;
}

Range heap_range() { return {kHeapBase, kHeapBase + heap_size()}; }
std::vector<Range> everything() { return {module_ranges().data, heap_range()}; }

// "main+1234" for the module, the address for the heap.
std::string where(uint64_t a) {
    char s[40];
    const Range d = module_ranges().data;
    if (d.has(a)) std::snprintf(s, sizeof s, "main+%llx", (unsigned long long)(a - main_module()->base));
    else std::snprintf(s, sizeof s, "%llx", (unsigned long long)a);
    return s;
}

// ---- the player's items ----

struct Candidate {
    ItemTable table;
    std::vector<Slot> last;
    int changes = 0, misses = 0;
};
std::vector<Candidate> g_tables;  // the thread's own

void find_items(bool heap) {
    const uint64_t t0 = plat::monotonic_ns();
    std::vector<Range> ranges = {module_ranges().data};
    if (heap) ranges.push_back(heap_range());
    std::vector<Candidate> found;
    for (const ItemTable& t : find_item_tables(ranges)) {
        Candidate c{t, read_slots(t.address)};
        for (const Candidate& old : g_tables)
            if (old.table.address == t.address) c.changes = old.changes;
        found.push_back(std::move(c));
    }
    g_tables = std::move(found);
    if (!g_tables.empty() || heap)
        log("live: %zu item tables in %.0f ms (%s)", g_tables.size(), double(plat::monotonic_ns() - t0) / 1e6,
            heap ? "everything" : "main");
    for (const Candidate& c : g_tables)
        log("live: item table at %s: %d items, %d slots", where(c.table.address).c_str(), c.table.used, c.table.run);
}

// The saves the game has loaded hold tables of the same shape: the one that changes is the player's, then the one in
// the game's own globals, then the fullest.
void poll_items() {
    const Range globals = module_ranges().data;
    Candidate* best = nullptr;
    auto rank = [&](const Candidate& c) {
        return c.changes * 100000 + (globals.has(c.table.address) ? 50000 : 0) + c.table.used;
    };
    for (Candidate& c : g_tables) {
        std::vector<Slot> now = read_slots(c.table.address);
        bool valid = !now.empty();
        c.table.used = 0;
        for (const Slot& s : now) valid &= slot_used(s) || slot_empty(s), c.table.used += slot_used(s);
        if (!valid) {  // caught in the middle of a change, or freed when it stays so
            c.misses++;
            continue;
        }
        c.misses = 0;
        if (now != c.last) c.changes++, c.last = std::move(now);
        if (!best || rank(c) > rank(*best)) best = &c;
    }
    std::erase_if(g_tables, [](const Candidate& c) { return c.misses > 5; });
    uint32_t money = 0;
    if (best) read_memory(best->table.address - 4, &money, 4);
    std::lock_guard lk(g_lock);
    g_found = best != nullptr;
    if (best) g_items = best->last, g_money = money;
    else g_items.clear();
}

// ---- recordings ----

class Report {
public:
    Report() {
        const std::string dir = plat::data_root() + "/../Download";
        file_ = plat::fopen_utf8(dir + "/nier-probe.txt", "ab");
        if (!file_) log("live: cannot write Download/nier-probe.txt");
    }
    ~Report() {
        if (file_) std::fclose(file_);
    }
    bool ok() const { return file_ != nullptr; }
    __attribute__((format(printf, 2, 3))) void line(const char* fmt, ...) {
        if (!file_) return;
        va_list ap;
        va_start(ap, fmt);
        vfprintf(file_, fmt, ap);
        va_end(ap);
        std::fputc('\n', file_);
    }
    FILE* file() { return file_; }

private:
    FILE* file_ = nullptr;
};

void report_words(Report& r, uint64_t address, int count) {
    std::vector<uint32_t> w(count);
    read_memory(address, w.data(), w.size() * 4);
    for (int k = 0; k < count; k += 8) {
        std::string s;
        for (int j = k; j < std::min(k + 8, count); j++) {
            char b[40];
            float f;
            std::memcpy(&f, &w[j], 4);
            if (std::isfinite(f) && std::fabs(f) > 1e-3f && std::fabs(f) < 1e5f) std::snprintf(b, sizeof b, " %08x(%g)", w[j], double(f));
            else std::snprintf(b, sizeof b, " %08x", w[j]);
            s += b;
        }
        r.line("    +%03x%s", k * 4, s.c_str());
    }
}

void report_header(Report& r, const char* what) {
    const Module m = module_ranges();
    r.line("\n=== %s: frame %llu, main at %llx, text %llx ro %llx data %llx, heap %llu MB", what,
           (unsigned long long)g_frame.load(), (unsigned long long)main_module()->base, (unsigned long long)m.text.size(),
           (unsigned long long)m.ro.size(), (unsigned long long)m.data.size(), (unsigned long long)(heap_size() >> 20));
    for (const Candidate& c : g_tables) {
        r.line("item table %s: %d items, %d changes", where(c.table.address).c_str(), c.table.used, c.changes);
        report_words(r, c.table.address - 64, 48);
    }
}

// The names of the game's files (not what they hold): where the map, the quests and the menus' pictures are.
void report_files(Report& r) {
    static bool done = false;
    if (done) return;
    done = true;
    for (int k = 0; k < 40; k++) {
        char name[16];
        std::snprintf(name, sizeof name, "data%03d.cpk", k);
        const std::string path = plat::data_root() + "/extract/romfs/" + name;
        if (FILE* f = plat::fopen_utf8(path, "rb")) std::fclose(f);
        else continue;
        std::string error;
        const std::vector<std::string> files = nier::list_cpk(path, error);
        r.line("-- %s: %zu files %s", name, files.size(), error.c_str());
        std::map<std::string, int> seen;
        for (const std::string& n : files) {
            const std::string dir = n.substr(0, n.rfind('/') == std::string::npos ? 0 : n.rfind('/'));
            std::string low = n;
            for (char& ch : low) ch = char(std::tolower(uint8_t(ch)));
            bool wanted = seen[dir]++ < 6;
            for (const char* word : {"ui", "map", "quest", "txt", "misc", "item", "menu", "core"}) wanted |= low.find(word) != std::string::npos;
            if (wanted) r.line("%s", n.c_str());
        }
        for (const auto& [dir, n] : seen) r.line("dir %s: %d", dir.c_str(), n);
    }
}

void record_screen() {
    Report r;
    if (!r.ok()) return status("Could not write to the Download folder");
    // One frame's draws go to nx.log (nvn_draw_trace.cpp), and from there into the report.
    const std::string log_path = plat::data_root() + "/nx.log";
    long log_from = 0;
    if (FILE* f = plat::fopen_utf8(log_path, "rb")) {
        std::fseek(f, 0, SEEK_END), log_from = std::ftell(f);
        std::fclose(f);
    }
    if (FILE* f = plat::fopen_utf8(plat::data_root() + "/trace_draws", "wb")) std::fputs("1", f), std::fclose(f);
    status("Recording this screen (1 of 4)");
    report_header(r, "screen");
    plat::sleep_ns(3'500'000'000ll);
    if (FILE* f = plat::fopen_utf8(log_path, "rb")) {
        std::fseek(f, log_from, SEEK_SET);
        std::vector<char> buf(4 << 20);
        const size_t n = std::fread(buf.data(), 1, buf.size(), f);
        std::fclose(f);
        r.line("-- log");
        std::fwrite(buf.data(), 1, n, r.file());
    }

    status("Recording this screen (2 of 4)");
    const Module m = module_ranges();
    static const Classes classes = find_classes(m);
    const auto live = count_instances(classes, everything());
    r.line("-- classes: %zu, with objects: %zu", classes.name.size(), live.size());
    int dumped = 0;
    for (const auto& [v, i] : live) {
        const std::string& name = classes.name.at(v);
        r.line("%s %s x%llu: %s %s %s %s", where(v).c_str(), name.empty() ? "?" : name.c_str(), (unsigned long long)i.count,
               where(i.first[0]).c_str(), i.count > 1 ? where(i.first[1]).c_str() : "", i.count > 2 ? where(i.first[2]).c_str() : "",
               i.count > 3 ? where(i.first[3]).c_str() : "");
        if (i.count > 3 || dumped >= 80) continue;
        for (const char* word : {"Pl0", "Player", "Map", "Quest", "Pause", "Menu", "Camera"})
            if (name.find(word) != std::string::npos) {
                report_words(r, i.first[0], 64);
                dumped++;
                break;
            }
    }

    status("Recording this screen (3 of 4)");
    static const std::vector<std::string> words = {"map", "quest", "pause", "menu", "item_", "player", "ui_", "phase"};
    for (const auto& [ranges, title] : {std::pair{std::vector<Range>{m.ro}, "main"}, std::pair{everything(), "memory"}}) {
        const auto strings = find_strings(ranges, words, 20000);
        r.line("-- strings in %s: %zu", title, strings.size());
        for (const auto& [s, a] : strings)
            r.line("%s %s", m.ro.has(a) ? ("main+" + std::to_string(a - main_module()->base)).c_str() : where(a).c_str(), s.c_str());
    }

    status("Recording this screen (4 of 4)");
    report_files(r);
    status("Recorded. You can go on playing");
}

void countdown(const char* what, int seconds) {
    for (int k = seconds; k > 0; k--) {
        status("%s  %d", what, k);
        plat::sleep_ns(1'000'000'000ll);
    }
}

uint64_t g_player_at = 0;  // the thread's own

void record_walk() {
    Report r;
    if (!r.ok()) return status("Could not write to the Download folder");
    Walk w;
    report_header(r, "walk");
    countdown("Stand still", 3);
    status("Stand still");
    w.begin(everything());
    r.line("standing: %zu", w.points().size());
    plat::sleep_ns(1'000'000'000ll);
    w.still();
    r.line("still: %zu", w.points().size());
    for (int round = 0; round < 3; round++) {
        w.mark();
        countdown(round == 1 ? "Run back" : "Run in one direction", 5);
        w.moved(1.0f, 400.0f);
        r.line("ran: %zu", w.points().size());
        countdown("Stop and stand still", 4);
        w.mark();
        plat::sleep_ns(700'000'000ll);
        w.still();
        r.line("stopped: %zu", w.points().size());
    }
    const auto groups = clusters(w.points(), 3.0f);
    if (groups.empty()) {
        r.line("nothing left");
        return status("No position found. Please try again, running for the whole count");
    }
    static const Classes classes = find_classes(module_ranges());
    int shown = 0;
    std::vector<std::pair<uint64_t, uint64_t>> owners;  // object, position's address
    for (const auto& g : groups) {
        if (shown >= 60) break;
        r.line("group of %zu at %g %g %g", g.size(), double(g[0].x), double(g[0].y), double(g[0].z));
        for (size_t k = 0; k < g.size() && k < 24; k++, shown++) {
            std::vector<uint64_t> before(0x2000 / 8);
            read_memory(g[k].address - 0x2000, before.data(), 0x2000);
            std::string owner = "?";
            for (size_t j = before.size(); j-- > 0;)
                if (classes.has(before[j])) {
                    const uint64_t object = g[k].address - 0x2000 + j * 8;
                    char s[48];
                    std::snprintf(s, sizeof s, "+%llx in ", (unsigned long long)(g[k].address - object));
                    owner = s + where(before[j]) + " " + classes.name.at(before[j]) + " at " + where(object);
                    owners.emplace_back(object, g[k].address);
                    break;
                }
            r.line("  %s: %s", where(g[k].address).c_str(), owner.c_str());
        }
    }
    // Globals that point at those objects: a way back to them in the next session.
    each_block(module_ranges().data, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
        for (size_t k = 0; k + 8 <= n; k += 8) {
            uint64_t v;
            std::memcpy(&v, p + k, 8);
            for (const auto& [object, at] : owners)
                if (v == object) {
                    r.line("global %s -> %s (position +%llx)", where(base + k).c_str(), where(object).c_str(), (unsigned long long)(at - object));
                    break;
                }
        }
        return true;
    });
    g_player_at = groups[0][0].address;
    status("Recorded. Your position is on the map tab");
}

void poll_player() {
    if (!g_player_at) return;
    float f[4] = {};
    const bool ok = read_memory(g_player_at, f, sizeof f) && f[3] == 1.0f && std::isfinite(f[0] + f[1] + f[2]);
    std::lock_guard lk(g_lock);
    g_player_known = ok;
    if (ok) std::copy(f, f + 3, g_player);
}

void run() {
    plat::set_thread_name("nier-live");
    // The first seconds load the most; there is nothing to show before the game is up.
    while (g_frame.load() < 300 || !heap_size() || !main_module()) plat::sleep_ns(500'000'000ll);
    int turn = 0, heap_scans = 0;
    bool named = false;
    for (;;) {
        int command = 0;
        {
            std::unique_lock lk(g_lock);
            g_wake.wait_for(lk, std::chrono::milliseconds(200), [] { return !g_commands.empty(); });
            if (!g_commands.empty()) command = g_commands.front(), g_commands.pop_front();
        }
        if (command == kRecordScreen) record_screen();
        if (command == kRecordWalk) record_walk();
        if (command == kFindItems) {
            status("Looking for your items");
            find_items(true);
            named = false;
            status(g_tables.empty() ? "No items found. Load a save first" : "");
        }
        poll_player();
        if (turn++ % 3) continue;
        poll_items();
        if (g_tables.empty()) {  // the globals every 3 s; the whole memory seldom, and not for ever
            if (turn % 15 == 1) find_items(false);
            if (g_tables.empty() && turn % 600 == 1 && heap_scans++ < 3) find_items(true);
        } else if (!named) {
            named = true;
            std::string how;
            auto names = find_item_names(everything(), how);
            log("live: %zu item names: %s", names.size(), how.c_str());
            std::lock_guard lk(g_lock);
            g_names = std::move(names);
        }
    }
}

std::string text_state() {
    std::lock_guard lk(g_lock);
    std::string s = "status\t" + g_status + "\n";
    char b[128];
    if (g_player_known) {
        std::snprintf(b, sizeof b, "player\t%.2f\t%.2f\t%.2f\n", double(g_player[0]), double(g_player[1]), double(g_player[2]));
        s += b;
    }
    if (!g_found) return s;
    s += "money\t" + std::to_string(g_money) + "\n";
    for (const Slot& i : g_items) {
        if (!slot_used(i)) continue;
        auto n = g_names.find(i.id);
        s += "item\t" + std::to_string(i.id) + "\t" + std::to_string(i.count) + "\t" + (n == g_names.end() ? "" : n->second) + "\n";
    }
    return s;
}

}  // namespace

}  // namespace nx

// Live.java. The state as lines of tab-separated fields: status, player (x y z), money, item (id count name).
extern "C" JNIEXPORT jstring JNICALL Java_io_github_nierrecomp_Live_state(JNIEnv* env, jclass) {
    static std::once_flag once;
    std::call_once(once, [] { std::thread(nx::run).detach(); });
    return env->NewStringUTF(nx::text_state().c_str());
}

extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_command(JNIEnv*, jclass, jint command) {
    std::lock_guard lk(nx::g_lock);
    if (nx::g_commands.empty()) nx::g_commands.push_back(command);
    nx::g_wake.notify_one();
}

#endif
