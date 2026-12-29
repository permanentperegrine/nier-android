// A quarter of the size: the mean of 4x4 texels. The same for the scene and the finished picture, so where nothing was drawn
// over the scene both come out equal.
vec3 small(highp sampler2D from, highp vec2 at, highp vec2 texel) {
    return 0.25 * (texture(from, at + texel * vec2(-1.0, -1.0)).rgb + texture(from, at + texel * vec2(1.0, -1.0)).rgb +
                   texture(from, at + texel * vec2(-1.0, 1.0)).rgb + texture(from, at + texel * vec2(1.0, 1.0)).rgb);
}
