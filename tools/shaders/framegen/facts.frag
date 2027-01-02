#version 450
#extension GL_GOOGLE_include_directive : require
// Of each 4x4 pixels: how bright the scene is there (t1, scene.frag's), and whether something was drawn over it since (t0 is the
// finished picture): the interface.
#include "common.glsl"
#include "small.glsl"
layout(location = 0) out vec4 color;
void main() {
    vec3 done = small(t0, gl_FragCoord.xy * p.size.xy, 1.0 / vec2(textureSize(t0, 0)));
    vec3 scene = texelFetch(t1, ivec2(gl_FragCoord.xy), 0).rgb, off = abs(done - scene);
    color = vec4(sqrt(dot(scene, vec3(0.299, 0.587, 0.114))), step(2.0 / 1023.0, max(off.r, max(off.g, off.b))), 0.0, 1.0);
}
