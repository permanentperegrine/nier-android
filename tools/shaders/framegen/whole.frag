#version 450
#extension GL_GOOGLE_include_directive : require
// One texel for the whole picture: how badly the best movements fit (a cut to another place), and how much the interface covers.
#include "common.glsl"
layout(location = 0) out vec4 color;
void main() {
    ivec2 size = textureSize(t0, 0);
    float bad = 0.0, over = 0.0, n = 0.0;
    for (int y = 0; y < size.y; y += 2)
        for (int x = 0; x < size.x; x += 2) bad += texelFetch(t0, ivec2(x, y), 0).z, over += texelFetch(t1, ivec2(x, y), 0).g, n += 1.0;
    color = vec4(bad / n, over / n, 0.0, 1.0);
}
