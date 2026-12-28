// The two styles that are drawn over the finished scene: coloured pencils and a woodblock print. Paper and strokes
// lie still on the screen, so that nothing crawls over the picture while the camera moves.
// Needs common.glsl and displayed(uv), the picture without strokes in sRGB.

uniform sampler2D uDepth;
uniform sampler2D uNormal;
uniform vec4 uDepthToView; // see post_outline.frag
uniform bool uOrtho;
uniform float uPixelScale; // pixels per 1/720 of the height
uniform vec2 uFade;        // distances where the lines start to fade and are gone

float brightness(vec3 color) { return dot(color, vec3(0.299, 0.587, 0.114)); }

// Tooth of the paper, 0..1.
float paper(vec2 p) { return 0.5 * valueNoise(0.35 * p) + 0.3 * valueNoise(0.8 * p + 7.0) + 0.2 * valueNoise(0.13 * p + 3.0); }

vec2 wobble(vec2 p, float size, float seed) { return vec2(valueNoise(size * p + seed), valueNoise(size * p + seed + 40.0)) - 0.5; }

// Linear over every plane, as in post_outline.frag.
float planarDepth(vec2 uv)
{
    float ndc = texture(uDepth, uv).r * 2.0 - 1.0;
    float viewZ = -(uDepthToView.x * ndc + uDepthToView.y) / (uDepthToView.z * ndc + uDepthToView.w);
    return uOrtho ? viewZ : 1.0 / viewZ;
}

// 1 on the outline of a shape or on a sharp edge. Unlike the ink of the comic style it may be looked up beside the
// pixel, which makes the line of a hand out of it.
float contour(vec2 uv, float width)
{
    vec2 reach = width * uPixelScale / vec2(textureSize(uDepth, 0));
    float center = planarDepth(uv);
    float outline = 0.0;
    float crease = 0.0;
    const vec2 AXES[4] = vec2[4](vec2(1.0, 0.0), vec2(0.0, 1.0), vec2(0.7071, 0.7071), vec2(0.7071, -0.7071));
    for (int i = 0; i < 4; ++i) {
        vec2 d = reach * AXES[i];
        float bend = planarDepth(uv + d) + planarDepth(uv - d) - 2.0 * center;
        outline = max(outline, uOrtho ? smoothstep(1.2, 2.0, bend) : smoothstep(0.02, 0.06, -bend / center));
        vec4 a = texture(uNormal, uv + d);
        vec4 b = texture(uNormal, uv - d);
        crease = max(crease, a.a * b.a * smoothstep(0.25, 0.6, 1.0 - dot(a.xyz * 2.0 - 1.0, b.xyz * 2.0 - 1.0)));
    }
    outline *= texture(uNormal, uv).a;
    if (!uOrtho) {
        outline *= 1.0 - smoothstep(uFade.x, uFade.y, 1.0 / center);
        crease *= 1.0 - smoothstep(0.4 * uFade.x, 0.4 * uFade.y, 1.0 / center);
    }
    return max(outline, crease);
}

// Parallel strokes with uneven pressure; more colour makes them wider until they touch.
float strokes(vec2 p, float angle, float gap, float amount)
{
    vec2 q = mat2(cos(angle), -sin(angle), sin(angle), cos(angle)) * p;
    q.y += 6.6 * (valueNoise(q * vec2(0.012, 0.03)) - 0.5);
    float stroke = floor(q.y / gap);
    float aside = 2.0 * abs(fract(q.y / gap) - 0.5);
    float pressure = 0.6 * valueNoise(vec2(0.022 * q.x + 31.0 * hash12(vec2(stroke, 1.0)), stroke)) + 0.4 * valueNoise(vec2(0.25 * q.x, 3.0 * stroke));
    float width = clamp(1.25 * amount - 0.35 * (1.0 - pressure), 0.0, 1.05);
    float soft = max(0.28, 1.4 / (gap * uPixelScale)); // small windows: a tone instead of a flickering pattern
    return (1.0 - smoothstep(width - soft, width + soft, aside)) * smoothstep(0.02, 0.15, amount);
}

