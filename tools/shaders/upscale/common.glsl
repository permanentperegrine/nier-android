// Shared by easu.frag and rcas.frag. Half precision where the GPU has it (RelaxedPrecision); -DFP16 makes it 16 bits for
// certain, to see on a PC what those do to the picture.
#ifdef FP16
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
#define H float16_t
#define H2 f16vec2
#define H3 f16vec3
#define H4 f16vec4
#else
precision mediump float;
precision highp int;
#define H float
#define H2 vec2
#define H3 vec3
#define H4 vec4
#endif
layout(set = 0, binding = 0) uniform highp sampler2D src;
layout(push_constant) uniform P {
    highp vec4 map;   // gl_FragCoord.xy * map.xy + map.zw: the place in the source, in texels, 0 at the first one's middle
    highp vec4 rect;  // the first and the last texel of the source that belong to the picture
    highp vec4 size;  // xy: 1 / the source's size; z: rcas.frag's sharpness, exp2(-stops)
} p;
layout(location = 0) out vec4 color;
