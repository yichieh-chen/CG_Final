flat in vec4 vEnds;
flat in float vHalfWidth;
flat in float vAlpha;
layout(location = 0) out vec4 fragColor; // premultiplied

uniform sampler2D uSceneDepth;

void main()
{
    if (gl_FragCoord.z > texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r)
        discard;
    vec2 line = vEnds.zw - vEnds.xy;
    vec2 p = gl_FragCoord.xy - vEnds.xy;
    float t = clamp(dot(p, line) / max(dot(line, line), 1e-3), 0.0, 1.0);
    // Thinner than a pixel: paler instead.
    float coverage = clamp(max(vHalfWidth, 0.5) + 0.5 - length(p - t * line), 0.0, 1.0) * min(2.0 * vHalfWidth, 1.0);
    float alpha = 0.50 * vAlpha * coverage * sin(3.14159 * t); // tapered at both ends
    fragColor = vec4(vec3(0.75, 0.68, 1.0) * alpha, alpha);
}
