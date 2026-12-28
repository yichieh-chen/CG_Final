#include "beam.glsl"

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uEye;

out vec2 vCorner; // 1 = the edge of the bright disc
flat out float vDepth;

const float HALO = 2.6; // radius of the ring of dots around the disc

void main()
{
    vec3 lamp = uLamps[gl_InstanceID];
    vec3 toEye = uEye - lamp;
    // Large enough to be seen from afar, and flaring up while one of the cones points at the eye.
    float aimed = abs(dot(normalize(toEye.xz + 1e-4), normalize(uBeamAxes[gl_InstanceID].xz)));
    float radius = clamp(0.012 * length(toEye), 1.7, 4.0) * (1.0 + 0.9 * smoothstep(0.96, 1.0, aimed));

    vCorner = HALO * (vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0);
    vec4 center = uView * vec4(lamp, 1.0);
    vDepth = -center.z;
    center.xy += radius * vCorner;
    gl_Position = uProjection * center;
}
