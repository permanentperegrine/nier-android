// The second screen's view of the running game (SecondScreen.java, GameActivity.java): a map of its own (own_map.h; until
// that has one, the minimap cut out of the presented picture, live_map.h), the player's items and quests, and recordings for finding
// the rest in a text file, Download/nier-probe.txt. One thread, started by the panel; it only reads the
// game's memory (live_scan.h).
#if defined(__ANDROID__)

#include <jni.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <nx/runtime.h>

#include "import/nier_shaders.h"
#include "credits.h"
#include "gear.h"
#include "gear_use.h"
#include "item_use.h"
#include "kernel.h"
#include "live_map.h"
#include "live_scan.h"
#include "logo.h"
#include "logo_file.h"
#include "map_looks.h"
#include "map_pieces.h"
#include "game_marker.h"
#include "map_store.h"
#include "minimap_marks.h"
#include "marker_quest.h"
#include "menu_symbols.h"
#include "misc_picture.h"
#include "achievement_record.h"
#include "movie_rate.h"
#include "nvn/nvn_frame_rows.h"
#include "nvn/nvn_live_settings.h"
#include "nvn/nvn_ui_quads.h"
#include "nvn/nvn_window_grab.h"
#include "own_map.h"
#include "pair_record.h"
#include "platform.h"
#include "romfs_dir.h"
#include "steady.h"
#include "store_trap.h"

namespace nx::nvn {
int perf_map_rate();  // nvn_perf_test.cpp
int perf_test_mode();
void perf_log_settings(const char* prefix, uint64_t at, uint64_t before_ns);
}

