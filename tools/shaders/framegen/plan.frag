#version 450
#extension GL_GOOGLE_include_directive : require
// What between.frag needs for each place, so that most of the screen's pixels take one look at it: the movement (t0), z: 1 where a
// closer look is due (two movements meet, the interface is near, or it comes from outside the picture), w: 1 for a cut.
#include "common.glsl"
layout(location = 0) out vec4 color;
void main() {
    ivec2 last = textureSize(t0, 0) - 1, c = ivec2(gl_FragCoord.xy);
    vec2 at = gl_FragCoord.xy * p.size.xy, d = texelFetch(t0, c, 0).xy, low = d, high = d;
    for (int k = 0; k < 9; k++) {
        vec2 v = texelFetch(t0, clamp(c + ivec2(k % 3 - 1, k / 3 - 1), ivec2(0), last), 0).xy;
        low = min(low, v), high = max(high, v);
    }
    vec2 from = at - p.how.x * d * p.size.zw, to = at + (1.0 - p.how.x) * d * p.size.zw, whole = texelFetch(t3, ivec2(0), 0).xy;
    // t1, t2: of this picture and the one before, the interface at the same size as t0. All around, for the pixels between places.
    float over = 0.0;
    for (int k = 0; k < 4; k++) {
        vec2 o = vec2(k % 2 == 0 ? -1.0 : 1.0, k < 2 ? -1.0 : 1.0) * p.size.xy;
        over += textureLod(t1, at + o, 0.0).g + textureLod(t1, to + o, 0.0).g + textureLod(t2, from + o, 0.0).g;
    }
    vec2 edge = 1.5 * p.size.xy;
    bool out_of = any(lessThan(min(from, to), edge)) || any(greaterThan(max(from, to), 1.0 - edge));
    bool look = max(high.x - low.x, high.y - low.y) > p.how.z || (over > 0.0 && whole.y <= 0.8) || out_of;
    color = vec4(d, look ? 1.0 : 0.0, whole.x > p.how.y ? 1.0 : 0.0);
}
