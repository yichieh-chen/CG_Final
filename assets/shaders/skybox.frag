in vec3 vDirection;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;

uniform samplerCube uSky;

void main()
{
    fragColor = vec4(texture(uSky, vDirection).rgb, 1.0);
    fragNormal = vec4(0.5, 0.5, 0.5, 0.0); // alpha 0: no surface here
}
