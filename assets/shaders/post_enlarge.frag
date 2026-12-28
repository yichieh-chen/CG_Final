// Enlarges the finished picture to the size of the window: a bicubic filter (Catmull-Rom), which keeps ink lines
// crisp where the plain one of the sampler blurs them. It overshoots beside hard edges, so the result stays
// between the darkest and the brightest of the four nearest pixels: no light seams along the ink.
#include "dither.glsl"

in vec2 vUv;
out vec4 oColor;

uniform sampler2D uPicture;

void main()
{
    vec2 size = vec2(textureSize(uPicture, 0));
    vec2 at = vUv * size;
    vec2 center = floor(at - 0.5) + 0.5;
    vec2 f = at - center;

    // Weights of four pixels along each axis. The two in the middle are read together: the sampler mixes them.
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 first = (center - 1.0) / size;
    vec2 middle = (center + w2 / w12) / size;
    vec2 last = (center + 2.0) / size;

    // Without the four corners, whose weights are tiny.
    vec4 sum = vec4(texture(uPicture, middle).rgb, 1.0) * w12.x * w12.y;
    sum += vec4(texture(uPicture, vec2(first.x, middle.y)).rgb, 1.0) * w0.x * w12.y;
    sum += vec4(texture(uPicture, vec2(last.x, middle.y)).rgb, 1.0) * w3.x * w12.y;
    sum += vec4(texture(uPicture, vec2(middle.x, first.y)).rgb, 1.0) * w12.x * w0.y;
    sum += vec4(texture(uPicture, vec2(middle.x, last.y)).rgb, 1.0) * w12.x * w3.y;

    vec2 between = (center + 0.5) / size;
    vec4 r = textureGather(uPicture, between, 0);
    vec4 g = textureGather(uPicture, between, 1);
    vec4 b = textureGather(uPicture, between, 2);
    vec3 lowest = vec3(min(min(r.x, r.y), min(r.z, r.w)), min(min(g.x, g.y), min(g.z, g.w)), min(min(b.x, b.y), min(b.z, b.w)));
    vec3 highest = vec3(max(max(r.x, r.y), max(r.z, r.w)), max(max(g.x, g.y), max(g.z, g.w)), max(max(b.x, b.y), max(b.z, b.w)));
    oColor = vec4(dither(clamp(sum.rgb / sum.a, lowest, highest)), 1.0);
}
