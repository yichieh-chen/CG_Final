flat in vec4 vEnds;
flat in vec2 vHalfWidth;
flat in int vKind;
layout(location = 0) out vec4 fragColor; // premultiplied

uniform sampler2D uSceneDepth;
uniform float uStrength;

void main()
{
    if (gl_FragCoord.z > texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r)
        discard;
    vec2 line = vEnds.zw - vEnds.xy;
    vec2 p = gl_FragCoord.xy - vEnds.xy;
    float t = clamp(dot(p, line) / max(dot(line, line), 1e-3), 0.0, 1.0);
    float d = length(p - t * line);
    float halfWidth = mix(vHalfWidth.x, vHalfWidth.y, t);
    if (vKind == 0) { // light only
        float glow = max(1.0 - d / halfWidth, 0.0);
        fragColor = vec4(vec3(0.42, 0.34, 0.75) * (uStrength * glow * glow), 0.0);
        return;
    }
    float coverage = clamp(halfWidth + 0.5 - d, 0.0, 1.0);
    vec3 color = vKind == 1 ? vec3(0.055, 0.015, 0.160) : vec3(2.2, 2.0, 2.4);
    fragColor = vec4(color * coverage, coverage);
}
