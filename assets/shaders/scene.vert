#include "common.glsl"
#include "wind.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec3 aColor;
layout(location = 4) in mat4 aModel;
layout(location = 8) in vec4 aTint;

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec4 uClipPlane;
uniform bool uSway; // the wind moves this model
uniform float uRage; // of the boss, 0..2

out vec3 vWorldPosition;
out vec3 vSway;          // as far as it has moved this point
out vec3 vLocalPosition; // scaled but neither rotated nor moved, so that patterns stick to moving objects
out vec3 vLocalNormal;
out vec4 vColor;
out vec2 vUv;
flat out mat3 vLocalToWorld;
flat out float vFacing; // -1 when the view or model matrix mirrors, which swaps front and back faces

void main()
{
    vec3 scale = vec3(length(aModel[0].xyz), length(aModel[1].xyz), length(aModel[2].xyz));
    vec4 world = aModel * vec4(aPosition, 1.0);
    vLocalPosition = aPosition * scale;
    vLocalNormal = aNormal / scale;
    vLocalToWorld = mat3(aModel[0].xyz / scale.x, aModel[1].xyz / scale.y, aModel[2].xyz / scale.z);
    vSway = vec3(0.0);
    if (uSway) {
        vec3 rest = world.xyz;
        vec3 normal = vLocalToWorld * vLocalNormal;
        sway(aModel, aUv, world.xyz, normal);
        vSway = world.xyz - rest;
        vLocalNormal = transpose(vLocalToWorld) * normal;
    }
    vWorldPosition = world.xyz;
    // Its blue skin turns violet, brighter than the stormy sea, and then red; the other colours stay.
    vec3 rage = mix(min(uRage, 1.0) * vec3(1.20, -0.42, 0.70), vec3(1.45, -0.52, -0.85), max(uRage - 1.0, 0.0));
    vColor = vec4(aColor + max(aColor.b - aColor.r, 0.0) * rage, 1.0) * aTint;
    vUv = aUv;
    vFacing = sign(determinant(mat3(uView)) * determinant(vLocalToWorld));
    gl_ClipDistance[0] = dot(uClipPlane, world);
    gl_Position = uProjection * uView * world;
}
