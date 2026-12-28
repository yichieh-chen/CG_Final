// Ink lines where depth or normals break. Blended over the scene before the
// particles are drawn, so that smoke covers the lines behind it.
in vec2 vUv;
out vec4 oColor;

uniform sampler2D uDepth;
uniform sampler2D uNormal;
uniform vec4 uDepthToView; // from the inverse projection: z = (x * ndc + y) / (z * ndc + w)
uniform bool uOrtho;
uniform vec3 uColor;
uniform float uStrength;
uniform int uWidth;        // pixels
uniform vec2 uFade;        // distances where the lines start to fade and are gone

// 1 / distance (perspective) and distance (orthographic) are both linear over
// a plane on the screen, so their second difference is zero on flat surfaces
// at any angle.
float planar(ivec2 p)
{
    float ndc = texelFetch(uDepth, p, 0).r * 2.0 - 1.0;
    float viewZ = -(uDepthToView.x * ndc + uDepthToView.y) / (uDepthToView.z * ndc + uDepthToView.w);
    return uOrtho ? viewZ : 1.0 / viewZ;
}

vec4 normalAt(ivec2 p)
{
    vec4 n = texelFetch(uNormal, p, 0);
    return vec4(n.xyz * 2.0 - 1.0, n.a);
}

// Depth lines go on the nearer side only, so they hug the object in front.
float depthEdge(ivec2 p, ivec2 offset, float center)
{
    ivec2 last = textureSize(uDepth, 0) - 1;
    float bend = planar(clamp(p - offset, ivec2(0), last)) + planar(clamp(p + offset, ivec2(0), last)) - 2.0 * center;
    return uOrtho ? smoothstep(1.2, 2.0, bend) : smoothstep(0.02, 0.05, -bend / center);
}

float normalEdge(ivec2 a, ivec2 b)
{
    ivec2 last = textureSize(uDepth, 0) - 1;
    vec4 na = normalAt(clamp(a, ivec2(0), last));
    vec4 nb = normalAt(clamp(b, ivec2(0), last));
    return na.a * nb.a * smoothstep(0.25, 0.55, 1.0 - dot(na.xyz, nb.xyz));
}

void main()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    float center = planar(p);
    float ink = 0.0;
    float crease = 0.0;
    int back = uWidth / 2;
    int front = uWidth - back;
    const ivec2 axes[4] = ivec2[4](ivec2(1, 0), ivec2(0, 1), ivec2(1, 1), ivec2(1, -1));
    for (int i = 0; i < 4; ++i) {
        // A diagonal step is longer, so take fewer of them to keep the width even.
        float steps = i < 2 ? 1.0 : 0.7071;
        ink = max(ink, depthEdge(p, axes[i] * int(ceil(steps * float(uWidth) - 0.3)), center));
        crease = max(crease, normalEdge(p - axes[i] * back, p + axes[i] * front));
    }
    ink *= texelFetch(uNormal, p, 0).a;
    if (!uOrtho) {
        float dist = 1.0 / center;
        ink *= 1.0 - smoothstep(uFade.x, uFade.y, dist);
        crease *= 1.0 - smoothstep(0.4 * uFade.x, 0.4 * uFade.y, dist);
    }
    oColor = vec4(uColor, uStrength * max(ink, crease));
}
