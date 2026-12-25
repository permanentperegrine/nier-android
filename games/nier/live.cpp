// The second screen's view of the running game (SecondScreen.java, GameActivity.java): the minimap, cut out of the
// presented picture (live_map.h), the player's items, and recordings for finding the rest (the quests) in a text file,
// Download/nier-probe.txt. One thread, started by the panel; it only reads the game's memory (live_scan.h), but for
// find_map_switch, which on request looks for what fades the minimap and holds it.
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

enum Command { kFindItems = 1, kRecordScreen = 2, kRecordDraws = 3, kFindMap = 4 };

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
    uint32_t money = 0;
};
std::vector<Candidate> g_tables;  // the thread's own
uint64_t g_players = 0;           // the address of the player's table; the thread's own

uint32_t money_of(uint64_t table) {
    uint32_t v = 0;
    read_memory(table - 4, &v, 4);
    return v;
}

void find_items(bool heap) {
    const uint64_t t0 = plat::monotonic_ns();
    const std::vector<Range> ranges = heap ? everything() : std::vector<Range>{module_ranges().data};
    std::vector<Candidate> found;
    for (const ItemTable& t : find_item_tables(ranges)) {
        Candidate c{t, read_slots(t.address), 0, 0, money_of(t.address)};
        for (const Candidate& old : g_tables)
            if (old.table.address == t.address) c.changes = old.changes;
        found.push_back(std::move(c));
    }
    if (!heap)  // those on the heap stay
        for (Candidate& old : g_tables)
            if (!module_ranges().data.has(old.table.address)) found.push_back(std::move(old));
    const bool news = heap || found.size() != g_tables.size();
    g_tables = std::move(found);
    if (!news) return;
    if (!g_tables.empty() || heap)
        log("live: %zu item tables in %.0f ms (%s)", g_tables.size(), double(plat::monotonic_ns() - t0) / 1e6,
            heap ? "everything" : "main");
    for (const Candidate& c : g_tables)
        log("live: item table at %s: %d items, %d slots, money %u", where(c.table.address).c_str(), c.table.used, c.table.run, c.money);
}

// The saves the game has loaded hold tables of the same shape: players_table().
void poll_items() {
    const Range globals = module_ranges().data;
    std::vector<TableState> states;
    std::vector<const Candidate*> valid_ones;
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
        const uint32_t money = money_of(c.table.address);
        if (now != c.last || money != c.money) c.changes++, c.last = std::move(now), c.money = money;
        states.push_back({c.money, c.table.used, c.changes, globals.has(c.table.address)});
        valid_ones.push_back(&c);
    }
    const int k = players_table(states);
    if (k >= 0) {
        const Candidate& best = *valid_ones[size_t(k)];
        if (best.table.address != g_players)
            log("live: the player's items are at %s, money %u", where(best.table.address).c_str(), best.money);
        g_players = best.table.address;
        std::lock_guard lk(g_lock);
        g_found = true, g_items = best.last, g_money = best.money;
    } else {
        g_players = 0;
        std::lock_guard lk(g_lock);
        g_found = false, g_items.clear();
    }
    std::erase_if(g_tables, [](const Candidate& c) { return c.misses > 5; });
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

