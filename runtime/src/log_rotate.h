// What becomes of the last sessions' logs when a new one begins: <file>.prev is the one before, and <file>.played the last session that was
// played, for as long as only short ones came after it. With "skip the launcher" every look into the app is a session, and two of
// those had pushed out the one that a player wanted to send.
#pragma once

#include <cstdio>
#include <string>

namespace nx {

constexpr long kPlayedLog = 100'000;  // bytes; up to the title it is ~30 KB, two minutes of play 200

inline long log_size(const std::string& file) {
    std::FILE* f = std::fopen(file.c_str(), "rb");
    if (!f) return -1;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fclose(f);
    return n;
}

inline void rotate_logs(const std::string& file) {
    const std::string prev = file + ".prev", played = file + ".played";
    if (log_size(file) < 0) return;
    if (log_size(file) >= kPlayedLog) std::remove(played.c_str());  // a newer one
    else if (log_size(prev) >= kPlayedLog) std::remove(played.c_str()), std::rename(prev.c_str(), played.c_str());
    std::remove(prev.c_str());
    std::rename(file.c_str(), prev.c_str());
}

}  // namespace nx
