#include "common.glsl"
#include "style.glsl"
#include "beam.glsl"

in vec2 vCorner;
flat in float vDepth;

layout(location = 0) out vec4 oColor; // premultiplied

uniform sampler2D uSceneDepth;
uniform vec4 uDepthToView;

void main()
{
    // The bars and panes around the lamp are a little in front of it.
    float ndc = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r * 2.0 - 1.0;
    float depth = -(uDepthToView.x * ndc + uDepthToView.y) / (uDepthToView.z * ndc + uDepthToView.w);
    if (depth < vDepth - 3.0)
        discard;
    float r = length(vCorner);
    float disc = 1.0 - smoothstep(1.0 - max(1.5 * fwidth(r), 1e-4), 1.0, r);
    float halo = comicDots(gl_FragCoord.xy, 11.0, 0.55 * uLampPower * (1.0 - smoothstep(0.8, 2.5, r)));
    float cover = max(disc * uLampPower, halo);
    if (cover <= 0.0)
        discard;
    oColor = vec4(mix(BEAM_COLOR, vec3(1.9, 1.5, 0.85), disc) * cover, cover);
}
