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

void main()
{
    vec3 way = vWorld - uEye;
    vec3 ray = uOrtho ? uForward : normalize(way);
    vec3 origin = uOrtho ? vWorld - dot(way, uForward) * uForward : uEye;
    float ndc = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r * 2.0 - 1.0;
    float depth = -(uDepthToView.x * ndc + uDepthToView.y) / (uDepthToView.z * ndc + uDepthToView.w);
    float amount = vStrength * beamAmount(origin, ray, depth / dot(ray, uForward), vLamp, vAxis);
    amount *= 1.0 - aimOpening(uAim, ray); // the player sees what he shoots at
    float dots = halftone(gl_FragCoord.xy, 11.0, amount);
    if (dots <= 0.0)
        discard;
    oColor = vec4(BEAM_COLOR, 1.0) * dots;
}
