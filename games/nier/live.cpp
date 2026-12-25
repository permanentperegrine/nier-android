// The second screen's view of the running game (SecondScreen.java, GameActivity.java): the minimap, cut out of the
// presented picture (live_map.h), the player's items, and recordings for finding the rest (the quests) in a text file,
// Download/nier-probe.txt. One thread, started by the panel; it only reads the game's memory (live_scan.h), so nothing
// here can change the game.
#if defined(__ANDROID__)

#include <jni.h>
#include <sys/resource.h>
#include <unistd.h>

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
#include "live_map.h"
#include "live_scan.h"
#include "nvn/nvn_window_grab.h"
#include "platform.h"

namespace nx {

namespace {

using namespace nier::live;

enum Command { kFindItems = 1, kRecordScreen = 2, kRecordDraws = 3 };

std::mutex g_lock;  // everything below
std::condition_variable g_wake;
std::deque<int> g_commands;
std::string g_status;               // what the thread is doing, for the panel ("": nothing)
std::vector<Slot> g_items;          // the player's table
uint32_t g_money = 0;
bool g_found = false;
std::map<uint32_t, std::string> g_names;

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

// NieR never calls svcSetHeapSize: its memory comes from svcMapPhysicalMemory, in the alias region.
std::vector<Range> heap_ranges() {
    std::vector<Range> r;
    for (const auto& [address, size] : vm_ranges(kMemHeap)) r.push_back({address, address + size});
    return r;
}
std::vector<Range> everything() {
    std::vector<Range> r = heap_ranges();
    r.insert(r.begin(), module_ranges().data);
    return r;
}
uint64_t heap_bytes() {
    uint64_t n = 0;
    for (const Range& r : heap_ranges()) n += r.size();
    return n;
}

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
    const std::vector<Range> ranges = heap ? everything() : std::vector<Range>{module_ranges().data};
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
           (unsigned long long)m.ro.size(), (unsigned long long)m.data.size(), (unsigned long long)(heap_bytes() >> 20));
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

// The draws of `frames` go to nx.log (nvn_draw_trace.cpp), and from there into the report.
void report_draws(Report& r, const char* frames = "1") {
    const std::string log_path = plat::data_root() + "/nx.log";
    long log_from = 0;
    if (FILE* f = plat::fopen_utf8(log_path, "rb")) {
        std::fseek(f, 0, SEEK_END), log_from = std::ftell(f);
        std::fclose(f);
    }
    if (FILE* f = plat::fopen_utf8(plat::data_root() + "/trace_draws", "wb")) std::fputs(frames, f), std::fclose(f);
    plat::sleep_ns(3'500'000'000ll);
    if (FILE* f = plat::fopen_utf8(log_path, "rb")) {
        std::fseek(f, log_from, SEEK_SET);
        std::vector<char> buf(4 << 20);
        const size_t n = std::fread(buf.data(), 1, buf.size(), f);
        std::fclose(f);
        r.line("-- log");
        std::fwrite(buf.data(), 1, n, r.file());
    }
}

// What the picture is drawn from, quickly: when the minimap shows for the first time, after a pickup, and on request.
void record_draws(const char* what, const char* frames = "1") {
    Report r;
    if (!r.ok()) return status("Could not write to the Download folder");
    status("Recording...");
    log("live: recording the draws (%s)", what);
    report_header(r, what);
    report_draws(r, frames);
    status("Recorded. You can go on playing");
}

void record_screen() {
    Report r;
    if (!r.ok()) return status("Could not write to the Download folder");
    status("Recording this screen (1 of 5)");
    report_header(r, "screen");
    report_draws(r);

    status("Recording this screen (2 of 5)");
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

    status("Recording this screen (3 of 5)");
    static const std::vector<std::string> words = {"map", "quest", "pause", "menu", "item_", "player", "ui_", "phase"};
    for (const auto& [ranges, title] : {std::pair{std::vector<Range>{m.ro}, "main"}, std::pair{everything(), "memory"}}) {
        const auto strings = find_strings(ranges, words, 20000);
        r.line("-- strings in %s: %zu", title, strings.size());
        for (const auto& [s, a] : strings)
            r.line("%s %s", m.ro.has(a) ? ("main+" + std::to_string(a - main_module()->base)).c_str() : where(a).c_str(), s.c_str());
    }

    // The texts: whole tables when they have the shape of one, and where some known titles are. The numbers of quests and
    // items are in their keys, or next to what points at them.
    status("Recording this screen (4 of 5)");
    const auto tables = find_text_tables(everything(), 60000);
    r.line("-- text tables: %zu", tables.size());
    for (const TextTable& t : tables) {
        r.line("table %s: %zu rows", where(t.address).c_str(), t.rows.size());
        size_t shown = 0;
        for (const auto& [key, text] : t.rows) {
            std::string low = key;
            for (char& ch : low) ch = char(std::tolower(uint8_t(ch)));
            const bool wanted = low.find("quest") != std::string::npos || low.find("item") != std::string::npos ||
                                low.find("name") != std::string::npos || low.find("title") != std::string::npos;
            // Titles, not the story: a few rows of every table, and the short ones of those that name things.
            if (shown >= 6 && (!wanted || shown >= 3000 || text.size() > 80)) continue;
            shown++;
            std::string cut = text.substr(0, 80);
            while (text.size() > 80 && !cut.empty() && (uint8_t(cut.back()) & 0x80)) cut.pop_back();
            r.line("%s\t%s", key.c_str(), cut.c_str());
        }
    }
    static const std::vector<std::string> titles = {
        "Small Recovery", "Medium Recovery", "Reconnaissance Squad", "Terminal Repairs", "Robo Dojo", "Lost Girl",
        "The Wandering Couple", "Storage Element", "Gathering Keepsakes", "Animal Care", "Photographs", "YoRHa Betrayers",
        "Resistance Disappearance", "Sorting Trouble", "Speed Star", "Data Analysis Freak"};
    std::vector<Range> places = everything();
    places.push_back(m.ro);
    const auto hits = find_phrases(places, titles, 4);
    r.line("-- known titles: %zu", hits.size());
    for (const PhraseHit& h : hits) {
        r.line("\"%s\" %s at %s", titles[h.phrase].c_str(), h.wide ? "UTF-16" : "8 bit", where(h.address).c_str());
        report_words(r, (h.address & ~uint64_t(3)) - 128, 80);
    }

    status("Recording this screen (5 of 5)");
    report_files(r);
    status("Recorded. You can go on playing");
}

// ---- the minimap ----

struct Minimap {  // the last one seen: it stays when the game's fades (the player stands still) or a menu hides it
    std::vector<uint32_t> texels;
    int side = 0, seq = 0;
};
std::mutex g_map_lock;
Minimap g_map;
std::atomic<uint64_t> g_map_asked{0};  // when the panel last asked for it
std::atomic<bool> g_map_seen{false};

// On the thread that presents, every other frame at most.
void take_minimap(const uint32_t* texels, int width, int height) {
    static MapKeeper keeper;
    static int logged = 0, state = 0;
    const bool changed = keeper.take(texels, width, height, plat::monotonic_ns());
    const int now = keeper.whole() ? 2 : keeper.framed() ? 1 : 0;
    if (now != state && logged < 60) {
        logged++;
        log("live: minimap %s at frame %llu, %d%% known colours", now == 2 ? "whole" : now ? "going or unknown" : "hidden",
            (unsigned long long)g_frame.load(), keeper.known_percent());
    }
    state = now;
    if (!changed) return;
    std::lock_guard lk(g_map_lock);
    g_map.texels = keeper.picture(), g_map.side = keeper.side(), g_map.seq++;
    g_map_seen = true;
}

void watch_minimap() {
    nvn::WindowGrab grab;
    grab.x = kGrabX, grab.y = kGrabY, grab.width = kGrabWidth, grab.height = kGrabHeight;
    grab.wanted = [] {
        static uint64_t frame = 0;
        return ++frame % 2 == 0 && plat::monotonic_ns() - g_map_asked.load() < 1'000'000'000ull;
    };
    grab.sink = take_minimap;
    nvn::set_window_grab(std::move(grab));
}

// How many items the player has in all.
uint64_t item_count() {
    std::lock_guard lk(g_lock);
    uint64_t n = 0;
    for (const Slot& s : g_items)
        if (slot_used(s)) n += s.count;
    return n;
}

void run() {
    plat::set_thread_name("nier-live");
    setpriority(PRIO_PROCESS, gettid(), 10);  // the game's threads go first
    watch_minimap();
    // The first seconds load the most; there is nothing to show before the game is up.
    while (g_frame.load() < 300 || heap_ranges().empty() || !main_module()) plat::sleep_ns(500'000'000ll);
    log("live: started, %llu MB of memory in %zu ranges", (unsigned long long)(heap_bytes() >> 20), heap_ranges().size());
    int turn = 0, pickups = 0, next_scan = 1, scan_gap = 600;  // turns of 0.2 s
    bool named = false, map_recorded = false;
    uint64_t items = 0;
    for (;;) {
        int command = 0;
        {
            std::unique_lock lk(g_lock);
            g_wake.wait_for(lk, std::chrono::milliseconds(200), [] { return !g_commands.empty(); });
            if (!g_commands.empty()) command = g_commands.front(), g_commands.pop_front();
        }
        if (command == kRecordScreen) record_screen();
        if (command == kRecordDraws) record_draws("request", "3 20");
        if (command == kFindItems) {
            status("Looking for your items");
            find_items(true);
            named = false;
            status(g_tables.empty() ? "No items found. Load a save first" : "");
        }
        if (g_map_seen && !map_recorded) map_recorded = true, record_draws("minimap");
        if (turn++ % 3) continue;
        poll_items();
        // The first pickups: their text at the bottom right was missing. More at once is a save being loaded.
        const uint64_t now = item_count();
        if (items && now > items && now - items <= 10 && pickups < 3) pickups++, record_draws("pickup", "3 20");  // the text types itself in
        items = now;
        // The globals every 3 s. The whole memory seldom, and less and less: also with tables found, until one of them
        // changes, because the first one can be a save's copy and not the player's.
        if (g_tables.empty() && turn % 15 == 1) find_items(false);
        if (turn >= next_scan && std::none_of(g_tables.begin(), g_tables.end(), [](const Candidate& c) { return c.changes > 0; })) {
            find_items(true);
            if (g_names.empty()) named = false;  // the names may have been loaded since
            next_scan = turn + scan_gap, scan_gap = std::min(scan_gap * 2, 3000);
        }
        if (!g_tables.empty() && !named) {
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

// Live.java. The state as lines of tab-separated fields: status, money, item (id count name).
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

// The minimap, enlarged for the panel: 0 when it is what the panel has (`last`, an earlier answer), else its number.
// size[0] is its side; the pixels are ARGB, row by row. A few ms: not for the activity's own thread.
extern "C" JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Live_minimap(JNIEnv* env, jclass, jint last, jintArray pixels,
                                                                         jintArray size) {
    nx::g_map_asked = nx::plat::monotonic_ns();
    nx::Minimap m;
    {
        std::lock_guard lk(nx::g_map_lock);
        if (nx::g_map.seq == last) return 0;
        m = nx::g_map;
    }
    const int times = m.side > 200 ? 3 : 4;  // about the panel's size, from a 1080p or a 720p picture
    const std::vector<uint32_t> large = nier::live::enlarge(m.texels, m.side, times);
    if (env->GetArrayLength(pixels) < jsize(large.size())) return 0;
    const jint side = m.side * times;
    env->SetIntArrayRegion(size, 0, 1, &side);
    env->SetIntArrayRegion(pixels, 0, jsize(large.size()), reinterpret_cast<const jint*>(large.data()));
    return m.seq;
}

// A line of the panel's for nx.log: logcat has often dropped it when the logs are exported.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_note(JNIEnv* env, jclass, jstring text) {
    const char* s = env->GetStringUTFChars(text, nullptr);
    if (!s) return;
    nx::log("%s", s);
    env->ReleaseStringUTFChars(text, s);
}

#endif
