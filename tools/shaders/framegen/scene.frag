#version 450
#extension GL_GOOGLE_include_directive : require
// The window texture with only the 3D scene in it, before the interface is drawn: t0 -> a quarter of its size.
#include "common.glsl"
#include "small.glsl"
layout(location = 0) out vec4 color;
void main() { color = vec4(small(t0, gl_FragCoord.xy * p.size.xy, 1.0 / vec2(textureSize(t0, 0))), 1.0); }
