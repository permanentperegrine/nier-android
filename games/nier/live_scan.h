// Finds what the second screen shows in the running game's memory (live.cpp): the item table, the names of the items,
// the objects of a class and the player's position. It looks for the shape of the data, not for fixed addresses, so it
// works on every region's build. It only reads. No dependency on the runtime: tests/live_scan_test.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace nier::live {

struct Range {
    uint64_t from = 0, to = 0;
    bool has(uint64_t a) const { return a >= from && a < to; }
    uint64_t size() const { return to > from ? to - from : 0; }
};

// Copies this process's memory, zeros where nothing is mapped (never faults). False when none of it could be read.
bool read_memory(uint64_t address, void* out, size_t size);

// Calls fn(address, data, size) over the range in blocks of up to 1 MiB, each with `overlap` bytes of the next one
// behind it. Blocks that hold only zeros are skipped. fn returns false to stop.
void each_block(Range r, size_t overlap, const std::function<bool(uint64_t, const uint8_t*, size_t)>& fn);

// ---- items ----

constexpr uint32_t kSlotUsed = 0x00070000, kNone = 0xFFFFFFFFu;
constexpr int kItemSlots = 256;

struct Slot {
    uint32_t id = kNone, status = kNone, count = 0;
    bool operator==(const Slot& o) const { return id == o.id && status == o.status && count == o.count; }
};
bool slot_used(const Slot& s);
bool slot_empty(const Slot& s);
// Whether there is an item in a slot of a table that is known to be one. The game itself asks only whether the number is
// kNone (main+64d480); what the other word is differs, and in a new game the slots are not as the two above expect.
bool slot_held(const Slot& s);

struct ItemTable {
    uint64_t address = 0;
    int run = 0;   // valid slots in a row from the address
    int used = 0;  // of the first kItemSlots
};
std::vector<ItemTable> find_item_tables(const std::vector<Range>& ranges);
std::vector<Slot> read_slots(uint64_t address, int count = kItemSlots);

// Which of the tables (by address) is the player's: the game also keeps copies, those of the saves. With two in the
// game's globals (`global`) the first is the save last loaded or written and the last one the player's: seen on a device,
// where the last one's money was in the first after saving. Else the one that changes most, then the global one, then the
// one whose money is not another's too, then the fullest. -1: no tables.
struct TableState {
    uint32_t money = 0;
    int used = 0, changes = 0;
    bool global = false;
};
int players_table(const std::vector<TableState>& tables);

// The kind of an item, in the order of the game's menu. From the ranges of the numbers and public lists of the items, not
// from a field of the game's.
enum ItemKind { kRestore, kEnhance, kSupport, kMaterial, kKeyItem, kFish, kOtherItem };
ItemKind item_kind(uint32_t id);
constexpr uint32_t kFirstFish = 8000, kFishes = 51;  // the numbers that the game has names for (main+6bc100)

// Script names of the items ("item_rec_S") by id, from the game's own table, empty when it is not recognised.
std::map<uint32_t, std::string> find_item_names(const std::vector<Range>& ranges, std::string& how);

// Follows a block of words that the game changes now and then (what a save holds): which changed since the last look,
// without those that change all the time (time played, positions).
class WordWatch {
public:
    struct Change {
        uint32_t index, before, after;
    };
    // The first look, or one after a load (much changed at once), gives none.
    std::vector<Change> look(const std::vector<uint32_t>& now);

private:
    static constexpr uint8_t kNoisy = 6;  // changes, after which a word is left out
    static constexpr size_t kLoad = 400;
    std::vector<uint32_t> last_;
    std::vector<uint8_t> times_;
};

// ---- classes ----

struct Module {
    Range text, ro, data;  // data: with bss
    Range all;             // every loaded module (type_info's own vtables are in another one)
};
struct Classes {
    Range data;
    std::vector<bool> is_vtable;                     // by (address - data.from) / 8
    std::unordered_map<uint64_t, std::string> name;  // vtable address -> class ("" without type information)
    bool has(uint64_t v) const { return data.has(v) && !(v & 7) && is_vtable[(v - data.from) / 8]; }
};
Classes find_classes(const Module& m);

