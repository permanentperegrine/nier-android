// Uniform reads whose component is known. The translator declares a constant buffer as vec4[4096] and reads a float at a
// computed byte offset as data[offset >> 4][(offset >> 2) & 3] (lights, light volumes, bone matrices). The driver can't
// tell that the component is always the same, so it reads the row and picks one of the four with compares and selects:
// 8 to 30% of the instructions of NieR's heavy shaders (docs/nvn/android-perf/THOR-2612.md).
//
// The offset is an index times the size of an element plus a constant, so its low bits are known whatever the index is.
// fix_components() works out which bits of each integer are known (`Bits`) and, where both of the component's are, writes
// the component as a constant: the same float is read. Anything it does not follow has no known bits, and that read stays.
// The translator keeps its values in function variables: one that is only loaded and stored has the bits that all
// its stores agree on. No dependency on the runtime: tests/spirv_lookup_test.cpp. NX_DIRECT_LOOKUPS=0: off.
#include "nvn_spirv_lookup.h"

#include <algorithm>
#include <map>
#include <tuple>
#include <utility>

namespace nx::nvn {

namespace {

enum : uint32_t {
    OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeArray = 28, OpTypeStruct = 30,
    OpTypePointer = 32, OpConstant = 43, OpFunction = 54, OpVariable = 59, OpLoad = 61, OpStore = 62,
    OpAccessChain = 65, OpInBoundsAccessChain = 66, OpCopyObject = 83, OpBitcast = 124, OpIAdd = 128, OpISub = 130,
    OpIMul = 132, OpSelect = 169, OpShiftRightLogical = 194, OpShiftRightArithmetic = 195, OpShiftLeftLogical = 196,
    OpBitwiseOr = 197, OpBitwiseXor = 198, OpBitwiseAnd = 199, OpPhi = 245, OpName = 5, OpDecorate = 71,
    OpCompositeExtract = 81, OpLabel = 248, OpBranch = 249, OpBranchConditional = 250, OpSwitch = 251,
    StorageUniform = 2, StorageFunction = 7,
};

struct Bits {
    uint32_t known = 0, value = 0;  // `value` has only known bits set
};

uint32_t low_known(Bits b) {  // how many bits are known from the lowest up
    uint32_t n = 0;
    while (n < 32 && (b.known >> n & 1)) n++;
    return n;
}

uint32_t low_zeros(Bits b) {  // how many bits from the lowest up are known to be 0
    uint32_t n = 0;
    while (n < 32 && (b.known >> n & 1) && !(b.value >> n & 1)) n++;
    return n;
}

uint32_t low_mask(uint32_t n) { return n >= 32 ? ~0u : (1u << n) - 1; }

Bits agree(Bits a, Bits b) {
    const uint32_t known = a.known & b.known & ~(a.value ^ b.value);
    return {known, a.value & known};
}

struct Module {
    const std::vector<uint32_t>& in;
    std::vector<size_t> defined;                      // id -> word index of the instruction that makes it (0: not followed)
    std::map<uint32_t, std::vector<uint32_t>> stores;  // function variable that is only loaded and stored -> ids stored
    std::vector<uint8_t> int32;                       // type id -> a 32-bit integer or float (a bitcast keeps the bits)
    std::vector<uint8_t> state;                       // id -> 0: not worked out, 1: under way, 2: done
    std::vector<Bits> done;

    explicit Module(const std::vector<uint32_t>& words)
        : in(words), defined(words[3]), int32(words[3]), state(words[3]), done(words[3]) {}

    // A value that depends on itself (a loop's counter) finds itself under way, with no known bits. The depth is
    // bounded for the stack's sake. Either way fewer bits are known than could be, never wrong ones.
    Bits bits(uint32_t id, int depth = 0) {
        if (id >= defined.size() || !defined[id] || state[id] == 1 || depth > 400) return {};
        if (state[id] == 2) return done[id];
        state[id] = 1;
        done[id] = work_out(&in[defined[id]], depth + 1);
        state[id] = 2;
        return done[id];
    }