const Classes& game_classes() {
    static const Classes c = find_classes(module_ranges());
    return c;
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

// The player's data around their items has the layout of a save (the items at 0x30570 of it, and the next copy in the
// game's globals starts 0x39ed0 after), so the quests' states should be in it: all of it, and what differs in the copies.
void report_save_data(Report& r) {
    constexpr uint64_t kItems = 0x30570, kSize = 0x39ed0;
    if (!g_players) return r.line("-- player's data: not found");
    std::vector<uint32_t> own(kSize / 4), other(kSize / 4);
    read_memory(g_players - kItems, own.data(), kSize);
    r.line("-- player's data at %s", where(g_players - kItems).c_str());
    bool gap = false;
    for (size_t k = 0; k < own.size(); k += 8) {
        const size_t n = std::min<size_t>(8, own.size() - k);
        const bool as_before = k >= 8 && std::equal(&own[k], &own[k] + n, &own[k - 8]);
        if (as_before) {
            if (!gap) r.line("*");
            gap = true;
            continue;
        }
        gap = false;
        std::string s;
        for (size_t j = k; j < k + n; j++) {
            char b[12];
            std::snprintf(b, sizeof b, " %x", own[j]);
            s += b;
        }
        r.line("%05zx%s", k * 4, s.c_str());
    }
    for (const Candidate& c : g_tables) {
        if (c.table.address == g_players) continue;
        read_memory(c.table.address - kItems, other.data(), kSize);
        r.line("-- the copy at %s", where(c.table.address - kItems).c_str());
        int lines = 0;
        for (size_t k = 0; k < own.size() && lines < 4000; k++)
            if (own[k] != other[k]) r.line("%05zx %x %x", k * 4, own[k], other[k]), lines++;
    }
}

void report_quests(Report& r, const std::vector<TextTable>& tables) {
    const std::vector<uint32_t> ids = quest_numbers(tables);
    const auto lists = ids.empty() ? std::vector<IdList>() : find_id_lists(everything(), ids, 40);
    r.line("-- quests: %zu numbers, %zu lists", ids.size(), lists.size());
    for (const IdList& l : lists) {
        r.line("list %s: %u of %u bytes, %s", where(l.address).c_str(), l.count, l.stride, l.hex ? "hex" : "decimal");
        report_words(r, l.address, int(std::min<uint32_t>(l.count * l.stride / 4, 2048)));
    }
}

void record_screen() {
    Report r;
    if (!r.ok()) return status("Could not write to the Download folder");
    status("Recording this screen (1 of 6)");
    report_header(r, "screen");
    report_draws(r, "3 20");

    status("Recording this screen (2 of 6)");
    const Module m = module_ranges();
    const Classes& classes = game_classes();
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

    status("Recording this screen (3 of 6)");
    static const std::vector<std::string> words = {"map", "quest", "pause", "menu", "item_", "player", "ui_", "phase"};
    for (const auto& [ranges, title] : {std::pair{std::vector<Range>{m.ro}, "main"}, std::pair{everything(), "memory"}}) {
        const auto strings = find_strings(ranges, words, 20000);
        r.line("-- strings in %s: %zu", title, strings.size());
        for (const auto& [s, a] : strings)
            r.line("%s %s", m.ro.has(a) ? ("main+" + std::to_string(a - main_module()->base)).c_str() : where(a).c_str(), s.c_str());
    }

    // The texts: whole tables when they have the shape of one, and where some known titles are. The numbers of quests and
    // items are in their keys, or next to what points at them.
    status("Recording this screen (4 of 6)");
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

    status("Recording this screen (5 of 6)");
    report_save_data(r);
    report_quests(r, tables);

    status("Recording this screen (6 of 6)");
    report_files(r);
    status("Recorded. You can go on playing");
}

// ---- the minimap ----

constexpr uint64_t kMs = 1'000'000;

struct Minimap {  // the last one seen: it stays when the game's fades (the player stands still) or a menu hides it
    std::vector<uint32_t> texels;
    int side = 0, seq = 0;
};
std::mutex g_map_lock;
Minimap g_map;
std::atomic<uint64_t> g_map_until{0};  // pictures are wanted until then
std::atomic<int> g_map_state{0};       // of the last picture: 0 hidden, 1 its frame only, 2 whole
std::atomic<uint64_t> g_map_since{0}, g_map_framed{0};  // when that changed; pictures with its frame so far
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
    if (now != state) g_map_since = plat::monotonic_ns();
    state = now, g_map_state = now;
    if (keeper.framed()) g_map_framed++;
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
        return ++frame % 2 == 0 && plat::monotonic_ns() < g_map_until.load();
    };
    grab.sink = take_minimap;
    nvn::set_window_grab(std::move(grab));
}

void want_minimap(uint64_t ms) {
    const uint64_t until = plat::monotonic_ns() + ms * kMs;
    if (g_map_until < until) g_map_until = until;
}

// ---- what fades the minimap ----

// The game hides its minimap while the player stands still. What does it is looked for by its effect: words that are on
// while the map shows and 0 while it is hidden (or the other way round), through a few fades; then holding them at what
// they were with the map on the screen, half of them at a time, until the one that brings it back is left.
struct Hold {
    uint64_t address;
    uint32_t value, on;
    uint64_t object = 0, vtable = 0;  // where the word is in the heap: the object has to be there still
};
std::mutex g_holds_lock;
std::vector<Hold> g_holds;

bool still_there(const Hold& h) {
    uint32_t now = 0;
    if (!read_memory(h.address, &now, 4)) return false;
    float f;
    std::memcpy(&f, &now, 4);
    if (now != 0 && now != h.on && !(h.on != 1 && f > 0 && f <= 255)) return false;  // something else lives here now
    uint64_t v = 0;
    return !h.object || (read_memory(h.object, &v, 8) && v == h.vtable);
}

