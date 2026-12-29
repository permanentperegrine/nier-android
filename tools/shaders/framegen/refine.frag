#version 450
#extension GL_GOOGLE_include_directive : require
// Better guesses on larger pictures: what the smaller ones found here and around (t2), what was found for the pictures before
// (t3), standing still; then steps around the best of them, from more.x down to more.y (more.z: not slantwise). The unit is the
// quarter-size texel.
#include "common.glsl"
#include "match.glsl"
layout(location = 0) out vec4 color;
vec2 at, texel, best, near;
float least, found;
int reach;
void attempt(vec2 d) {
    float e = differs(at, d, texel, reach), c = e + p.how.z * length(d - near);
    if (c < least) least = c, best = d, found = e;
}
void main() {
    at = gl_FragCoord.xy * p.size.xy;
    texel = 1.0 / vec2(textureSize(t0, 0));
    reach = int(p.how.y);
    ivec2 last = textureSize(t2, 0) - 1, c = min(ivec2(at * vec2(textureSize(t2, 0))), last);
    near = texelFetch(t2, c, 0).xy;
    least = 1e9;
    attempt(near);
    attempt(texelFetch(t2, clamp(c + ivec2(1, 0), ivec2(0), last), 0).xy);
    attempt(texelFetch(t2, clamp(c - ivec2(1, 0), ivec2(0), last), 0).xy);
    attempt(texelFetch(t2, clamp(c + ivec2(0, 1), ivec2(0), last), 0).xy);
    attempt(texelFetch(t2, clamp(c - ivec2(0, 1), ivec2(0), last), 0).xy);
    attempt(vec2(0.0));
    if (p.how.w > 0.0) attempt(texture(t3, at).xy);
    for (float s = p.more.x; s >= p.more.y; s *= 0.5) {
        vec2 from = best;
        attempt(from + vec2(s, 0.0));
        attempt(from - vec2(s, 0.0));
        attempt(from + vec2(0.0, s));
        attempt(from - vec2(0.0, s));
        if (p.more.z > 0.0) continue;
        attempt(from + vec2(s, s));
        attempt(from - vec2(s, s));
        attempt(from + vec2(s, -s));
        attempt(from + vec2(-s, s));
    }
    color = vec4(best, found, 1.0);
}
