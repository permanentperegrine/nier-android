#version 450
#extension GL_GOOGLE_include_directive : require
// FSR 1's EASU (edge adaptive spatial upsampling) after AMD FidelityFX FSR 1.0 (MIT), for a phone's GPU:
// - edges are looked for in green alone, four gathers for the 12 texels around the pixel;
// - where those hardly differ (sky, fog, walls) the pixel is a plain bilinear sample;
// - only at the others red and blue are gathered too, and the 12 weights are worked out four at a time.
// Values are cut to 0..1 first, as the target would.
#include "common.glsl"

H4 weights(H4 x, H4 y, H2 dir, H2 len, H lob, H clp) {
    H4 u = (x * dir.x + y * dir.y) * len.x, v = (y * dir.x - x * dir.y) * len.y;
    H4 d2 = min(u * u + v * v, H4(clp));
    H4 b = H(0.4) * d2 - H(1.0), a = lob * d2 - H(1.0);
    b *= b, a *= a;
    return (H(1.5625) * b - H(0.5625)) * a;
}

// One of the four texels in the middle, c, with its neighbours: which way the picture changes there and how much like an edge.
void look(inout H2 dir, inout H len, H w, H up, H left, H c, H right, H down) {
    H2 d = H2(right - left, down - up);
    H2 most = H2(max(abs(right - c), abs(c - left)), max(abs(down - c), abs(c - up)));
    H2 e = clamp(abs(d) / max(most, H2(1.0 / 1024.0)), H2(0.0), H2(1.0));
    dir += d * w;
    len += dot(e, e) * w;
}

void main() {
    highp vec2 pos = gl_FragCoord.xy * p.map.xy + p.map.zw;
    highp vec2 at = floor(pos);
    // At the picture's border texels beyond it would count, and those are left over from other frames.
    bool inside = all(greaterThanEqual(at, p.rect.xy + 1.0)) && all(lessThanEqual(at, p.rect.zw - 2.0));
    //   b c        q0: . b  q1: c .
    // e f g h          e f      g h
    // i j k l      q2: i j  q3: k l
    //   n o            . n      o .     a gather's x y z w: lower left, lower right, upper right, upper left
    highp vec2 u0 = at * p.size.xy, u3 = (at + 2.0) * p.size.xy;
    if (inside) {
        H4 g0 = min(H4(textureGather(src, u0, 1)), H4(1.0)), g1 = min(H4(textureGather(src, vec2(u3.x, u0.y), 1)), H4(1.0));
        H4 g2 = min(H4(textureGather(src, vec2(u0.x, u3.y), 1)), H4(1.0)), g3 = min(H4(textureGather(src, u3, 1)), H4(1.0));
        H3 lo3 = min(min(g0.xyz, g1.xyw), min(g2.yzw, g3.xzw)), hi3 = max(max(g0.xyz, g1.xyw), max(g2.yzw, g3.xzw));
        if (max(hi3.x, max(hi3.y, hi3.z)) - min(lo3.x, min(lo3.y, lo3.z)) > H(0.03)) {
            H2 pp = H2(pos - at);
            H2 dir = H2(0.0);
            H len = H(0.0);
            H2 qq = H(1.0) - pp;
            look(dir, len, qq.x * qq.y, g0.z, g0.x, g0.y, g1.x, g2.z);  // f
            look(dir, len, pp.x * qq.y, g1.w, g0.y, g1.x, g1.y, g3.w);  // g
            look(dir, len, qq.x * pp.y, g0.y, g2.w, g2.z, g3.w, g2.y);  // j
            look(dir, len, pp.x * pp.y, g1.x, g2.z, g3.w, g3.z, g3.x);  // k
            H l2 = dot(dir, dir);
            dir = l2 < H(1.0 / 32768.0) ? H2(1.0, 0.0) : dir * inversesqrt(max(l2, H(1.0 / 32768.0)));
            len = H(0.5) * len;
            len *= len;
            H stretch = H(1.0) / max(abs(dir.x), abs(dir.y));
            H2 len2 = H2(H(1.0) + (stretch - H(1.0)) * len, H(1.0) - H(0.5) * len);
            H lob = H(0.5) - H(0.29) * len, clp = H(1.0) / lob;
            H4 w0 = weights(H4(-1, 0, 0, -1) - pp.x, H4(0, 0, -1, -1) - pp.y, dir, len2, lob, clp) * H4(1, 1, 1, 0);
            H4 w1 = weights(H4(1, 2, 2, 1) - pp.x, H4(0, 0, -1, -1) - pp.y, dir, len2, lob, clp) * H4(1, 1, 0, 1);
            H4 w2 = weights(H4(-1, 0, 0, -1) - pp.x, H4(2, 2, 1, 1) - pp.y, dir, len2, lob, clp) * H4(0, 1, 1, 1);
            H4 w3 = weights(H4(1, 2, 2, 1) - pp.x, H4(2, 2, 1, 1) - pp.y, dir, len2, lob, clp) * H4(1, 0, 1, 1);
            H4 r0 = min(H4(textureGather(src, u0, 0)), H4(1.0)), r1 = min(H4(textureGather(src, vec2(u3.x, u0.y), 0)), H4(1.0));
            H4 r2 = min(H4(textureGather(src, vec2(u0.x, u3.y), 0)), H4(1.0)), r3 = min(H4(textureGather(src, u3, 0)), H4(1.0));
            H4 b0 = min(H4(textureGather(src, u0, 2)), H4(1.0)), b1 = min(H4(textureGather(src, vec2(u3.x, u0.y), 2)), H4(1.0));
            H4 b2 = min(H4(textureGather(src, vec2(u0.x, u3.y), 2)), H4(1.0)), b3 = min(H4(textureGather(src, u3, 2)), H4(1.0));
            H3 sum = H3(dot(r0, w0) + dot(r1, w1) + dot(r2, w2) + dot(r3, w3), dot(g0, w0) + dot(g1, w1) + dot(g2, w2) + dot(g3, w3),
                        dot(b0, w0) + dot(b1, w1) + dot(b2, w2) + dot(b3, w3));
            H4 one = H4(1.0);
            sum /= dot(w0, one) + dot(w1, one) + dot(w2, one) + dot(w3, one);
            H3 f = H3(r0.y, g0.y, b0.y), g = H3(r1.x, g1.x, b1.x), j = H3(r2.z, g2.z, b2.z), k = H3(r3.w, g3.w, b3.w);
            color = vec4(clamp(sum, min(min(f, g), min(j, k)), max(max(f, g), max(j, k))), 1.0);
            return;
        }
    }
    color = vec4(textureLod(src, (clamp(pos, p.rect.xy, p.rect.zw) + 0.5) * p.size.xy, 0.0).rgb, 1.0);
}
