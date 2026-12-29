// How badly the pictures agree if what is at a place of this picture (t0) was `d` before it in the one before (t1), both at the same
// reduced size. Matched from a picture in between, both sides of a small thing would be the plain wall behind it, which fits, and
// the thing would be lost. This picture's side is the same for every movement tried: read once (differs_at).
#ifndef TAPS
#define TAPS 9
#endif
#if TAPS == 13
const vec2 kTap[13] = vec2[](vec2(-2, -2), vec2(0, -2), vec2(2, -2), vec2(-1, -1), vec2(1, -1), vec2(-2, 0), vec2(0, 0), vec2(2, 0),
                             vec2(-1, 1), vec2(1, 1), vec2(-2, 2), vec2(0, 2), vec2(2, 2));
#elif TAPS == 9
const vec2 kTap[9] = vec2[](vec2(-1, -1), vec2(0, -1), vec2(1, -1), vec2(-1, 0), vec2(0, 0), vec2(1, 0), vec2(-1, 1), vec2(0, 1), vec2(1, 1));
#else
const vec2 kTap[5] = vec2[](vec2(0, -1), vec2(-1, 0), vec2(0, 0), vec2(1, 0), vec2(0, 1));
#endif
mediump float g_is[TAPS];
highp vec2 g_at, g_texel;
void differs_at(highp vec2 at, highp vec2 texel) {
    g_at = at, g_texel = texel;
    for (int k = 0; k < TAPS; k++) g_is[k] = textureLod(t0, at + kTap[k] * texel, 0.0).r;
}
highp float differs(highp vec2 d) {
    highp vec2 was = g_at - d * p.size.zw;
    mediump float sum = 0.0;
    for (int k = 0; k < TAPS; k++) sum += abs(g_is[k] - textureLod(t1, was + kTap[k] * g_texel, 0.0).r);
    // Out of the picture there is nothing to compare: the edge's texels would agree with themselves.
    highp vec2 beyond = max(max(-was, was - 1.0), 0.0);
    return sum / float(TAPS) + 0.5 * (beyond.x + beyond.y);
}
