#version 450
#extension GL_GOOGLE_include_directive : require
// One pass instead of EASU and RCAS, after Qualcomm's Snapdragon Game Super Resolution 1 (sgsr1_shader_mobile.frag, BSD-3-Clause,
// THIRD_PARTY_NOTICES.md). A pixel is a linear sample; where green changes around it, the 12 texels nearby (three more gathers)
// say how much lighter or darker it ought to be, and all three channels are moved by that. It sharpens as it goes: p.size.z is
// how much, and no pixel leaves the range of the four texels around it by its green.
#include "common.glsl"

// The weights of four texels at (x, y) from the pixel, whose green is c above the mean, and their share of the sum.
void add(inout H2 sum, H4 x, H4 y, H4 c, H spread) {
    H4 d = (x * x + y * y) * H(0.55) + clamp(abs(c) * spread, H4(0.0), H4(1.0));
    H4 a = d - H(4.0), b = d * a - a;
    H4 w = b * a * a;
    sum += H2(dot(w, H4(1.0)), dot(w, c));
}

void main() {
    highp vec2 pos = gl_FragCoord.xy * p.map.xy + p.map.zw;
    H3 rgb = min(H3(textureLod(src, (clamp(pos, p.rect.xy, p.rect.zw) + 0.5) * p.size.xy, 0.0).rgb), H3(1.0));
    color = vec4(rgb, 1.0);
    highp vec2 at = floor(pos);
    // At the picture's border texels beyond it would count, and those are left over from other frames.
    if (any(lessThan(at, p.rect.xy + 1.0)) || any(greaterThan(at, p.rect.zw - 2.0))) return;
    //     u v          a gather's x y z w: lower left, lower right, upper right, upper left
    //   l.w l.z r.w r.z
    //   l.x l.y r.x r.y
    //     s t
    H4 l = min(H4(textureGather(src, (at + vec2(0.0, 1.0)) * p.size.xy, 1)), H4(1.0));
    if (abs(l.z - l.y) + abs(rgb.g - l.y) + abs(rgb.g - l.z) <= H(8.0 / 255.0)) return;
    H4 r = min(H4(textureGather(src, (at + vec2(2.0, 1.0)) * p.size.xy, 1)), H4(1.0));
    H4 e = H4(textureGather(src, at * p.size.xy + vec2(p.size.x, 0.0), 1).wz, textureGather(src, (at + vec2(1.0, 2.0)) * p.size.xy, 1).xy);
    e = min(e, H4(1.0));  // u v s t
    H mean = (l.y + l.z + r.x + r.w) * H(0.25);
    l -= mean, r -= mean, e -= mean;
    H4 most = abs(l) + abs(r) + abs(e);
    H spread = H(2.181818) / max(most.x + most.y + most.z + most.w, H(1.0 / 1024.0));
    H2 q = H2(pos - at), sum = H2(0.0);
    add(sum, q.x - H4(0, 1, 0, 1), q.y - H4(-1, -1, 2, 2), e, spread);
    add(sum, q.x - H4(-1, 0, 0, -1), q.y - H4(1, 1, 0, 0), l, spread);
    add(sum, q.x - H4(1, 2, 2, 1), q.y - H4(1, 1, 0, 0), r, spread);
    H low = min(min(l.y, l.z), min(r.x, r.w)), high = max(max(l.y, l.z), max(r.x, r.w));
    H to = clamp(H(p.size.z) * sum.y / sum.x, low, high) - (rgb.g - mean);
    color.rgb = clamp(rgb + clamp(to, H(-23.0 / 255.0), H(23.0 / 255.0)), H3(0.0), H3(1.0));
}
