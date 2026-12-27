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

namespace nx::nvn {

namespace {

enum : uint32_t {
    OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeArray = 28, OpTypeStruct = 30,
    OpTypePointer = 32, OpConstant = 43, OpFunction = 54, OpVariable = 59, OpLoad = 61, OpStore = 62,
    OpAccessChain = 65, OpInBoundsAccessChain = 66, OpCopyObject = 83, OpBitcast = 124, OpIAdd = 128, OpISub = 130,
    OpIMul = 132, OpSelect = 169, OpShiftRightLogical = 194, OpShiftRightArithmetic = 195, OpShiftLeftLogical = 196,
    OpBitwiseOr = 197, OpBitwiseXor = 198, OpBitwiseAnd = 199, OpPhi = 245,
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

}  // namespace nx::nvn