vec3 pencilDrawing(vec2 uv)
{
    vec2 p = gl_FragCoord.xy / uPixelScale;
    vec2 pixel = uPixelScale / vec2(textureSize(uDepth, 0));
    vec3 color = displayed(uv);
    for (int i = 0; i < 8; ++i) { // a pencil cannot show what is finer than its strokes
        float a = 0.25 * PI * float(i);
        color += displayed(uv + 2.0 * pixel * vec2(cos(a), sin(a)));
    }
    color /= 9.0;
    float dark = clamp(1.0 - 1.12 * brightness(color), 0.0, 1.0);
    float tooth = paper(2.1 * p);
    vec3 lead = clamp(mix(vec3(brightness(color)), color, 1.65), 0.0, 1.0) * mix(1.0, 0.55, dark);

    // A light rub first, then up to three layers of strokes, each in another direction. The first one turns with the surface.
    vec3 drawing = mix(vec3(0.965, 0.945, 0.895) * (0.94 + 0.09 * tooth), lead + 0.12, 0.20 + 0.22 * dark);
    vec4 normal = texture(uNormal, uv);
    float turn = normal.a > 0.02 ? 0.25 * floor(3.6 * (normal.x - 0.5) + 0.5) : 0.0;
    float grip = smoothstep(0.18, 0.55, tooth + 0.35 * dark);
    drawing = mix(drawing, lead, 0.85 * grip * strokes(p, 0.72 + turn, 4.4, 0.40 + 0.75 * dark));
    drawing = mix(drawing, 0.62 * lead, 0.75 * grip * strokes(p, -0.62, 4.6, 1.7 * (dark - 0.42)));
    drawing = mix(drawing, 0.40 * lead, 0.75 * grip * strokes(p, 1.45, 4.0, 2.2 * (dark - 0.66)));

    // Every outline is drawn twice, and the two never quite meet.
    float line = max(contour(uv + 3.4 * pixel * wobble(p, 0.06, 0.0), 1.0), 0.55 * contour(uv + 6.0 * pixel * wobble(p, 0.05, 80.0), 0.8));
    return mix(drawing, vec3(0.13, 0.11, 0.14), 0.88 * line * smoothstep(0.0, 0.3, tooth));
}

vec3 woodblockPrint(vec2 uv)
{
    vec2 p = gl_FragCoord.xy / uPixelScale;
    vec2 pixel = uPixelScale / vec2(textureSize(uDepth, 0));
    vec3 color = displayed(uv + 1.6 * pixel * wobble(p, 0.08, 0.0));
    color = clamp((mix(vec3(brightness(color)), color, 1.25) - 0.45) * 1.12 + 0.45, 0.0, 1.0);

    // Every tone needs a block of its own, so there are only a few.
    float tone = brightness(color);
    float level = 7.0 * tone;
    float printed = (floor(level) + smoothstep(0.42, 0.58, fract(level))) / 7.0;
    color *= mix(1.0, (printed + 0.02) / (tone + 0.02), 0.75);

    // The grain of the wood shows where little ink was on it, and so do the fibres of the paper.
    float rings = valueNoise(vec2(0.006 * p.x, 0.045 * p.y + 2.0 * valueNoise(p * vec2(0.004, 0.012))));
    float grain = 0.5 + 0.5 * sin(46.0 * rings + 3.0 * valueNoise(p * vec2(0.02, 0.4)));
    float fibre = paper(p * vec2(0.7, 2.2));
    const vec3 PAPER = vec3(0.945, 0.885, 0.755);
    float ink = 0.95 - 0.07 * grain - 0.12 * smoothstep(0.55, 0.80, fibre);
    return mix(PAPER * (0.95 + 0.06 * fibre), color, ink) * mix(vec3(1.0), 1.06 * PAPER, 0.30);
}
