// What the game's own code does: from samples of every thread with their call chains (plat::profile_threads_log), a
// report into Download/<game>-code.txt that the exported logs hold: the game's threads with the names it gave them, the
// functions their time goes to, the chains that lead there and the machine code of those functions, from memory. It is
// only read, and only in the power test.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <nx/game.h>
#include <nx/module.h>

#include "guest_code.h"
#include "guest_profile.h"
#include "kernel_state.h"
#include "platform.h"

namespace nx {

using namespace kstate;

namespace {

constexpr size_t kMostCode = 900 << 10;       // bytes of code in the report, as text a little over twice that
constexpr uint64_t kMostFunction = 24 << 10;  // of one function

const LoadedModule* main_module() {
    return module_at(kModuleBase);
}

std::string place(uint64_t a) {
    char b[32];
    const LoadedModule* m = module_at(a);
    if (m && std::strcmp(m->info->name, "main") == 0) return std::snprintf(b, sizeof b, "main+%llx", (unsigned long long)(a - m->base)), b;
    return m ? describe(a) : "host";
}

// Mapped guest memory: `size` bytes at a.
bool readable(uint64_t a, uint64_t size) {
    const VmInfo v = vm_query(a);
    return v.state != kMemFree && v.state != kMemInaccessible && a + size <= v.addr + v.size;
}

std::string text_of(uint64_t a) { return readable(a, 64) ? text_at(reinterpret_cast<const char*>(a), 60) : ""; }

// The names in and behind an nn::os ThreadType, and the game's functions it holds (its entry point).
std::string about_thread(const KThread& t) {
    std::string s;
    const uint64_t type = t.tls && readable(t.tls, 0x200) ? ld<uint64_t>(t.tls + 0x1f8) : 0;
    if (!type || !readable(type, 0x1c0)) return s;
    for (uint64_t k = 0; k < 0x1c0; k += 8) {
        const uint64_t v = ld<uint64_t>(type + k);
        const LoadedModule* m = module_at(v);
        std::string name;
        if (m && v - m->base < m->info->text_size) name = place(v);
        else if (v >= 0x10000) name = text_of(v);
        if (!name.empty() && s.find(name) == std::string::npos) s += "  " + name;
    }
    return s;
}

// The class whose table of functions holds the pointer at `slot` (Itanium: type information before the first one).
std::string class_of(uint64_t slot, const GuestCode& code, uint64_t data) {
    uint64_t a = slot;
    for (int k = 0; k < 256 && a > data + 16 && code.has(ld<uint64_t>(a)); k++) a -= 8;
    const uint64_t info = ld<uint64_t>(a);
    if (a == slot || !module_at(info) || !readable(info, 16)) return "";
    return text_of(ld<uint64_t>(info + 8));
}

}  // namespace

std::map<int64_t, const uint64_t*> guest_link_registers() {
    std::map<int64_t, const uint64_t*> out;
    std::lock_guard al(g_all_lock);
    for (auto& w : g_all)
        if (auto t = w.lock(); t && t->host_tid && !t->exited) out[t->host_tid] = &t->ctx.x[30];
    return out;
}

#if defined(NX_PUBLIC)
void report_guest_code(const std::vector<GuestSample>&, int) {}  // the report holds the game's code: not in the build for others
#else
void report_guest_code(const std::vector<GuestSample>& samples, int seconds) {
    const LoadedModule* m = main_module();
    if (!m || !m->info->text_size) return;
    const std::string path = plat::data_root() + "/../Download/" + game::kInfo.id + "-code.txt";
    FILE* f = plat::fopen_utf8(path, "wb");
    if (!f) return log("code: cannot write Download/%s-code.txt", game::kInfo.id);
    const ModuleInfo& i = *m->info;
    const uint64_t data = m->base + i.data;
    const std::vector<std::pair<const uint64_t*, size_t>> tables = {
        {reinterpret_cast<const uint64_t*>((m->base + i.ro + 7) & ~7ull), size_t(i.ro_size / 8 - 1)},
        {reinterpret_cast<const uint64_t*>(data), size_t(i.data_size / 8)}};
    const GuestCode code(m->base + i.text, reinterpret_cast<const uint32_t*>(m->base + i.text), size_t(i.text_size / 4), tables);

    struct Use {
        uint32_t self = 0, all = 0;
        std::map<uint64_t, uint32_t> at;
    };
    std::map<uint64_t, Use> total;
    struct Thread {
        uint32_t samples = 0;
        std::map<uint64_t, Use> uses;
        std::map<std::string, uint32_t> chains;
    };
    std::map<int64_t, Thread> threads;
    for (const GuestSample& s : samples) {
        Thread& t = threads[s.tid];
        t.samples++;
        std::set<uint64_t> seen;
        std::string chain, last;
        for (size_t k = 0; k < s.pc.size(); k++) {
            // A caller's address is where it goes on: the call is the instruction before.
            const uint64_t pc = s.pc[k] - (k ? 4 : 0), fn = code.start(pc);
            const std::string name = place(fn ? fn : pc);
            if (name != last) chain += (chain.empty() ? "" : " < ") + name;
            last = name;
            if (!fn) continue;
            if (k == 0) t.uses[fn].self++, total[fn].self++, total[fn].at[pc]++;
            if (seen.insert(fn).second) t.uses[fn].all++, total[fn].all++;
        }
        t.chains[chain]++;
    }

    std::fprintf(f, "=== the game's code: %d s, frame %llu, main at %llx, text %llx ro %llx+%llx data %llx+%llx\n", seconds, (unsigned long long)g_frame.load(),
                 (unsigned long long)m->base, (unsigned long long)i.text_size, (unsigned long long)i.ro, (unsigned long long)i.ro_size,
                 (unsigned long long)i.data, (unsigned long long)i.data_size);
    {
        std::lock_guard al(g_all_lock);
        for (auto& w : g_all) {
            auto t = w.lock();
            if (!t || !t->started || t->exited) continue;
            std::fprintf(f, "thread %llx: tid %lld, priority %d, core %d, %u samples, entry %s%s\n", (unsigned long long)t->id, (long long)t->host_tid,
                         t->prio, t->core, threads.count(t->host_tid) ? threads[t->host_tid].samples : 0, place(t->entry).c_str(), about_thread(*t).c_str());
        }
    }
    for (const auto& [tid, t] : threads) {
        if (t.uses.empty() || t.samples < 8) continue;
        std::fprintf(f, "\n--- tid %lld: %u samples\n", (long long)tid, t.samples);
        std::vector<std::pair<uint64_t, Use>> uses(t.uses.begin(), t.uses.end());
        std::sort(uses.begin(), uses.end(), [](const auto& a, const auto& b) { return a.second.all > b.second.all; });
        for (size_t k = 0; k < uses.size() && k < 150; k++)
            if (uses[k].second.all > 1) std::fprintf(f, "%s all=%u self=%u\n", place(uses[k].first).c_str(), uses[k].second.all, uses[k].second.self);
        std::vector<std::pair<uint32_t, std::string>> chains;
        for (const auto& [c, n] : t.chains) chains.push_back({n, c});
        std::sort(chains.rbegin(), chains.rend());
        for (size_t k = 0; k < chains.size() && k < 120; k++) std::fprintf(f, "%u: %s\n", chains[k].first, chains[k].second.c_str());
    }

    // The code: of the functions with the most samples first, and of what the busiest call.
    std::vector<std::pair<uint64_t, uint64_t>> order;  // weight, function
    std::map<uint64_t, uint64_t> weight;
    for (const auto& [fn, u] : total) {
        weight[fn] = std::max<uint64_t>(weight[fn], u.self * 4 + u.all);
        if (u.self < 10) continue;
        for (uint64_t c : code.callees(fn, std::min(code.end(fn), fn + kMostFunction))) weight[c] = std::max<uint64_t>(weight[c], u.self / 4);
    }
    for (const auto& [fn, w] : weight)
        if (w >= 2) order.push_back({w, fn});
    std::sort(order.rbegin(), order.rend());
    std::map<uint64_t, std::string> classes;
    for (const auto& [p, n] : tables)
        for (size_t k = 0; k < n; k++)
            if (const auto it = weight.find(p[k]); it != weight.end() && it->second >= 2 && classes[p[k]].size() < 200)
                if (const std::string c = class_of(uint64_t(p + k), code, uint64_t(p)); !c.empty()) classes[p[k]] += " " + c;
    size_t written = 0, functions = 0;
    std::fprintf(f, "\n");
    for (const auto& [w, fn] : order) {
        const uint64_t to = std::min(code.end(fn), fn + kMostFunction);
        if (written + (to - fn) > kMostCode) continue;
        written += to - fn, functions++;
        const Use& u = total[fn];
        std::fprintf(f, "function %s: %llu bytes, all=%u self=%u", place(fn).c_str(), (unsigned long long)(code.end(fn) - fn), u.all, u.self);
        if (const auto it = classes.find(fn); it != classes.end()) std::fprintf(f, " classes:%s", it->second.c_str());
        for (const auto& [pc, n] : u.at)
            if (n > 1) std::fprintf(f, " %llx=%u", (unsigned long long)(pc - m->base), n);
        std::fprintf(f, "\n");
        for (uint64_t a : code.addresses(fn, to))
            if (const std::string s = text_of(a); !s.empty()) std::fprintf(f, "  text %llx: %s\n", (unsigned long long)(a - m->base), s.c_str());
        std::fprintf(f, "code main+%llx", (unsigned long long)(fn - m->base));
        for (uint64_t a = fn; a < to; a += 4) std::fprintf(f, "%c%08x", (a - fn) % 32 ? ' ' : '\n', ld<uint32_t>(a));
        std::fprintf(f, "\n");
    }
    std::fclose(f);
    log("code: %zu samples, %zu functions, %zu KB of code in Download/%s-code.txt", samples.size(), functions, written >> 10, game::kInfo.id);
}

#endif

}  // namespace nx