    Bits work_out(const uint32_t* w, int depth) {
        const uint32_t op = w[0] & 0xffff, len = w[0] >> 16;
        if (w[1] >= int32.size() || !int32[w[1]]) return {};
        auto arg = [&](uint32_t k) { return k < len ? bits(w[k], depth) : Bits{}; };
        switch (op) {
        case OpConstant: return {~0u, w[3]};
        case OpCopyObject:
        case OpBitcast: return arg(3);
        case OpLoad: {
            auto v = stores.find(w[3]);
            if (v == stores.end() || v->second.empty()) return {};
            Bits all = bits(v->second[0], depth);
            for (size_t k = 1; k < v->second.size() && all.known; k++) all = agree(all, bits(v->second[k], depth));
            return all;
        }
        case OpPhi: {
            Bits all = arg(3);
            for (uint32_t k = 5; k < len && all.known; k += 2) all = agree(all, arg(k));
            return all;
        }
        case OpSelect: return agree(arg(4), arg(5));
        case OpShiftLeftLogical:
        case OpShiftRightLogical:
        case OpShiftRightArithmetic: {
            const Bits by = arg(4), a = arg(3);
            if (by.known != ~0u || by.value > 31) return {};
            const uint32_t s = by.value;
            if (op == OpShiftLeftLogical) return {a.known << s | low_mask(s), a.value << s};
            if (op == OpShiftRightLogical) return {a.known >> s | ~(~0u >> s), a.value >> s};
            return {a.known >> s & (~0u >> s), a.value >> s & (~0u >> s)};  // the copies of the sign: not followed
        }
        case OpIAdd:
        case OpISub: {
            const Bits a = arg(3), b = arg(4);  // a carry only goes up
            const uint32_t known = low_mask(std::min(low_known(a), low_known(b)));
            return {known, (op == OpIAdd ? a.value + b.value : a.value - b.value) & known};
        }
        case OpIMul: {
            const Bits a = arg(3), b = arg(4);
            const uint32_t known = low_mask(std::min(low_known(a), low_known(b)));
            const uint32_t zeros = low_mask(std::min(32u, low_zeros(a) + low_zeros(b)));
            return zeros > known ? Bits{zeros, 0} : Bits{known, a.value * b.value & known};
        }
        case OpBitwiseAnd: {
            const Bits a = arg(3), b = arg(4);
            return {(a.known & b.known) | (a.known & ~a.value) | (b.known & ~b.value), a.value & b.value};
        }
        case OpBitwiseOr: {
            const Bits a = arg(3), b = arg(4);
            return {(a.known & b.known) | a.value | b.value, a.value | b.value};
        }
        case OpBitwiseXor: {
            const Bits a = arg(3), b = arg(4);
            return {a.known & b.known, (a.value ^ b.value) & a.known & b.known};
        }
        default: return {};
        }
    }
};

}  // namespace

uint32_t fix_components(const std::vector<uint32_t>& in, std::vector<uint32_t>& out, uint32_t* left) {
    if (left) *left = 0;
    // Every id takes at least a word of the module, but for a few dropped by a tool: a wild bound is not a module.
    if (in.size() < 5 || in[3] > in.size() * 4) return 0;
    const uint32_t bound = in[3];
    Module m(in);
    std::map<uint32_t, uint32_t> vector_of, array_of, struct_of, pointer_to;  // type id -> what it is made of
    std::vector<uint8_t> uniform(bound), local(bound), integer(bound), constant(bound);
    std::map<uint32_t, uint32_t> small[4];  // 0..3 -> integer type -> constant id
    std::vector<size_t> chains;             // word indices: uniform variable, member, row, component
    size_t first_function = 0;
    uint32_t int_type = 0;
    for (size_t i = 5; i < in.size();) {
        const uint32_t* w = &in[i];
        const uint32_t op = w[0] & 0xffff, len = w[0] >> 16;
        if (!len || i + len > in.size()) return 0;
        const bool result = len >= 3 && w[1] < bound && w[2] < bound;
        if (op == OpTypeInt && len == 4 && w[1] < bound && w[2] == 32) m.int32[w[1]] = integer[w[1]] = 1, int_type = w[1];
        else if (op == OpTypeFloat && len >= 3 && w[1] < bound && w[2] == 32) m.int32[w[1]] = 1;
        else if (op == OpTypeVector && len == 4) vector_of[w[1]] = w[2];
        else if (op == OpTypeArray && len == 4) array_of[w[1]] = w[2];
        else if (op == OpTypeStruct && len >= 3) struct_of[w[1]] = w[2];
        else if (op == OpTypePointer && len == 4) pointer_to[w[1]] = w[3];
        else if (op == OpFunction && !first_function) first_function = i;
        else if (op == OpConstant && len == 4 && result) {
            constant[w[2]] = 1, m.defined[w[2]] = i;
            if (integer[w[1]] && w[3] < 4) small[w[3]].emplace(w[1], w[2]);
        } else if (op == OpVariable && len >= 4 && result) {
            // One member, an array of vec4 (constant buffers only).
            if (w[3] == StorageUniform)
                if (auto p = pointer_to.find(w[1]); p != pointer_to.end())
                    if (auto s = struct_of.find(p->second); s != struct_of.end())
                        if (auto a = array_of.find(s->second); a != array_of.end()) uniform[w[2]] = vector_of.count(a->second);
            if (w[3] == StorageFunction && len == 4) local[w[2]] = 1, m.stores[w[2]];  // one with an initial value: not followed
        }
        else if (first_function && result &&
                 (op == OpLoad || op == OpCopyObject || op == OpBitcast || op == OpIAdd || op == OpISub || op == OpIMul ||
                  op == OpSelect || (op >= OpShiftRightLogical && op <= OpBitwiseAnd) || op == OpPhi) &&
                 len >= (op == OpSelect ? 6u : op == OpLoad || op == OpCopyObject || op == OpBitcast ? 4u : 5u))
            m.defined[w[2]] = i;
        if ((op == OpAccessChain || op == OpInBoundsAccessChain) && len == 7 && w[3] < bound && uniform[w[3]] &&
            w[6] < bound && !constant[w[6]])
            chains.push_back(i);
        // A variable whose address goes anywhere else may be written there. (A literal that equals its id counts too:
        // the variable is then left out for nothing, no harm.)
        if (first_function && op != OpVariable) {
            if (op == OpStore && len >= 3 && w[1] < bound && local[w[1]]) m.stores[w[1]].push_back(w[2]);
            for (uint32_t k = 1; k < len; k++)
                if (w[k] < bound && local[w[k]] && !(op == OpLoad && k == 3) && !(op == OpStore && k == 1))
                    m.stores.erase(w[k]), local[w[k]] = 0;
        }
        i += len;
    }
    if (chains.empty() || !first_function || !int_type) return 0;

    uint32_t next = bound;
    std::vector<uint32_t> constants;
    std::map<size_t, uint32_t> fixed;  // word index of the chain -> the constant
    for (size_t at : chains) {
        const Bits b = m.bits(in[at + 6]);
        // Known whole and in range: the translator masks it with 3, so its upper bits are known zeros.
        if (b.known != ~0u || b.value > 3) {
            if (left) ++*left;
            continue;
        }
        auto [c, made] = small[b.value].emplace(int_type, 0);
        if (made) c->second = next++, constants.insert(constants.end(), {4u << 16 | OpConstant, int_type, c->second, b.value});
        fixed[at] = c->second;
    }
    if (fixed.empty()) return 0;
    out.assign(in.begin(), in.begin() + first_function);
    out.insert(out.end(), constants.begin(), constants.end());
    out.insert(out.end(), in.begin() + first_function, in.end());
    for (auto [at, id] : fixed) out[at + constants.size() + 6] = id;
    out[3] = next;
    return uint32_t(fixed.size());
}

// ---- rows read once ----------------------------------------------------------------------------------------------
// With the component known, x, y and z of one row are still read one by one, each from an address of its own:
// (n * 32 + 16) >> 4, then ((((n * 32 + 16) >> 2) + 1) >> 2), ... The driver doesn't see that these are the same row, so
// it computes each one (some 8 instructions) and reads the memory again. Here a row is written as (root + constant) >> shift
// with everything the known low bits show to make no difference left out, and the whole vec4 is read there: once per block
// for the same row, and what is left over in other blocks is the same expression, which drivers do merge.
//
// The root has to be defined wherever the row is read, so the values the translator keeps in function variables are
// followed only where that is certain: one store, right in the block that made the value, which dominates the load.

namespace {

struct Blocks {
    std::map<uint32_t, uint32_t> of_label;
    std::vector<std::vector<uint32_t>> to;
    std::vector<uint32_t> function;     // the function's first block
    std::vector<uint32_t> up, order;    // the immediate dominator, the place in reverse postorder (~0u: not reached)

