// The guesses of nvn_pass_trim.cpp: never less than what was seen, and a pass that keeps changing is begun whole.
#include <cstdio>
#include <cstdlib>

#include "nvn/nvn_pass_trim.h"

using namespace nx::nvn;

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

int main() {
    check(pass_needs_expected(1) == kPassAll, "a new pass is begun whole");
    pass_needs_seen(1, 1);
    check(pass_needs_expected(1) == 1, "then with what it used");
    check(pass_needs_expected(2) == kPassAll, "another one is not touched by it");
    pass_needs_seen(3, 0);
    check(pass_needs_expected(3) == kPassAll, "a pass without draws tells nothing");
    pass_needs_missed(1, 1 | kPassDepthRead);
    pass_needs_seen(1, 1);
    check(pass_needs_expected(1) == (1 | kPassDepthRead), "after a miss the needs stay");
    for (int k = 0; k < 3; k++) pass_needs_missed(1, 1);
    check(pass_needs_expected(1) == kPassAll, "after four it is begun whole");
    for (uint64_t k = 10; k < 10000; k++) pass_needs_seen(k, 1);
    check(pass_needs_expected(1) == kPassAll, "forgotten passes are begun whole");
    const PassTrimStats s = pass_trim_take_stats();
    check(s.missed == 4 && s.passes == 7, "counts");
    std::puts("ok");
}
