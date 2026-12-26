// When the second screen takes a film or a scene for one (movie_rate.h, steady.h).
#include <cstdio>
#include <cstdlib>

#include "movie_rate.h"
#include "steady.h"

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

constexpr uint64_t kMs = 1'000'000, kStart = 5'000'000 * kMs;

int main() {
    nx::MovieRate r;
    uint64_t t = kStart;
    check(!r.shown(t), "no film yet");
    for (int k = 0; k < 3; k++) r.taken(t += 2 * kMs);
    check(!r.shown(t), "one that is made ready");
    t += 60'000 * kMs;
    int before = 0;
    while (!r.shown(t) && before < 100) r.taken(t += 33 * kMs), before++;
    check(before >= 7 && before <= 10, "it begins within a third of a second");
    for (int k = 0; k < 300; k++) r.taken(t += 33 * kMs), check(r.shown(t + 32 * kMs), "it goes on");
    check(r.shown(t + 400 * kMs), "a hitch");
    check(!r.shown(t + 600 * kMs), "it is over");
    for (int film = 0; film < 5; film++) {
        t += 20'000 * kMs;
        for (int k = 0; k < 3; k++) r.taken(t += 2 * kMs);
        check(!r.shown(t), "the next ones are made ready");
    }

    nier::live::Steady s(200 * kMs, 400 * kMs);
    check(!s.take(true, t) && !s.take(true, t + 100 * kMs) && !s.take(false, t + 150 * kMs), "too short");
    t += 1000 * kMs;
    check(!s.take(true, t) && s.take(true, t + 200 * kMs), "on");
    check(s.take(false, t + 300 * kMs) && s.take(true, t + 600 * kMs) && s.take(false, t + 700 * kMs), "a gap between two shots");
    check(s.take(false, t + 1000 * kMs) && !s.take(false, t + 1100 * kMs), "off");
    std::printf("scene: ok\n");
}
