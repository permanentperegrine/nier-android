// Shared by the passes of frame generation (runtime/src/nvn/nvn_framegen.h). A place is a uv of the picture, 0..1. A movement is
// how far something goes from the picture before to this one, in texels of the quarter-size pictures (4 pixels of the screen's).
layout(set = 0, binding = 0) uniform highp sampler2D t0;
layout(set = 0, binding = 1) uniform highp sampler2D t1;
layout(set = 0, binding = 2) uniform highp sampler2D t2;
layout(set = 0, binding = 3) uniform highp sampler2D t3;
layout(set = 0, binding = 4) uniform highp sampler2D t4;
layout(set = 0, binding = 5) uniform highp sampler2D t5;
layout(push_constant) uniform P {
    highp vec4 size;   // xy: 1 / the target's size; zw: 1 / the quarter-size pictures' size
    highp vec4 how;    // x: when the new picture is, 0 at the one before and 1 at this one; the rest: each shader's own
    highp vec4 more;
} p;
