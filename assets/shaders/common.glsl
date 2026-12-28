const float PI = 3.14159265358979;

// The weather: dusk, storm, lightning, wind. All 0 in the golden evening light; see FrameContext.
uniform vec4 uMood;

// How the picture is drawn: one of STYLE_*, see render/ArtStyle.h.
uniform int uStyle = 0;
const int STYLE_COMIC = 0;
const int STYLE_REALISTIC = 1;
const int STYLE_PENCIL = 2;
const int STYLE_WOODBLOCK = 3;

float hash12(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float valueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x),
               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y);
}

float fbm(vec2 p)
{
    float sum = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 4; ++i) {
        sum += amplitude * valueNoise(p);
        p = p * 2.03 + 7.1;
        amplitude *= 0.5;
    }
    return sum;
}
