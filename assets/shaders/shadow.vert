#include "common.glsl"
#include "wind.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec2 aUv;
layout(location = 4) in mat4 aModel;

uniform mat4 uLightMatrix;
uniform bool uSway;

out vec3 vLocalPosition;

void main()
{
    vLocalPosition = aPosition * vec3(length(aModel[0].xyz), length(aModel[1].xyz), length(aModel[2].xyz));
    vec4 world = aModel * vec4(aPosition, 1.0);
    vec3 unused = vec3(0.0, 1.0, 0.0);
    if (uSway && uMood.w > 0.0)
        sway(aModel, aUv, world.xyz, unused);
    gl_Position = uLightMatrix * world;
}
