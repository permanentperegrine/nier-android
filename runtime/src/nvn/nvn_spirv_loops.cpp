// Loops that always end. A loop whose count is garbage, or whose exit compares a NaN, ends on Maxwell or is cut there;
// here it hangs the GPU and the device is lost (DEBUG.md #21: a light list read past its end). limit_loops() counts
// the turns of every loop of a graphics module and leaves it at a limit no real loop comes near, so such a draw comes
// out wrong instead. The translator writes a loop as do-while (SpirvGenerator.cs): the continue block ends with a
// conditional branch, back to the header or out to the merge block, and that condition gets "and turns < limit".
// The count runs over the whole invocation (an inner loop's turns add up). Android only by default; NX_LOOP_LIMIT=<n>,
// 0: off. No dependency on the runtime: tests/spirv_loops_test.cpp.
#include "nvn_spirv_loops.h"

#include <algorithm>
#include <map>

namespace nx::nvn {

uint32_t limit_loops(const std::vector<uint32_t>& in, uint32_t limit, std::vector<uint32_t>& out) {
    enum : uint32_t {
        OpTypeBool = 20, OpTypeInt = 21, OpTypePointer = 32, OpConstant = 43, OpFunction = 54, OpFunctionEnd = 56,
        OpVariable = 59, OpLoad = 61, OpStore = 62, OpIAdd = 128, OpLogicalOr = 166, OpLogicalAnd = 167,
        OpUGreaterThanEqual = 174, OpULessThan = 176, OpPhi = 245, OpLoopMerge = 246, OpLabel = 248,
        OpBranchConditional = 250, OpLine = 8, OpNoLine = 317, StorageFunction = 7,
    };
    struct Inst {
        size_t at;
        uint32_t op, len;
    };
    if (in.size() < 5) return 0;
    std::vector<Inst> insts;
    for (size_t i = 5; i < in.size();) {
        const uint32_t len = in[i] >> 16;
        if (!len || i + len > in.size()) return 0;
        insts.push_back({i, in[i] & 0xffff, len});
        i += len;
    }
    uint32_t bool_type = 0, uint_type = 0, pointer = 0;
    std::map<uint32_t, uint32_t> merge_of;  // loop header -> merge block
    std::map<uint32_t, uint32_t> constants;  // uint value -> id
    uint32_t label = 0;
    for (const Inst& n : insts) {
        const uint32_t* w = &in[n.at];
        if (n.op == OpTypeBool) bool_type = w[1];
        else if (n.op == OpTypeInt && w[2] == 32 && w[3] == 0) uint_type = w[1];
        else if (n.op == OpTypePointer && w[2] == StorageFunction && uint_type && w[3] == uint_type) pointer = w[1];
        else if (n.op == OpConstant && uint_type && w[1] == uint_type) constants.emplace(w[3], w[2]);
        else if (n.op == OpLabel) label = w[1];
        else if (n.op == OpLoopMerge) merge_of[label] = w[1];
    }
    if (merge_of.empty() || !bool_type) return 0;
    // The back branches, by word index: the header may be either target.
    std::map<size_t, bool> back;  // -> the header is the true target
    for (const Inst& n : insts) {
        const uint32_t* w = &in[n.at];
        if (n.op != OpBranchConditional) continue;
        if (auto m = merge_of.find(w[2]); m != merge_of.end() && m->second == w[3]) back[n.at] = true;
        else if (auto o = merge_of.find(w[3]); o != merge_of.end() && o->second == w[2]) back[n.at] = false;
    }
    if (back.empty()) return 0;

    uint32_t bound = in[3];
    std::vector<uint32_t> globals;
    if (!uint_type) uint_type = bound++, globals.insert(globals.end(), {4u << 16 | OpTypeInt, uint_type, 32, 0});
    if (!pointer) pointer = bound++, globals.insert(globals.end(), {4u << 16 | OpTypePointer, pointer, StorageFunction, uint_type});
    auto constant = [&](uint32_t v) {
        uint32_t& id = constants[v];
        if (!id) id = bound++, globals.insert(globals.end(), {4u << 16 | OpConstant, uint_type, id, v});
        return id;
    };
    const uint32_t zero = constant(0), one = constant(1), most = constant(limit);

    // Per function: its back branches, each with a variable of its own.
    out.assign(in.begin(), in.begin() + 5);
    bool globals_done = false, entry = false, labelled = false;
    std::vector<uint32_t> variables;  // of the function being written
    size_t next_variable = 0;
    for (size_t k = 0; k < insts.size(); k++) {
        const Inst& n = insts[k];
        const uint32_t* w = &in[n.at];
        if (n.op == OpFunction) {
            if (!globals_done) out.insert(out.end(), globals.begin(), globals.end()), globals_done = true;
            variables.clear(), next_variable = 0, entry = true, labelled = false;
            for (size_t j = k; j < insts.size() && insts[j].op != OpFunctionEnd; j++)
                if (back.count(insts[j].at)) variables.push_back(bound++);
        }
        if (entry && labelled && n.op != OpVariable && n.op != OpLine && n.op != OpNoLine) {
            entry = false;  // the first instruction after the entry block's variables
            for (uint32_t v : variables) out.insert(out.end(), {3u << 16 | OpStore, v, zero});
        }
        if (auto b = back.find(n.at); b != back.end()) {
            // A loop of one block: its OpLoopMerge stays right before the branch.
            const Inst& before = insts[k - 1];
            const bool merge = before.op == OpLoopMerge;
            if (merge) out.resize(out.size() - before.len);
            const uint32_t v = variables[next_variable++], turns = bound++, more = bound++, test = bound++, cond = bound++;
            out.insert(out.end(), {4u << 16 | OpLoad, uint_type, turns, v,                       //
                                   5u << 16 | OpIAdd, uint_type, more, turns, one,               //
                                   3u << 16 | OpStore, v, more,                                  //
                                   5u << 16 | (b->second ? OpULessThan : OpUGreaterThanEqual), bool_type, test, more, most,
                                   5u << 16 | (b->second ? OpLogicalAnd : OpLogicalOr), bool_type, cond, w[1], test});
            if (merge) out.insert(out.end(), &in[before.at], &in[before.at] + before.len);
            const size_t at = out.size();
            out.insert(out.end(), w, w + n.len);
            out[at + 1] = cond;
            continue;
        }
        out.insert(out.end(), w, w + n.len);
        if (entry && n.op == OpLabel) {
            labelled = true;
            for (uint32_t v : variables) out.insert(out.end(), {4u << 16 | OpVariable, pointer, v, StorageFunction});
        }
    }
    out[3] = bound;
    return uint32_t(back.size());
}

}  // namespace nx::nvn
