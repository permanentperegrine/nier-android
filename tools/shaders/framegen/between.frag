#version 450
#extension GL_GOOGLE_include_directive : require
// The picture in between, at the screen's full size: each pixel from where it was (t1) and where it is (t0), by its movement (t2).
// Where the interface is (t3, and t4 for the picture before) this picture is taken as it is.
#include "common.glsl"
layout(location = 0) out vec4 color;
vec2 at;
mediump vec3 was, is;
vec2 from, to;
float apart(vec2 d) {
    from = at - p.how.x * d * p.size.zw, to = at + (1.0 - p.how.x) * d * p.size.zw;
    was = textureLod(t1, from, 0.0).rgb, is = textureLod(t0, to, 0.0).rgb;
    mediump vec3 e = abs(was - is);
    return e.r + e.g + e.b;
}
bool inside(vec2 u) { return all(greaterThanEqual(u, vec2(0.0))) && all(lessThanEqual(u, vec2(1.0))); }
void main() {
    at = gl_FragCoord.xy * p.size.xy;
    vec4 plan = textureLod(t2, at, 0.0);  // plan.frag
    if (plan.w > 0.5) {
        color = vec4(textureLod(t0, at, 0.0).rgb, 1.0);
        return;
    }
    if (plan.z == 0.0) {  // nearly all of the picture
        apart(plan.xy);
        color = vec4(mix(was, is, p.how.x), 1.0);
        return;
    }
    bool covered = texelFetch(t5, ivec2(0), 0).y > 0.8;  // all of it: an effect over the whole picture, not the interface
    if (!covered && textureLod(t3, at, 0.0).g > 0.01) {
        color = vec4(textureLod(t0, at, 0.0).rgb, 1.0);
        return;
    }
    vec2 size = vec2(textureSize(t2, 0)), g = at * size - 0.5;
    ivec2 last = ivec2(size) - 1, c = ivec2(floor(g));
    vec2 a = texelFetch(t2, clamp(c, ivec2(0), last), 0).xy, b = texelFetch(t2, clamp(c + ivec2(1, 0), ivec2(0), last), 0).xy;
    vec2 e = texelFetch(t2, clamp(c + ivec2(0, 1), ivec2(0), last), 0).xy, f = texelFetch(t2, clamp(c + ivec2(1, 1), ivec2(0), last), 0).xy;
    vec2 low = min(min(a, b), min(e, f)), high = max(max(a, b), max(e, f)), w = g - vec2(c);
    vec2 d = mix(mix(a, b, w.x), mix(e, f, w.x), w.y);
    if (max(high.x - low.x, high.y - low.y) > p.how.z) {  // two movements meet here: the one that fits this pixel
        float ea = apart(a), eb = apart(b), ee = apart(e), ef = apart(f), ed = apart(d) + 0.02;
        if (ea < ed) d = a, ed = ea;
        if (eb < ed) d = b, ed = eb;
        if (ee < ed) d = e, ed = ee;
        if (ef < ed) d = f;
    }
    apart(d);
    // One of the two alone where the other is outside or has the interface there.
    bool ok0 = inside(from) && (covered || textureLod(t4, from, 0.0).g <= 0.01);
    bool ok1 = inside(to) && (covered || textureLod(t3, to, 0.0).g <= 0.01);
    mediump vec3 mixed = ok0 && ok1 ? mix(was, is, p.how.x) : ok0 ? was : ok1 ? is : textureLod(t0, at, 0.0).rgb;
    color = vec4(mixed, 1.0);
}
