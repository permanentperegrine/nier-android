// What a save proves of the achievements, in made-up saves.
#include "achievement_save.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failures++; \
    } while (0)

using namespace nier::achievements;

struct Save {
    std::vector<uint8_t> b = std::vector<uint8_t>(kSaveSize);
    void put(size_t at, uint32_t v) { std::memcpy(&b[at], &v, 4); }
    void text(const std::string& s) { std::memcpy(&b[0x7c], s.c_str(), s.size() + 1); }
    uint64_t is(uint32_t pods = 1) const { return proven(b.data(), b.size(), pods); }
};
static uint64_t bits(std::initializer_list<int> n) {
    uint64_t v = 0;
    for (int k : n) v |= uint64_t(1) << k;
    return v;
}

int main() {
    Save s;
    CHECK(s.is() == 0 && proven(s.b.data(), 100, 7) == 0);
    s.b[0x304fc] = 99, s.b[0x30503] = 254, s.put(0x3056c, 99999), s.put(0x3050c, 0x7ffff), s.put(0x31d70, 1070), s.put(0x31d74, 3);
    s.put(0x3840c, 1), s.put(0x38410, 102), s.put(0x38414, 4);  // to report, running, 4: how it ended is not known
    CHECK(s.is() == 0);
    s.b[0x304fc] = 100, s.b[0x30503] = 255, s.put(0x3056c, 100000), s.put(0x30510, 1u << 31), s.put(0x31d74, 4), s.put(0x38418, 2);
    CHECK(s.is() == bits({20, 34, 37, 39, 27, 21}));
    CHECK(s.is(7) == bits({20, 34, 37, 39, 27, 21, 36}));
    s.put(0x31d74, 9);  // not a save of this version
    CHECK(s.is() == 0);

    Save p;
    for (uint32_t k = 0; k < 17; k++) p.put(0x323b4 + 8 * k, 2001 + k), p.put(0x323b8 + 8 * k, 1);
    CHECK(p.is() == bits({26}));
    p.put(0x323b4, 2002);  // one twice
    CHECK(p.is() == 0);

    Save t;
    const std::string head = "version v0.0.2\n\nScene\n Action\n  6e482b30\n   done 1\n Route/B\n";
    t.text(head + "SceneState\n Route/A\nFlags\nQuest\n ft_RC\n");  // the names in the wrong parts
    CHECK(t.is() == 0 && story_marks(t.b.data(), t.b.size()) == std::vector<std::string>{"SceneState/Route/A"});
    t.text(head + "SceneState\n Route/A\n Unlock_RCtoAP\nFlags\n ft_RC\n");
    CHECK(t.is() == bits({0, 1}));
    t.text(head + "SceneState\n Route/A\n Unlock_RCtoAP\n DT_NPCtalk_adamborn\nFlags\n ft_RC\n");
    CHECK(t.is() == bits({0, 1, 2}));
    t.text(head + "SceneState\n Route/B\n");
    CHECK(t.is() == 0x3ff);
    t.text(head + "SceneState\n Route/C\n");
    CHECK(t.is() == 0x7ff);
    t.text("version v0.0.3\n\nSceneState\n Route/C\n");
    CHECK(t.is() == 0);
    const auto ends = [&](const std::string& marks) { t.text(head + "SceneState\n" + marks); return t.is(); };
    CHECK(ends(" ending_A\n") == 0x3ff && ends(" ending_A\n ending_B\n") == 0x7ff);
    CHECK(ends(" ending_C\n") == 0x1ffff && ends(" ending_D\n") == 0x2ffff);
    CHECK(ends(" ending_A\n ending_B\n ending_CD\n") == 0x7ffff);
    t.put(0x39514, 0x7ffff8);
    CHECK(t.is() == 0x7ffff);
    t.put(0x39514, 0x7ffffc);
    CHECK(t.is() == (0x7ffff | bits({45})));
    CHECK(ends(" ending_CD\n") == 0x7ffff);

    const auto at = [](uint32_t part, const char* scene) {
        Save q;
        q.put(0x395f0, part), std::memcpy(&q.b[0x395f4], scene, std::strlen(scene) + 1);
        return q.is();
    };
    CHECK(at(0x100, "") == 0 && at(0x100, "00_30_A_RobotM_Prologue_STG1") == 0 && at(0x100, "56_10_AB_Danchi_Boss_Battle") == 0);
    CHECK(at(0x100, "70_AB_Amusement_Park") == 0x7 && at(0x100, "90_00_AB_Ruined_City") == 0xf);
    CHECK(at(0x200, "00_AB_Ruined_City") == 0xf && at(0x200, "10_20_AB_Alien_Ship_Battle") == 0xf);
    CHECK(at(0x200, "60_05_AB_Forest_Castle") == 0x1f && at(0x200, "94_50_A_Kaiju_Battle_Body") == 0x3f);
    CHECK(at(0x200, "100_A_Submerge_City_2B") == 0x7f && at(0x200, "140_30_A_RobotM_CR_GuruBattle") == 0xff);
    CHECK(at(0x200, "160_A_Ruined_City_2B") == 0x1ff && at(0x400, "160_A_Ruined_City_2B") == 0 && at(0x200, "160_X") == 0);
    CHECK(at(0x300, "70_CD_1_Ruined_City_A2") == 0 && at(0x300, "81_CD_1_DesertBoss_HD_A2") == 0x1fff);
    CHECK(at(0x300, "260_00_CD_Ruined_City_9S") == 0x1fff && at(0x300, "315_CD_Tower_Unite") == 0xffff && at(0x100, "315_CD_Tower_Unite") == 0);

    Save c;
    const float ride = 5000, less = 4999.5f, hour = 3600.5f;
    std::memcpy(&c.b[0x30508], &less, 4), c.put(0x30504, 0x45610000);  // an hour exactly
    c.put(0x38728, 4), c.put(0x3872c, 4), c.put(0x38730, 3);
    CHECK(c.is() == 0);
    std::memcpy(&c.b[0x30508], &ride, 4), std::memcpy(&c.b[0x30504], &hour, 4), c.put(0x38730, 4);
    CHECK(c.is() == bits({29, 38, 42}));

    std::vector<uint8_t> full(kSaveSize, 'x');  // a text without an end
    std::memcpy(&full[0x7c], "version v0.0.2\n", 15);
    CHECK(story_marks(full.data(), full.size()).empty());
    if (!failures) std::printf("achievement_save: ok\n");
    return failures != 0;
}
