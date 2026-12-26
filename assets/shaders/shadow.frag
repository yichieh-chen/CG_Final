#include "scene.glsl"

in vec3 vLocalPosition;

uniform float uDissolve;

void main()
{
    if (uDissolve > 0.0 && dissolveMargin(vLocalPosition, uDissolve) < 0.0)
        discard;
}
