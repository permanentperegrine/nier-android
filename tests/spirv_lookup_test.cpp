// runtime/src/nvn/nvn_spirv_lookup.cpp on small modules made here: what is always the same component is written as a
// constant, and nothing else is touched. Then share_rows: fewer reads of the same places.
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

// share_rows: a module with some reads of (row, component). `rows`: the vec4 reads that are left in the end, 0: no change.
// Each float has to come from the row and component it came from before, whatever Unknown is.
struct Reads {
    std::vector<std::pair<uint32_t, uint32_t>> at;  // row id, component id
};
constexpr uint32_t kFirstRead = 200;  // their ids

uint32_t run(const Words& w, uint32_t id, uint32_t unknown);  // the integer `id`, in code without a loop

uint32_t place(const Words& w, uint32_t read, uint32_t unknown) {  // of a float: row * 4 + component
    for (size_t i = 5; i < w.size(); i += w[i] >> 16) {
        const uint32_t o = w[i] & 0xffff;
        if (o != Load && o != 81) continue;
        if (w[i + 2] != read) continue;
        uint32_t from = w[i + 3], component = 0;
        const bool whole = o == 81;
        if (whole) component = w[i + 4];
        for (size_t j = 5; whole && j < i; j += w[j] >> 16)
            if ((w[j] & 0xffff) == Load && w[j + 2] == from) { from = w[j + 3]; break; }
        for (size_t j = 5; j < i; j += w[j] >> 16)
            if ((w[j] & 0xffff) == 65 && w[j + 2] == from)
                return run(w, w[j + 5], unknown) * 4 + (whole ? component : run(w, w[j + 6], unknown));
    }
    return ~0u;
}

uint32_t run(const Words& w, uint32_t id, uint32_t unknown) {
    if (id == Unknown) return unknown;
    for (size_t i = 5; i < w.size(); i += w[i] >> 16) {
        const uint32_t o = w[i] & 0xffff;
        if (o != 43 && o != Load && !(o >= Add && o <= And)) continue;
        if (w[i + 2] != id) continue;
        if (o == 43) return w[i + 3];
        if (o == Load) {  // the last store before it
            uint32_t v = 0;
            for (size_t j = 5; j < i; j += w[j] >> 16)
                if ((w[j] & 0xffff) == Store && w[j + 1] == w[i + 3]) v = w[j + 2];
            return run(w, v, unknown);
        }
        const uint32_t a = run(w, w[i + 3], unknown), b = run(w, w[i + 4], unknown);
        switch (o) {
            case Add: return a + b;
            case Mul: return a * b;
            case Shr: return a >> b;
            case Shl: return a << b;
            case And: return a & b;
        }
    }
    return ~0u;
}

void check_rows(const char* name, int rows, const std::function<Reads(Maker&)>& make) {
    Maker m;
    m.op(20, {Bool}), m.op(19, {Void}), m.op(33, {FnType, Void}), m.op(22, {Float, 32}), m.op(21, {Int, 32, 1});
    const uint32_t ids[] = {C0, C1, C2, C3, C4, C5, C16, C24, C48, C4096}, values[] = {0, 1, 2, 3, 4, 5, 16, 24, 48, 4096};
    for (int k = 0; k < 10; k++) m.op(43, {Int, ids[k], values[k]});
    m.op(23, {Vec4, Float, 4}), m.op(28, {Arr, Vec4, C4096}), m.op(30, {Struct, Arr});
    m.op(32, {PtrStruct, 2, Struct}), m.op(32, {PtrFloat, 2, Float}), m.op(32, {PtrInt, 7, Int}), m.op(59, {PtrStruct, Ubo, 2});
    m.op(54, {Void, Main, 0, FnType}), m.op(248, {Label});
    m.op(59, {PtrInt, Var, 7});
    m.op(400, {Int, Unknown, C5});
    const Reads reads = make(m);
    m.op(253, {}), m.op(56, {});
    m.w[3] = kFirstRead + 20;
    Words out;
    const uint32_t n = nx::nvn::share_rows(m.w, out);
    bool ok = rows ? n == reads.at.size() : !n && out.empty();
    if (ok && rows) {
        int loads = 0;
        for (size_t i = 5; i < out.size(); i += out[i] >> 16) loads += (out[i] & 0xffff) == Load && out[i + 1] == Vec4;
        ok = loads == rows;
        for (uint32_t k = 0; k < reads.at.size(); k++)
            for (const uint32_t u : {0u, 1u, 2u, 3u, 7u, 100u, 12345u, 0x0fffffffu, 0xffffffffu, 0x80000003u})
                ok &= place(m.w, kFirstRead + k, u) == place(out, kFirstRead + k, u) && place(out, kFirstRead + k, u) != ~0u;
    }
    if (!ok) failures++;
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", name);
}

