// The colours of the vortex: a dark funnel in flat bands, arms of foam that run into it, and the light of the
// glowing heart in the middle. Needs style.glsl, whirlpool.glsl and uTime.

uniform float uWhirlpoolGlow; // of the heart, 0..1

// Size of a pixel along a horizontal vector. perPixel = how the place changes from one pixel to the next.
float pixelsAlong(vec2 direction, mat2 perPixel) { return length(direction * perPixel); }

// Value noise that the water carries along: faster near the middle, and inwards. Two copies take turns, so that
// neither is stretched for long. p in units of the rim.
float carriedNoise(vec2 p, float scale)
{
    float r = max(length(p), 0.05);
    float rate = 0.35 + 0.30 / (r + 0.15); // turns against the arms' phase: like the arms, clockwise from above
    float sum = 0.0;
    for (int i = 0; i < 2; ++i) {
        float clock = fract(0.22 * uWhirlpoolTurn + 0.5 * float(i));
        float back = 4.5 * (clock - 0.5);
        float a = rate * back;
        vec2 from = (1.0 + 0.16 * back) * mat2(cos(a), sin(a), -sin(a), cos(a)) * p;
        sum += (1.0 - abs(2.0 * clock - 1.0)) * valueNoise(scale * from + 17.0 * float(i));
    }
    return sum;
}

// color is that of the open sea. facing: how much the surface leans towards the light, as in water.frag.
vec3 whirlpoolColor(vec3 color, vec2 xz, mat2 perPixel, float lean)
{
    if (uWhirlpool.w == 0.0)
        return color;
    vec2 p = (xz - uWhirlpool.xy) / uWhirlpool.z;
    float r = length(p);
    if (r > 2.0)
        return color;
    perPixel /= uWhirlpool.z;
    vec2 outwards = p / max(r, 1e-3);
    float across = pixelsAlong(outwards, perPixel);
    float soft = 0.12 * (1.0 - uComic.x); // without bands every edge is a gradient

    float ragged = carriedNoise(p, 9.0) - 0.5;
    float fine = carriedNoise(p, 24.0) - 0.5;
    float opened = smoothstep(0.0, 0.25, uWhirlpool.w);

    // Tones that follow the arms down into the dark. Dots lead from each one to the next.
    float phase = whirlpoolPhase(p) + 1.7 * ragged + 0.5 * fine;
    float down = 1.0 - r + 0.05 * sin(phase - 0.9) + 0.05 * ragged;
    vec3 rimTone = byMood(vec3(0.165, 0.050, 0.275), vec3(0.120, 0.036, 0.240), vec3(0.074, 0.030, 0.165));
    vec3 deepTone = vec3(0.007, 0.0015, 0.020);
    vec3 funnel = rimTone;
    const vec3 EDGES = vec3(0.24, 0.46, 0.68);
    const vec3 TONES = vec3(0.42, 0.75, 1.0);
    float before = 0.02;
    for (int i = 0; i < 3; ++i) {
        vec3 tone = mix(rimTone, deepTone, TONES[i]);
        funnel = mix(funnel, tone, halftone(gl_FragCoord.xy, 7.0, uComic.y * 0.75 * smoothstep(before, EDGES[i], down)));
        funnel = mix(funnel, tone, smoothstep(-across - soft, across + soft, down - EDGES[i]));
        before = EDGES[i];
    }
    // One side of the funnel looks at the light.
    float bend = 0.12 + 0.6 * (1.0 - uComic.x);
    funnel *= mix(vec3(1.0), vec3(0.62, 0.56, 0.78), smoothstep(0.30 - bend, 0.30 + bend, lean));
    funnel += rimTone * vec3(0.55, 0.42, 0.40) * smoothstep(0.30 - bend, 0.30 + bend, -lean);

    // Arms: a seam of violet around cream foam, wide outside and tight at the throat.
    vec2 along = (WHIRL_PITCH * p + WHIRL_ARMS * vec2(-p.y, p.x)) / max(r * r, 1e-3);
    float pixel = 0.7 * pixelsAlong(along, perPixel) + 2.5 * soft;
    float wave = sin(phase);
    float turned = max(abs(cos(phase)), 0.25) * pixel; // how much the sine changes within a pixel
    float inner = smoothstep(0.10, 0.17, r);
    vec3 seam = byMood(vec3(0.420, 0.130, 0.400), vec3(0.300, 0.085, 0.350), vec3(0.185, 0.085, 0.330));
    funnel = mix(funnel, seam, inner * smoothstep(-turned, turned, wave - mix(0.42, 0.05, 1.0 - r)));
    float foam = inner * smoothstep(-turned, turned, wave - mix(0.80, 0.42, 1.0 - r));
    // Thin streaks race along between the arms, and outside the sea is already drawn towards the rim.
    float strand = 2.0 * phase + 9.0 * carriedNoise(p, 3.0);
    float drawn = smoothstep(0.42, 0.50, carriedNoise(p, 5.0) + 0.12 * (1.0 - r));
    float streak = drawn * smoothstep(-1.0, 1.0, (sin(strand) - 0.93) / max(3.0 * abs(cos(strand)) * pixel, 0.03));
    funnel = mix(funnel, mix(seam, FOAM_COLOR, 0.45), 0.8 * inner * streak);
    funnel = mix(funnel, FOAM_COLOR, foam);

    // The heart lights the middle: dots first, then flat, and the foam there turns to gold.
    float light = uWhirlpoolGlow * (1.0 - smoothstep(0.10, 0.80, r));
    float lit = max(halftone(gl_FragCoord.xy, 7.0, uComic.y * 0.8 * smoothstep(0.10, 0.45, light)), smoothstep(0.45 - soft, 0.46 + soft, light));
    funnel = mix(funnel, (0.12 + funnel) * vec3(1.50, 0.62, 0.22), lit * inner);

    float far = opened * (1.0 - smoothstep(1.0, 2.0, r));
    color *= 1.0 - 0.30 * max(halftone(gl_FragCoord.xy, 7.0, uComic.y * far), smoothstep(0.62 - soft, 0.64 + soft, far));
    color = mix(color, FOAM_COLOR, 0.85 * streak * smoothstep(0.25, 0.45, far));

    vec3 foamTone = FOAM_COLOR;
    float edge = r - 1.0 - 0.05 * ragged - 0.02 * fine;
    color = mix(color, funnel, opened * (1.0 - smoothstep(-across - soft, across + soft, edge)));
    color = mix(color, foamTone, opened * (1.0 - smoothstep(-across - soft, across + soft, abs(edge) - 0.032)));
    return color;
}
