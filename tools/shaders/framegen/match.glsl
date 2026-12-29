// How badly the pictures agree if what is at `at` in the picture at how.x (0: the one before, 1: this one) moves by `d`. Only 0 or
// 1 will do: matched from a picture in between, both sides of a small thing are the plain wall behind it, which fits, and the
// thing is lost. t0: this picture, t1: the one before, at the same reduced size.
highp float differs(highp vec2 at, highp vec2 d, highp vec2 texel, int reach) {
    highp vec2 was = at - p.how.x * d * p.size.zw, is = at + (1.0 - p.how.x) * d * p.size.zw;
    highp float sum = 0.0, n = 0.0;
    for (int y = -reach; y <= reach; y++)
        for (int x = -reach; x <= reach; x++) {
            if (reach > 1 && ((x + y) & 1) != 0) continue;
            highp vec2 o = vec2(x, y) * texel;
            sum += abs(textureLod(t0, is + o, 0.0).r - textureLod(t1, was + o, 0.0).r), n += 1.0;
        }
    // Out of the picture there is nothing to compare: the edge's texels would agree with themselves.
    highp vec2 out0 = max(max(-was, was - 1.0), 0.0), out1 = max(max(-is, is - 1.0), 0.0);
    return sum / n + 0.5 * (out0.x + out0.y + out1.x + out1.y);
}
