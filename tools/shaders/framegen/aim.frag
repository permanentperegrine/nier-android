#version 450
#extension GL_GOOGLE_include_directive : require
// What was found is where the things of this picture came from (t2, and coarser in t3). Here it is turned into what passes each
// place of the picture in between: a movement d belongs to `at` if it is the one found at at + (1 - x) * d. More than one may:
// something in front of something else that moves otherwise. Then the one with more to see wins, so that things do not vanish
// into a plain background that would fit as well.
#include "common.glsl"
layout(location = 0) out vec4 color;
vec2 at;
float least = 1e9;
void attempt(vec2 d) {
    for (int k = 0; k < 1; k++) d = textureLod(t2, at + (1.0 - p.how.x) * d * p.size.zw, 0.0).xy;
    vec2 is = at + (1.0 - p.how.x) * d * p.size.zw, was = at - p.how.x * d * p.size.zw;
    float off = distance(textureLod(t2, is, 0.0).xy, d);
    float e = 0.0, low = 1e9, high = -1e9;
    for (int k = 0; k < 5; k++) {
        vec2 o = vec2(k == 1 ? 1.0 : k == 2 ? -1.0 : 0.0, k == 3 ? 1.0 : k == 4 ? -1.0 : 0.0) * p.size.zw;
        float i = textureLod(t0, is + o, 0.0).r;
        e += abs(i - textureLod(t1, was + o, 0.0).r) * 0.2;
        low = min(low, i), high = max(high, i);
    }
    vec2 beyond = max(max(-is, is - 1.0), 0.0) + max(max(-was, was - 1.0), 0.0);
    float c = e + p.how.y * min(off, 4.0) - p.how.z * min(high - low, 0.25) + beyond.x + beyond.y;
    if (c < least) least = c, color = vec4(d, e, 1.0);
}
void main() {
    at = gl_FragCoord.xy * p.size.xy;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            if (x * y == 0) attempt(textureLod(t2, at + vec2(x, y) * p.more.x * p.size.zw, 0.0).xy);
            if (x * y == 0) attempt(textureLod(t3, at + vec2(x, y) * p.more.y * p.size.zw, 0.0).xy);
        }
}
