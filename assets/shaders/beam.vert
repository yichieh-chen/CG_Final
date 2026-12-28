#include "beam.glsl"

uniform mat4 uViewProjection;
uniform vec3 uEye;

out vec3 vWorld;
flat out vec3 vLamp;
flat out vec3 vAxis;
flat out float vStrength;

// One instance per cone, a closed hull with flat sides. Of each side: a triangle at the lamp, two
// along the cone and one at its end, given as (end, side, on the rim).
const int SIDES = 12;
const ivec3 CORNERS[12] = ivec3[](ivec3(0, 0, 0), ivec3(0, 1, 1), ivec3(0, 0, 1),
                                  ivec3(0, 0, 1), ivec3(0, 1, 1), ivec3(1, 1, 1),
                                  ivec3(0, 0, 1), ivec3(1, 1, 1), ivec3(1, 0, 1),
                                  ivec3(1, 0, 0), ivec3(1, 0, 1), ivec3(1, 1, 1));

void main()
{
    int lamp = gl_InstanceID / 2;
    vLamp = uLamps[lamp];
    vAxis = uBeamAxes[lamp] * (gl_InstanceID % 2 == 0 ? vec3(1.0) : vec3(-1.0, 1.0, -1.0));

    // Thin while the eye is inside or close by, or a passing beam would hide the whole picture.
    vec3 toEye = uEye - vLamp;
    float nearest = clamp(dot(toEye, vAxis), 0.0, BEAM_LENGTH);
    float off = length(toEye - nearest * vAxis) / (1.0 + BEAM_SPREAD * nearest);
    vStrength = mix(0.18, 1.0, smoothstep(1.0, 4.0, off));

    ivec3 corner = CORNERS[gl_VertexID % 12];
    float along = float(corner.x) * BEAM_LENGTH;
    float angle = 2.0 * 3.14159265 * float(gl_VertexID / 12 + corner.y) / float(SIDES);
    float radius = 1.1 * float(corner.z) * (1.0 + BEAM_SPREAD * along); // around the round cone, dots and all
    vec3 side = normalize(vec3(-vAxis.z, 0.0, vAxis.x));
    vec3 up = cross(vAxis, side);
    vWorld = vLamp + along * vAxis + radius * (cos(angle) * side + sin(angle) * up);
    gl_Position = uViewProjection * vec4(vWorld, 1.0);
}