void hold_thread() {
    plat::set_thread_name("nier-hold");
    for (;;) {
        plat::sleep_ns(2'000'000ll);
        std::lock_guard lk(g_holds_lock);
        const size_t before = g_holds.size();
        std::erase_if(g_holds, [](const Hold& h) { return !still_there(h) || !write_word(h.address, h.value); });
        if (g_holds.size() != before) log("live: the minimap's switch is gone, no longer held");
    }
}

struct GaveUp {
    const char* why;
};

// Waits until the minimap has been in a state for a while.
void wait_map(int state, uint64_t ms, int seconds, const char* why) {
    const uint64_t end = plat::monotonic_ns() + uint64_t(seconds) * 1000 * kMs;
    for (;;) {
        want_minimap(2000);
        const uint64_t now = plat::monotonic_ns(), since = g_map_since;
        if (g_map_state == state && now > since && now - since >= ms * kMs) return;
        if (now > end) throw GaveUp{why};
        plat::sleep_ns(30'000'000ll);
    }
}

struct Owner {
    uint64_t object = 0, vtable = 0;
};
Owner owner_of(uint64_t address) {
    constexpr uint64_t kBack = 0x8000;
    std::vector<uint64_t> before(kBack / 8);
    const uint64_t from = (address & ~7ull) - kBack;
    read_memory(from, before.data(), kBack);
    for (size_t j = before.size(); j-- > 0;)
        if (game_classes().has(before[j])) return {from + j * 8, before[j]};
    return {};
}

void report_switches(Report& r, const std::vector<Switches::Word>& words, const Switches& shown, size_t most) {
    const std::vector<Switches::Word> first = shown.words();
    for (size_t k = 0; k < words.size() && k < most; k++) {
        const Switches::Word& w = words[k];
        const bool with = std::any_of(first.begin(), first.end(), [&](const auto& f) { return f.address == w.address; });
        const Owner o = owner_of(w.address);
        r.line("switch %s: %08x while the map is %s, +%llx in %s %s at %s", where(w.address).c_str(), w.on, with ? "shown" : "hidden",
               (unsigned long long)(w.address - o.object), where(o.vtable).c_str(),
               o.vtable ? game_classes().name.at(o.vtable).c_str() : "?", where(o.object).c_str());
        if (k < 40) report_words(r, (w.address & ~31ull) - 128, 80);
        if (k >= 10 || !o.object) continue;
        report_words(r, o.object, 64);
        each_block(module_ranges().data, 0, [&](uint64_t base, const uint8_t* p, size_t n) {  // a way to it next time
            for (size_t j = 0; j + 8 <= n; j += 8) {
                uint64_t v;
                std::memcpy(&v, p + j, 8);
                if (v == o.object) r.line("  global %s points at the object", where(base + j).c_str());
            }
            return true;
        });
    }
}

