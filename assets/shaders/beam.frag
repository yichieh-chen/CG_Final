#include "common.glsl"
#include "style.glsl"
#include "beam.glsl"

in vec3 vWorld;
flat in vec3 vLamp;
flat in vec3 vAxis;
flat in float vStrength;

layout(location = 0) out vec4 oColor; // premultiplied

uniform sampler2D uSceneDepth;
uniform vec4 uDepthToView;
uniform vec3 uEye;
uniform vec3 uForward;
uniform bool uOrtho;
uniform vec3 uAim; // see aimOpening()
uniform bool uGiveWay; // in a round: nothing that the player has to see may disappear behind a cone

// What is left of a cone in a round. It dissolves where it comes near enough to fill the picture. It is thin in
// front of anything close, so that monsters and bombs stand out against it, and behind the status line at the top.
float givingWay(float thickness, float behind)
{
    float near = smoothstep(0.055, 0.115, thickness);
    float close = 1.0 - smoothstep(90.0, 260.0, behind);
    float top = smoothstep(0.80, 0.93, gl_FragCoord.y / float(textureSize(uSceneDepth, 0).y));
    return (1.0 - near) * (1.0 - 0.6 * close) * (1.0 - 0.5 * top) * byMood(1.0, 0.8, 0.28);
}

void main()
{
    vec3 way = vWorld - uEye;
    vec3 ray = uOrtho ? uForward : normalize(way);
    vec3 origin = uOrtho ? vWorld - dot(way, uForward) * uForward : uEye;
    float ndc = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r * 2.0 - 1.0;
    float depth = -(uDepthToView.x * ndc + uDepthToView.y) / (uDepthToView.z * ndc + uDepthToView.w);
    float behind = depth / dot(ray, uForward);
    float thickness;
    float amount = vStrength * beamAmount(origin, ray, behind, vLamp, vAxis, thickness);
    if (uGiveWay)
        amount *= givingWay(thickness, behind);
    amount *= 1.0 - aimOpening(uAim, ray); // the player sees what he shoots at
    float dots = comicDots(gl_FragCoord.xy, 11.0, amount);
    if (dots <= 0.0)
        discard;
    oColor = vec4(BEAM_COLOR, 1.0) * dots;
}