struct Instances {
    uint64_t count = 0;
    uint64_t first[4] = {};
};
std::map<uint64_t, Instances> count_instances(const Classes& c, const std::vector<Range>& ranges);

// ---- strings ----

// Distinct names (letters, digits, "_-./") of 5 to 63 characters that contain one of `words` (lowercase), ASCII and
// UTF-16, with the address of the first of each.
std::map<std::string, uint64_t> find_strings(const std::vector<Range>& ranges, const std::vector<std::string>& words,
                                             size_t limit);

// Tables of the game's texts, by shape: records in a row of a length (32 bits, in UTF-16 characters), a key (letters,
// digits, "_", "/"), a length and the text. A guess at the format: a table is only taken with 4 records or more in a row.
struct TextTable {
    uint64_t address = 0;
    std::vector<std::pair<std::string, std::string>> rows;  // key, text (UTF-8)
};
std::vector<TextTable> find_text_tables(const std::vector<Range>& ranges, size_t row_limit);

// The items' names in the game's language, from the rows that the game itself takes them from (main+6bbf70):
// CORE_ITEM_NAME_<id>, and for the fish CORE_FISH_<id - 8000>; the American wording (.._US) when both exist. The item
// table holds no other kinds.
std::map<uint32_t, std::string> item_titles(const std::vector<TextTable>& tables);
// The weapons', from CORE_WP_NAME_<id>; two have their model's number in the key instead (1875: 00f0, 1876: 00f1).
std::map<uint32_t, std::string> weapon_titles(const std::vector<TextTable>& tables);
// The same for any key that is `prefix` and a number.
std::map<uint32_t, std::string> numbered_texts(const std::vector<TextTable>& tables, const std::string& prefix);
// The numbers in the keys PAUSE_QUEST_NAME_q<number>.
std::vector<uint32_t> quest_numbers(const std::vector<TextTable>& tables);


// ---- quests ----

// The game's own list of its quests, in the module: 68 records of 52 bytes with the number, the name ("q020") and, at
// +0x30, a mark on those that are not used. A quest's place in it is its place in the save. Empty when it is not found.
struct Quest {
    uint32_t number = 0, place = 0;
};
std::vector<Quest> find_quests(Range read_only);
// Where a quest's state is in the save-shaped block: the last places are another list's.
constexpr uint32_t quest_state_offset(uint32_t place) { return (place < 66 ? 0x3840c : 0x38578) + 4 * place; }

// What the game's quest menu makes of a state: 101.. the step it is at, 1 all of it done but not reported yet (still
// active), 201.. how it failed, 2 to 4 done.
struct QuestState {
    enum Kind { kNotShown, kRunning, kFailed, kDone } kind = kNotShown;
    uint32_t step = 0;
    static constexpr uint32_t kToReport = 100;  // the step of a running one after all others
};
QuestState quest_state(uint32_t value);

// The rows PAUSE_QUEST_.. of the texts; the American wording (.._US) under the plain key when both exist.
std::map<std::string, std::string> quest_texts(const std::vector<TextTable>& tables);
std::string quest_name(const std::map<std::string, std::string>& texts, uint32_t number);  // "" when it has none
std::string quest_help(const std::map<std::string, std::string>& texts, uint32_t number, QuestState state);

// What a step of a quest asks for: so many of an item. From the game's own table (QuestProgressInfo.que), which its quest
// menu shows them from (main+1938ac, main+726ec0).
struct QuestNeed {
    uint32_t quest = 0, step = 0;
    uint32_t place = 0;  // 1 to 5: its line
    uint32_t item = 0, count = 0;
    uint32_t text = 0;  // which PAUSE_SUBQUEST_PROGRESS_.. the menu words it with; 1: the item's name and the numbers
};
constexpr uint64_t kQuestNeeds = 0x136e9d8;  // in the main module: where the table is, once it is loaded
// The table at `address`, by line; empty when it is not of the expected shape. Those that are not of items are left out.
std::vector<QuestNeed> quest_needs(uint64_t address);
// The words for one, without the numbers: what the menu's text has before them, else the item's name.
std::string need_name(const QuestNeed& need, const std::map<uint32_t, std::string>& wordings, const std::string& item);

