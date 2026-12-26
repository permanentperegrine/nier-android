#version 450
#extension GL_GOOGLE_include_directive : require
// FSR 1's RCAS (robust contrast adaptive sharpening) after AMD FidelityFX FSR 1.0 (MIT): one source texel per pixel.
#include "common.glsl"

H3 texel(ivec2 at) { return clamp(H3(texelFetch(src, clamp(at, ivec2(p.rect.xy), ivec2(p.rect.zw)), 0).rgb), H3(0.0), H3(1.0)); }

void main() {
    ivec2 at = ivec2(floor(gl_FragCoord.xy * p.map.xy + p.map.zw + 0.5));
    H3 b = texel(at + ivec2(0, -1)), d = texel(at + ivec2(-1, 0)), e = texel(at), f = texel(at + ivec2(1, 0)), h = texel(at + ivec2(0, 1));
    H3 low = min(min(b, d), min(f, h)), high = max(max(b, d), max(f, h));
    H3 to_black = min(low, e) / max(H(4.0) * high, H3(1.0 / 1024.0));
    H3 to_white = (H(1.0) - max(high, e)) / max(H(4.0) - H(4.0) * low, H3(1.0 / 1024.0));
    H3 most = min(to_black, to_white);  // how much may be taken without leaving 0..1
    H lobe = -min(min(most.r, min(most.g, most.b)), H(0.1875)) * H(p.size.z);
    color = vec4(((b + d + f + h) * lobe + e) / (H(4.0) * lobe + H(1.0)), 1.0);
}
