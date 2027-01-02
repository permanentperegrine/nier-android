// The logs of the last sessions (runtime/src/log_rotate.h):
//   g++ -std=c++20 -Iruntime/src tests/log_rotate_test.cpp
#include "log_rotate.h"

static int g_failed = 0;
static void check(bool ok, const char* what) { std::printf("%s: %s\n", ok ? "ok" : "FAILED", what), g_failed += !ok; }

int main() {
    const std::string f = "log_rotate_test.log", prev = f + ".prev", played = f + ".played";
    for (const auto& x : {f, prev, played}) std::remove(x.c_str());
    auto session = [&](long bytes) {
        nx::rotate_logs(f);
        std::FILE* o = std::fopen(f.c_str(), "wb");
        for (long k = 0; k < bytes; k++) std::fputc('x', o);
        std::fclose(o);
    };
    using nx::log_size;
    session(300'000);
    check(log_size(prev) < 0 && log_size(played) < 0, "the first session");
    session(20'000);
    check(log_size(prev) == 300'000 && log_size(played) < 0, "the one before is kept");
    session(21'000), session(22'000), session(23'000);
    check(log_size(f) == 23'000 && log_size(prev) == 22'000 && log_size(played) == 300'000, "a played one outlives short ones");
    session(200'000), session(24'000);
    check(log_size(prev) == 200'000 && log_size(played) < 0, "until there is a newer one");
    session(210'000), session(220'000);
    check(log_size(prev) == 210'000 && log_size(played) < 0, "one played after the other: as before");
    for (const auto& x : {f, prev, played}) std::remove(x.c_str());
    return g_failed != 0;
}
