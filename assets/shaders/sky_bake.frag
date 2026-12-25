#include "common.glsl"
#include "sky.glsl"

in vec2 vUv;
out vec4 fragColor;

// Direction = forward + right * x + up * y for the cube face being drawn.
uniform vec3 uForward;
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uSunDir;

void main()
{
    vec2 p = vUv * 2.0 - 1.0;
    fragColor = vec4(skyColor(normalize(uForward + uRight * p.x + uUp * p.y), uSunDir), 1.0);
}
