#include "pair_record.h"

#if !defined(NX_PUBLIC)

#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <nx/runtime.h>

#include "achievement_record.h"
#include "gear_use.h"
#include "item_use.h"
#include "live_scan.h"
#include "pair_scan.h"
#include "platform.h"

namespace nier::pair {

namespace {

using namespace nx;
using live::read_memory;

constexpr const char* kCodeFile = "nier-pair-code.txt";
constexpr const char* kFile = "nier-pair.txt";  // deleted: begun anew
constexpr const char* kEnd = "=== end of the code, 2";
constexpr long kMostFile = 5 << 20;         // of the recording in play
constexpr uint64_t kMostCode = 1700 << 10;  // bytes of code; as text a third more

// Offsets in update 1.0.3.
constexpr uint64_t kTakeOver = 0x604150;                      // makes the entity of a handle the one that is played
constexpr uint64_t kGiven = 0x2df0d0, kTaken = 0x2df260;      // which calls these for the new one and the old one
constexpr uint64_t kGivenAt = 0x604328, kTakenAt = 0x6041b4;  // there
constexpr uint64_t kPlayed = 0x12c20e8;                       // where the address of the played one's handle is
constexpr uint64_t kEntities = 0x12c0148;                     // where the address of the table of all entities is (main+571088)
constexpr uint32_t kCompanion = 0x1644c;                      // in the played one: the companion's handle
constexpr uint32_t kInfo = 0x620, kFlags = 0x5a4, kObject = 0x16600;

const LoadedModule* g_main = nullptr;
uint64_t g_take = 0, g_given = 0, g_taken = 0;
std::atomic<bool> g_wants_save{false};

// ---- what the game's threads see ----

struct Event {
    const char* what;
    uint64_t frame, a, b;
    uint32_t kind, flags, handle;
    uint64_t callers[12];
};
std::mutex g_lock;
std::vector<Event> g_events;
std::map<const char*, int> g_counts;

template <class T>
T get(uint64_t a) {
    T v{};
    if (a >= 0x10000) read_memory(a, &v, sizeof v);
    return v;
}

void note(CPU& c, const char* what, bool entity) {
    Event e{what, g_frame.load(), c.x[0], c.x[1], 0, 0, 0, {}};
    {
        std::lock_guard lk(g_lock);
        if (g_counts[what]++ >= 60 || g_events.size() >= 200) return;
    }
    if (entity) e.kind = get<uint32_t>(e.a + use::kEntityKind), e.flags = get<uint32_t>(e.a + kFlags), e.handle = get<uint32_t>(e.b);
    else e.handle = get<uint32_t>(e.a);
    e.callers[0] = c.x[30];
    uint64_t frame = c.x[29];
    for (int k = 1; k < 12 && frame && !(frame & 7); k++) {
        uint64_t record[2] = {};
        if (!read_memory(frame, record, sizeof record) || !record[1]) break;
        e.callers[k] = record[1], frame = record[0];
    }
    std::lock_guard lk(g_lock);
    g_events.push_back(e);
}

void take_hook(CPU& c) { note(c, "take over", false), call(c, g_take); }
void given_hook(CPU& c) { note(c, "given", true), call(c, g_given); }
void taken_hook(CPU& c) { note(c, "taken", true), call(c, g_taken); }

// ---- the files ----

std::string download(const char* name) { return plat::data_root() + "/../Download/" + name; }

class Out {
public:
    Out(const char* name, const char* mode) : file_(plat::fopen_utf8(download(name), mode)) {
        if (file_ && std::fseek(file_, 0, SEEK_END) == 0 && std::ftell(file_) > kMostFile) std::fclose(file_), file_ = nullptr;
    }
    ~Out() {
        if (file_) std::fclose(file_);
    }
    Out(const Out&) = delete;
    Out& operator=(const Out&) = delete;
    explicit operator bool() const { return file_ != nullptr; }
    __attribute__((format(printf, 2, 3))) void line(const char* fmt, ...) {
        if (!file_) return;
        va_list ap;
        va_start(ap, fmt);
        std::vfprintf(file_, fmt, ap);
        va_end(ap);
        std::fputc('\n', file_);
    }
    void bytes(const uint8_t* p, size_t n) {
        for (size_t k = 0; k < n; k += 96) line("%s", base64(p + k, std::min<size_t>(96, n - k)).c_str());
    }
    void memory(uint64_t a, size_t n) {
        std::vector<uint8_t> b(n);
        read_memory(a, b.data(), n);
        bytes(b.data(), n);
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

// ---- the code, once ----

bool code_there() {
    FILE* f = plat::fopen_utf8(download(kCodeFile), "rb");
    if (!f) return false;
    char tail[64] = {};
    std::fseek(f, 0, SEEK_END);
    std::fseek(f, -std::min<long>(std::ftell(f), 60), SEEK_CUR);
    const size_t n = std::fread(tail, 1, sizeof tail - 1, f);
    std::fclose(f);
    return std::string(tail, n).find(kEnd) != std::string::npos;
}

struct Text {
    uint64_t base = 0;
    std::vector<uint32_t> words;
    std::vector<uint64_t> data;  // from data_at on, 8 bytes each
    uint64_t data_at = 0;
    std::vector<std::pair<const uint64_t*, size_t>> pointers() const { return {{data.data(), data.size()}}; }
};

// The module as it is in memory: the code, and from the constants to the end of the initialised data.
Text read_module() {
    const ModuleInfo& i = *g_main->info;
    Text t;
    t.base = g_main->base + i.text, t.words.resize(i.text_size / 4);
    read_memory(t.base, t.words.data(), t.words.size() * 4);
    t.data_at = (g_main->base + i.ro + 7) & ~uint64_t(7);
    t.data.resize((g_main->base + i.data + i.data_size - t.data_at) / 8);
    read_memory(t.data_at, t.data.data(), t.data.size() * 8);
    return t;
}

// The game's names for what has to do with it.
std::map<uint64_t, std::string> names_in(const Text& t) {
    std::map<uint64_t, std::string> out;
    const char* const p = reinterpret_cast<const char*>(t.data.data());
    const size_t n = t.data.size() * 8;
    for (size_t k = 0; k < n && out.size() < 160;) {
        size_t e = k;
        while (e < n && p[e] >= 32 && p[e] < 127) e++;
        if (e < n && !p[e] && e - k >= 5 && e - k < 100) {
            std::string low(p + k, e - k);
            for (char& c : low) c = char(std::tolower(uint8_t(c)));
            for (const char* word : {"changeplayer", "setplayer", "playerchange", "buddy", "partner"})
                if (low.find(word) != std::string::npos) {
                    out[t.data_at + k] = std::string(p + k, e - k);
                    break;
                }
        }
        k = e + 1;
    }
    return out;
}

// Where the main module calls a function of the system: the stub that goes through the slot of its address.
uint64_t stub_of(const Text& t, const GuestCode& code, const char* symbol) {
    const ModuleInfo& i = *g_main->info;
    for (size_t k = 0; k < i.reloc_count; k++) {
        const Reloc& r = i.relocs[k];
        if (r.type != R_AARCH64_JUMP_SLOT || r.sym >= i.symbol_count || std::strcmp(i.symbols[r.sym].name, symbol) != 0) continue;
        for (const live::CodeRef& c : live::code_refs(t.base, t.words.data(), t.words.size()))
            if (c.loaded && c.to == g_main->base + r.offset) return code.start(c.at);
    }
    return 0;
}

void write_code(Out& out, const Text& t, const Piece& p) {
    out.line("code %s rank %d %s", where(p.from).c_str(), p.rank, p.why.c_str());
    out.bytes(reinterpret_cast<const uint8_t*>(&t.words[(p.from - t.base) / 4]), p.to - p.from);
}

bool record_code() {
    const Text t = read_module();
    const GuestCode code(t.base, t.words.data(), t.words.size(), t.pointers());
    const auto names = names_in(t);
    Wanted w;
    const uint64_t table = get<uint64_t>(use::player());  // the class's functions
    for (uint64_t at : {0x358, 0x360})  // what one that is not played does in each frame, and the played one
        if (const uint64_t f = table ? get<uint64_t>(table + at) : 0) w.functions.push_back(f);
    for (uint64_t f : achievements::behind())
        if (f) w.functions.push_back(f);
    // The change itself; the last six are the game's achievement calls, which the recordings lack as well.
    for (uint64_t f : {0x604150, 0x2df0d0, 0x2df260, 0x2b2780, 0x5f4d4c, 0x568a48, 0x54efc8, 0x7d4da4, 0x7d48a0, 0x19d278, 0x19d324, 0x19d38c, 0x13acd0,
                       0x603eb0, 0x604780, 0x604b10, 0x2c0bcc, 0x2e0690, 0x222e90, 0x2ac264, 0x5f5be0, 0x2a1f8c, 0x224cec, 0x541584, 0x2263a8, 0x220da0,
                       0x2df2f0, 0x571088, 0x21b38c, 0x21b4dc, 0x21d6dc, 0x2360c4, 0x6043a0, 0x0bd524, 0x5fc430, 0x9a97ec, 0x857490, 0x857590, 0x857700, 0x8577f0, 0x9a6ad8, 0x9a6be8})
        w.functions.push_back(g_main->base + f);
    w.callers_of = {g_main->base + kTakeOver, g_main->base + kGiven, g_main->base + kTaken, g_main->base + 0x21b38c, g_main->base + 0x21b4dc, g_main->base + 0x21d6dc,
                    g_main->base + 0x9a97ec, g_main->base + 0x857490, g_main->base + 0x857590};
    const uint64_t commit = stub_of(t, code, "_ZN2nn2fs6CommitEPKc");  // who saves
    if (commit) w.callers_of.push_back(commit);
    for (const auto& [a, name] : names) w.names.push_back(a);
    w.globals = {g_main->base + kPlayed};
    w.fields = {{0x10b34, 0x10b38}, {0x16420, 0x16500}};
    w.flags = kFlags;
    const auto pieces = find_code(code, t.base, t.words.data(), t.words.size(), t.pointers(), w, kMostCode);

    Out out(kCodeFile, "wb");
    if (!out) return false;
    uint64_t total = 0;
    out.line("=== the code around the change of the character: main at %llx, text %llx, commit at %s", (unsigned long long)g_main->base,
             (unsigned long long)g_main->info->text_size, where(commit).c_str());
    for (const auto& [a, name] : names) out.line("name %s: %s", where(a).c_str(), name.c_str());
    for (size_t k = 0; k < t.data.size(); k++) {  // the tables that hold a name or the change
        if (!names.count(t.data[k]) && t.data[k] != g_main->base + kTakeOver) continue;
        std::string s;
        for (size_t j = k - std::min<size_t>(k, 4); j < std::min(t.data.size(), k + 6); j++) s += " " + where(t.data[j]);
        out.line("table %s:%s", where(t.data_at + k * 8).c_str(), s.c_str());
    }
    if (table) out.line("the class's functions at %s, 600", where(table).c_str()), out.memory(table, 0x600);
    out.line("tables of the modes at main+fe4260, 60"), out.memory(g_main->base + 0xfe4260, 0x60);
    for (const Piece& p : pieces) write_code(out, t, p), total += p.to - p.from;
    out.line("%s", kEnd);
    log("pair: %zu pieces of code, %llu KB, %zu names", pieces.size(), (unsigned long long)(total >> 10), names.size());
    return true;
}

// ---- in play ----

struct Entity {
    uint32_t handle = 0, kind = 0;
    uint64_t info = 0, at = 0;
};

// Every entity of the game that has an object like the player's; `slot`: where an entity's information has its address.
std::vector<Entity> entities(uint32_t slot) {
    std::vector<Entity> out;
    const uint64_t list = get<uint64_t>(g_main->base + kEntities);
    const uint32_t count = std::min<uint32_t>(get<uint32_t>(list), 0x10000);
    const uint64_t table = get<uint64_t>(list + 0x10);
    if (!list || !table || !count) return out;
    struct Row {
        uint32_t handle, pad;
        uint64_t info;
    };
    std::vector<Row> rows(count);
    read_memory(table, rows.data(), rows.size() * sizeof(Row));
    for (const Row& r : rows) {
        if (!r.info || (r.info & 7)) continue;
        uint8_t about[0x80];
        if (!read_memory(r.info, about, sizeof about) || (about[0x2c] & 3)) continue;
        Entity e;
        e.info = r.info;
        std::memcpy(&e.handle, about + 0x30, 4), std::memcpy(&e.at, about + slot, 8);
        if (!e.at || (e.at & 7) || get<uint64_t>(e.at + kInfo) != e.info) continue;
        e.kind = get<uint32_t>(e.at + use::kEntityKind);
        out.push_back(e);
    }
    return out;
}

uint32_t entity_slot(uint64_t player) {
    const uint64_t info = get<uint64_t>(player + kInfo);
    uint64_t w[16] = {};
    if (info) read_memory(info, w, sizeof w);
    for (uint32_t k = 0; k < 16; k++)
        if (w[k] == player) return k * 8;
    return 0;
}

bool nines(uint32_t kind) { return kind >> 8 == 0x102; }

std::string class_name(uint64_t object) {
    char s[64] = {};
    const uint64_t table = get<uint64_t>(object), type = table ? get<uint64_t>(table - 8) : 0, name = type ? get<uint64_t>(type + 8) : 0;
    if (name) read_memory(name, s, sizeof s - 1);
    return text_at(s, 60);
}

// Where an object holds the other's handle or address.
void report_links(Out& out, const char* name, uint64_t from, size_t size, const Entity& other) {
    std::vector<uint32_t> w(size / 4);
    read_memory(from, w.data(), w.size() * 4);
    std::string s;
    for (size_t k = 0; k < w.size() && s.size() < 1500; k++) {
        const uint64_t both = k + 1 < w.size() ? uint64_t(w[k + 1]) << 32 | w[k] : 0;
        const char* what = w[k] == other.handle && other.handle ? "handle" : both == other.at ? "object" : both == other.info ? "info" : nullptr;
        if (!what) continue;
        char b[40];
        std::snprintf(b, sizeof b, " +%zx=%s", k * 4, what);
        s += b;
    }
    out.line("links %s:%s", name, s.empty() ? " none" : s.c_str());
}

void report_entity(Out& out, const char* who, const Entity& e, bool whole) {
    out.line("%s: object %llx, class %s %s, kind %x, flags %x, handle %x, info %llx", who, (unsigned long long)e.at, where(get<uint64_t>(e.at)).c_str(),
             class_name(e.at).c_str(), e.kind, get<uint32_t>(e.at + kFlags), e.handle, (unsigned long long)e.info);
    if (!whole) return;
    out.line("info of %s, 100", who), out.memory(e.info, 0x100);
    out.line("object of %s, %x", who, kObject), out.memory(e.at, kObject);
}

struct State {
    bool code = false, pair = false, save = false, scene = false;
    bool all() const { return code && pair && save && scene; }
};

// For the menu of the game (GameMenu), which shows it; kept, as what is still missing can take more than one session.
std::string state_path() { return plat::data_root() + "/pair_state2.txt"; }  // the first recorder ticked its scene off wrongly
State load_state() {
    State s;
    char b[8] = {};
    if (FILE* f = plat::fopen_utf8(state_path(), "rb")) {
        const size_t n = std::fread(b, 1, 4, f);
        std::fclose(f);
        if (n == 4) s.code = b[0] == '1', s.pair = b[1] == '1', s.save = b[2] == '1', s.scene = b[3] == '1';
    }
    return s;
}
void keep_state(const State& s) {
    if (FILE* f = plat::fopen_utf8(state_path(), "wb")) std::fprintf(f, "%d%d%d%d", s.code, s.pair, s.save, s.scene), std::fclose(f);
    log("pair: recorded: code %d, the two together %d, a save %d, a scene %d", s.code, s.pair, s.save, s.scene);
}

// Words of an object whose changes are noted, each a few times: the places the change of the character writes to.
struct Watch {
    static constexpr std::pair<uint32_t, uint32_t> kParts[] = {{0x590, 0x640}, {0x10000, 0x10040}, {0x107a0, 0x10810}, {0x10b20, 0x10b60}, {0x16400, 0x16500}};
    uint64_t at = 0;
    std::map<uint32_t, uint32_t> last;
    std::map<uint32_t, int> times;
    std::string changes(uint64_t object) {
        std::string s;
        const bool first = object != at;
        if (first) at = object, last.clear();
        for (const auto& [from, to] : kParts) {
            std::vector<uint32_t> w((to - from) / 4);
            read_memory(object + from, w.data(), w.size() * 4);
            for (size_t k = 0; k < w.size(); k++) {
                const uint32_t off = from + uint32_t(k) * 4;
                const auto it = last.find(off);
                if (!first && it != last.end() && it->second != w[k] && times[off]++ < 25) {
                    char b[48];
                    std::snprintf(b, sizeof b, " +%x:%x>%x", off, it->second, w[k]);
                    s += b;
                }
                last[off] = w[k];
            }
        }
        return s;
    }
};

void run() {
    plat::set_thread_name("nier-pair");
    setpriority(PRIO_PROCESS, gettid(), 10);  // the game's threads go first
    State state = load_state();
    state.code = code_there();
    if (FILE* f = plat::fopen_utf8(download(kFile), "rb")) std::fclose(f);
    else state.pair = state.save = state.scene = false;  // the recording was deleted
    while (!use::watched() || !use::player_present()) plat::sleep_ns(1'000'000'000ll);
    plat::sleep_ns(8'000'000'000ll);  // the first moments of play load the most
    if (!state.code) {
        state.code = record_code();
        if (!state.code) log("pair: cannot write Download/%s", kCodeFile);
        g_wants_save = true;
    }
    keep_state(state);
    {
        Out out(kFile, "ab");
        if (!out) return log("pair: Download/%s is full or cannot be written", kFile);
        out.line("\n=== pair: main at %llx, frame %llu, hooks %d %d %d", (unsigned long long)g_main->base, (unsigned long long)g_frame.load(), g_take != 0, g_given != 0, g_taken != 0);
    }

    Watch mine, theirs;
    Entity partner;
    uint32_t slot = 0;
    std::string last_state;
    const int most_whole = state.all() ? 1 : 7;  // a session; the file has an end
    int whole = 0, listed = 0;
    bool wants_whole = true;  // the objects in full: together for the first time, and after a scene, a load and a save
    uint64_t last_handle = ~0ull;
    uint64_t scene_from = 0, next_list = 0;
    long lines = 0, states = 0;
    bool linked = false, linked_before = false;  // whether the partner follows the player: now, and when the scene began
    bool was_loading = false;
    for (uint64_t turn = 0;; turn++) {
        plat::sleep_ns(200'000'000ll);
        std::vector<Event> events;
        {
            std::lock_guard lk(g_lock);
            events.swap(g_events);
        }
        uint32_t flags[2] = {};
        const bool scene = use::in_event(flags), loading = use::loading(), paused = use::paused(), present = use::player_present();
        const uint64_t frame = g_frame.load(), player = present ? use::player() : 0;
        std::vector<std::string> say;
        const auto add = [&](const char* fmt, auto... v) {
            char b[400];
            std::snprintf(b, sizeof b, fmt, v...);
            say.push_back(b);
        };
        for (const Event& e : events) {
            add("frame %llu: %s: x0 %llx x1 %llx handle %x kind %x flags %x", (unsigned long long)e.frame, e.what, (unsigned long long)e.a, (unsigned long long)e.b,
                e.handle, e.kind, e.flags);
            std::string s = "  from";
            for (uint64_t c : e.callers)
                if (c) s += " " + where(c);
            say.push_back(s);
            if (std::strcmp(e.what, "save") == 0) {
                wants_whole = true;
                if (linked && !state.save) state.save = true, keep_state(state);
            }
        }
        const uint32_t kind = player ? get<uint32_t>(player + use::kEntityKind) : 0;
        char now[200];
        std::snprintf(now, sizeof now, "player %llx kind %x%s%s%s, flags %08x %08x", (unsigned long long)player, kind, scene ? ", scene" : "", loading ? ", loading" : "",
                      paused ? ", paused" : "", flags[0], flags[1]);
        if (now != last_state && states++ < 3000) last_state = now, add("frame %llu: %s", (unsigned long long)frame, now);
        const uint32_t played = get<uint32_t>(get<uint64_t>(g_main->base + kPlayed));
        if (played != last_handle) last_handle = played, add("frame %llu: the played one's handle is %x", (unsigned long long)frame, played);

        if (scene && !scene_from) scene_from = frame, linked_before = linked, mine.times.clear(), theirs.times.clear();
        if (!scene && scene_from) {
            if (linked_before && frame - scene_from > 60 && !state.scene) state.scene = true, keep_state(state);
            scene_from = 0, wants_whole = true, mine.times.clear(), theirs.times.clear();
        }
        if (loading) linked = false;
        if (loading && !was_loading) wants_whole = true, mine.times.clear(), theirs.times.clear();
        was_loading = loading;

        if (player && !loading) {
            if (!slot) slot = entity_slot(player);
            if (slot && turn % 10 == 0) {
                const std::vector<Entity> all = entities(slot);
                Entity me, other;
                const uint32_t companion = get<uint32_t>(player + kCompanion);
                for (const Entity& e : all) {
                    if (e.at == player) me = e;
                    else if (e.handle == companion && companion) other = e;
                    else if (nines(e.kind) && (!other.at || other.handle != companion)) other = e;  // there, but not following
                }
                const bool now_linked = other.at && other.handle == companion;
                if (now_linked != linked) linked = now_linked, wants_whole |= linked, add("frame %llu: %s", (unsigned long long)frame, linked ? "following" : "not following");
                if (other.at != partner.at) add("frame %llu: %s", (unsigned long long)frame, other.at ? "somebody is with the player" : "nobody is with the player"), partner = other;
                if (me.at && listed < 8 && turn >= next_list && (wants_whole || !listed)) {
                    listed++, next_list = turn + 900;
                    add("frame %llu: %zu entities", (unsigned long long)frame, all.size());
                    size_t n = 0;
                    for (const Entity& e : all)
                        if (n++ < 150) add(" entity %x kind %x object %llx class %s", e.handle, e.kind, (unsigned long long)e.at, class_name(e.at).c_str());
                }
                if (me.at && partner.at && wants_whole && whole < most_whole && !scene) {
                    wants_whole = false, whole++;
                    if (Out out(kFile, "ab"); out) {
                        out.line("frame %llu: the two together", (unsigned long long)frame);
                        report_entity(out, "player", me, true), report_entity(out, "partner", partner, true);
                        report_links(out, "player to partner", me.at, kObject, partner), report_links(out, "partner to player", partner.at, kObject, me);
                        const ModuleInfo& i = *g_main->info;
                        const uint64_t data = g_main->base + i.data, end = g_main->base + std::max(i.data + i.data_size, i.bss + i.bss_size);
                        report_links(out, "data to partner", data, end - data, partner), report_links(out, "data to player", data, end - data, me);
                        for (uint64_t global : {kPlayed, uint64_t(0x12b5cb8), uint64_t(0x12b5cd8), uint64_t(0x12baca0), kEntities}) {
                            const uint64_t to = get<uint64_t>(g_main->base + global);
                            out.line("global main+%llx to %s, 200", (unsigned long long)global, where(to).c_str()), out.memory(to, 0x200);
                        }
                        if (linked && !state.pair) state.pair = true, keep_state(state);
                    }
                }
            }
            if (const std::string s = mine.changes(player); !s.empty() && lines < 20000) say.push_back("frame " + std::to_string(frame) + ": player" + s);
        }
        if (partner.at && get<uint64_t>(partner.at + kInfo) == partner.info) {
            if (const std::string s = theirs.changes(partner.at); !s.empty() && lines < 20000) say.push_back("frame " + std::to_string(frame) + ": partner" + s);
        } else {
            partner = {};
        }
        if (say.empty()) continue;
        lines += long(say.size());
        Out out(kFile, "ab");
        for (const std::string& s : say) out.line("%s", s.c_str());
    }
}

}  // namespace

bool wants_save_data() { return g_wants_save.load(); }
void save_data_done() { g_wants_save = false; }
const char* file_name() { return kFile; }

void install() {
    g_main = module_at(find_symbol("nnMain"));
    if (!g_main) return;
    const auto word = [](uint64_t at) { return ld<uint32_t>(g_main->base + at); };
    const auto call_to = [&](uint64_t at) { return at + uint64_t(int64_t(int32_t(word(at) << 6)) >> 4); };
    if (g_main->info->text_size < kTakeOver + 0x400 || word(kTakeOver) != 0xd10203ff || (word(kGivenAt) >> 26) != 0x25 || call_to(kGivenAt) != kGiven ||
        (word(kTakenAt) >> 26) != 0x25 || call_to(kTakenAt) != kTaken)
        return log("pair: the game's code is not as expected: nothing is recorded");
    g_take = hook_function(g_main->base + kTakeOver, take_hook);
    g_given = hook_function(g_main->base + kGiven, given_hook);
    g_taken = hook_function(g_main->base + kTaken, taken_hook);
    on_save_commit([](CPU& c) { note(c, "save", false); });
    log("pair: recording, hooks %d %d %d", g_take != 0, g_given != 0, g_taken != 0);
    std::thread(run).detach();
}

}  // namespace nier::pair

#endif
