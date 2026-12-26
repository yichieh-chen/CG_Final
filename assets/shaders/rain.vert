#include "common.glsl"
#include "stroke.glsl"

// Drops in a box in front of the camera, one stroke per instance. Where a drop is depends on its number
// and the time alone: the box only decides which of its endless copies is shown.
const float LENGTH = 7.0; // world units

uniform mat4 uViewProjection;
uniform vec2 uViewport;
uniform vec3 uEye;
uniform vec3 uAhead;
uniform vec3 uBox;
uniform vec3 uFall;   // direction
uniform vec3 uFallen; // since the beginning
uniform mat4 uShelterMatrix;
uniform sampler2D uShelter;

flat out vec4 vEnds;
flat out float vHalfWidth;
flat out float vAlpha;

void main()
{
    float number = float(gl_InstanceID);
    vec3 home = uBox * vec3(hash12(vec2(number, 1.7)), hash12(vec2(number, 5.1)), hash12(vec2(number, 9.3)));
    vec3 corner = uEye + uAhead * 0.42 * uBox.x - 0.5 * uBox;
    vec3 p = corner + mod(home + uFallen - corner, uBox);

    // Nothing pops up at the sides of the box or in front of the lens.
    vec3 side = abs((p - corner) / uBox * 2.0 - 1.0);
    float distanceToEye = distance(p, uEye);
    vAlpha = (1.0 - smoothstep(0.75, 1.0, max(side.x, max(side.y, side.z)))) * smoothstep(3.0, 8.0, distanceToEye);
    vec3 shelter = (uShelterMatrix * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    if (all(lessThan(abs(shelter - 0.5), vec3(0.5))) && shelter.z > textureLod(uShelter, shelter.xy, 0.0).r)
        vAlpha = 0.0;

    vHalfWidth = 0.0011 * uViewport.y * clamp(22.0 / distanceToEye, 0.45, 1.5);
    vec3 reach = 0.5 * LENGTH * uFall;
    gl_Position = strokeCorner(uViewProjection * vec4(p - reach, 1.0), uViewProjection * vec4(p + reach, 1.0), vHalfWidth, uViewport, vEnds);
    if (vAlpha == 0.0)
        gl_Position = vec4(0.0);
}
