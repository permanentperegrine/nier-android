// The game's own code in the power test's profile (guest_profile.cpp).
#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace nx {

struct GuestSample {
    int64_t tid;
    std::vector<uint64_t> pc;  // where it was, then the return addresses, the innermost first
};

// Of every guest thread, by host thread id: its x30 as the runtime took it over, the caller of the function it is in.
std::map<int64_t, const uint64_t*> guest_link_registers();
void report_guest_code(const std::vector<GuestSample>& samples, int seconds);

}  // namespace nx
