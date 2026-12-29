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
    std::vector<uint8_t> full(kSaveSize, 'x');  // a text without an end
    std::memcpy(&full[0x7c], "version v0.0.2\n", 15);
    CHECK(story_marks(full.data(), full.size()).empty());
    if (!failures) std::printf("achievement_save: ok\n");
    return failures != 0;
}
