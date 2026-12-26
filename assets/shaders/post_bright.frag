in vec2 vUv;
out vec4 oColor;

uniform sampler2D uScene;
uniform float uThreshold;

vec3 tap(vec2 uv)
{
    // The clamp also stops single extreme pixels from flickering in the blur.
    return min(texture(uScene, uv).rgb, vec3(12.0));
}

void main()
{
    vec2 texel = 1.0 / vec2(textureSize(uScene, 0));
    vec3 color = 0.25 * (tap(vUv + texel * vec2(-1.0, -1.0)) + tap(vUv + texel * vec2(1.0, -1.0))
                       + tap(vUv + texel * vec2(-1.0, 1.0)) + tap(vUv + texel * vec2(1.0, 1.0)));
    float brightness = max(color.r, max(color.g, color.b));
    oColor = vec4(color * max(brightness - uThreshold, 0.0) / max(brightness, 1e-4), 1.0);
}
