#include "achievement_save.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <set>

#include "gear.h"
#include "live_scan.h"

namespace nier::achievements {

namespace {

constexpr size_t kText = 0x7c, kTextEnd = 0x304fc;  // the story's text, up to the counters
constexpr size_t kCounters = 0x304fc, kFish = 0x3050c, kMoney = 0x3056c;
constexpr size_t kUndressed = 0x30504, kRidden = 0x30508;  // seconds and metres, both counted as floats
constexpr size_t kPodLevels = 0x38728, kEndings = 0x39514;
constexpr size_t kPart = 0x395f0, kScene = 0x395f4, kSceneSize = 0x20;  // where in the story: "70_AB_..." of part 0x100
constexpr uint32_t kOtherEndings = 0x7ffffc;                             // those that are not of the story, F to Z
constexpr uint32_t kQuests = 66, kReported = 2;
constexpr size_t kPrograms = 17;  // all that there are

constexpr uint64_t bit(int number) { return uint64_t(1) << number; }

uint32_t word(const uint8_t* save, size_t at) {
    uint32_t v;
    std::memcpy(&v, save + at, 4);
    return v;
}

float number(const uint8_t* save, size_t at) {
    float v;
    std::memcpy(&v, save + at, 4);
    return v == v && v < 1e9f ? v : 0;
}

// The scenes of a part are numbered in the order of the story. Part 0x100 ends with the crater, 0x200 with the first ending,
// and 0x300 is what comes after the second.
uint64_t before_scene(const uint8_t* save) {
    const char* const from = reinterpret_cast<const char*>(save) + kScene;
    const std::string scene(from, strnlen(from, kSceneSize));
    if (scene.size() < 4 || !std::isdigit(uint8_t(scene[0]))) return 0;
    const int n = std::atoi(scene.c_str());
    const auto of = [&](const char* route) { return scene.find(route) != std::string::npos; };
    const bool first = of("_A_") || of("_AB_");
    int known = 0;  // all below this one
    switch (word(save, kPart)) {
        case 0x100:
            if (first) known = n >= 79 ? 4 : n >= 70 ? 3 : 0;
            break;
        case 0x200:
            if (first) known = n >= 160 ? 9 : n >= 140 ? 8 : n >= 100 ? 7 : n >= 80 ? 6 : n >= 20 ? 5 : 4;
            break;
        case 0x300:
            if (of("_CD_")) known = n >= 290 ? 16 : n >= 80 ? 13 : 0;
            break;
    }
    return bit(known) - 1;
}

}  // namespace

std::vector<std::string> story_marks(const uint8_t* save, size_t size) {
    static const std::string kVersion = "version v0.0.2\n";
    if (size < kTextEnd) return {};
    const char* const from = reinterpret_cast<const char*>(save) + kText;
    const std::string text(from, strnlen(from, kTextEnd - kText));
    if (text.compare(0, kVersion.size(), kVersion) != 0) return {};
    std::vector<std::string> out;
    std::string part;  // a line without a space in front names the part that follows
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.empty()) continue;
        if (line[0] != ' ') part = line;
        else if ((part == "SceneState" || part == "Flags") && line.size() > 1 && line[1] != ' ') out.push_back(part + "/" + line.substr(1));
    }
    std::sort(out.begin(), out.end());
    return out;
}

uint64_t proven(const uint8_t* save, size_t size, uint32_t pods) {
    if (size < kSaveSize) return 0;
    live::Gear gear;
    if (!live::read_gear([&](uint32_t at) { return word(save, at); }, gear)) return 0;  // not such a block
    uint64_t is = 0;

    // The counters stop at their goal, where the game unlocks.
    constexpr struct {
        int number, goal;
    } kCounted[8] = {{20, 100}, {31, 100}, {32, 50}, {33, 50}, {35, 10}, {40, 10}, {41, 10}, {34, 255}};
    for (int k = 0; k < 8; k++)
        if (save[kCounters + k] >= kCounted[k].goal) is |= bit(kCounted[k].number);
    if (__builtin_popcount(word(save, kFish)) + __builtin_popcount(word(save, kFish + 4) & 0xffe00000u) >= 20) is |= bit(39);

    const uint32_t money = word(save, kMoney);
    if (money >= 100000 && money < 10000000) is |= bit(37);
    for (uint32_t k = 0; k < kQuests; k++)
        if (word(save, live::quest_state_offset(k)) == kReported) is |= bit(21);
    std::set<uint32_t> programs;
    for (const auto& p : gear.programs) programs.insert(p.id);
    if (programs.size() >= kPrograms) is |= bit(26);
    for (const auto& w : gear.weapons)
        if (w.level >= 4) is |= bit(27);
    if ((pods & 7) == 7) is |= bit(36);
    if (word(save, kPodLevels) == 4 && word(save, kPodLevels + 4) == 4 && word(save, kPodLevels + 8) == 4) is |= bit(29);
    if (number(save, kUndressed) > 3600) is |= bit(42);
    if (number(save, kRidden) >= 5000) is |= bit(38);

    const auto marks = story_marks(save, size);
    const auto has = [&](const char* mark) { return std::binary_search(marks.begin(), marks.end(), mark); };
    // The camp in the city's ruins comes after both the Bunker and the arrival.
    if (has("Flags/ft_RC")) is |= bit(0) | bit(1);
    // The way on from the camp is opened once the desert is over.
    if (has("SceneState/Unlock_RCtoAP") && has("SceneState/DT_NPCtalk_adamborn")) is |= bit(0) | bit(1) | bit(2);
    // The second and third playthroughs begin after the endings of those before, and the first one has numbers 0 to 9.
    const bool third = has("SceneState/Route/C") || has("SceneState/Route/D");
    if (third || has("SceneState/Route/B")) is |= bit(10) - 1;
    if (third) is |= bit(10);
    is |= before_scene(save);
    // The game notes the endings right where it unlocks theirs. The last two of the story can come in either order.
    const bool a = has("SceneState/ending_A"), b = has("SceneState/ending_B"), last = has("SceneState/ending_CD");
    const bool c = has("SceneState/ending_C"), d = has("SceneState/ending_D");
    if (a) is |= bit(10) - 1;
    if (b) is |= bit(11) - 1;
    if (c || d) is |= bit(16) - 1;
    if (c) is |= bit(16);
    if (d) is |= bit(17);
    if (last) is |= bit(19) - 1;
    if (a && b && last && (word(save, kEndings) & kOtherEndings) == kOtherEndings) is |= bit(45);
    return is;
}

}  // namespace nier::achievements
