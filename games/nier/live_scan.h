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

// Writes a word, unless nothing writable is mapped there (never faults).
bool write_word(uint64_t address, uint32_t value);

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

struct ItemTable {
    uint64_t address = 0;
    int run = 0;   // valid slots in a row from the address
    int used = 0;  // of the first kItemSlots
};
std::vector<ItemTable> find_item_tables(const std::vector<Range>& ranges);
std::vector<Slot> read_slots(uint64_t address, int count = kItemSlots);

// Which of the tables is the player's: the game also keeps copies, those of the saves. The one that changes most; before
// any did, the one in the game's globals (`global`) whose money is not another's too (a loaded save has copies on the
// heap, the player's money moves on), then the fullest. -1: no tables.
struct TableState {
    uint32_t money = 0;
    int used = 0, changes = 0;
    bool global = false;
};
int players_table(const std::vector<TableState>& tables);

// Script names of the items ("item_rec_S") by id, from the game's own table, empty when it is not recognised.
std::map<uint32_t, std::string> find_item_names(const std::vector<Range>& ranges, std::string& how);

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
// digits, "_"), a length and the text. A guess at the format: a table is only taken with 4 records or more in a row.
struct TextTable {
    uint64_t address = 0;
    std::vector<std::pair<std::string, std::string>> rows;  // key, text (UTF-8)
};
std::vector<TextTable> find_text_tables(const std::vector<Range>& ranges, size_t row_limit);

// The items' names in the game's language, from the rows CORE_ITEM_NAME_<id>; the American wording (.._US) when both exist.
std::map<uint32_t, std::string> item_titles(const std::vector<TextTable>& tables);
// The numbers in the keys PAUSE_QUEST_NAME_q<number>.
std::vector<uint32_t> quest_numbers(const std::vector<TextTable>& tables);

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

// ---- switches ----

// Words that are on (1, 1.0, 100.0 or 255.0) in one state of the game and 0 in another: an opacity, a flag. Kept while
// they follow it.
class Switches {
public:
    struct Word {
        uint64_t address;
        uint32_t on;
    };
    void gather(const std::vector<Range>& ranges, size_t limit);  // every word that is on now
    void keep(bool on);                                          // those that are on (0) now
    size_t size() const { return found_.size(); }
    std::vector<Word> words() const;

private:
    std::vector<uint64_t> found_;  // ascending within a range; the two low bits: which value is on
};

// The smallest part of `all` for which works() still says yes, by halves; empty when it does not for all of them.
std::vector<Switches::Word> narrow(std::vector<Switches::Word> all,
                                   const std::function<bool(const std::vector<Switches::Word>&)>& works);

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
