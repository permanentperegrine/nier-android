// runtime/src/nvn/nvn_spirv_lookup.cpp on small modules made here: what is always the same component is written as a
// constant, and nothing else is touched.
//   spirv_lookup_test <in.spv> <out.spv>: on a module read from a file instead, for spirv-val. Prints changed and left.
#include <cstdio>
#include <functional>
#include <vector>

#include "nvn_spirv_lookup.h"

namespace {

using Words = std::vector<uint32_t>;

enum : uint32_t { Bool = 1, Void, FnType, Float, Int, Vec4, Arr, Struct, PtrStruct, PtrFloat, PtrInt, Ubo, Main, Label,
                  Unknown, Var, C0, C1, C2, C3, C4, C5, C16, C24, C48, C4096, FirstFree = 40 };

struct Maker {
    Words w{0x07230203, 0x00010300, 0, 0, 0};
    uint32_t next = FirstFree;
    void op(uint32_t code, Words args) {
        w.push_back(uint32_t(args.size() + 1) << 16 | code);
        w.insert(w.end(), args.begin(), args.end());
    }
    uint32_t value(uint32_t code, Words args) {  // <op> int <id> ...
        const uint32_t id = next++;
        args.insert(args.begin(), {uint32_t(Int), id});
        op(code, args);
        return id;
    }
};

int failures = 0;

// `component` makes the component's id; `expect`: 0..3, or -1: the read has to stay as it is.
void check(const char* name, int expect, const std::function<uint32_t(Maker&)>& component, bool initial = false) {
    Maker m;
    m.op(20, {Bool}), m.op(19, {Void}), m.op(33, {FnType, Void}), m.op(22, {Float, 32}), m.op(21, {Int, 32, 1});
    const uint32_t ids[] = {C0, C1, C2, C3, C4, C5, C16, C24, C48, C4096}, values[] = {0, 1, 2, 3, 4, 5, 16, 24, 48, 4096};
    for (int k = 0; k < 10; k++)
        if (ids[k] != C1) m.op(43, {Int, ids[k], values[k]});  // 1 has to be made when it is needed
    m.op(23, {Vec4, Float, 4}), m.op(28, {Arr, Vec4, C4096}), m.op(30, {Struct, Arr});
    m.op(32, {PtrStruct, 2, Struct}), m.op(32, {PtrFloat, 2, Float}), m.op(32, {PtrInt, 7, Int}), m.op(59, {PtrStruct, Ubo, 2});
    m.op(54, {Void, Main, 0, FnType}), m.op(248, {Label});
    initial ? m.op(59, {PtrInt, Var, 7, C1}) : m.op(59, {PtrInt, Var, 7});
    m.op(400, {Int, Unknown, C1});  // some instruction the pass does not know
    const uint32_t c = component(m), chain = m.next++;
    m.op(65, {PtrFloat, chain, Ubo, C0, Unknown, c});
    m.op(253, {}), m.op(56, {});
    m.w[3] = m.next;
    Words out;
    uint32_t left = 9;
    const uint32_t n = nx::nvn::fix_components(m.w, out, &left);
    bool ok = n == (expect >= 0 ? 1u : 0u) && left == (expect >= 0 ? 0u : 1u) && out.empty() == (expect < 0);
    if (ok && expect >= 0) {
        std::vector<uint32_t> constant(out[3], ~0u);
        uint32_t got = ~0u, differ = 0;
        size_t j = 5;  // the original, side by side
        for (size_t i = 5; i < out.size(); i += out[i] >> 16) {
            const uint32_t o = out[i] & 0xffff, len = out[i] >> 16;
            if (o == 43) constant[out[i + 2]] = out[i + 3];
            if (o == 65) got = constant[out[i + 6]];
            if (o == 43 && out[i + 2] >= m.w[3]) continue;  // the constant it added
            for (uint32_t k = 0; k < len; k++) differ += out[i + k] != m.w[j + k];
            j += len;
        }
        ok = got == uint32_t(expect) && differ == 1 && j == m.w.size();
    }
    if (!ok) failures++;
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", name);
}

enum : uint32_t { Load = 61, Store = 62, Bitcast = 124, Add = 128, Sub = 130, Mul = 132, Select = 169, Shr = 194, Sar = 195, Shl = 196,
                  Or = 197, And = 199 };

uint32_t of_offset(Maker& m, uint32_t offset) {  // (offset >> 2) & 3
    return m.value(And, {m.value(Shr, {offset, C2}), C3});
}

int on_file(const char* from, const char* to) {
    Words in(1 << 20), out;
    FILE* f = std::fopen(from, "rb");
    if (!f) return 2;
    in.resize(std::fread(in.data(), 4, in.size(), f));
    std::fclose(f);
    uint32_t left = 0;
    const uint32_t n = nx::nvn::fix_components(in, out, &left);
    std::printf("%u %u\n", n, left);
    if ((f = std::fopen(to, "wb"))) std::fwrite((n ? out : in).data(), 4, (n ? out : in).size(), f), std::fclose(f);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3) return on_file(argv[1], argv[2]);
    check("index * 16 + 24", 2, [](Maker& m) { return of_offset(m, m.value(Add, {m.value(Shl, {Unknown, C4}), C24})); });
    check("index * 48 + 4", 1, [](Maker& m) { return of_offset(m, m.value(Add, {m.value(Mul, {Unknown, C48}), C4})); });
    check("a later float", 3, [](Maker& m) {
        const uint32_t dword = m.value(Shr, {m.value(Add, {m.value(Shl, {Unknown, C4}), C24}), C2});
        return m.value(And, {m.value(Add, {dword, C5}), C3});
    });
    check("minus 16 of an index * 48", 0, [](Maker& m) { return of_offset(m, m.value(Sub, {m.value(Mul, {Unknown, C48}), C16})); });
    check("through a variable", 2, [](Maker& m) {
        m.op(Store, {Var, m.value(Add, {m.value(Shl, {Unknown, C4}), C24})});
        return of_offset(m, m.value(Load, {Var}));
    });
    check("a variable with two stores that agree", 0, [](Maker& m) {
        m.op(Store, {Var, C16}), m.op(Store, {Var, m.value(Shl, {Unknown, C5})});
        return of_offset(m, m.value(Load, {Var}));
    });
    check("a select of two that agree", 1, [](Maker& m) {
        return of_offset(m, m.value(Add, {m.value(Select, {Unknown, C16, C48}), C4}));
    });
    check("a loop's counter * 16", 0, [](Maker& m) {
        m.op(Store, {Var, C0});
        const uint32_t i = m.value(Load, {Var});
        m.op(Store, {Var, m.value(Add, {i, C5})});
        return of_offset(m, m.value(Shl, {i, C4}));
    });
    check("an unknown offset stays", -1, [](Maker& m) { return of_offset(m, Unknown); });
    check("index * 8 stays", -1, [](Maker& m) { return of_offset(m, m.value(Shl, {Unknown, C3})); });
    check("only its lower bit known stays", -1, [](Maker& m) { return of_offset(m, m.value(Add, {m.value(Shl, {Unknown, C3}), C4})); });
    check("a loop's counter stays", -1, [](Maker& m) {
        m.op(Store, {Var, C0});
        const uint32_t i = m.value(Load, {Var});
        m.op(Store, {Var, m.value(Add, {i, C5})});
        return m.value(And, {i, C3});
    });
    check("two stores that differ stay", -1, [](Maker& m) {
        m.op(Store, {Var, C16}), m.op(Store, {Var, C4});
        return of_offset(m, m.value(Load, {Var}));
    });
    check("a select of two that differ stays", -1, [](Maker& m) { return of_offset(m, m.value(Select, {Unknown, C4, C16})); });
    check("a variable written elsewhere stays", -1, [](Maker& m) {
        m.op(Store, {Var, C16});
        m.op(57, {Void, m.next++, Main, Var});  // its address passed to a function
        return of_offset(m, m.value(Load, {Var}));
    });
    check("a variable with an initial value stays", -1, [](Maker& m) {
        m.op(Store, {Var, C16});
        return of_offset(m, m.value(Load, {Var}));
    }, true);
    check("out of range stays", -1, [](Maker& m) { return m.value(Add, {C4, C1}); });
    std::printf("%d failed\n", failures);
    return failures != 0;
}