// Records a fixed distance apart (up to 256 bytes) that start with different numbers of `ids`, 8 or more in a row, as
// decimal numbers or read as hexadecimal ones (q031: 31 or 0x31).
struct IdList {
    uint64_t address = 0;
    uint32_t stride = 0, count = 0;
    bool hex = false;
};
std::vector<IdList> find_id_lists(const std::vector<Range>& ranges, const std::vector<uint32_t>& ids, size_t limit);

// Where known texts are (ASCII), at most `each` places for a text and an encoding: around them is how the game keeps
// its texts, whatever the format.
struct PhraseHit {
    size_t phrase;
    bool wide;  // UTF-16
    uint64_t address;
};
std::vector<PhraseHit> find_phrases(const std::vector<Range>& ranges, const std::vector<std::string>& phrases, size_t each);

// The instructions in ARM64 code that make one of the addresses (ADRP + ADD) or a number in `numbers` (MOVZ + MOVK), and
// what the pairs of ADRP with ADD (`loaded` false) or LDR (true) in a piece of code point at.
std::vector<uint64_t> find_code_refs(Range text, const std::vector<uint64_t>& addresses, Range numbers);
struct CodeRef {
    uint64_t at, to;
    bool loaded;
};
std::vector<CodeRef> code_refs(uint64_t address, const uint32_t* code, size_t count);

// ---- places ----

// The map's plane from the world's x and z: x_plane = scale x + left, y_plane = scale z + top. Learned while the player
// walks, from the camera, which looks at them from about the same distance in front of it (a few metres).
class WorldFit {
public:
    // Where the camera is and looks (x, z), and where the player is on the plane. Those near the last one are left out.
    void add(double eye_x, double eye_z, double look_x, double look_z, double plane_x, double plane_y);
    // False until they have walked some way. `known`: the scale that the game's map has, taken instead of one that is
    // measured to be nearly that: a small error in it is a large one far from the player.
    bool solve(double known = 0);
    void clear() { *this = WorldFit(); }

    double scale = 0, distance = 0, left = 0, top = 0;
    int count = 0;
    bool sure = false;  // it has the known scale, and the camera has turned: right to about a metre everywhere

private:
    double a_[4][4] = {}, b_[4] = {};
    double last_x_ = 1e9, last_y_ = 1e9, low_[2] = {1e9, 1e9}, high_[2] = {-1e9, -1e9};
};

// Three floats in a row, x, y and z, of which x and z are within `reach` of one of `places` (its number in the list).
struct Place2 {
    double x, z;
};
struct PlaceHit {
    uint64_t address;
    size_t place;
    float x, y, z;
};
std::vector<PlaceHit> find_places(const std::vector<Range>& ranges, const std::vector<Place2>& places, float reach, size_t each);
// The places are known to within a few metres, all off by the same: the offset that most different ones have. Leaves the
// hits that have it, to within `slack`.
Place2 agree(std::vector<PlaceHit>& hits, const std::vector<Place2>& places, float slack);

// Where one of the addresses is kept as a pointer, and what it is.
std::vector<std::pair<uint64_t, uint64_t>> find_pointers(const std::vector<Range>& ranges, Range to, size_t limit);

// ---- the player ----

// Positions (x, y, z, 1) kept while they behave as the player's: still while the player stands, moving with them.
class Walk {
public:
    struct Point {
        uint64_t address;
        float x, y, z;
    };
    void begin(const std::vector<Range>& ranges);  // the player stands still
    void still();                                  // nothing moved since the last call
    void mark();                                   // where they are now: moved() measures from here
    void moved(float least, float most);           // each moved by a distance in between since mark()
    const std::vector<Point>& points() const { return points_; }

private:
    void refresh(const std::function<bool(Point&, const float*)>& keep);
    std::vector<Point> points_;
};
// The positions most others agree with, best first.
std::vector<std::vector<Walk::Point>> clusters(const std::vector<Walk::Point>& points, float radius);

}  // namespace nier::live
