// runtime/src/nvn/nvn_spirv_loops.cpp on a module read from a file: writes the changed one, for spirv-val.
//   spirv_loops_test <in.spv> <out.spv> <limit> -> prints the loops changed
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "nvn_spirv_loops.h"

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    std::vector<uint32_t> in(1 << 20), out;
    FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 2;
    in.resize(std::fread(in.data(), 4, in.size(), f));
    std::fclose(f);
    const uint32_t n = nx::nvn::limit_loops(in, uint32_t(std::atoi(argv[3])), out);
    std::printf("%u\n", n);
    if (n && (f = std::fopen(argv[2], "wb"))) std::fwrite(out.data(), 4, out.size(), f), std::fclose(f);
    return 0;
}
