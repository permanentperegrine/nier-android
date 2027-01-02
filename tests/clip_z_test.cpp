// When the vertex shaders map clip z themselves (runtime/src/nvn/nvn_spirv_clip.cpp): asked for, or a driver without
// VK_EXT_depth_clip_control, and only in NVN's depth mode 0. With a path, writes the changed module there, for spirv-val.
//   c++ -std=c++20 -I runtime/src -I runtime/src/nvn -I <Vulkan headers> tests/clip_z_test.cpp runtime/src/nvn/nvn_spirv_clip.cpp -o /tmp/clip && /tmp/clip
#include <cstdio>
#include <vector>

#include "nvn_pipeline.h"

static bool g_extension = true, g_minus_one = true;
namespace nx {
void log(const char*, ...) {}
}  // namespace nx
namespace nx::nvn {
bool vk_depth_clip_control() { return g_extension; }
bool clip_z_minus_one() { return g_minus_one; }
}  // namespace nx::nvn

int main(int argc, char** argv) {
    auto op = [](uint32_t code, uint32_t words) { return words << 16 | code; };
    // void main() { gl_Position = vec4(1); }
    const std::vector<uint32_t> plain = {
        0x07230203, 0x00010000, 0, 11, 0,
        op(17, 2), 1, op(14, 3), 0, 1, op(15, 6), 0, 9, 0x6e69616d, 0, 8,  // Shader; Logical GLSL450; Vertex %9 "main" %8
        op(71, 4), 8, 11, 0,                                              // %8 BuiltIn Position
        op(19, 2), 1, op(33, 3), 2, 1, op(22, 3), 3, 32, op(23, 4), 4, 3, 4,
        op(43, 4), 3, 5, 0x3f800000, op(44, 7), 4, 6, 5, 5, 5, 5, op(32, 4), 7, 3, 4, op(59, 4), 7, 8, 3,
        op(54, 5), 1, 9, 0, 2, op(248, 2), 10, op(62, 3), 8, 6, op(253, 1), op(56, 1)};
    nx::nvn::ShaderInfo info{};
    int failed = 0;
    auto check = [&](bool extension, bool minus_one, bool mapped, const char* what) {
        g_extension = extension, g_minus_one = minus_one;
        std::vector<uint32_t> code = plain;
        nx::nvn::clip_z_module(&info, code);
        const bool ok = (code != plain) == mapped;
        std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
        failed += !ok;
        if (mapped && argc > 1)
            if (FILE* f = std::fopen(argv[1], "wb")) std::fwrite(code.data(), 4, code.size(), f), std::fclose(f);
    };
    check(true, true, false, "the driver maps z: the shader stays");
    check(false, true, true, "no extension, clip z -w..w: the shader maps it");
    check(false, false, false, "no extension, clip z already 0..w: the shader stays");
    return failed != 0;
}