void find_map_switch() {
    Report r;
    {
        std::lock_guard lk(g_holds_lock);
        g_holds.clear();
    }
    report_header(r, "map switch");
    constexpr int kRounds = 4, kMostRounds = 8;
    constexpr size_t kMostTried = 4000;
    const auto unchanged_since = [](uint64_t t) { return g_map_since < t; };
    try {
        // On with the map: everything that is on now. A change of the map in the middle spoils it.
        Switches shown, hidden;
        for (int k = 0;; k++) {
            status("Walk around, in the open (1 of %d)", kRounds);
            wait_map(2, 700, 180, "The game's minimap did not show");
            const uint64_t t = plat::monotonic_ns();
            want_minimap(30000);
            shown.gather(everything(), 40'000'000);
            if (unchanged_since(t)) break;
            if (k == 8) throw GaveUp{"The minimap came and went too fast"};
        }
        r.line("on with the map: %zu", shown.size());
        for (int k = 0;; k++) {
            status("Now stand still, also after the top map is gone (1 of %d)", kRounds);
            wait_map(0, 1200, 180, "The game's minimap did not go");
            const uint64_t t = plat::monotonic_ns();
            want_minimap(30000);
            Switches next = shown;
            next.keep(false);
            hidden.gather(everything(), 40'000'000);
            if (unchanged_since(t)) {
                shown = std::move(next);
                break;
            }
            if (k == 8) throw GaveUp{"The minimap came and went too fast"};
        }
        r.line("0 without it: %zu, on without it: %zu", shown.size(), hidden.size());
        report_draws(r);  // whether the map is still drawn while it does not show

        // The rest of the fades, looking all the time: also while the player already stands and the map still shows,
        // which tells its switch from the player's own.
        int round = 1, samples = 0;
        bool was_hidden = true;
        const uint64_t end = plat::monotonic_ns() + 600'000 * kMs;
        while (round < kRounds || (shown.size() + hidden.size() > kMostTried && round < kMostRounds) || !was_hidden) {
            if (plat::monotonic_ns() > end) throw GaveUp{"It took too long"};
            want_minimap(3000);
            status(was_hidden ? "Walk around (%d of %d)" : "Stand still until the top map is gone (%d of %d)",
                   std::min(round + 1, kMostRounds), std::max(kRounds, round));
            const int state = g_map_state;
            const uint64_t t = plat::monotonic_ns(), since = g_map_since;
            if (state == 1 || t < since || t - since < 500 * kMs) {
                plat::sleep_ns(50'000'000ll);
                continue;
            }
            Switches s = shown, h = hidden;
            s.keep(state == 2), h.keep(state == 0);
            for (int k = 0; k < 12; k++) want_minimap(3000), plat::sleep_ns(50'000'000ll);
            if (!unchanged_since(t)) continue;  // it was already going, or coming
            shown = std::move(s), hidden = std::move(h), samples++;
            if (state == 0 && !was_hidden) {
                round++, was_hidden = true;
                r.line("fade %d: %zu and %zu left after %d looks", round, shown.size(), hidden.size(), samples);
            } else if (state == 2) {
                was_hidden = false;
            }
        }

        std::vector<Switches::Word> all = shown.words();
        for (const Switches::Word& w : hidden.words()) all.push_back(w);
        std::map<uint64_t, uint32_t> values;  // while the map shows
        for (const Switches::Word& w : shown.words()) values[w.address] = w.on;
        for (const Switches::Word& w : hidden.words()) values.emplace(w.address, 0);
        if (all.empty()) throw GaveUp{"Nothing found that follows the map"};
        if (all.size() > kMostTried) {
            report_switches(r, all, shown, 100);
            throw GaveUp{"Too much follows the map"};
        }
        int tries = 0;
        const auto works = [&](const std::vector<Switches::Word>& part) {
            status("Keep standing still. Testing, %zu left", part.size());
            wait_map(0, 400, 60, "Moved during the test");
            const uint64_t framed = g_map_framed, stop = plat::monotonic_ns() + 900 * kMs;
            bool back = false;
            while (!back && plat::monotonic_ns() < stop) {
                want_minimap(2000);
                for (const Switches::Word& w : part) write_word(w.address, values[w.address]);
                plat::sleep_ns(1'000'000ll);
                back = g_map_framed >= framed + 3;
            }
            tries++;
            return back;
        };
        const std::vector<Switches::Word> found = narrow(all, works);
        // Twice more: the player may have moved at the wrong moment.
        const bool sure = !found.empty() && works(found) && works(found);
        r.line("tried %zu words %d times: %zu left, %s", all.size(), tries, found.size(), sure ? "sure" : "not it");
        log("live: minimap switch: %zu words tried, %zu left, %s", all.size(), found.size(), sure ? "sure" : "not it");
        report_switches(r, sure ? found : all, shown, sure ? 40 : 150);
        if (!sure) throw GaveUp{"Nothing brought the map back"};
        std::vector<Hold> holds;
        for (const Switches::Word& w : found) {
            const Owner o = owner_of(w.address);
            const bool global = module_ranges().data.has(w.address);
            if (global || o.object) holds.push_back({w.address, values[w.address], w.on, global ? 0 : o.object, o.vtable});
        }
        if (holds.size() < found.size()) throw GaveUp{"Found, but not safe to hold"};
        {
            static std::once_flag once;
            std::call_once(once, [] { std::thread(hold_thread).detach(); });
            std::lock_guard lk(g_holds_lock);
            g_holds = std::move(holds);
        }
        plat::sleep_ns(500'000'000ll);
        report_draws(r);
        status("Found it. The map should stay on now");
    } catch (const GaveUp& g) {
        r.line("gave up: %s", g.why);
        log("live: minimap switch: %s", g.why);
        status("%s. Saved for the logs", g.why);
    }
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
        if (command == kFindMap) find_map_switch();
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
        const bool sure = std::any_of(g_tables.begin(), g_tables.end(), [](const Candidate& c) { return c.changes > 0; });
        if (!sure && turn % (g_tables.empty() ? 15 : 75) == 1) find_items(false);
        if (!sure && turn >= next_scan) {
            find_items(true);
            if (g_names.empty()) named = false;  // the names may have been loaded since
            next_scan = turn + scan_gap, scan_gap = std::min(scan_gap * 2, 3000);
        }
        if (!g_tables.empty() && !named) {
            named = true;
            std::string how = "the game's texts";
            auto names = item_titles(find_text_tables(everything(), 60000));
            if (names.size() < 50) names = find_item_names(everything(), how);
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
    nx::want_minimap(1000);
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
