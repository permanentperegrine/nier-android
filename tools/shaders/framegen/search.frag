#version 450
#extension GL_GOOGLE_include_directive : require
// The first guess, on the smallest pictures: every movement of up to how.y of its texels, each more.x of the unit.
#include "common.glsl"
#define TAPS 13
#include "match.glsl"
layout(location = 0) out vec4 color;
void main() {
    vec2 at = gl_FragCoord.xy * p.size.xy;
    int most = int(p.how.y);
    differs_at(at, p.size.xy);
    vec2 best = vec2(0.0);
    float least = differs(best), found = least;
    for (int y = -most; y <= most; y++)
        for (int x = -most; x <= most; x++) {
            if (x == 0 && y == 0) continue;
            vec2 d = vec2(x, y) * p.more.x;
            float e = differs(d), c = e + p.how.z * length(vec2(x, y));
            if (c < least) least = c, best = d, found = e;
        }
    color = vec4(best, found, 1.0);
}
