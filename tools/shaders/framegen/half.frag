#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) out vec4 color;
void main() { color = vec4(texture(t0, gl_FragCoord.xy * p.size.xy).rg, 0.0, 1.0); }
