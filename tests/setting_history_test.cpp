// The performance test's settings over time (nvn_setting_history.h), as a mark in the log asks for them.
#include <cstdio>
#include <cstdlib>

#include "nvn/nvn_setting_history.h"

using namespace nx::nvn;

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

int main() {
    SettingHistory h;
    check(h.between(0, 100).empty(), "nothing before the first frame");
    for (uint64_t t = 10; t < 18; t++) h.note(0, t);
    for (uint64_t t = 18; t < 26; t++) h.note(1, t);
    h.note(2, 26);
    auto s = h.between(20, 30);
    check(s.size() == 2 && s[0].setting == 1 && s[0].from == 20 && s[0].to == 26, "the one before, cut at the start");
    check(s[1].setting == 2 && s[1].from == 26 && s[1].to == 30, "the one that is on, until the end");
    s = h.between(0, 12);
    check(s.size() == 1 && s[0].setting == 0 && s[0].from == 10 && s[0].to == 12, "none before the test began");
    check(h.between(18, 26).size() == 1, "a change at the end does not count");
    for (int k = 0; k < 1000; k++) h.note(k % 5, 100 + uint64_t(k) * 8);
    s = h.between(100 + 990 * 8, 100 + 1000 * 8);
    check(s.size() == 10 && s.front().setting == 0 && s.back().setting == 4, "the latest are kept");
    check(h.between(0, 1'000'000).size() == 32, "old ones are forgotten");
    h.clear();
    check(h.between(0, 1'000'000).empty(), "none of the test before");
    std::puts("ok");
}
