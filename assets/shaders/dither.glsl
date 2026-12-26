// The window has 8 bits per colour, too few for the smooth gradients of the evening sky: they would show stripes.
// Noise of up to one step hides them. The sum of two random numbers spreads like a triangle: then the mean stays,
// and the grain is the same on every colour. The noise does not change with time, so a still picture stays still,
// and black and white stay pure. Only the last pass may add it: the anti-aliasing would take it for edges.
uniform bool uDither;

vec3 hash32(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yxz + 33.33);
    return fract((q.xxy + q.yzz) * q.zyx);
}

vec3 dither(vec3 color)
{
    if (!uDither)
        return color;
    vec3 noise = hash32(gl_FragCoord.xy) + hash32(gl_FragCoord.xy + 413.7) - 1.0;
    return color + noise * min(min(color, 1.0 - color), 1.0 / 255.0);
}
