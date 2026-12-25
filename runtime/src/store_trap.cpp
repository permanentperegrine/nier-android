#include "store_trap.h"

#include <algorithm>
#include <atomic>

#if defined(__ANDROID__) && defined(__aarch64__)
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#endif

namespace nx::plat {

#if defined(__ANDROID__) && defined(__aarch64__)

namespace {
constexpr uint32_t kHits = 32;
StoreHit g_hits[kHits];
std::atomic<uint32_t> g_taken{0}, g_done{0};
std::atomic<uint64_t> g_from{0}, g_to{0};
// Kept after the end: a store can fault just before the page is opened for good and get to the handler after it.
std::atomic<uint64_t> g_page{0};
std::atomic<bool> g_open{true};

uint64_t page_size() {
    static const uint64_t p = uint64_t(sysconf(_SC_PAGESIZE));
    return p;
}
void protect(int how) { mprotect(reinterpret_cast<void*>(g_page.load()), page_size(), how); }
}  // namespace

bool store_trap_begin(uint64_t from, uint64_t to) {
    const uint64_t page = from & ~(page_size() - 1);
    if (from >= to || to > page + page_size() || g_to.load()) return false;
    g_taken = 0, g_done = 0;
    g_page = page, g_from = from, g_to = to;
    g_open = true;
    store_trap_rearm();
    return true;
}

void store_trap_rearm() {
    if (g_to.load() && g_open.exchange(false)) protect(PROT_READ);
}

size_t store_trap_hits() { return std::min(g_done.load(), kHits); }

std::vector<StoreHit> store_trap_end() {
    g_from = 0, g_to = 0;
    if (g_page.load()) protect(PROT_READ | PROT_WRITE);
    g_open = true;
    usleep(20000);  // a handler still writing its hit
    return {g_hits, g_hits + store_trap_hits()};
}

bool store_trap_fault(void* at, void* context) {
    const uint64_t a = reinterpret_cast<uint64_t>(at), page = g_page.load();
    if (!page || a < page || a >= page + page_size()) return false;
    if (a >= g_from.load() && a < g_to.load()) {
        const uint32_t k = g_taken.fetch_add(1);
        if (k < kHits) {
            const mcontext_t& m = static_cast<ucontext_t*>(context)->uc_mcontext;
            StoreHit& h = g_hits[k];
            h = StoreHit();
            h.address = a, h.pc = m.pc, h.sp = m.sp;
            for (int r = 0; r < 31; r++) h.x[r] = m.regs[r];
            // Frame records on this stack only, going up.
            uint64_t fp = m.regs[29], lo = m.sp;
            for (int n = 0; n < 16 && fp >= lo && fp < m.sp + (1u << 20) && !(fp & 7); n++) {
                const uint64_t* record = reinterpret_cast<const uint64_t*>(fp);
                h.callers[n] = record[1];
                lo = fp + 16, fp = record[0];
            }
            g_done.fetch_add(1);
        }
    }
    protect(PROT_READ | PROT_WRITE);  // the store is tried again and succeeds
    g_open = true;
    return true;
}

#else

bool store_trap_begin(uint64_t, uint64_t) { return false; }
void store_trap_rearm() {}
size_t store_trap_hits() { return 0; }
std::vector<StoreHit> store_trap_end() { return {}; }
bool store_trap_fault(void*, void*) { return false; }

#endif

}  // namespace nx::plat
