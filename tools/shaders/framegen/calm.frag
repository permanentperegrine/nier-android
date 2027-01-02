#version 450
#extension GL_GOOGLE_include_directive : require
// The movement among a place and its neighbours that is nearest to all the others (their vector median): single wrong ones go,
// and the border between two movements stays sharp.
#include "common.glsl"
layout(location = 0) out vec4 color;
void main() {
    ivec2 last = textureSize(t0, 0) - 1, c = ivec2(gl_FragCoord.xy);
    vec4 v[9];
    for (int k = 0; k < 9; k++) v[k] = texelFetch(t0, clamp(c + ivec2(k % 3 - 1, k / 3 - 1), ivec2(0), last), 0);
    float least = 1e9;
    for (int k = 0; k < 9; k++) {
        float sum = 0.0;
        for (int j = 0; j < 9; j++) sum += distance(v[k].xy, v[j].xy);
        if (k == 4) sum *= 0.9;
        if (sum < least) least = sum, color = v[k];
    }
}
