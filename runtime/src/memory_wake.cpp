#include "memory_wake.h"

#include <algorithm>
#include <atomic>

#include "nx/runtime.h"
#include "platform.h"

#if defined(__linux__)
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#endif

namespace nx {

void swapped_runs(const uint64_t* entries, size_t count, uint64_t from, uint64_t page, uint64_t most, std::vector<PageRun>& out) {
    constexpr uint64_t kSwapped = 1ull << 62;
    bool open = false;  // the last run of `out` ends right before this page
    for (size_t k = 0; k < count; k++) {
        if (!(entries[k] & kSwapped)) {
            open = false;
            continue;
        }
        if (open && out.back().size + page <= most) out.back().size += page;
        else out.push_back({from + k * page, page});
        open = true;
    }
}

#if defined(__linux__)
namespace {

#ifndef MADV_POPULATE_READ
#define MADV_POPULATE_READ 22  // Linux 5.14
#endif

std::atomic<bool> g_running{false};
constexpr int kThreads = 3;
constexpr uint64_t kMost = 1ull << 20;

// What is swapped out of the memory that can be read: the game's and our own.
std::vector<PageRun> find_swapped() {
    std::vector<PageRun> runs;
    const int pages = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
    FILE* maps = fopen("/proc/self/maps", "re");
    if (pages >= 0 && maps) {
        const uint64_t page = uint64_t(sysconf(_SC_PAGESIZE));
        std::vector<uint64_t> entries(32768);
        char line[512];
        bool whole = true;  // `line` begins a line
        while (fgets(line, sizeof line, maps)) {
            const bool begins = whole;
            whole = false;
            for (const char* p = line; *p; p++) whole |= *p == '\n';
            unsigned long long from = 0, to = 0;
            char how[5] = "";
            if (!begins || std::sscanf(line, "%llx-%llx %4s", &from, &to, how) != 3 || how[0] != 'r' || how[3] != 'p') continue;
            for (uint64_t at = from; at < to;) {
                const uint64_t n = std::min<uint64_t>(entries.size(), (to - at) / page);
                const ssize_t got = pread(pages, entries.data(), n * 8, off_t(at / page * 8));
                if (got < 8) break;
                swapped_runs(entries.data(), size_t(got) / 8, at, page, kMost, runs);
                at += uint64_t(got) / 8 * page;
            }
        }
    }
    if (maps) fclose(maps);
    if (pages >= 0) close(pages);
    return runs;
}

void wake() {
    const uint64_t t0 = plat::monotonic_ns();
    const std::vector<PageRun> runs = find_swapped();
    const uint64_t t1 = plat::monotonic_ns();
    uint64_t bytes = 0;
    for (const PageRun& r : runs) bytes += r.size;
    std::atomic<size_t> next{0};
    std::atomic<uint64_t> refused{0};
    auto work = [&] {
        for (size_t k; (k = next.fetch_add(1)) < runs.size();) {
            void* p = reinterpret_cast<void*>(runs[k].from);
            // Reads only: what is write-protected to notice the game's writes stays so. An older kernel at least reads them in.
            // A part that was given back meanwhile is refused, which is all right.
            if (madvise(p, runs[k].size, MADV_POPULATE_READ) != 0 && (errno != EINVAL || madvise(p, runs[k].size, MADV_WILLNEED) != 0))
                refused += runs[k].size;
        }
    };
    std::vector<std::thread> more;
    if (runs.size() > 64)
        for (int k = 1; k < kThreads; k++) more.emplace_back(work);
    work();
    for (std::thread& t : more) t.join();
    log("memory: back in front, %.0f MB were swapped out: found in %.0f ms, back in %.0f ms, %.0f MB refused", double(bytes) / 1e6,
        double(t1 - t0) / 1e6, double(plat::monotonic_ns() - t1) / 1e6, double(refused.load()) / 1e6);
}

}  // namespace

void memory_wake_begin() {
    if (g_running.exchange(true)) return;
    std::thread([] {
        wake();
        g_running.store(false);
    }).detach();
}
bool memory_wake_done() { return !g_running.load(); }
#else
void memory_wake_begin() {}
bool memory_wake_done() { return true; }
#endif

}  // namespace nx