namespace nx {

namespace {

using namespace nier::live;

enum Command { kFindItems = 1, kRecordScreen = 2, kRecordDraws = 3, kRecordMarkers = 4, kLearnUse = 5 };

std::mutex g_lock;  // everything below
std::condition_variable g_wake;
std::deque<int> g_commands;
std::string g_status;               // what the thread is doing, for the panel ("": nothing)
std::vector<Slot> g_items;          // the player's table
uint32_t g_money = 0;
bool g_found = false;
std::map<uint32_t, std::string> g_names;
std::vector<std::pair<uint32_t, QuestState>> g_quests;  // by number, those the game's menu shows
std::map<std::string, std::string> g_quest_texts;
std::vector<QuestNeed> g_quest_needs;             // all quests', once the game has loaded them
std::map<uint32_t, std::string> g_need_wordings;  // QuestNeed::text
Gear g_gear;
bool g_gear_found = false;
int g_who = -1;                     // whose sets are in use (Gear::kOthers, kNines), -1: nobody is played
uint32_t g_set = 0;                 // the one in hand, 0 or 1; 2: something else is
uint32_t g_pod_out = 3;             // 0 to 2; 3: not known
std::map<uint32_t, std::string> g_story_names, g_new_quest_names;  // what the map's cursor says of the story's objective (1), of a new quest (999)
std::set<int> g_objective_quests;   // those with an objective on the map now
std::map<uint32_t, std::string> g_weapon_names, g_program_names, g_chip_names, g_pod_names;  // by name_number(); the pods from 1 on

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

// The player's items where the game's own item manager has them, once someone is played: also in a new game, whose table
// find_item_tables() does not take for one (seen in the prologue, until the first save is loaded). 0: not known.
uint64_t managers_table() {
    static bool played = false;
    static uint64_t logged = 0;
    if (!played && !(played = nier::use::player_present())) return 0;
    const uint64_t at = nier::use::items();
    const Range globals = module_ranges().data;
    const bool ok = at && globals.has(at - 0x30570) && globals.has(at + kItemSlots * sizeof(Slot));
    if (at != logged) {
        logged = at;
        log("live: the game's own items are at %s%s", where(at).c_str(), ok ? "" : ", not where they are expected");
        int odd = 0;  // what keeps the table from being found by its shape
        const std::vector<Slot> slots = ok ? read_slots(at) : std::vector<Slot>();
        for (size_t k = 0; k < slots.size(); k++)
            if (!slot_used(slots[k]) && !slot_empty(slots[k]) && odd++ < 6)
                log("live: slot %zu is of another shape: %x %x %x", k, slots[k].id, slots[k].status, slots[k].count);
        if (ok) log("live: %d of %zu slots are of another shape", odd, slots.size());
    }
    return ok ? at : 0;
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
    if (const uint64_t at = managers_table()) {
        std::vector<Slot> slots = read_slots(at);
        if (slots.empty()) return;
        const uint32_t money = money_of(at);
        if (at != g_players) log("live: the player's items are at %s, money %u, as the game has it", where(at).c_str(), money);
        g_players = at;
        std::lock_guard lk(g_lock);
        g_found = true, g_items = std::move(slots), g_money = money;
        std::erase_if(g_tables, [](const Candidate& c) { return c.misses > 5; });
        return;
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

// ---- the player's quests ----

void find_quest_needs() {
    if (!g_quest_needs.empty()) return;  // only this thread writes it
    static uint64_t looked_at = 0;
    uint64_t at = 0;
    if (!read_memory(main_module()->base + kQuestNeeds, &at, 8) || !at || at == looked_at) return;
    looked_at = at;
    auto needs = quest_needs(at);
    log("live: %zu items asked for by quests, in the game's table at %s", needs.size(), where(at).c_str());
    std::string s;  // quest/step: item x count (its text)
    for (size_t k = 0; k < needs.size(); k++) {
        char one[64];
        std::snprintf(one, sizeof one, " %u/%u:%ux%u(%u)", needs[k].quest, needs[k].step, needs[k].item, needs[k].count, needs[k].text);
        s += one;
        if (k % 12 == 11 || k + 1 == needs.size()) log("live: asked for:%s", s.c_str()), s.clear();
    }
    std::lock_guard lk(g_lock);
    g_quest_needs = std::move(needs);
}

void poll_quests() {
    find_quest_needs();
    static const std::vector<Quest> all = [] {
        auto quests = find_quests(module_ranges().ro);
        log("live: %zu quests in the game's list", quests.size());
        return quests;
    }();
    static std::vector<uint32_t> last;
    std::vector<uint32_t> now(all.size());
    std::vector<std::pair<uint32_t, QuestState>> shown;
    for (size_t k = 0; k < all.size() && g_players; k++) {
        if (!read_memory(g_players - 0x30570 + quest_state_offset(all[k].place), &now[k], 4)) return;
        if (last.size() == now.size() ? now[k] != last[k] : now[k] != kNone)
            log("live: quest %03u: state %d", all[k].number, int(now[k]));
        if (const QuestState s = quest_state(now[k]); s.kind != QuestState::kNotShown) shown.push_back({all[k].number, s});
    }
    if (g_players) last = std::move(now);
    std::lock_guard lk(g_lock);
    g_quests = std::move(shown);
}

// ---- what the player has equipped ----

void poll_gear() {
    std::vector<uint32_t> w((kGearTo - kGearFrom) / 4);
    Gear now;
    uint32_t bad = 0;
    const bool ok = g_players && read_memory(g_players - 0x30570 + kGearFrom, w.data(), w.size() * 4) &&
                    read_gear([&](uint32_t at) { return w[(at - kGearFrom) / 4]; }, now, &bad);
    uint32_t kind = 0, set = 2, out = 3;
    const uint64_t player = nier::use::player();
    const int who = player && read_memory(player + nier::use::kEntityKind, &kind, 4) && read_memory(player + nier::use::kSetInUse, &set, 4) ? nier::use::sets_of(kind) : -1;
    if (who < 0 || !read_memory(player + nier::use::kPodOut, &out, 4) || out > 3) out = 3;
    static int logged = 0, bads = 0;
    static uint32_t last_bad = 0;
    if (bad && bad != last_bad && bads++ < 20) log("live: gear: not as expected at +%x: %x", bad, w[(bad - kGearFrom) / 4]);
    last_bad = bad;
    std::lock_guard lk(g_lock);
    if (ok == g_gear_found && now == g_gear && who == g_who && set == g_set && out == g_pod_out) return;
    if (logged++ < 200) {
        const auto& s = now.sets;
        log("live: gear: %s, %zu weapons, %zu programs, %zu chips, loadout %u, sets %u %u / %u %u, 9S %u %u / %u %u, played %x, set %d, pod %u", ok ? "read" : "not read",
            now.weapons.size(), now.programs.size(), now.chips.size(), now.loadout, s[0].weapon[0][0], s[0].weapon[0][1], s[0].weapon[1][0],
            s[0].weapon[1][1], s[1].weapon[0][0], s[1].weapon[0][1], s[1].weapon[1][0], s[1].weapon[1][1], kind, int(set), out);
    }
    g_gear_found = ok, g_gear = std::move(now), g_who = who, g_set = set, g_pod_out = out;
}

// ---- recordings ----

// They hold the game's code, its texts and what is in its memory, and the exported logs hold them. So the build for others
// (CMake NX_PUBLIC) has none of them.
#if !defined(NX_PUBLIC)

constexpr const char* kProgress = "nier-progress.txt";

class Report {
public:
    // Both in Download: "nier-probe.txt" with the draws, several MB each, and "nier-progress.txt" for what they would push
    // out of the exported logs (the end of each file), begun anew when it is that large.
    explicit Report(const char* name = "nier-probe.txt") {
        const std::string path = plat::data_root() + "/../Download/" + name;
        file_ = plat::fopen_utf8(path, "ab");
        if (file_ && std::fseek(file_, 0, SEEK_END) == 0 && std::ftell(file_) > (6 << 20) && std::strcmp(name, kProgress) == 0) {
            std::fclose(file_);
            std::rename(path.c_str(), (path.substr(0, path.size() - 4) + "-before.txt").c_str());  // the last one is kept
            file_ = plat::fopen_utf8(path, "wb");
        }
        if (!file_) log("live: cannot write Download/%s", name);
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
        const std::string path = romfs_dir() + "/" + name;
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

// What the picture is drawn from, quickly: when the minimap shows for the first time and on request.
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
constexpr uint64_t kItems = 0x30570, kSize = 0x39ed0;

void report_save_data(Report& r) {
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

void report_code(Report& r, uint64_t a, uint64_t b) {
    std::vector<uint32_t> w((b - a) / 4);
    read_memory(a, w.data(), w.size() * 4);
    r.line("code main+%llx", (unsigned long long)(a - main_module()->base));
    for (size_t k = 0; k < w.size(); k += 8) {
        std::string s;
        for (size_t j = k; j < std::min(k + 8, w.size()); j++) {
            char t[12];
            std::snprintf(t, sizeof t, "%08x ", w[j]);
            s += t;
        }
        r.line("%s", s.c_str());
    }
}

// What the game itself does when the player uses an item: who stores the new count, called by whom, with what. It is
// needed to have the game use one that is tapped on the panel; writing the count would be no use of the item.
void learn_use() {
    if (!g_players) return status("Load a save first");
    Report r(kProgress);
    if (!r.ok()) return status("Could not write to the Download folder");
    const uint64_t from = g_players, to = std::min<uint64_t>(from + kItemSlots * sizeof(Slot), (from & ~4095ull) + 4096);
    auto counts = [&] {
        std::map<uint32_t, uint32_t> n;
        for (const Slot& s : read_slots(from))
            if (slot_held(s)) n[s.id] += s.count;
        return n;
    };
    const auto before = counts();
    uint32_t used = kNone;
    if (!plat::store_trap_begin(from, to)) return status("This does not work on this device");
    const uint64_t start = plat::monotonic_ns();
    for (int k = 0; k < 40000 && used == kNone; k++) {
        plat::store_trap_rearm();
        plat::sleep_ns(1'000'000);
        const uint64_t passed = (plat::monotonic_ns() - start) / 1'000'000'000ull;
        if (passed >= 40) break;
        if (k % 100) continue;
        status("Now use one item in the game  %d", int(40 - passed));
        const auto now = counts();
        for (const auto& [id, n] : before) {
            auto it = now.find(id);
            if ((it == now.end() ? 0 : it->second) < n) used = id;
        }
    }
    const auto hits = plat::store_trap_end();
    report_header(r, "item use");
    r.line("used: %d, stores: %zu", int(used), hits.size());
    log("live: item use: item %d, %zu stores", int(used), hits.size());
    const Module m = module_ranges();
    std::vector<uint64_t> code;
    for (const plat::StoreHit& h : hits) {
        r.line("store to %s at %s, sp %llx", where(h.address).c_str(), describe(h.pc).c_str(), (unsigned long long)h.sp);
        for (int k = 0; k < 31; k += 4) {
            std::string s;
            for (int j = k; j < std::min(k + 4, 31); j++) s += " " + where(h.x[j]);
            r.line("  x%-2d%s", k, s.c_str());
        }
        code.push_back(h.pc);
        for (uint64_t c : h.callers) {
            if (!c) break;
            r.line("  from %s", describe(c).c_str());
            code.push_back(c);
        }
        for (int k : {0, 1, 2, 19, 20, 21, 22}) {
            if (!m.data.has(h.x[k]) && vm_query(h.x[k]).state != kMemHeap) continue;
            r.line("  x%d ->", k);
            report_words(r, h.x[k] & ~7ull, 32);
        }
    }
    // The instructions around each: where those functions begin and what they are given.
    std::sort(code.begin(), code.end());
    uint64_t past = 0;
    int blocks = 0;
    for (uint64_t c : code) {
        if (!m.text.has(c) || blocks >= 24) continue;
        const uint64_t a = std::max({past, m.text.from, uint64_t((c & ~3ull) - 0x300)}), b = std::min<uint64_t>(m.text.to, (c & ~3ull) + 0x100);
        if (a >= b) continue;
        report_code(r, a, b);
        past = b, blocks++;
    }
    if (used == kNone) status("No item was used. You can try again");
    else status(hits.empty() ? "Missed it. Please try again" : "Recorded. You can go on playing");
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

#endif  // !NX_PUBLIC

// ---- the minimap ----

constexpr uint64_t kMs = 1'000'000;

struct Minimap {  // the last one seen: it stays when the game's fades (the player stands still) or a menu hides it
    std::vector<uint32_t> texels;
    int side = 0, seq = 0;
};
std::mutex g_map_lock;
Minimap g_map;
std::atomic<uint64_t> g_map_until{0};  // pictures are wanted until then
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
        return ++frame % 2 == 0 && plat::monotonic_ns() < g_map_until.load();
    };
    grab.sink = take_minimap;
    nvn::set_window_grab(std::move(grab));
}

void want_minimap(uint64_t ms) {
    const uint64_t until = plat::monotonic_ns() + ms * kMs;
    if (g_map_until < until) g_map_until = until;
}

// ---- the second screen's own map (own_map.h) ----

struct MapPicture {  // as the game's shader drew it
    int width = 0, height = 0;
    std::vector<uint32_t> texels;
    uint64_t used = 0;  // when it was last on the map
};
std::mutex g_own_lock;
OwnMap g_own;
std::map<uint64_t, MapPicture> g_own_pictures;
uint64_t g_own_frames = 0;
std::atomic<uint64_t> g_own_until{0};  // the quads are wanted until then
std::atomic<bool> g_own_seen{false};
std::atomic<uint64_t> g_own_live{0};   // when the game last drew its map
WorldFit g_fit;                         // of g_own's map in the world
int g_fit_of = 0;                       // MapIcons::clears() then
struct Objective {                      // of the game's list of the map's icons
    double x, y, radius;                // on the plane of g_own's map; 0: no area
    int quest;                          // its number, 0: the story, nier::use::kNoQuest
};
std::vector<Objective> g_objectives;
// The world on the plane of g_own's map, as MinimapFrame::world has it for the window.
double g_world[6];
int g_world_of = -1;  // as g_fit_of
std::atomic<bool> g_told_failed{false};  // the icons drawn are not what the game's code says (minimap_marks.h): as if it said nothing
std::atomic<bool> g_told{false};         // g_own has its icons from there
int g_objectives_of = -1;               // as g_fit_of
constexpr double kMapScale = 1024.0 / 560;  // of the map's plane, for a metre
constexpr uint64_t kPictureAge = 120'000 * kMs;

// Where the camera was in the last seconds, for the player's marks in the log. With g_own_lock.
struct CameraAt {
    uint64_t time;
    float eye[3], look[3];
};
std::deque<CameraAt> g_camera;

void keep_camera(const float* v, uint64_t now) {
    CameraAt c{now, {}, {-v[8], -v[9], -v[10]}};
    for (int k = 0; k < 3; k++) c.eye[k] = -(v[k] * v[3] + v[4 + k] * v[7] + v[8 + k] * v[11]);
    nx::nvn::row_camera(c.eye, c.look);
    if (!g_camera.empty() && now - g_camera.back().time < 250 * kMs) return;
    g_camera.push_back(c);
    if (g_camera.size() > 64) g_camera.pop_front();
}

// The player held a finger on the panel because something was to be seen, `held_ms` ago and a little before that. The
// log's lines have no time of their own, so what helps to find and to repeat it is all here. Answers the mark's number.
int mark(int held_ms) {
    static std::atomic<int> marks{0};
    const int number = ++marks;
    const uint64_t now = plat::monotonic_ns(), down = now - uint64_t(std::max(held_ms, 0)) * kMs;
    char name[24], clock[32] = "";
    std::snprintf(name, sizeof name, "MARK %d", number);
    const std::time_t wall = std::time(nullptr);
    std::tm local{};
    if (localtime_r(&wall, &local)) std::strftime(clock, sizeof clock, "%Y-%m-%d %H:%M:%S", &local);
    log("%s: %s, frame %llu%s: the player saw something; the finger came down %.1f s before this line, times below are from then",
        name, clock, (unsigned long long)g_frame.load(), nier::use::paused() ? ", paused" : "", double(now - down) / 1e9);
    std::deque<CameraAt> camera;
    {
        std::lock_guard lk(g_own_lock);
        camera = g_camera;
    }
    for (const uint64_t before : {6000, 4000, 2000, 0}) {
        const CameraAt* last = nullptr;
        for (const CameraAt& c : camera)
            if (c.time + before * kMs <= down) last = &c;
        if (last && last->time + (before + 1000) * kMs > down)
            log("%s: %+.1f s: camera at %.1f %.1f %.1f, looking along %.2f %.2f %.2f", name, (double(last->time) - double(down)) / 1e9,
                last->eye[0], last->eye[1], last->eye[2], last->look[0], last->look[1], last->look[2]);
    }
    std::vector<std::string> map;
    {
        std::lock_guard lk(g_own_lock);
        map = g_own.icons().report();
    }
    for (const std::string& s : map) log("%s: map: %s", name, s.c_str());
    nvn::perf_log_settings(name, down, 15'000 * kMs);
    plat::log_clocks(name);
    return number;
}

// What the game's code said of the icons among `quads`, those of `frame`, and in `of` the game's frame that they are from.
// How many it had lately, or -1: it says nothing.
int tell(std::vector<MapQuad>& quads, const nvn::UiFrame& frame, uint64_t now, MinimapFrame& of) {
    static MinimapTrust trust;
    static int logged = 0, changes = 0;
    static bool found = false;
    MinimapFrame last;
    if (!minimap_frames().last(last)) return -1;
    std::vector<size_t> icons;
    std::vector<std::array<float, 2>> at, others;
    bool map = false;
    for (size_t k = 0; k < quads.size(); k++) {
        const MapQuad& q = quads[k];
        map |= OwnMap::is_map(q);
        if (!q.icon) continue;
        const float u = (q.left + q.right) / 2, v = (q.top + q.bottom) / 2;
        const std::array<float, 2> middle{q.m[0] * u + q.m[1] * v + q.m[2] - kMapX, q.m[3] * u + q.m[4] * v + q.m[5] - kMapY};
        if (frame.quads[k].own) icons.push_back(k), at.push_back(middle);
        else others.push_back(middle);
    }
    std::vector<bool> known;
    const std::vector<MinimapMark> marks = minimap_frames().match(at, &known, &of);
    const bool listed = !last.marks.empty() && now - last.time < 500 * kMs, own = !marks.empty();
    trust.take(map, listed, own);
    if (!own) {  // near enough until an icon is known
        of = MinimapFrame();
        if (g_world_of != g_own.icons().clears() && now - last.time < 100 * kMs) of = last;
    }
    if ((own && !found) || (!own && map && listed && trust.wrong() % 60 == 59 && logged++ < 10)) {
        found |= own;
        const auto& drawn = own ? at : others;
        std::string a, b;
        for (size_t k = 0; k < drawn.size() && k < 6; k++) a += " " + std::to_string(drawn[k][0]) + "," + std::to_string(drawn[k][1]);
        for (size_t k = 0; k < last.marks.size() && k < 6; k++) b += " " + std::to_string(last.marks[k].x) + "," + std::to_string(last.marks[k].y);
        log("live: own map: the icons drawn are %s, %zu at%s; %zu others; the game's last %zu, %.0f ms ago, at%s", own ? "known" : "not the game's", drawn.size(), a.c_str(),
            own ? others.size() : 0, last.marks.size(), double(now - last.time) / 1e6, b.c_str());
    }
    if (trust.failed() != g_told_failed) {
        g_told_failed = trust.failed();
        if (changes++ < 20) log("live: own map: the minimap's window is %s at frame %llu", trust.failed() ? "left as it is" : "without an edge again", (unsigned long long)g_frame.load());
    }
    if (trust.failed()) return -1;
    for (size_t k = 0; k < marks.size(); k++) {
        MapQuad& q = quads[icons[k]];
        q.told = true;
        if (!known[k]) continue;
        const MinimapMark& m = marks[k];
        q.marker = m.kind == nier::use::kMarkerKind, q.objective = m.objective, q.quest = m.quest, q.radius = m.radius * last.scale;
        q.move_x = m.true_x - m.x, q.move_y = m.true_y - m.y;
    }
    // What else the same shader draws there is not the map's.
    std::erase_if(quads, [](const MapQuad& q) { return q.icon && !q.told; });
    return int(last.marks.size());
}

// On the thread that replays the game's drawing, with every frame.
void take_quads(const nvn::UiFrame& frame) {
    static int logged = 0;
    static bool was_live = false, did_turn = false;
    const uint64_t now = plat::monotonic_ns();
    if (now > g_own_until) return;
    std::vector<MapQuad> quads;
    for (const nvn::UiQuad& q : frame.quads) {
        MapQuad m;
        m.picture = q.picture, m.part = q.part;
        std::copy(q.m, q.m + 6, m.m);
        m.left = q.left, m.top = q.top, m.right = q.right, m.bottom = q.bottom;
        m.alpha = q.alpha, m.fade = q.fade;
        m.texture_width = q.texture_width, m.texture_height = q.texture_height, m.icon = q.icon;
        quads.push_back(m);
    }
    std::lock_guard lk(g_own_lock);
    MinimapFrame of;
    const int listed = tell(quads, frame, now, of);
    g_own.take(quads, frame.has_view ? frame.view : nullptr, now, frame.has_border, listed);
    g_told = listed >= 0;
    if (of.placed && g_own.live()) {
        const MapIcons& i = g_own.icons();
        double x0, y0, x1, y1, x2, y2;
        i.on_plane(of.world[2], of.world[5], x0, y0);
        i.on_plane(of.world[2] + 1000 * of.world[0], of.world[5] + 1000 * of.world[3], x1, y1);
        i.on_plane(of.world[2] + 1000 * of.world[1], of.world[5] + 1000 * of.world[4], x2, y2);
        const double world[6] = {(x1 - x0) / 1000, (x2 - x0) / 1000, x0, (y1 - y0) / 1000, (y2 - y0) / 1000, y0};
        std::copy(world, world + 6, g_world);
        if (g_world_of != i.clears())
            g_world_of = i.clears(), log("live: own map: the world on it: %.4f %.4f %.1f, %.4f %.4f %.1f", world[0], world[1], world[2], world[3], world[4], world[5]);
    }
    if (listed >= 0 && g_own.live()) {
        g_objectives.clear();
        for (const MapIcons::Objective& o : g_own.icons().objectives()) g_objectives.push_back({o.x, o.y, o.radius, o.quest});
        g_objectives_of = g_own.icons().clears();
    }
    g_own_frames++;
    // For finding scenes in the log: when the minimap goes and comes, and the camera's cuts.
    static int window = -1, windows = 0, cuts = 0;
    if (const int is = g_own.live() ? 2 : frame.has_border ? 1 : 0; is != window && windows++ < 300)
        window = is, log("live: the minimap is %s at frame %llu", is == 2 ? "drawn" : is ? "only a frame" : "gone", (unsigned long long)g_frame.load());
    if (frame.has_view) {
        static float last[3];
        const float* v = frame.view;
        float at[3];
        for (int k = 0; k < 3; k++) at[k] = -(v[k] * v[3] + v[4 + k] * v[7] + v[8 + k] * v[11]);
        const float far = std::hypot(at[0] - last[0], at[1] - last[1], at[2] - last[2]);
        if (far > 3 && cuts++ < 300) log("live: the camera cuts by %.1f m at frame %llu", double(far), (unsigned long long)g_frame.load());
        std::copy(at, at + 3, last);
    }
    if (frame.has_view) keep_camera(frame.view, now);
    for (const MapQuad& q : quads)
        if (auto p = g_own_pictures.find(q.picture); p != g_own_pictures.end()) p->second.used = now;
    if (g_own.live()) g_own_seen = true, g_own_live = now;
    if (g_own.live() && frame.has_view) {
        if (g_fit_of != g_own.icons().clears()) g_fit.clear(), g_fit_of = g_own.icons().clears();
        const float* v = frame.view;
        const auto eye = [&](int k) { return -(double(v[k]) * v[3] + double(v[4 + k]) * v[7] + double(v[8 + k]) * v[11]); };
        g_fit.add(eye(0), eye(2), -v[8], -v[10], g_own.icons().player_x(), g_own.icons().player_y());
    }
    static uint64_t frames = 0, live = 0, reported = now, spent = 0;  // a line every 20 s, for the exported logs
    frames++, live += g_own.live(), spent += plat::monotonic_ns() - now;
    if (now - reported > 20'000 * kMs) {
        const nvn::UiQuadCounts c = nvn::take_ui_quad_counts();
        size_t maps = 0;
        const auto shown = g_own.now();
        for (const MapQuad& q : shown) maps += OwnMap::is_map(q);
        for (const MapQuad& q : shown)
            if (q.show) log("live: own map: %s at %.0f %.0f", q.show == MapQuad::kArea ? "an area" : "an icon beyond the game's window", double(q.m[2]), double(q.m[5]));
        log("live: own map: %llu frames, the game drew it in %llu, %s; now %zu maps and %zu marks; draws %u, quads %u, left "
            "out %u %u %u %u, without a picture %u, pictures %zu and %zu, far icons %d of %d, areas %d, %d near, kept %d, gone %d, dropped %d, maps left %d, %zu pieces kept%s",
            (unsigned long long)frames, (unsigned long long)live, g_own.turns() ? "turns" : "does not turn", maps,
            shown.size() - maps, c.draws, c.quads, c.other_shape, c.other_space, c.no_texture, c.full,
            c.no_picture, c.pictures, g_own_pictures.size(), g_own.icons().found(), g_own.icons().held(), g_own.icons().areas(), g_own.icons().near(), g_own.icons().kept(), g_own.icons().gone(), g_own.icons().dropped(), g_own.icons().clears(), g_own.icons().pictures().size(), c.failed ? ", FAILED" : "");
        if (const auto past = g_own.icons().held_past(); !past.empty()) {
            std::string s;
            for (double p : past) s += (s.empty() ? "" : ", ") + std::to_string(p);
            log("live: own map: icons are also held up to this far from the window's edge, by kind: %s", s.c_str());
        }
        static int reports = 0;
        if (g_own.icons().held() && g_own.live() && reports++ < 200)
            for (const std::string& s : g_own.icons().report()) log("live: own map: %s", s.c_str());
        size_t bytes = 0;
        for (const auto& [id, p] : g_own_pictures) bytes += p.texels.size() * 4;
        log("live: own map: cost in each of the game's frames: %.3f ms to note its quads, %.3f ms to place them; %zu MB of pictures",
            double(c.spent_ns) / 1e6 / double(frames), double(spent) / 1e6 / double(frames), bytes >> 20);
        frames = live = spent = 0, reported = now;
    }
    if ((g_own.live() != was_live || g_own.turns() != did_turn) && logged < 100) {
        logged++;
        log("live: own map at frame %llu: %s, %zu quads, %zu icons, the game's last at %.3f of their strength, camera %s, %s", (unsigned long long)g_frame.load(),
            g_own.live() ? "the game draws it" : "kept", quads.size(), g_own.icons().told(), double(g_own.icons().faded()), frame.has_view ? "seen" : "not seen",
            g_own.turns() ? "turns with it" : "does not turn");
    }
    was_live = g_own.live(), did_turn = g_own.turns();
}

// Where the game's own marker is on g_own's map as it is now, with g_own_lock. False without one.
bool marker_on_map(float& x, float& y) {
    float wx, wz;
    if (g_world_of != g_own.icons().clears() || !nier::use::game_marker(wx, wz)) return false;
    g_own.place(g_world[0] * wx + g_world[1] * wz + g_world[2], g_world[3] * wx + g_world[4] * wz + g_world[5], x, y);
    return true;
}

// Puts it on the map, below the objectives: also while the minimap is away, which would have a new one only when it is back.
void add_marker(std::vector<MapQuad>& quads) {
    float x, y;
    if (quads.empty() || !g_told || !marker_on_map(x, y)) return;
    MapQuad q = g_own.icons().marker_look();
    q.show = MapQuad::kMarker;
    if (!q.picture) {  // the panel draws one until the game has drawn it once
        const float m[6] = {1, 0, 0, 0, 1, 0};
        std::copy(m, m + 6, q.m);
        q.icon = true;
        q.left = q.top = -9, q.right = q.bottom = 9;
    }
    q.m[2] = x, q.m[5] = y;
    quads.insert(std::find_if(quads.begin(), quads.end(), [](const MapQuad& o) { return o.show == MapQuad::kFar || o.show == MapQuad::kFarArea; }), q);
}

// ---- the logo of the loading screen (logo.h), and when to show it ----

std::mutex g_logo_lock;
LogoPicture g_logo;                     // once it was found
std::atomic<uint64_t> g_logo_until{0};  // it is looked for until then
std::atomic<uint64_t> g_logo_loading{0};  // since when the game has been loading, 0: it is not

// Both on the thread that replays the game's drawing.
std::map<uint64_t, std::shared_ptr<const LogoPicture>> g_logo_parts;

void take_logo_part(nvn::UiPicture&& p) {
    g_logo_parts[p.id] = std::make_shared<LogoPicture>(logo_picture(p.texels.data(), p.width, p.height));
}

void look_for_logo(const nvn::UiFrame& frame) {
    static std::vector<float> last;  // what the last look was at
    static LogoPicture cut;          // from the masks, which have the screen's few texels: taken when there is no better one soon
    static uint64_t cut_at = 0;
    const uint64_t time = plat::monotonic_ns();
    if (time > g_logo_until) return;
    const auto found = [](LogoPicture&& logo, const char* what) {
        log("live: logo: found at frame %llu, %dx%d from %s", (unsigned long long)g_frame.load(), logo.width, logo.height, what);
        g_logo_parts.clear();
        g_logo_until = 0;
        std::lock_guard lk(g_logo_lock);
        g_logo = std::move(logo);
    };
    if (cut_at && time - cut_at > 1500 * kMs) {
        cut_at = 0;
        return found(std::move(cut), "the masks");
    }
    if (frame.spot.empty()) return;
    std::vector<LogoPiece> pieces, masks;
    std::vector<float> now;
    for (const nvn::UiQuad& q : frame.spot) {
        const auto it = g_logo_parts.find(q.picture);
        if (it == g_logo_parts.end()) continue;  // on its way
        LogoPiece p;
        p.picture = it->second;
        std::copy(q.m, q.m + 6, p.m);
        p.left = q.left, p.top = q.top, p.right = q.right, p.bottom = q.bottom;
        now.insert(now.end(), q.m, q.m + 6);
        now.insert(now.end(), {q.left, q.top, q.right, q.bottom, float(q.picture & 0xffffff)});
        (q.masked ? masks : pieces).push_back(std::move(p));
    }
    if (now.empty() || now == last) return;
    last = std::move(now);
    if (g_logo_parts.size() > 64)  // the masks' are made again and again
        std::erase_if(g_logo_parts, [&](const auto& p) {
            return std::none_of(frame.spot.begin(), frame.spot.end(), [&](const nvn::UiQuad& q) { return q.picture == p.first; });
        });
    if (LogoPicture logo = find_logo(pieces); !logo.ink.empty()) return found(std::move(logo), "the game's pictures");
    if (cut_at) return;
    if (LogoPicture logo = find_logo(masks); !logo.ink.empty()) cut = std::move(logo), cut_at = time;
}

// When the game's drawing has not shown it by now: out of the player's own game files, on a thread of its own.
void read_logo() {
    plat::set_thread_name("nier-logo");
    setpriority(PRIO_PROCESS, gettid(), 15);
    plat::sleep_ns(15'000'000'000ll);
    {
        std::lock_guard lk(g_logo_lock);
        if (!g_logo.ink.empty()) return;
    }
    LogoPicture logo = logo_from_files(romfs_dir(), [](const std::string& s) { log("live: logo: %s", s.c_str()); });
    if (logo.ink.empty()) return;
    std::lock_guard lk(g_logo_lock);
    if (g_logo.ink.empty()) g_logo = std::move(logo), g_logo_until = 0;
}

// ---- the symbols of the menu's tabs (menu_symbols.h) ----

struct Sheet {  // as the game has it in its memory
    std::vector<uint8_t> tiled;
    uint32_t gobs = 0;
};
std::mutex g_sheet_lock;
std::vector<Sheet> g_sheets;               // not looked at yet
std::atomic<uint64_t> g_symbols_until{0};  // they are looked for until then

// On the thread that replays the game's drawing: only a copy.
void take_sheet(const uint8_t* tiled, uint64_t size, uint32_t gobs) {
    std::lock_guard lk(g_sheet_lock);
    if (g_sheets.size() < 4) g_sheets.push_back({{tiled, tiled + size}, gobs});
}

// From one thread at a time, until they are found.
LogoPicture find_symbols() {
    g_symbols_until = plat::monotonic_ns() + 1000 * kMs;
    std::vector<Sheet> sheets;
    {
        std::lock_guard lk(g_sheet_lock);
        sheets.swap(g_sheets);
    }
    for (const Sheet& s : sheets) {
        std::string why;
        LogoPicture found = menu_symbols(s.tiled, s.gobs, why);
        log("live: the menu's symbols: %s at frame %llu, ink, at the edge, uneven:%s", found.ink.empty() ? "not in this texture" : "found",
            (unsigned long long)g_frame.load(), why.c_str());
        if (found.ink.empty()) continue;
        g_symbols_until = 0;
        return found;
    }
    return {};
}

std::atomic<bool> g_credits{false};  // the credits roll, as of the last scene()

// Before a save is loaded and while the game loads. After that until the game draws its map, or, where it has none, until
// there is someone to play; in the main menu there may be too, so that counts only after a load.
bool idle() {
    static std::atomic<uint64_t> loaded{1};  // the last time the game was loading; 0: played since
    static std::atomic<int> logged{0};
    static std::atomic<bool> ever{false};  // the game has loaded something
    const uint64_t now = plat::monotonic_ns();
    if (g_credits) return loaded = now, false;  // they look like a pause; the main menu follows them
    const bool loading = nier::use::loading(), was = loaded != 0;
    if (loading) loaded = now, ever = true;
    else if (was && (g_own_live > loaded || (ever && nier::use::player_present()))) loaded = 0;
    if (loading && !g_logo_loading) g_logo_loading = now;
    if (!loaded) g_logo_loading = 0;
    const bool is = loaded != 0;
    if (is != was && logged++ < 40) log("live: %s at frame %llu", is ? "loading" : "in play", (unsigned long long)g_frame.load());
    return is;
}

// Every change in what the game keeps about its state, for the log: should a scene be missed, or something else be taken for one.
// `known`: whether the code is update 1.0.3's, which the offsets are of. From one thread, often.
void watch_state(bool known) {
    if (!known) return;
    struct Word {
        uint32_t slot, offset;  // of the pointer in the module, and from where it points
        uint32_t last = 0, noisy = 0;  // bits that go on and off all the time
        std::array<uint8_t, 32> turns{};
        int logged = 0;
        bool read = false;
    };
    static std::vector<Word> words = [] {
        std::vector<Word> w;
        for (uint32_t at = 0; at < 0x120; at += 4) w.push_back({0x12b5ba0, at});  // the frame's flags
        // What the pause's code asks besides: the screens above the play, the pause's own flags and its state.
        for (uint32_t at : {0x158, 0x178, 0x320, 0xc38, 0xc58, 0xe00, 0xfe0, 0x13a0, 0x1684}) w.push_back({0x12b7928, at});
        w.push_back({0x12c2810, 0}), w.push_back({0x12bc390, 0}), w.push_back({0x12b5d18, 8}), w.push_back({0x12c4f48, 0});
        return w;
    }();
    // Each pointer once, and the frame's flags in one go: this comes 20 times a second.
    uint32_t slot = 0, flags[0x120 / 4];
    uint64_t to = 0;
    bool whole = false;
    for (Word& w : words) {
        uint32_t v = 0;
        if (w.slot != slot) {
            slot = w.slot;
            if (!read_memory(main_module()->base + slot, &to, sizeof to)) to = 0;
            whole = to && slot == 0x12b5ba0 && read_memory(to, flags, sizeof flags);
        }
        if (!to) continue;
        if (whole) v = flags[w.offset / 4];
        else if (!read_memory(to + w.offset, &v, sizeof v)) continue;
        const uint32_t changed = w.read ? (v ^ w.last) & ~w.noisy : 0;
        for (int b = 0; b < 32; b++)
            if (changed >> b & 1 && ++w.turns[b] >= 40) w.noisy |= 1u << b;
        if (changed && w.logged < 200) {  // a clock or a counter is soon silent
            w.logged++;
            log("live: state %x+%x: %08x to %08x at frame %llu", w.slot, w.offset, w.last, v, (unsigned long long)g_frame.load());
        }
        w.last = v, w.read = true;
    }
}

// Whether the credits roll. From one thread, often.
bool credits() {
    if (!nier::use::watched()) return false;  // the code may not be there yet
    static const bool known = [] {
        const LoadedModule* m = main_module();
        const uint64_t from = m ? m->info->text : 0, to = m ? from + m->info->text_size : 0;
        const bool is = nier::use::credits_code_known([&](uint64_t at) { return at >= from && at + 4 <= to ? ld<uint32_t>(m->base + at) : 0; });
        if (!is) log("live: the credits cannot be seen");
        return is;
    }();
    static nier::use::Credits credits;
    uint64_t at = 0, phase_at = 0;
    uint32_t rolls = 0, phase = 0;
    const auto read = [](uint64_t from, auto& to) { return read_memory(from, &to, sizeof to); };
    return known && read(main_module()->base + nier::use::kCreditsRoll, at) && at && read(at, rolls) &&
           read(main_module()->base + nier::use::kPhase, phase_at) && phase_at && read(phase_at, phase) && credits.take(rolls == 1, phase);
}

// Whether the game shows a scene: a film, one it plays itself, or the credits. A film while the game draws its map is one on some
// screen in the world, and no scene. From one thread, often.
bool scene() {
    static Steady steady(200 * kMs, 400 * kMs);
    static bool was = false;
    static int changes = 0;
    static uint64_t began = 0;
    const uint64_t now = plat::monotonic_ns(), map = g_own_live;
    uint32_t flags[2];
    const bool event = nier::use::in_event(flags), film = movie_shown() && now > map + 500 * kMs;
    const bool roll = credits(), is = steady.take(event || film, now) || roll;
    g_credits = roll;
    if (is != was && changes++ < 200) {
        if (is) log("live: a scene at frame %llu: %s%s%s, flags %08x %08x", (unsigned long long)g_frame.load(), event ? "the game's own" : "", film ? event ? ", a film" : "a film" : "", roll ? event || film ? ", the credits" : "the credits" : "", flags[0], flags[1]);
        else log("live: the scene is over at frame %llu, after %.1f s, flags %08x %08x", (unsigned long long)g_frame.load(), double(now - began) / 1e9, flags[0], flags[1]);
    }
    if (is && !was) began = now;
    was = is;
    static uint64_t looked = 0;
    if (now - looked >= 50 * kMs) looked = now, watch_state(nier::use::watched());
    return is;
}

void take_picture(nvn::UiPicture&& picture) {
    const uint64_t now = plat::monotonic_ns();
    std::lock_guard lk(g_own_lock);
    g_own_pictures[picture.id] = {picture.width, picture.height, std::move(picture.texels), now};
    // Those of areas left long ago; asked for again when the game draws them again.
    std::vector<uint64_t> shown;
    for (const MapQuad& q : g_own.now()) shown.push_back(q.picture);
    for (uint64_t id : g_own.icons().pictures()) shown.push_back(id);
    for (uint64_t id : g_own.icons().kind_pictures()) shown.push_back(id);
    std::erase_if(g_own_pictures, [&](const auto& p) {
        if (now - p.second.used < kPictureAge || std::find(shown.begin(), shown.end(), p.first) != shown.end()) return false;
        nvn::forget_ui_picture(p.first);
        return true;
    });
}

void watch_quads() {
    nvn::UiQuadWatch w;
    w.vs = "ab24a4dfd53a980a", w.fs = "8eef74323465ece6";            // what is inside the minimap, and nothing else
    w.icons_fs = "c6c2e21bcb763c56";                                 // the objective, save points, ...
    const float side = kMapSide / 2 + 12, area[4] = {kMapX - side, kMapY - side, kMapX + side, kMapY + side};
    std::copy(area, area + 4, w.icons_area);
    w.own_icons = [](const std::vector<std::array<float, 2>>& middles) {
        auto at = middles;
        for (auto& p : at) p[0] -= kMapX, p[1] -= kMapY;
        return !minimap_frames().match(at).empty();
    };
    // While the minimap itself is not shown its window has no end, so that the game puts all icons where they are.
    set_minimap_wide([] { return !g_told_failed && nvn::live(nvn::Live::HideMinimap) && plat::monotonic_ns() < g_own_until.load(); });
    w.view_vs = "833624c03e17b4ae", w.view_fs = "089e6f0adee3a387";  // a full-screen pass of the 3D
    w.wanted = [] { return plat::monotonic_ns() < g_own_until.load(); };
    w.border_fs[0] = "db501c4d4c142e11", w.border_fs[1] = "5a05b9f46313f632";
    const float half = kMapSide / 2, border[4] = {kMapX - half, kMapY - half, kMapX + half, kMapY + half};
    std::copy(border, border + 4, w.border);
    // The launcher's "Main screen minimap": hidden, but only while the second screen is there to show one.
    w.hidden = [] { return nvn::live(nvn::Live::HideMinimap) && plat::monotonic_ns() < g_own_until.load(); };
    {
        // While it is, that is. The log of what was picked up is above the minimap: its newest line at 608, older ones 30 higher each. Where
        // there is no minimap the game has it at 818, in the corner, and so it is here without one.
        w.move.vs[0] = w.vs, w.move.vs[1] = "379716faf61494b4";  // its marks, and text
        w.move.depth = 2.56607f;
        w.move.top = 400, w.move.bottom = 623, w.move.down = 818 - 608;
    }
    w.spot_wanted = [] { return plat::monotonic_ns() < g_logo_until.load(); };
    w.spot = logo_spot;
    w.spot_picture = take_logo_part;
    w.sheet_wanted = [] { return plat::monotonic_ns() < g_symbols_until.load(); };
    w.sheet_side = kSheetSide, w.sheet_format = kSheetFormat;
    w.sheet = take_sheet;
    w.frame = [](const nvn::UiFrame& frame) { take_quads(frame), look_for_logo(frame); };
    w.picture = take_picture;
    nvn::set_ui_quad_watch(std::move(w));
}

// ---- the game's own list of the map's icons (map_store.h) ----

const MapStore* map_store() {
    static const MapStore* found = [] {
        static MapStore s;
        const char* why = "";
        const Range text = module_ranges().text;
        const uint64_t base = main_module()->base;
        const bool ok = find_map_store([&](uint64_t at) {
            uint32_t w = 0;
            if (text.has(base + at)) read_memory(base + at, &w, sizeof w);
            return w;
        }, s, why);
        log("live: the game's list of the map's icons: %s%s", ok ? "known" : "not known, unexpected code at ", ok ? "" : why);
        return ok ? &s : nullptr;
    }();
    return found;
}

// Its entries now. `address`: where it is.
bool read_markers(std::vector<StoredMarker>& out, uint64_t& address) {
    const MapStore* s = map_store();
    uint64_t flags = 0, options = 0;
    uint32_t hidden = 0;
    uint8_t world = 0;
    if (!s || !read_memory(main_module()->base + s->lists, &address, 8) || !read_memory(main_module()->base + s->flags, &flags, 8) ||
        !read_memory(main_module()->base + s->options, &options, 8)) return false;
    std::vector<uint8_t> data(kStoreSize);
    if (!address || !flags || !read_memory(address, data.data(), data.size()) || !read_memory(flags + 2, &world, 1) ||
        !options || !read_memory(options + kOptionsAt, &hidden, sizeof hidden)) return false;
    return read_map_store(address, data.data(), world >> 6 & 1, hidden, out);
}

// How the kinds of icons look is kept for the next start: at first from then, and written when there is one more.
void keep_looks() {
    static const std::string path = plat::data_root() + "/map_icon_looks";
    static bool loaded = false;
    static size_t kept = 0;
    static std::set<uint32_t> known;
    MapLooks looks;
    if (!loaded) {
        loaded = true;
        const bool ok = load_looks(path, looks);
        log("live: the looks of the map's icons from before: %s, %zu kinds, %zu pictures", ok ? "read" : "none", looks.kinds.size(), looks.pictures.size());
        const uint64_t now = plat::monotonic_ns();
        std::lock_guard lk(g_own_lock);
        g_own.teach(looks.kinds);
        for (auto& [id, p] : looks.pictures) g_own_pictures.try_emplace(id, MapPicture{p.width, p.height, std::move(p.texels), now});
        return;
    }
    {
        std::lock_guard lk(g_own_lock);
        looks.kinds = g_own.icons().learned();
        for (auto k = looks.kinds.begin(); k != looks.kinds.end();) {
            const bool whole = std::all_of(k->second.begin(), k->second.end(), [](const MapQuad& q) { return g_own_pictures.count(q.picture) != 0; });
            k = whole ? std::next(k) : looks.kinds.erase(k);
        }
        const size_t before = known.size();
        for (const auto& [k, look] : looks.kinds) known.insert(k);
        if (known.size() == before || known.size() <= kept) return;
        for (const auto& [k, look] : looks.kinds)
            for (const MapQuad& q : look)
                if (const MapPicture& p = g_own_pictures[q.picture]; !looks.pictures.count(q.picture)) looks.pictures[q.picture] = {p.width, p.height, p.texels};
    }
    kept = known.size();
    const bool ok = save_looks(path, looks);
    log("live: the looks of the map's icons: %zu kinds, %zu pictures %s", looks.kinds.size(), looks.pictures.size(), ok ? "kept" : "NOT kept");
}

// The map's pieces are kept as well: written once when they were seen, and read when the player is on their map again.
void keep_pieces() {
    static MapPieces store(plat::data_root() + "/map_pieces");
    static bool loaded = false;
    static std::set<uint64_t> bad;  // pictures that could not be written or read
    static size_t read_now = 0, reported = 0;
    if (!loaded) {
        loaded = true;
        const bool ok = store.load();
        log("live: the map's pieces from before: %s, %zu of %zu maps", ok ? "read" : "none", store.count(), store.maps().size());
        std::lock_guard lk(g_own_lock);
        g_own.remember(store.maps());
        return;
    }
    std::vector<MapPiece> pieces;
    MapPicture fresh;  // one at a time
    uint64_t part = 0;
    std::vector<uint64_t> missing;
    {
        std::lock_guard lk(g_own_lock);
        pieces = g_own.icons().pieces();
        for (const MapPiece& p : pieces) {
            const MapPiece* kept = store.find(p.part);
            const auto picture = g_own_pictures.find(p.look.picture);
            if (kept) {
                // The large picture has done its duty when the player is elsewhere.
                if (kept->look.picture == p.look.picture ? picture == g_own_pictures.end() : g_own_pictures.count(kept->look.picture) == 0)
                    missing.push_back(kept->look.picture);
                else g_own.piece_picture(p.part, kept->look.picture);
            } else if (!part && !bad.count(p.look.picture) && picture != g_own_pictures.end() && picture->second.width >= 256 && picture->second.height >= 256) {
                part = p.part, fresh = picture->second;
            }
        }
    }
    for (uint64_t name : missing) {
        PiecePicture p;
        if (bad.count(name)) continue;
        if (!store.read(name, p)) {
            bad.insert(name);
            log("live: a piece of the map from before could not be read");
            continue;
        }
        read_now++;
        std::lock_guard lk(g_own_lock);
        g_own_pictures.try_emplace(name, MapPicture{p.width, p.height, std::move(p.texels), plat::monotonic_ns()});
    }
    if (read_now != reported && missing.empty()) log("live: %zu pieces of the map from before are shown again", read_now), reported = read_now;
    std::map<uint64_t, std::pair<uint64_t, bool>> added;
    if (part) {
        const PiecePicture half = half_picture(fresh.texels.data(), fresh.width, fresh.height);
        const uint64_t name = store.add(half);
        if (name) added[part] = {name, is_plain(half)};
        else {
            for (const MapPiece& p : pieces) if (p.part == part) bad.insert(p.look.picture);
            log("live: a piece of the map could not be written");
        }
    }
    std::vector<MapPiece> whole;
    for (MapPiece p : pieces) {
        if (const MapPiece* kept = store.find(p.part)) p.look = kept->look, p.plain = kept->plain;
        else if (const auto a = added.find(p.part); a != added.end()) p.look.picture = a->second.first, p.plain = a->second.second;
        else continue;
        whole.push_back(p);
    }
    if (!store.take(whole)) return;
    const bool ok = store.save();
    log("live: the map's pieces: %zu of %zu maps %s", store.count(), store.maps().size(), ok ? "kept" : "NOT kept");
    std::lock_guard lk(g_own_lock);
    g_own.remember(store.maps());
}

void poll_markers() {
    static int logged = 0;
    static std::vector<int> last;
    static bool was = false;
    std::vector<StoredMarker> stored;
    uint64_t address = 0;
    const bool ok = read_markers(stored, address);
    std::vector<int> counts(kStoreLists);
    for (const StoredMarker& m : stored) counts[size_t(m.list)]++;
    if ((ok != was || counts != last) && logged++ < 80) {
        std::string s;
        for (int n : counts) s += " " + std::to_string(n);
        log("live: the game's list of the map's icons at frame %llu: %s,%s%s", (unsigned long long)g_frame.load(), ok ? "read" : "not there", s.c_str(),
            nier::use::paused() ? ", paused" : "");
    }
    was = ok, last = counts;
    std::vector<Objective> objectives;  // in the world, until the map's plane is known
    for (const StoredMarker& m : stored) {
        if (m.list != nier::use::kQuestList && m.list != nier::use::kStoryList) continue;
        float radius;
        std::memcpy(&radius, &m.words[9], sizeof radius);
        objectives.push_back({double(m.x), double(m.z), radius > 0 && radius < 1e4f ? double(radius) : 0, m.list == nier::use::kStoryList ? 0 : nier::use::quest_of(m.words)});
    }
    std::vector<int> on_map;  // also those that are not on the list
    if (g_told) {
        std::lock_guard lk(g_own_lock);
        for (const Objective& o : g_objectives) on_map.push_back(o.quest);
    }
    {
        std::lock_guard lk(g_lock);
        g_objective_quests.clear();
        for (const Objective& o : objectives) g_objective_quests.insert(o.quest);
        for (const int quest : on_map) g_objective_quests.insert(quest);
    }
    std::vector<MapMarker> markers;
    for (const StoredMarker& m : stored) markers.push_back({double(m.x), double(m.z), m.kind(), m.id()});
    MapIcons::MarkerCounts c;
    bool sure = false;
    double at_x = 0, at_z = 0;
    std::map<uint32_t, std::vector<MapQuad>> looks;
    {
        std::lock_guard lk(g_own_lock);
        WorldFit fit = g_fit;
        if (!g_told) g_objectives.clear();
        if (g_fit_of != g_own.icons().clears() || !fit.solve(kMapScale)) return;
        g_own.set_markers(markers, fit.scale, fit.left, fit.top, fit.sure);
        sure = fit.sure;
        c = g_own.icons().markers(), looks = g_own.icons().learned();
        for (Objective& o : objectives) o.x = fit.scale * o.x + fit.left + c.off_x, o.y = fit.scale * o.y + fit.top + c.off_y, o.radius *= std::fabs(fit.scale);
        if (!g_told) g_objectives = std::move(objectives), g_objectives_of = g_fit_of;
        at_x = (g_own.icons().player_x() - fit.left - c.off_x) / fit.scale, at_z = (g_own.icons().player_y() - fit.top - c.off_y) / fit.scale;
    }
    static uint64_t reported = 0;
    if (const uint64_t now = plat::monotonic_ns(); now - reported > 20'000 * kMs) {
        reported = now;
        log("live: own map: icons from the game's list: %d listed, their places %s, %d agree (off by %.1f %.1f), %d of %d kinds known, %d shown, %d not drawn by the game",
            c.listed, sure ? "known" : "not sure", c.agree, c.off_x, c.off_y, c.known_kinds, c.kinds, c.shown, c.refused);
        // How far the nearest of each list is, for the kinds that were not seen yet.
        std::string line;
        for (int l = 0; l < kStoreLists; l++) {
            const StoredMarker* nearest = nullptr;
            const auto far = [&](const StoredMarker& m) { return std::hypot(double(m.x) - at_x, double(m.z) - at_z); };
            for (const StoredMarker& m : stored)
                if (m.list == l && (!nearest || far(m) < far(*nearest))) nearest = &m;
            if (!nearest) continue;
            char part[96];
            std::snprintf(part, sizeof part, "%s list %d%s %.0f m (%.0f %.0f)", line.empty() ? "" : ",", l, looks.count(nearest->kind()) ? "" : " unseen",
                          far(*nearest), double(nearest->x), double(nearest->z));
            line += part;
        }
        log("live: own map: the player is at %.0f %.0f; the nearest of%s", at_x, at_z, line.c_str());
    }
}

// The list as it is, what is known of the icons, and the code that fills the list and that draws it: to tell which of its
// entries the game shows and which not.
#if !defined(NX_PUBLIC)
void record_markers() {
    std::vector<MapIcons::Known> known;
    WorldFit fit;
    {
        std::lock_guard lk(g_own_lock);
        known = g_own.icons().known(), fit = g_fit;
    }
    Report r;
    if (!r.ok()) return status("Could not write to the Download folder");
    status("Recording");
    log("live: recording the map's markers");
    report_header(r, "markers 2");
    const Module m = module_ranges();
    const uint64_t base = main_module()->base;
    const bool solved = fit.solve(kMapScale);
    r.line("-- world: %s, %d points, scale %.5f, camera %.2f in front, plane at %.2f %.2f", solved ? "known" : "not known",
           fit.count, fit.scale, fit.distance, fit.left, fit.top);
    for (const MapIcons::Known& k : known)
        r.line("known: %.2f %.2f on the plane, %.2f %.2f in the world, part %llx%s%s%s", k.x, k.y, solved ? (k.x - fit.left) / fit.scale : 0.0,
               solved ? (k.y - fit.top) / fit.scale : 0.0, (unsigned long long)k.part, k.area ? ", area" : "", k.held ? ", held" : "", k.drawn ? ", drawn" : "");

    std::vector<StoredMarker> stored;
    uint64_t address = 0;
    const bool ok = read_markers(stored, address);
    r.line("-- the list: %s, %zu entries, at %s", ok ? "read" : "not read", stored.size(), where(address).c_str());
    std::vector<uint64_t> slots;
    for (uint64_t at : {0x12bac98, 0x12b7948, 0x12c2f40, 0x12b5ba0}) slots.push_back(base + at);
    for (uint64_t slot : slots) {
        uint64_t to = 0;
        if (!read_memory(slot, &to, sizeof to) || !to) continue;
        r.line("-- slot %s -> %s", where(slot).c_str(), where(to).c_str());
        if (slot != slots[0]) {
            report_words(r, to, 0x400 / 4);
            continue;
        }
        for (uint32_t offset : kStoreOffsets) {
            uint64_t head[4] = {};
            read_memory(to + offset, head, sizeof head);
            r.line("-- list at +%x: %llu of %llu", offset, (unsigned long long)head[2], (unsigned long long)head[3]);
            report_words(r, to + offset, int(8 + std::min<uint64_t>(head[2], kStoreEntries) * 12));
        }
        r.line("-- behind the lists");
        report_words(r, to + kStoreSize, 0x4200 / 4);
    }

    std::vector<std::pair<uint64_t, uint64_t>> spans;
    for (const auto& [from, to] : {std::pair<uint64_t, uint64_t>{0x617000, 0x61e000}, {0x80a000, 0x811000}, {0x803000, 0x80a000}, {0x6ba000, 0x6be000},
                                   {0x7c000, 0x7d000}, {0x570e00, 0x571200}, {0x679000, 0x67a000}, {0x754000, 0x758000}})
        spans.push_back({base + from, base + to});
    each_block(m.text, 64, [&](uint64_t at, const uint8_t* p, size_t n) {
        std::vector<uint32_t> w(n / 4);
        std::memcpy(w.data(), p, w.size() * 4);
        for (const CodeRef& c : code_refs(at, w.data(), w.size()))
            if (c.loaded && (c.to == slots[0] || c.to == slots[1])) spans.push_back({c.at - 0x600, c.at + 0xa00});
        return true;
    });
    r.line("-- code: %zu spans", spans.size());
    std::sort(spans.begin(), spans.end());
    uint64_t past = m.text.from, words = 0;
    for (const auto& [from, to] : spans) {
        const uint64_t a = std::max(past, from), b = std::min(m.text.to, to);
        if (a >= b || words > 160000) continue;
        report_code(r, a, b);
        past = b, words += (b - a) / 4;
    }
    log("live: the map's markers: recorded, %zu known, %zu in the list, %llu words of code", known.size(), stored.size(), (unsigned long long)words);
    status("Recorded");
}

#endif

void run() {
    plat::set_thread_name("nier-live");
    setpriority(PRIO_PROCESS, gettid(), 10);  // the game's threads go first
    watch_minimap();
    watch_quads();
    // The first seconds load the most; there is nothing to show before the game is up.
    while (g_frame.load() < 300 || heap_ranges().empty() || !main_module()) plat::sleep_ns(500'000'000ll);
    log("live: started, %llu MB of memory in %zu ranges", (unsigned long long)(heap_bytes() >> 20), heap_ranges().size());
    int turn = 0, next_scan = 1, scan_gap = 600;  // turns of 0.2 s
    bool named = false;
    int name_again = 0, name_tries = 0;  // turns; the texts may not be loaded yet when the first items are there
    for (;;) {
        int command = 0;
        {
            std::unique_lock lk(g_lock);
            g_wake.wait_for(lk, std::chrono::milliseconds(200), [] { return !g_commands.empty(); });
            if (!g_commands.empty()) command = g_commands.front(), g_commands.pop_front();
        }
#if !defined(NX_PUBLIC)
        // The logo was not known: what the loading screen is drawn from, once.
        static bool loading_recorded = false;
        if (const uint64_t since = g_logo_loading; since && !loading_recorded && plat::monotonic_ns() < g_logo_until &&
                                                   plat::monotonic_ns() - since > 2500 * kMs)
            loading_recorded = true, record_draws("loading screen without the logo");
        if (command == kRecordScreen) record_screen();
        if (command == kRecordDraws) record_draws("request", "3 20");
        if (command == kRecordMarkers) record_markers();
        if (command == kLearnUse) learn_use();
        if (nier::pair::wants_save_data() && g_players) {
            Report r(nier::pair::file_name());
            if (r.ok()) report_save_data(r);
            nier::pair::save_data_done();
        }
#endif
        if (command == kFindItems) {
            status("Looking for your items");
            find_items(true);
            named = false;
            status(g_tables.empty() && !g_players ? "No items found. Load a save first" : "");
        }
        if (turn++ % 3) continue;
        poll_items();
        poll_quests();
        poll_gear();
        keep_looks();
        keep_pieces();
        poll_markers();
        // The globals every 3 s. The whole memory seldom, and less and less: also with tables found, until one of them
        // changes, because the first one can be a save's copy and not the player's.
        const auto globals = std::count_if(g_tables.begin(), g_tables.end(), [](const Candidate& c) { return module_ranges().data.has(c.table.address); });
        const bool sure = globals >= 2;  // the save's and the player's
        if (!sure && turn % (g_tables.empty() ? 15 : 30) == 1) find_items(false);
        if (!sure && turn >= next_scan) {
            if (!managers_table()) find_items(true);
            if (g_names.empty()) named = false;  // the names may have been loaded since
            next_scan = turn + scan_gap, scan_gap = std::min(scan_gap * 2, 3000);
        }
        if (named && g_names.empty() && turn >= name_again && name_tries < 8) named = false, name_tries++;
        if ((!g_tables.empty() || g_players) && !named) {
            named = true, name_again = turn + 150;
            std::string how = "the game's texts";
            auto texts = find_text_tables(everything(), 200000);
            auto names = item_titles(texts);
            auto quests = quest_texts(texts);
            auto weapons = weapon_titles(texts), programs = numbered_texts(texts, kProgramNames), chips = numbered_texts(texts, kChipNames);
            if (names.size() < 50) names = find_item_names(everything(), how);
            const auto fish = std::distance(names.lower_bound(kFirstFish), names.end());
            log("live: %zu item names (%d of fish): %s; %zu texts of quests; %zu weapons, %zu programs, %zu chips", names.size(), int(fish), how.c_str(), quests.size(),
                weapons.size(), programs.size(), chips.size());
            std::lock_guard lk(g_lock);
            g_names = std::move(names);
            g_quest_texts = std::move(quests);
            g_need_wordings = numbered_texts(texts, "PAUSE_SUBQUEST_PROGRESS_");
            g_story_names = numbered_texts(texts, "CORE_MAP_MAIN_"), g_new_quest_names = numbered_texts(texts, "CORE_SUB_QUEST_MARKER_Q");
            g_weapon_names = std::move(weapons), g_program_names = std::move(programs), g_chip_names = std::move(chips), g_pod_names = numbered_texts(texts, kPodNames);
        }
    }
}

// Whether the item has a "Use" in the game's menu: medicines, those that raise or protect, bait and the like.
bool usable(uint32_t id) { return item_kind(id) <= kSupport; }

// What became of an item used from the panel, for a few seconds, else what the thread is doing. With g_lock.
std::string use_status() {
    uint32_t id = 0;
    const auto answer = nier::use::answer(id);
    if (answer == nier::use::kNone) return g_status;
    if (id == nier::use::kGearRequest)
        return answer == nier::use::kRefused ? "It cannot be changed right now" : answer == nier::use::kPaused ? "Close the game's menu first" : "";
    const auto n = g_names.find(id);
    const std::string name = n == g_names.end() || n->second.empty() ? "Item " + std::to_string(id) : n->second;
    switch (answer) {
    case nier::use::kUsed: return "Used: " + name;
    case nier::use::kRefused: return "It cannot be used right now";
    case nier::use::kPaused: return "Close the game's menu first";
    default: return "";
    }
}

std::string text_state() {
    std::lock_guard lk(g_lock);
    std::string s = "status\t" + use_status() + "\n";
    if (!g_found) return s;
    s += "money\t" + std::to_string(g_money) + "\n";
    std::vector<Slot> sorted;
    for (const Slot& i : g_items)
        if (slot_held(i)) sorted.push_back(i);
    std::stable_sort(sorted.begin(), sorted.end(), [](const Slot& a, const Slot& b) {
        return std::pair(item_kind(a.id), a.id) < std::pair(item_kind(b.id), b.id);
    });
    for (const Slot& i : sorted) {
        auto n = g_names.find(i.id);
        s += "item\t" + std::to_string(i.id) + "\t" + std::to_string(i.count) + "\t" + (n == g_names.end() ? "" : n->second) + "\t" +
             std::to_string(int(item_kind(i.id))) + "\t" + (nier::use::ready() && usable(i.id) ? "1" : "0") + "\n";
    }
    const auto one_line = [](std::string t) {  // the game breaks the lines of long ones
        std::replace_if(t.begin(), t.end(), [](char c) { return c == '\n' || c == '\r' || c == '\t'; }, ' ');
        return t;
    };
    for (const auto& [number, state] : g_quests) {
        s += "quest\t" + std::to_string(number) + "\t" + std::to_string(int(state.kind)) + "\t" + one_line(quest_name(g_quest_texts, number)) +
             "\t" + one_line(quest_help(g_quest_texts, number, state)) + "\n";
        if (state.kind != QuestState::kRunning) continue;
        for (const QuestNeed& need : g_quest_needs) {
            if (need.quest != number || need.step != state.step) continue;
            uint32_t have = 0;
            for (const Slot& i : g_items)
                if (slot_held(i) && i.id == need.item) have = i.count;
            const auto n = g_names.find(need.item);
            s += "need\t" + std::to_string(number) + "\t" + std::to_string(need.item) + "\t" + std::to_string(have) + "\t" + std::to_string(need.count) + "\t" +
                 one_line(need_name(need, g_need_wordings, n == g_names.end() ? "" : n->second)) + "\n";
        }
    }
    for (int quest : g_objective_quests) {  // the game's quest menu need not have it yet
        const auto& special = quest ? g_new_quest_names : g_story_names;
        const auto n = special.find(quest ? uint32_t(quest) : 1);
        s += "objective\t" + std::to_string(quest) + "\t" + one_line(n != special.end() ? n->second : quest > 0 ? quest_name(g_quest_texts, uint32_t(quest)) : "") + "\n";
    }
    if (!g_gear_found) return s;
    const auto name = [&](const std::map<uint32_t, std::string>& names, uint32_t id) {
        const auto n = names.find(name_number(id));
        return n == names.end() ? std::string() : one_line(n->second);
    };
    s += "loadout\t" + std::to_string(g_gear.loadout) + "\t";
    for (uint32_t k = 0; k < 3; k++) s += nier::use::gear_ready() && nier::use::has_os_chip(g_gear, k) ? "1" : "0";
    s += "\n";
    if (g_who >= 0) {
        const auto& w = g_gear.sets[g_who].weapon;
        for (uint32_t k = 0; k < 2; k++)
            s += "set\t" + std::to_string(w[k][0]) + "\t" + (g_who == Gear::kNines ? "-" : std::to_string(w[k][1])) + "\t" + (k == g_set ? "1" : "0") + "\t" +
                 (nier::use::gear_ready() ? "1" : "0") + "\n";
        constexpr uint32_t kFists = 1001;  // only its name: in a set, no weapon is 0
        s += "fists\t" + name(g_weapon_names, kFists) + "\n";
    }
    for (const Gear::Weapon& w : g_gear.weapons)
        s += "weapon\t" + std::to_string(w.id) + "\t" + std::to_string(w.level) + "\t" + name(g_weapon_names, w.id) + "\n";
    for (uint32_t k = 0; k < Gear::kPods; k++)
        if (nier::use::has_pod(k)) s += "pod\t" + std::to_string(k) + "\t" + std::to_string(g_gear.pod[k]) + "\t" + name(g_pod_names, k + 1) + "\t" + (nier::use::pods_ready() && k == g_pod_out ? "1" : "0") + "\n";
    for (const Gear::Program& p : g_gear.programs)
        s += "program\t" + std::to_string(p.id) + "\t" + std::to_string(p.level) + "\t" + name(g_program_names, p.id) + "\n";
    for (const Gear::Chip& c : g_gear.chips)
        s += "chip\t" + std::to_string(c.id) + "\t" + std::to_string(c.cost) + "\t" + (c.in[0] ? "1" : "0") + (c.in[1] ? "1" : "0") + (c.in[2] ? "1" : "0") +
             "\t" + name(g_chip_names, c.id) + "\n";
    return s;
}

}  // namespace

}  // namespace nx

// Live.java. The state as lines of tab-separated fields: status, money, item (id count name kind usable),
// quest (number, QuestState::Kind, name, text), need (what its step asks for: the quest's number, the item's, how many the player has, how many it takes, name), objective (its quest as in Live_objectives, name; once for each quest), loadout (0 to 2, "101": those that can be taken), set (its light and its heavy
// weapon, 0: none, -: 9S has no heavy one; "1" if in use; "1" if it can be changed; twice), fists (name), pod (0 to 2, its program or 0, name, "1" if it is out and another can be taken),
// weapon (id level name), program (id level name), chip (id, cost, "101": the loadouts that have it, name).
extern "C" JNIEXPORT jstring JNICALL Java_io_github_nierrecomp_Live_state(JNIEnv* env, jclass) {
    static std::once_flag once;
    std::call_once(once, [] { std::thread(nx::run).detach(); });
    nx::g_own_until = nx::plat::monotonic_ns() + 2000 * nx::kMs;  // asked twice a second: also with another tab open
    return env->NewStringUTF(nx::text_state().c_str());
}

extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_command(JNIEnv*, jclass, jint command) {
    std::lock_guard lk(nx::g_lock);
    if (nx::g_commands.empty()) nx::g_commands.push_back(command);
    nx::g_wake.notify_one();
}

// Has the game use one of the player's items.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_use(JNIEnv*, jclass, jint id) {
    std::lock_guard lk(nx::g_lock);
    for (const auto& i : nx::g_items)
        if (nx::slot_held(i) && i.id == uint32_t(id) && nx::usable(i.id)) return nier::use::request(i.id);
}

// Puts a weapon in a set or takes another set or loadout: what and the numbers as in gear_use.h.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_change(JNIEnv*, jclass, jint what, jint set, jint slot, jint id) {
    nier::use::request_change({nier::use::Change::What(what), uint32_t(set), uint32_t(slot), uint32_t(id)});
}

// Whether the controller is for the port's menu (GameActivity.onPad) instead of the game.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_screenWish(JNIEnv*, jclass, jboolean on) { nx::plat::screen_wish(on); }
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_menuTakesPad(JNIEnv*, jclass, jboolean on) { nx::plat::menu_takes_pad(on); }

// The sound of an achievement's popup.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_earned(JNIEnv*, jclass) { nier::use::request_earned_sound(); }

// Has the game play a sound of its menu: Sound of gear_use.h.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_sound(JNIEnv*, jclass, jint sound) {
    nier::use::request_sound(nier::use::Sound(sound));
}

// Whether the game is paused or has a menu open. From any thread, often.
extern "C" JNIEXPORT jboolean JNICALL Java_io_github_nierrecomp_Live_paused(JNIEnv*, jclass) {
    return nier::use::paused() ? JNI_TRUE : JNI_FALSE;
}

// Whether the game shows a film or a scene. From one thread, often.
extern "C" JNIEXPORT jboolean JNICALL Java_io_github_nierrecomp_Live_scene(JNIEnv*, jclass) { return nx::scene() ? JNI_TRUE : JNI_FALSE; }

// Whether to show the logo: in the main menu and while the game loads. From one thread, often.
extern "C" JNIEXPORT jboolean JNICALL Java_io_github_nierrecomp_Live_idle(JNIEnv*, jclass) { return nx::idle() ? JNI_TRUE : JNI_FALSE; }

// The logo's ink as ARGB white with alpha, its width and height in `size`; null until it was found, for which the game's
// drawing is watched while this is asked.
extern "C" JNIEXPORT jintArray JNICALL Java_io_github_nierrecomp_Live_logo(JNIEnv* env, jclass, jintArray size) {
    std::lock_guard lk(nx::g_logo_lock);
    const nier::live::LogoPicture& p = nx::g_logo;
    if (p.ink.empty()) {
        static std::once_flag once;
        std::call_once(once, [] { std::thread(nx::read_logo).detach(); });
        nx::g_logo_until = nx::plat::monotonic_ns() + 1000 * nx::kMs;
        return nullptr;
    }
    std::vector<jint> texels(p.ink.size());
    for (size_t k = 0; k < texels.size(); k++) texels[k] = jint(uint32_t(p.ink[k]) << 24 | 0xffffffu);
    const jint wh[2] = {p.width, p.height};
    env->SetIntArrayRegion(size, 0, 2, wh);
    jintArray out = env->NewIntArray(jsize(texels.size()));
    if (out) env->SetIntArrayRegion(out, 0, jsize(texels.size()), texels.data());
    return out;
}

// The symbols of the menu's tabs next to each other, each as wide as the picture is high: their ink, 0 to 255. Null until the
// game has drawn something from their texture, which is watched for while this is asked. From one thread at a time.
extern "C" JNIEXPORT jbyteArray JNICALL Java_io_github_nierrecomp_Live_symbols(JNIEnv* env, jclass) {
    const nier::live::LogoPicture p = nx::find_symbols();
    if (p.ink.empty()) return nullptr;
    jbyteArray out = env->NewByteArray(jsize(p.ink.size()));
    if (out) env->SetByteArrayRegion(out, 0, jsize(p.ink.size()), reinterpret_cast<const jbyte*>(p.ink.data()));
    return out;
}

// The achievements' pictures (misc_picture.h): the one with this number as ARGB, its width and height in `size`; null when there is
// none. All are read at the first call, which takes a while; -1 lets go of them. From one thread at a time.
extern "C" JNIEXPORT jintArray JNICALL Java_io_github_nierrecomp_Live_trophy(JNIEnv* env, jclass, jint number, jintArray size) {
    static std::map<int, nier::live::MiscPicture> all;
    static bool read = false;
    if (number < 0) return all.clear(), read = false, nullptr;
    if (!read) {
        read = true;
        std::string why;
        const uint64_t from = nx::plat::monotonic_ns();
        all = nier::live::trophy_pictures(nx::romfs_dir(), why);
        nx::log("achievements: %zu pictures in the game's files, %s, in %llu ms", all.size(), why.c_str(), (unsigned long long)((nx::plat::monotonic_ns() - from) / 1000000));
    }
    const auto it = all.find(number);
    if (it == all.end()) return nullptr;
    const jint wh[2] = {it->second.width, it->second.height};
    env->SetIntArrayRegion(size, 0, 2, wh);
    jintArray out = env->NewIntArray(jsize(it->second.argb.size()));
    if (out) env->SetIntArrayRegion(out, 0, jsize(it->second.argb.size()), reinterpret_cast<const jint*>(it->second.argb.data()));
    return out;
}

// Live.achievementsNow(): the two sets of bits, each as two ints, the lower ones first, and the counters.
extern "C" JNIEXPORT jboolean JNICALL Java_io_github_nierrecomp_Live_achievements(JNIEnv* env, jclass, jintArray out) {
#if defined(NX_PUBLIC)
    return JNI_FALSE;  // nothing listens in it yet
#else
    nier::achievements::State s;
    if (!nier::achievements::state(s) || env->GetArrayLength(out) < 13) return JNI_FALSE;
    jint v[13] = {jint(s.seen), jint(s.seen >> 32), jint(s.said), jint(s.said >> 32)};
    std::copy(std::begin(s.counts), std::end(s.counts), v + 4);
    env->SetIntArrayRegion(out, 0, 13, v);
    return JNI_TRUE;
#endif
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

// Sets the game's own marker at a place of that map, or removes it (game_marker.h). False when it cannot be asked for.
extern "C" JNIEXPORT jboolean JNICALL Java_io_github_nierrecomp_Live_setMarker(JNIEnv*, jclass, jboolean there, jfloat x, jfloat y) {
    if (!nier::use::game_marker_ready()) return false;
    if (!there) return nier::use::remove_game_marker(), true;
    double wx, wz;
    {
        std::lock_guard lk(nx::g_own_lock);
        const double* w = nx::g_world;
        const double det = w[0] * w[4] - w[1] * w[3];
        if (nx::g_world_of != nx::g_own.icons().clears() || std::fabs(det) < 1e-6) return false;
        double px, py;
        nx::g_own.unplace(x, y, px, py);
        px -= w[2], py -= w[5];
        wx = (w[4] * px - w[1] * py) / det, wz = (w[0] * py - w[3] * px) / det;
    }
    nier::use::set_game_marker(float(wx), float(wz));
    return true;
}

// The panel's own map (own_map.h). `quads`: 12 floats each, the six of the matrix, left, top, width, height, alpha,
// and MapQuad::Show, in the order to draw them, around 0, 0 in the minimap's units; `ids`: two each, the picture and the part
// of the texture, which stays the same in other colours. How many there are, 0 while there is no map, or -1 when no frame was
// drawn since the last call or it looks as it did: a redraw costs power (0.2-0.4 W at 60 a second on a Thor). Twice a second
// all the same: the panel looks after its pictures then.
extern "C" JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Live_map(JNIEnv* env, jclass, jfloatArray quads, jlongArray ids) {
    static uint64_t last = 0;
    const uint64_t time = nx::plat::monotonic_ns();
    nx::g_own_until = time + 2000 * nx::kMs;
    // NX_MAP_RATE. It is asked every 16 ms, so half of that early is near enough.
    static uint64_t given = 0;
    if (const int rate = nx::nvn::perf_map_rate(); rate < 60 && time - given + 8 * nx::kMs < 1'000'000'000ull / uint64_t(rate)) return -1;
    std::vector<nier::live::MapQuad> now;
    {
        std::lock_guard lk(nx::g_own_lock);
        if (nx::g_own_frames == last) return -1;
        last = nx::g_own_frames;
        now = nx::g_own.now();
        nx::add_marker(now);
    }
    static std::vector<nier::live::MapQuad> shown;
    if (time - given < 500 * nx::kMs && nier::live::same_map_picture(shown, now)) return -1;
    shown = now, given = time;
    const size_t n = std::min({now.size(), size_t(env->GetArrayLength(ids)) / 2, size_t(env->GetArrayLength(quads)) / 12});
    std::vector<jfloat> f;
    std::vector<jlong> i;
    for (size_t k = 0; k < n; k++) {
        const nier::live::MapQuad& q = now[k];
        f.insert(f.end(), q.m, q.m + 6);
        f.insert(f.end(), {q.left, q.top, q.right - q.left, q.bottom - q.top, q.alpha, float(q.show)});
        i.insert(i.end(), {jlong(q.picture), jlong(q.part ? q.part : q.picture)});
    }
    env->SetFloatArrayRegion(quads, 0, jsize(f.size()), f.data());
    env->SetLongArrayRegion(ids, 0, jsize(i.size()), i.data());
    return jint(n);
}

// The objectives of the game's list where they are on that map now, 4 floats each: x, y, the radius of an area or 0, and the
// quest's number, 0: the story, -1: not known. How many there are; none while their places are not known.
extern "C" JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Live_objectives(JNIEnv* env, jclass, jfloatArray out) {
    std::vector<jfloat> f;
    {
        std::lock_guard lk(nx::g_own_lock);
        if (nx::g_objectives_of != nx::g_own.icons().clears()) return 0;
        for (const nx::Objective& o : nx::g_objectives) {
            float x, y, edge_x, edge_y;
            nx::g_own.place(o.x, o.y, x, y);
            nx::g_own.place(o.x + o.radius, o.y, edge_x, edge_y);
            f.insert(f.end(), {x, y, std::hypot(edge_x - x, edge_y - y), float(o.quest)});
        }
    }
    const jsize n = std::min(jsize(f.size()), env->GetArrayLength(out)) / 4;
    env->SetFloatArrayRegion(out, 0, 4 * n, f.data());
    return n;
}

// A picture of that map as ARGB, row by row, its width and height in `size`; null while there is none. `times` above 1:
// enlarged with sharp edges, which takes a while.
extern "C" JNIEXPORT jintArray JNICALL Java_io_github_nierrecomp_Live_picture(JNIEnv* env, jclass, jlong id, jint times,
                                                                              jintArray size) {
    nx::MapPicture p;
    {
        std::lock_guard lk(nx::g_own_lock);
        const auto it = nx::g_own_pictures.find(uint64_t(id));
        if (it == nx::g_own_pictures.end()) return nullptr;
        p = it->second;
    }
    for (uint32_t& t : p.texels) t = (t & 0xff00ff00u) | (t >> 16 & 0xff) | (t & 0xff) << 16;
    if (times > 1 && p.width == p.height) {
        p.texels = nier::live::enlarge_clear(p.texels, p.width, times);
        p.width *= times, p.height *= times;
    }
    const jint wh[2] = {p.width, p.height};
    env->SetIntArrayRegion(size, 0, 2, wh);
    jintArray out = env->NewIntArray(jsize(p.texels.size()));
    if (out) env->SetIntArrayRegion(out, 0, jsize(p.texels.size()), reinterpret_cast<const jint*>(p.texels.data()));
    return out;
}

extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_battery(JNIEnv*, jclass, jlong current, jint millivolts,
                                                                          jint percent, jint tenths, jboolean plugged) {
    nx::plat::battery_sample(current, millivolts, percent, tenths, plugged == JNI_TRUE);
}

// Whether the player can mark moments: only while one of the performance tests is on.
extern "C" JNIEXPORT jboolean JNICALL Java_io_github_nierrecomp_Live_marking(JNIEnv*, jclass) {
    return nx::g_frame.load() && nx::nvn::perf_test_mode() != 0 ? JNI_TRUE : JNI_FALSE;
}

// The menu's settings (GameMenu.java), not before the first frame: config.txt may not have been read until then. ask: 1 on
// with the next frame, 2 only from the next start on, 0 not yet possible. test: which one is on or about to be, -1 not yet known.
extern "C" JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Live_ask(JNIEnv* env, jclass, jstring name, jstring value) {
    if (!nx::g_frame.load()) return 0;
    const char *n = env->GetStringUTFChars(name, nullptr), *v = env->GetStringUTFChars(value, nullptr);
    const bool taken = n && v && nx::nvn::live_ask(n, v) == nx::nvn::LiveAnswer::Taken;
    if (n) env->ReleaseStringUTFChars(name, n);
    if (v) env->ReleaseStringUTFChars(value, v);
    return taken ? 1 : 2;
}
extern "C" JNIEXPORT jlong JNICALL Java_io_github_nierrecomp_Live_presented(JNIEnv*, jclass) { return jlong(nx::g_frame.load()); }
extern "C" JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Live_test(JNIEnv*, jclass) {
    return nx::g_frame.load() ? nx::nvn::live_asked(nx::nvn::Live::Test) : -1;
}

// Marks this moment in the log (nx::mark).
extern "C" JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Live_mark(JNIEnv*, jclass, jint held_ms) { return nx::mark(held_ms); }

// A line of the panel's for nx.log: logcat has often dropped it when the logs are exported.
extern "C" JNIEXPORT void JNICALL Java_io_github_nierrecomp_Live_note(JNIEnv* env, jclass, jstring text) {
    const char* s = env->GetStringUTFChars(text, nullptr);
    if (!s) return;
    nx::log("%s", s);
    env->ReleaseStringUTFChars(text, s);
}

#endif
