layout(location = 0) in vec4 aPositionSize; // world centre, radius
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec4 aStretchGlow;  // world-space streak, then 0 = lit .. 1 = unshaded
layout(location = 3) in vec3 aShape;        // random seed, outline wobble, 1 = additive

uniform mat4 uView;
uniform mat4 uProjection;

out vec2 vCorner;
flat out vec3 vCenter;
flat out float vRadius;
flat out vec4 vColor;
flat out float vGlow;
flat out vec3 vShape;
flat out vec3 vAxisX;
flat out vec3 vAxisY;
flat out float vTail; // of a drop of water: 0 = round .. 1 = pointed behind

void main()
{
    vCorner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    vec4 center = uView * vec4(aPositionSize.xyz, 1.0);
    vec2 streak = (mat3(uView) * aStretchGlow.xyz).xy;
    float streakLength = length(streak);
    vec2 axis = streakLength > 1e-4 ? streak / streakLength : vec2(1.0, 0.0);
    vec2 offset = axis * vCorner.x * (aPositionSize.w + 0.5 * streakLength) + vec2(-axis.y, axis.x) * vCorner.y * aPositionSize.w;
    center.xy += offset;

    mat3 toWorld = transpose(mat3(uView));
    vAxisX = toWorld * vec3(axis, 0.0);
    vAxisY = toWorld * vec3(-axis.y, axis.x, 0.0);
    vCenter = aPositionSize.xyz;
    vRadius = aPositionSize.w;
    vColor = aColor;
    vGlow = aStretchGlow.w;
    vShape = aShape;
    vTail = aShape.y == 0.0 && aShape.z == 0.0 ? clamp(0.8 * streakLength / aPositionSize.w - 0.4, 0.0, 1.0) : 0.0;
    gl_Position = uProjection * center;
}