    void solve() {
        const uint32_t n = uint32_t(to.size());
        up.assign(n, ~0u), order.assign(n, ~0u);
        std::vector<std::vector<uint32_t>> from(n);
        for (uint32_t b = 0; b < n; b++)
            for (uint32_t t : to[b]) from[t].push_back(b);
        for (uint32_t first = 0; first < n; first++) {
            if (function[first] != first) continue;
            std::vector<uint32_t> post;
            std::vector<std::pair<uint32_t, size_t>> stack{{first, 0}};
            order[first] = 0;  // seen
            while (!stack.empty()) {
                auto& [b, k] = stack.back();
                if (k == to[b].size()) {
                    post.push_back(b), stack.pop_back();
                    continue;
                }
                const uint32_t t = to[b][k++];
                if (order[t] == ~0u) order[t] = 0, stack.push_back({t, 0});
            }
            for (size_t k = 0; k < post.size(); k++) order[post[k]] = uint32_t(post.size() - 1 - k);
            up[first] = first;
            for (bool changed = true; changed;) {
                changed = false;
                for (size_t k = post.size(); k-- > 0;) {
                    const uint32_t b = post[k];
                    if (b == first) continue;
                    uint32_t best = ~0u;
                    for (uint32_t f : from[b]) {
                        if (up[f] == ~0u) continue;
                        if (best == ~0u) {
                            best = f;
                            continue;
                        }
                        uint32_t x = f;
                        while (x != best) {
                            while (order[x] > order[best]) x = up[x];
                            while (order[best] > order[x]) best = up[best];
                        }
                    }
                    if (best != up[b]) up[b] = best, changed = true;
                }
            }
        }
    }
    bool dominates(uint32_t a, uint32_t b) const {
        if (order[a] == ~0u || order[b] == ~0u || function[a] != function[b]) return false;
        while (order[b] > order[a]) b = up[b];
        return a == b;
    }
};

struct Row {
    uint32_t root = 0, add = 0, shift = 0;  // (root + add) >> shift
    bool operator<(const Row& o) const { return std::tie(root, add, shift) < std::tie(o.root, o.add, o.shift); }
};

}  // namespace

uint32_t share_rows(const std::vector<uint32_t>& in, std::vector<uint32_t>& out) {
    if (in.size() < 5 || in[3] > in.size() * 4) return 0;
    const uint32_t bound = in[3];
    Module m(in);
    struct Pointer {
        uint32_t storage, type;
    };
    std::map<uint32_t, uint32_t> vector_of, array_of, struct_of;
    std::map<uint32_t, Pointer> pointers;
    std::map<uint32_t, uint32_t> uniform;  // constant buffer variable -> its vec4 type
    std::vector<uint8_t> local(bound), integer(bound), constant(bound);
    std::vector<uint32_t> type_of(bound), block_of(bound, ~0u);  // block_of: ~0u: outside functions
    struct Chain {
        uint32_t variable, member, row, component, vec4;
    };
    std::map<uint32_t, Chain> chains;            // chain id -> it, while only loads use it
    std::map<uint32_t, uint32_t> stored_in;      // variable -> the block of its last store
    std::map<uint32_t, size_t> stored_at;        // and its place
    std::map<uint32_t, uint32_t> constants;      // of the unsigned type: value -> id
    std::map<uint32_t, uint32_t> vec4_pointers;  // vec4 type -> its Uniform pointer type
    Blocks blocks;
    size_t first_function = 0;
    uint32_t uint_type = 0, block = ~0u, function = 0;
    bool entry = false;
    for (size_t i = 5; i < in.size();) {
        const uint32_t* w = &in[i];
        const uint32_t op = w[0] & 0xffff, len = w[0] >> 16;
        if (!len || i + len > in.size()) return 0;
        const bool result = len >= 3 && w[1] < bound && w[2] < bound;
        if (op == OpTypeInt && len == 4 && w[1] < bound && w[2] == 32) {
            m.int32[w[1]] = integer[w[1]] = 1;
            if (!w[3]) uint_type = w[1];
        } else if (op == OpTypeFloat && len >= 3 && w[1] < bound && w[2] == 32) m.int32[w[1]] = 1;
        else if (op == OpTypeVector && len == 4 && w[3] == 4) vector_of[w[1]] = w[2];
        else if (op == OpTypeArray && len == 4) array_of[w[1]] = w[2];
        else if (op == OpTypeStruct && len >= 3) struct_of[w[1]] = w[2];
        else if (op == OpTypePointer && len == 4) {
            pointers[w[1]] = {w[2], w[3]};
            if (w[2] == StorageUniform && vector_of.count(w[3])) vec4_pointers.emplace(w[3], w[1]);
        } else if (op == OpConstant && len == 4 && result) {
            constant[w[2]] = 1, m.defined[w[2]] = i, type_of[w[2]] = w[1];
            if (uint_type && w[1] == uint_type) constants.emplace(w[3], w[2]);
        } else if (op == OpVariable && len >= 4 && result) {
            if (w[3] == StorageUniform)
                if (auto p = pointers.find(w[1]); p != pointers.end())
                    if (auto s = struct_of.find(p->second.type); s != struct_of.end())
                        if (auto a = array_of.find(s->second); a != array_of.end())
                            if (vector_of.count(a->second)) uniform[w[2]] = a->second;
            if (w[3] == StorageFunction && len == 4) local[w[2]] = 1, m.stores[w[2]];
        } else if (op == OpFunction) {
            if (!first_function) first_function = i;
            entry = true;
        } else if (op == OpLabel && len == 2) {
            block = uint32_t(blocks.to.size());
            if (entry) function = block, entry = false;
            if (!blocks.of_label.emplace(w[1], block).second) return 0;
            blocks.to.emplace_back(), blocks.function.push_back(function);
        } else if (first_function && result && block != ~0u &&
                   (op == OpLoad || op == OpCopyObject || op == OpBitcast || op == OpIAdd || op == OpISub || op == OpIMul ||
                    op == OpSelect || (op >= OpShiftRightLogical && op <= OpBitwiseAnd) || op == OpPhi) &&
                   len >= (op == OpSelect ? 6u : op == OpLoad || op == OpCopyObject || op == OpBitcast ? 4u : 5u)) {
            m.defined[w[2]] = i, type_of[w[2]] = w[1], block_of[w[2]] = block;
        }
        if ((op == OpAccessChain || op == OpInBoundsAccessChain) && len == 7 && result && w[5] < bound && w[6] < bound &&
            uniform.count(w[3]) && constant[w[6]] && !constant[w[5]] && in[m.defined[w[6]] + 3] < 4)
            chains[w[2]] = {w[3], w[4], w[5], in[m.defined[w[6]] + 3], uniform[w[3]]};
        // A chain used by anything but a plain load stays. So does a variable whose address goes elsewhere. (A literal
        // that equals the id counts too, no harm.)
        if (op != OpName && op != OpDecorate && first_function && op != OpVariable) {
            if (op == OpStore && len >= 3 && w[1] < bound && local[w[1]])
                m.stores[w[1]].push_back(w[2]), stored_in[w[1]] = block, stored_at[w[1]] = i;
            for (uint32_t k = 1; k < len; k++) {
                if (w[k] >= bound) continue;
                if (local[w[k]] && !(op == OpLoad && k == 3) && !(op == OpStore && k == 1)) m.stores.erase(w[k]), local[w[k]] = 0;
                if (!chains.empty() && !(k == 2 && (op == OpAccessChain || op == OpInBoundsAccessChain)) &&
                    !(op == OpLoad && k == 3 && len == 4))
                    chains.erase(w[k]);
            }
        }
        i += len;
    }
    if (chains.empty() || !first_function) return 0;
    // The edges, now that every label is known.
    block = ~0u;
    for (size_t i = first_function; i < in.size(); i += in[i] >> 16) {
        const uint32_t* w = &in[i];
        const uint32_t op = w[0] & 0xffff, len = w[0] >> 16;
        auto edge = [&](uint32_t label) {
            auto b = blocks.of_label.find(label);
            if (b == blocks.of_label.end() || block == ~0u) return false;
            blocks.to[block].push_back(b->second);
            return true;
        };
        if (op == OpLabel) block = blocks.of_label[w[1]];
        else if (op == OpBranch && len >= 2) {
            if (!edge(w[1])) return 0;
        } else if (op == OpBranchConditional && len >= 4) {
            if (!edge(w[2]) || !edge(w[3])) return 0;
        } else if (op == OpSwitch) {  // 32-bit selectors: default, then value and label
            if (len < 3 || !(len & 1) || !edge(w[2])) return 0;
            for (uint32_t k = 4; k < len; k += 2)
                if (!edge(w[k])) return 0;
        }
    }
    blocks.solve();

    // The value itself, past copies, bitcasts between integers and variables.
    auto source = [&](uint32_t id) {
        for (int k = 0; k < 64 && id < bound && m.defined[id] && !constant[id]; k++) {
            const size_t at = m.defined[id];
            const uint32_t* w = &in[at];
            const uint32_t op = w[0] & 0xffff;
            uint32_t next = 0;
            if (op == OpCopyObject || op == OpBitcast) next = w[3];
            else if (op == OpLoad) {
                auto s = m.stores.find(w[3]);
                if (s == m.stores.end() || s->second.size() != 1) return id;
                next = s->second[0];
                if (next >= bound) return id;
                const uint32_t from = stored_in[w[3]], here = block_of[id];
                if (!constant[next] && block_of[next] != from) return id;
                if (from == here ? stored_at[w[3]] > at : !blocks.dominates(from, here)) return id;
            } else return id;
            if (next >= bound || !m.defined[next] || !integer[type_of[next]]) return id;
            id = next;
        }
        return id;
    };
    auto known = [&](uint32_t id, uint32_t& value) {
        id = source(id);
        if (id >= bound || !constant[id] || !integer[type_of[id]]) return false;
        value = in[m.defined[id] + 3];
        return true;
    };
    auto row_of = [&](uint32_t id) {  // id >> 0, taken apart
        Row r{source(id), 0, 0};
        for (int k = 0; k < 64; k++) {
            if (constant[r.root] || !m.defined[r.root]) break;
            const uint32_t* w = &in[m.defined[r.root]];
            const uint32_t op = w[0] & 0xffff;
            uint32_t v = 0;
            if (op == OpIAdd) {
                uint32_t a = w[3];
                if (!known(w[4], v)) {
                    if (!known(w[3], v)) break;
                    a = w[4];
                }
                r.root = source(a), r.add += v;
            } else if (op == OpShiftRightLogical && known(w[4], v) && v + r.shift < 32) {
                // ((x >> v) + add) >> shift is x >> (v + shift) if the sum of the low bits carries nothing up.
                const uint32_t low = low_mask(r.shift);
                const Bits b = m.bits(r.root);
                if (r.add && (r.add > low || (b.known & low) != low || (b.value & low) + r.add > low)) break;
                r.root = source(w[3]), r.shift += v, r.add = 0;
            } else break;
        }
        // The part of `add` below the row, where it carries nothing.
        const uint32_t low = low_mask(r.shift);
        const Bits b = m.bits(r.root);
        if ((b.known & low) == low && (b.value & low) + (r.add & low) <= low) r.add &= ~low;
        return r;
    };

    uint32_t next = bound;
    std::vector<uint32_t> globals;
    if (!uint_type) uint_type = next++, globals.insert(globals.end(), {4u << 16 | OpTypeInt, uint_type, 32, 0});
    auto constant_id = [&](uint32_t v) {
        uint32_t& id = constants[v];
        if (!id) id = next++, globals.insert(globals.end(), {4u << 16 | OpConstant, uint_type, id, v});
        return id;
    };
    for (const auto& [id, c] : chains) {
        uint32_t& p = vec4_pointers[c.vec4];
        if (!p) p = next++, globals.insert(globals.end(), {4u << 16 | OpTypePointer, p, StorageUniform, c.vec4});
    }
    std::vector<uint32_t> body;
    body.reserve(in.size());
    std::map<Row, uint32_t> rows;                                  // of this block
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> loaded;      // variable, row id -> the vec4 read in this block
    uint32_t changed = 0;
    for (size_t i = first_function; i < in.size(); i += in[i] >> 16) {
        const uint32_t* w = &in[i];
        const uint32_t op = w[0] & 0xffff, len = w[0] >> 16;
        if (op == OpLabel) rows.clear(), loaded.clear();
        if ((op == OpAccessChain || op == OpInBoundsAccessChain) && chains.count(w[2])) continue;
        const auto c = op == OpLoad ? chains.find(w[3]) : chains.end();
        if (c == chains.end()) {
            body.insert(body.end(), w, w + len);
            continue;
        }
        const Chain& chain = c->second;
        const Row r = row_of(chain.row);
        uint32_t& row = rows[r];
        if (!row) {
            row = r.root;
            if (r.add) {
                const uint32_t id = next++;
                body.insert(body.end(), {5u << 16 | OpIAdd, uint_type, id, row, constant_id(r.add)}), row = id;
            }
            if (r.shift) {
                const uint32_t id = next++;
                body.insert(body.end(), {5u << 16 | OpShiftRightLogical, uint_type, id, row, constant_id(r.shift)}), row = id;
            }
        }
        uint32_t& vec4 = loaded[{chain.variable, row}];
        if (!vec4) {
            const uint32_t pointer = next++;
            vec4 = next++;
            body.insert(body.end(), {6u << 16 | OpAccessChain, vec4_pointers[chain.vec4], pointer, chain.variable, chain.member, row,
                                     4u << 16 | OpLoad, chain.vec4, vec4, pointer});
        }
        body.insert(body.end(), {5u << 16 | OpCompositeExtract, w[1], w[2], vec4, chain.component});
        changed++;
    }
    if (!changed) return 0;
    out.assign(in.begin(), in.begin() + 5);
    for (size_t i = 5; i < first_function; i += in[i] >> 16) {
        const uint32_t op = in[i] & 0xffff;
        if ((op == OpName || op == OpDecorate) && chains.count(in[i + 1])) continue;  // of what is gone
        out.insert(out.end(), in.begin() + i, in.begin() + i + (in[i] >> 16));
    }
    out.insert(out.end(), globals.begin(), globals.end());
    out.insert(out.end(), body.begin(), body.end());
    out[3] = next;
    return changed;
}

}  // namespace nx::nvn
