// games/nier/live_scan.cpp on memory made up here.
//   g++ -std=c++20 -O2 -Igames/nier tests/live_scan_test.cpp games/nier/live_scan.cpp -o /tmp/live_scan_test
#include <sys/mman.h>

#include <cstdio>
#include <cmath>
#include <cstring>

#include "live_scan.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

int main() {
    constexpr size_t kSize = 64 << 20;
    uint8_t* m = static_cast<uint8_t*>(mmap(nullptr, kSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
    const uint64_t base = reinterpret_cast<uint64_t>(m);
    const std::vector<Range> all = {{base, base + kSize}};
    uint32_t seed = 1;
    auto rnd = [&] { return seed = seed * 1664525 + 1013904223; };
    for (size_t k = 8 << 20; k < 24 << 20; k += 4) { uint32_t v = rnd(); std::memcpy(m + k, &v, 4); }

    // Items, across a 1 MiB block's edge, with the money before them and other bytes behind.
    Slot* items = reinterpret_cast<Slot*>(m + (30 << 20) - 100);
    for (int k = 0; k < 512; k++) items[k] = {kNone, kNone, 0};
    reinterpret_cast<uint32_t*>(items)[-1] = 12345;
    reinterpret_cast<uint32_t*>(items)[-2] = 77;
    items[512] = {5, 5, 5};
    check(find_item_tables(all).empty(), "an empty table is not taken for the player's");
    items[3] = {0, kSlotUsed, 7};
    auto t = find_item_tables(all);
    check(t.size() == 1 && t[0].address == reinterpret_cast<uint64_t>(items) && t[0].used == 1, "one item is enough");
    for (int k = 4; k < 60; k++) items[k] = {uint32_t(k * 9), kSlotUsed, uint32_t(k)};
    t = find_item_tables(all);
    check(t.size() == 1 && t[0].run == 512 && t[0].used == 57, "many items, one table");
    check(read_slots(t.at(0).address)[3].count == 7, "their counts");

    // Without the shape a scan looks for, as the prologue's: what the game itself takes for an item.
    check(slot_held({0, 0, 3}) && slot_held({160, 0x00030000, 1}) && slot_held({5, kSlotUsed, 99}), "items whatever the other word is");
    check(!slot_held({kNone, kNone, 0}) && !slot_held({kNone, kSlotUsed, 1}) && !slot_held({0, 0, 0}) && !slot_held({5, kSlotUsed, kNone}), "no items");

    // Unmapped pages in the middle.
    munmap(m + (40 << 20), 1 << 16);
    check(find_item_tables(all).size() == 1, "a hole in the memory does not matter");
    uint32_t v = 1;
    check(!read_memory(base + (40 << 20), &v, 4) && v == 0, "unmapped memory reads as zeros");

    // Names in the records, then names behind pointers.
    struct Rec { uint32_t id, a; char name[40]; };
    Rec* recs = reinterpret_cast<Rec*>(m + (32 << 20) - 1000);
    for (int k = 0; k < 900; k++) {
        recs[k].id = uint32_t(k), recs[k].a = 9;
        std::snprintf(recs[k].name, 40, "item_x_%d", k);
    }
    for (int k = 0; k < 3; k++) std::snprintf(recs[580 + k].name, 40, "item_mt_machine_%c", "SML"[k]);
    std::string how;
    auto names = find_item_names(all, how);
    check(names.size() == 900 && names[581] == "item_mt_machine_M" && names[0] == "item_x_0", "names in a table");
    struct Ptr { uint64_t name; uint32_t id, b; };
    Ptr* ptrs = reinterpret_cast<Ptr*>(m + (34 << 20));
    char* pool = reinterpret_cast<char*>(m + (35 << 20));
    for (int k = 0; k < 900; k++) {
        std::strcpy(pool, recs[k].name);
        ptrs[k] = {reinterpret_cast<uint64_t>(pool), uint32_t(k), 0};
        pool += std::strlen(pool) + 1 + rnd() % 7;
    }
    std::memset(recs, 0, 900 * sizeof(Rec));
    names = find_item_names(all, how);
    check(names.size() == 900 && names[582] == "item_mt_machine_L", "names behind pointers");

    // A module: type information, a vtable, objects on the heap.
    Module mod;
    mod.text = {base + (1 << 20), base + (2 << 20)}, mod.ro = {base + (2 << 20), base + (3 << 20)};
    mod.data = {base + (3 << 20), base + (4 << 20)}, mod.all = {base + (1 << 20), base + (4 << 20)};
    std::strcpy(reinterpret_cast<char*>(m + (2 << 20) + 64), "6Pl0000");
    uint64_t* d = reinterpret_cast<uint64_t*>(m + (3 << 20));
    d[10] = mod.data.from + 800, d[11] = mod.ro.from + 64;           // type_info
    d[20] = 0, d[21] = mod.data.from + 80, d[22] = mod.text.from + 16;  // its vtable
    d[30] = 0, d[31] = 0, d[32] = mod.text.from + 32;                   // one without type information
    Classes c = find_classes(mod);
    check(c.name.size() == 2 && c.name[mod.data.from + 22 * 8] == "6Pl0000", "a class by its type information");
    uint64_t obj = mod.data.from + 22 * 8;
    std::memcpy(m + (36 << 20), &obj, 8), std::memcpy(m + (37 << 20) + 8, &obj, 8);
    auto inst = count_instances(c, all);
    check(inst[obj].count == 2 && inst[obj].first[1] == base + (37 << 20) + 8, "its objects");

    // Strings of both kinds.
    std::strcpy(reinterpret_cast<char*>(m + (38 << 20)), "ui/ui_worldmap.dat");
    for (int k = 0; const char* q = "Quest_010" + k; k++) { m[(38 << 20) + 256 + 2 * k] = uint8_t(*q); if (!*q) break; }
    auto s = find_strings({{base + (38 << 20), base + (39 << 20)}}, {"map", "quest"}, 100);
    check(s.size() == 2 && s.count("ui/ui_worldmap.dat") && s.count("Quest_010"), "strings, ASCII and UTF-16");

    // The same behind pointers with the heap below the module, and in the lowest of several ranges.
    const std::vector<Range> split = {{base + (50 << 20), base + (51 << 20)}, {base + (32 << 20), base + (36 << 20)},
                                      {base + (52 << 20), base + (53 << 20)}};
    check(find_item_names(split, how).size() == 900, "names in the lowest range");

    // Texts: a table across a block's edge, with an accent, an empty key's look-alike before it, and known titles.
    uint8_t* q = m + (57 << 20) - 200;
    auto put_text = [&](const std::u16string& s) {
        const uint32_t n = uint32_t(s.size()) + 1;
        std::memcpy(q, &n, 4), std::memcpy(q + 4, s.c_str(), n * 2), q += 4 + n * 2;
    };
    for (int k = 0; k < 50; k++) {
        const std::string key = "QUEST_NAME_" + std::to_string(k);
        put_text(std::u16string(key.begin(), key.end())), put_text(k == 7 ? u"Caf\u00e9" : u"Lost Girl");
    }
    std::strcpy(reinterpret_cast<char*>(m + (58 << 20) - 4), "Small Recovery");
    auto tt = find_text_tables(all, 1000);
    check(tt.size() == 1 && tt[0].address == base + (57 << 20) - 200 && tt[0].rows.size() == 50 &&
              tt[0].rows[7].first == "QUEST_NAME_7" && tt[0].rows[7].second == "Caf\xc3\xa9", "a table of texts");
    check(find_text_tables(all, 20).at(0).rows.size() == 20, "no more rows than asked for");
    auto ph = find_phrases(all, {"Lost Girl", "Small Recovery"}, 3);
    check(ph.size() == 4 && ph[0].wide && !ph[3].wide && ph[3].address == base + (58 << 20) - 4, "known titles");

    // The tables of a real recording (Asian release, 1.0.3): the player's is the global one with money of its own.
    std::vector<TableState> states = {{11360, 1, 0, true}, {14360, 1, 0, true}, {11360, 1, 0, false}, {11360, 1, 0, false}};
    check(players_table(states) == 1, "the player's table among the saves'");
    states[0].money = 14360, states[0].changes = 1;
    check(players_table(states) == 1, "still after saving");
    states[0].global = false, states[1].global = false;
    check(players_table(states) == 0 && players_table({}) == -1, "without globals the one that changes, or none");
    check(item_kind(1) == kRestore && item_kind(82) == kKeyItem && item_kind(170) == kEnhance && item_kind(162) == kSupport &&
              item_kind(300) == kSupport && item_kind(580) == kMaterial && item_kind(845) == kKeyItem, "kinds of items");
    WordWatch watch;
    std::vector<uint32_t> words(1000);
    check(watch.look(words).empty(), "a first look");
    size_t noisy = 0;
    for (int k = 0; k < 20; k++) words[7]++, noisy += watch.look(words).size();
    words[7]++, words[90] = 5;
    auto ch = watch.look(words);
    check(noisy == 6 && ch.size() == 1 && ch[0].index == 90 && ch[0].before == 0 && ch[0].after == 5, "rare changes only");
    for (uint32_t& word : words) word += 3;
    check(watch.look(words).empty() && watch.look(words).empty(), "a load is not a change");

    // Names and numbers from the texts' keys.
    const std::vector<TextTable> keys = {{1, {{"CORE_ITEM_NAME_700_US", "Letter for Jean-Paul"}, {"CORE_ITEM_NAME_700", "Letter"},
        {"CORE_ITEM_NAME_001", "Medium Recovery"}, {"CORE_ITEM_NAME_x", "?"}, {"PAUSE_QUEST_NAME_q020", "a"},
        {"PAUSE_QUEST_NAME_q020_US", "b"}, {"PAUSE_QUEST_NAME_q110", "c"}, {"PAUSE_QUEST_HELP_q111", "d"}}}};
    auto titles = item_titles(keys);
    check(titles.size() == 2 && titles[1] == "Medium Recovery" && titles[700] == "Letter for Jean-Paul", "items' names by number");
    const std::vector<TextTable> others = {{1, {{"CORE_FISH_03", "Killifish"}, {"CORE_FISH_HELP_03", "Caught in a river."}, {"CORE_FISH_50", "Last"},
        {"CORE_FISH_51", "None"}, {"CORE_ITEM_NAME_003", "Large Recovery"}, {"CORE_WP_NAME_1070", "Virtuous Contract"}, {"CORE_WP_NAME_00f0", "By its model"}}}};
    titles = item_titles(others);
    check(titles.size() == 3 && titles[8003] == "Killifish" && titles[8050] == "Last" && titles[3] == "Large Recovery", "the fish's names");
    titles = weapon_titles(others);
    check(titles.size() == 2 && titles[1070] == "Virtuous Contract" && titles[1875] == "By its model", "the weapons' names");
    check(quest_numbers(keys) == std::vector<uint32_t>{20, 110}, "quests' numbers");
    const std::vector<uint32_t> ids = {20, 31, 32, 40, 70, 71, 72, 85, 90, 91, 92};
    std::memset(m + (60 << 20), 0, 1 << 20);
    for (size_t k = 0; k < ids.size(); k++) {
        std::memcpy(m + (60 << 20) + 256 + k * 24, &ids[k], 4);
        const uint32_t h = (ids[k] / 10) << 4 | ids[k] % 10;
        std::memcpy(m + (60 << 20) + 8192 + k * 8, &h, 4);
    }
    auto lists = find_id_lists({{base + (60 << 20), base + (61 << 20)}}, ids, 10);
    check(lists.size() == 2 && lists[0].stride == 24 && lists[0].count == 11 && !lists[0].hex && lists[1].stride == 8 &&
              lists[1].hex && lists[1].address == base + (60 << 20) + 8192, "lists of quests, decimal and hexadecimal");

    {  // The game's list of quests, and what a state shows.
        uint8_t* ro = m + (62 << 20);
        std::memset(ro, 0, 1 << 20);
        for (uint32_t k = 0; k < 68; k++) {
            const uint32_t number = k == 16 ? 120 : k == 61 ? 770 : k == 0 ? 20 : 500 + k;
            uint8_t* q = ro + 4096 + k * 0x34;
            std::memcpy(q, &number, 4);
            std::snprintf(reinterpret_cast<char*>(q + 4), 8, "q%03u", number);
            std::strcpy(reinterpret_cast<char*>(q + 9), "sarutoru");
            q[0x30] = k == 5;
        }
        const Range list{base + (62 << 20), base + (63 << 20)};
        const auto quests = find_quests(list);
        check(quests.size() == 67 && quests[0].number == 20 && quests[5].place == 6 && quests[15].number == 120, "the game's list of quests");
        ro[4096 + 16 * 0x34] = 121;
        check(find_quests(list).empty(), "no list in another order");
        check(quest_state_offset(16) == 0x3844c && quest_state_offset(61) == 0x38500 && quest_state_offset(66) == 0x38680, "where the states are");
        const auto texts = quest_texts({{1, {{"PAUSE_QUEST_NAME_q120", "Trader"}, {"PAUSE_QUEST_NAME_q020_US", "b"}, {"PAUSE_QUEST_NAME_q020", "a"},
            {"PAUSE_QUEST_HELP_Q120/RUN_1", "Go"}, {"PAUSE_QUEST_HELP_Q120/DONE", "Done"}, {"PAUSE_QUEST_HELP_Q120/CLR", "Report"},
            {"PAUSE_QUEST_HELP_Q770/FIN", "End"}, {"PAUSE_QUEST_HELP_Q770/DONE", "Done"}, {"PAUSE_QUEST_HELP_Q770/RUN_2", "Two"}, {"PAUSE_QUEST_HELP_Q120/FAIL_2", "Oh"}}}});
        check(quest_name(texts, 120) == "Trader" && quest_name(texts, 20) == "b" && quest_name(texts, 31).empty(), "quests' names");
        check(quest_help(texts, 120, quest_state(101)) == "Go" && quest_help(texts, 120, quest_state(103)) == "Go" &&
                  quest_help(texts, 120, quest_state(202)) == "Oh" && quest_help(texts, 120, quest_state(2)) == "Done" &&
                  quest_help(texts, 120, quest_state(4)) == "Done", "quests' texts by state");
        check(quest_state(1).kind == QuestState::kRunning && quest_help(texts, 120, quest_state(1)) == "Report" &&
                  quest_help(texts, 770, quest_state(1)) == "Two" && quest_help(texts, 770, quest_state(4)) == "End",
              "a quest to report is still active");
        check(quest_state(kNone).kind == QuestState::kNotShown && quest_state(0).kind == QuestState::kNotShown, "quests not accepted");
        {  // What the steps ask for, as in the game's file.
            uint8_t* file = ro + 131072;
            const uint32_t from = 0x18, count = 4;
            std::memcpy(file + 8, &from, 4), std::memcpy(file + 16, &count, 4);
            auto put = [&](int k, uint16_t quest, uint8_t step, uint8_t place, uint32_t item, uint32_t need, uint8_t text) {
                uint8_t* r = file + from + k * 0x18;
                std::memcpy(r, &quest, 2), r[2] = step, r[8] = place, std::memcpy(r + 12, &item, 4), std::memcpy(r + 16, &need, 4), r[20] = text;
            };
            put(0, 770, 1, 1, 582, 4, 1), put(1, 560, 1, 2, 525, 5, 1), put(2, 560, 1, 1, 520, 5, 1), put(3, 330, 1, 1, 0xffffffff, 3, 2);
            const uint64_t address = base + (62 << 20) + 131072;
            const auto needs = quest_needs(address);
            check(needs.size() == 3 && needs[0].item == 520 && needs[1].item == 525 && needs[2].quest == 770 && needs[2].count == 4 && needs[2].step == 1,
                  "what quests ask for, by line");
            put(0, 7700, 1, 1, 582, 4, 1);
            check(quest_needs(address).empty() && quest_needs(0).empty(), "nothing from another table");
            const std::map<uint32_t, std::string> wordings = {{1, "<ITEM_NAME> <ITEM_NUM>/<REQ_NUM>"}, {3, "Stamps: <ENEMY_NUM>/<REQ_NUM>"}, {4, "<ENEMY_NUM>/<REQ_NUM>"}, {5, "スタンプ：<ENEMY_NUM>"}};
            auto said = [&](uint32_t text) { return need_name({1, 1, 1, 5, 1, text}, wordings, "Gear"); };
            check(said(1) == "Gear" && said(3) == "Stamps" && said(4) == "Gear" && said(5) == "スタンプ" && said(9) == "Gear", "how it is worded");
        }
        const char16_t* rows[] = {u"Q1/RUN_1", u"One", u"Q1/DONE", u"Two", u"Q2/RUN_1", u"Three", u"Q2/DONE", u"Four"};
        uint8_t* w = ro + 65536;
        for (const char16_t* s : rows) {
            const uint32_t n = uint32_t(std::char_traits<char16_t>::length(s)) + 1;
            std::memcpy(w, &n, 4), std::memcpy(w + 4, s, 2 * n), w += 4 + 2 * n;
        }
        const auto slashed = find_text_tables({list}, 100);
        check(slashed.size() == 1 && slashed[0].rows.size() == 4 && slashed[0].rows[3].first == "Q2/DONE", "keys with a slash");
    }

    // Code that makes an address and a number, across the edge of a block and among code that makes others.
    {
        uint32_t* code = reinterpret_cast<uint32_t*>(m + (56 << 20));
        std::memset(code, 0, 2 << 20);
        const uint64_t text = base + (56 << 20), name = text + 0x5123;
        const size_t k = (1 << 20) / 4 - 1;
        const uint64_t pages = (name >> 12) - ((text + 4 * k) >> 12);
        code[k] = 0x90000000u | uint32_t(pages & 3) << 29 | uint32_t(pages >> 2 & 0x7ffff) << 5 | 1;
        code[k + 2] = 0x91000000u | uint32_t(name & 0xfff) << 10 | 1 << 5 | 1;
        code[100] = 0x52800000u | 0x8440u << 5 | 9, code[102] = 0x72a00000u | 3u << 5 | 9;
        code[200] = 0x52800000u | 0x8600u << 5 | 9, code[201] = 0x72a00000u | 3u << 5 | 9;
        const auto refs = find_code_refs({text, text + (2 << 20)}, {name}, {0x38400, 0x38520});
        check(refs == std::vector<uint64_t>{text + 400, text + 4 * (k + 2)}, "code that refers to a name or a number");
    }

    // Places on the map: what they are in the world, and a list of them in memory among others.
    {
        WorldFit fit;
        for (int k = 0; k < 200; k++) {
            const double turn = 0.05 * k, px = 200 + k, pz = -300 + 0.5 * k;
            fit.add(px - 5 * std::sin(turn), pz - 5 * std::cos(turn), std::sin(turn), std::cos(turn), 1.8 * px + 2400, 1.8 * pz + 1868);
        }
        check(fit.solve() && std::fabs(fit.scale - 1.8) < 1e-6 && std::fabs(fit.distance - 5) < 1e-5 && std::fabs(fit.left - 2400) < 1e-3 &&
                  std::fabs(fit.top - 1868) < 1e-3, "the map's plane in the world");
        // The camera's distance changes, so that what is measured is a little off, as in the game.
        WorldFit rough;
        const double known = 1024.0 / 560;
        for (int k = 0; k < 400; k++) {
            const double turn = 0.05 * k, px = -300 + 0.3 * k, pz = -60 + 0.5 * k, d = 5 + 0.008 * k + 0.5 * std::sin(0.7 * k);
            rough.add(px - d * std::sin(turn), pz - d * std::cos(turn), std::sin(turn), std::cos(turn), known * px + 877.5, known * pz - 680.5);
        }
        check(rough.solve() && !rough.sure && rough.solve(known) && rough.sure && rough.scale == known && std::fabs(rough.left - 877.5) < 1 &&
                  std::fabs(rough.top + 680.5) < 1, "and with the scale that is known");
        check(rough.solve(2.5) && !rough.sure, "but not when it is another one");
        WorldFit ahead;
        for (int k = 0; k < 400; k++) ahead.add(k, 5, 0, 1, known * k + 10, known * 10 + 0.01 * k);
        check(!ahead.solve(known) || !ahead.sure, "nor when the camera only looks one way");
        const Range list{base + (58 << 20), base + (60 << 20)};
        std::memset(m + (58 << 20), 0, 2 << 20);
        const std::vector<Place2> places = {{100, 200}, {-340, 50}, {77, -900}};
        for (int k = 0; k < 3; k++) {
            const float v[3] = {float(places[size_t(k)].x) + 1.25f, 7, float(places[size_t(k)].z) - 0.75f};
            std::memcpy(m + (59 << 20) - 100 + k * 100, v, 12);  // across the edge of a block
        }
        const float other[3] = {98, 3, 201};
        std::memcpy(m + (58 << 20) + 64, other, 12);
        auto hits = find_places({list}, places, 3, 100);
        check(hits.size() == 4, "all places near the known ones");
        const Place2 by = agree(hits, places, 0.5f);
        check(hits.size() == 3 && std::fabs(by.x - 1.25) < 0.6 && std::fabs(by.z + 0.75) < 0.6, "those that are off by the same");
        const uint64_t pointer = list.from + 128;
        std::memcpy(m + (58 << 20) + 256, &pointer, 8);
        const auto to = find_pointers({list}, {pointer, pointer + 8}, 10);
        check(to.size() == 1 && to[0].first == list.from + 256 && to[0].second == pointer, "what points at one");
    }

    // A walk among positions that stay, that never stop and that move somewhere else entirely.
    float* f = reinterpret_cast<float*>(m + (44 << 20));
    auto put = [&](int k, float x, float y, float z) { f[4 * k] = x, f[4 * k + 1] = y, f[4 * k + 2] = z, f[4 * k + 3] = 1; };
    for (int k = 0; k < 100000; k++) put(k, float(k % 700) + 2, 3, float(k / 700));
    Walk w;
    float x = 100;
    auto player = [&] { put(500, x, 10, 50); put(90000, x, 10, 50); put(700, x, 11, 50); };
    int tick = 0;
    auto world = [&] { tick++; put(800, float(5 + tick), 0, 0); player(); };
    world(), w.begin(all), world(), w.still();
    w.mark(), x += 20, world(), put(900, 9000, 1, 1), w.moved(2, 400);
    w.mark(), world(), w.still();
    auto cl = clusters(w.points(), 3);
    check(w.points().size() == 3 && cl.size() == 1 && cl[0].size() == 3, "the player's positions, and only those");
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
