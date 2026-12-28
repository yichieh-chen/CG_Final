#include "common.glsl"
#include "sky.glsl"

in vec3 vDirection;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;

uniform vec3 uSunDir;

void main()
{
    // Not from the cube map, whose texels are larger than the pixels of a big window.
    fragColor = vec4(skyFlash(skyColor(normalize(vDirection), uSunDir)), 1.0);
    fragNormal = vec4(0.5, 0.5, 0.5, 0.0); // alpha 0: no surface here
}