// The float `component` (constant id) of `row`, read right here.
void read(Maker& m, Reads& r, uint32_t row, uint32_t component) {
    const uint32_t chain = m.next++;
    m.op(65, {PtrFloat, chain, Ubo, C0, row, component});
    m.op(Load, {Float, uint32_t(kFirstRead + r.at.size()), chain});
    r.at.push_back({row, component});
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

    // As the translator writes a row's second and third float: ((offset >> 2) + 1) >> 2.
    const auto later = [](Maker& m, uint32_t offset, uint32_t add) {
        return m.value(Shr, {m.value(Add, {m.value(Shr, {offset, C2}), add}), C2});
    };
    check_rows("three floats of one row", 1, [&](Maker& m) {
        Reads r;
        const uint32_t offset = m.value(Add, {m.value(Shl, {Unknown, C5}), C16});
        read(m, r, m.value(Shr, {offset, C4}), C0), read(m, r, later(m, offset, C1), C1), read(m, r, later(m, offset, C2), C2);
        return r;
    });
    check_rows("the next row", 2, [&](Maker& m) {
        Reads r;
        const uint32_t dword = m.value(Shr, {m.value(Shl, {Unknown, C5}), C2});
        const uint32_t adds[] = {C3, C4, C5}, components[] = {C3, C0, C1};
        for (int k = 0; k < 3; k++) read(m, r, m.value(Shr, {m.value(Add, {dword, adds[k]}), C2}), components[k]);
        return r;
    });
    check_rows("low bits not known: a carry may come up", 2, [&](Maker& m) {
        Reads r;
        read(m, r, later(m, Unknown, C1), C1), read(m, r, later(m, Unknown, C2), C2);
        return r;
    });
    check_rows("low bits that do carry", 2, [&](Maker& m) {
        Reads r;
        const uint32_t offset = m.value(Add, {m.value(Shl, {Unknown, C4}), C24});  // its third float
        read(m, r, later(m, offset, C1), C3), read(m, r, later(m, offset, C2), C0);
        return r;
    });
    check_rows("through a variable", 1, [&](Maker& m) {
        Reads r;
        const uint32_t offset = m.value(Shl, {Unknown, C4});
        m.op(Store, {Var, offset});
        read(m, r, m.value(Shr, {offset, C4}), C0), read(m, r, later(m, m.value(Load, {Var}), C1), C1);
        return r;
    });
    check_rows("a variable with two stores", 2, [&](Maker& m) {
        Reads r;
        m.op(Store, {Var, m.value(Shl, {Unknown, C4})});
        read(m, r, m.value(Shr, {m.value(Load, {Var}), C4}), C0);
        m.op(Store, {Var, m.value(Shl, {Unknown, C5})});
        read(m, r, m.value(Shr, {m.value(Load, {Var}), C4}), C0);
        return r;
    });
    check_rows("a load before the variable's only store", 1, [&](Maker& m) {
        Reads r;
        const uint32_t early = m.value(Load, {Var});
        m.op(Store, {Var, C16});
        read(m, r, m.value(Shr, {early, C4}), C0);
        return r;
    });
    check_rows("the same row in the next block", 2, [&](Maker& m) {
        Reads r;
        const uint32_t row = m.value(Shr, {m.value(Shl, {Unknown, C5}), C4}), label = m.next++;
        read(m, r, row, C0), m.op(249, {label}), m.op(248, {label}), read(m, r, row, C1);
        return r;
    });
    check_rows("a constant row stays", 0, [&](Maker& m) {
        Reads r;
        read(m, r, C5, C0);
        return r;
    });
    check_rows("a component that is not constant stays", 0, [&](Maker& m) {
        Reads r;
        read(m, r, m.value(Shr, {Unknown, C4}), m.value(And, {Unknown, C3}));
        return r;
    });
    std::printf("%d failed\n", failures);
    return failures != 0;
}
