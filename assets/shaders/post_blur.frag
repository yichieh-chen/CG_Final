in vec2 vUv;
out vec4 oColor;

uniform sampler2D uImage;
uniform vec2 uStep; // one texel along the blur axis

void main()
{
    // Gaussian with sigma 4 texels; offsets between texels let the sampler average pairs.
    const float sigma = 4.0;
    vec3 sum = texture(uImage, vUv).rgb;
    float total = 1.0;
    for (int i = 0; i < 5; ++i) {
        float offset = 1.5 + 2.0 * float(i);
        float weight = 2.0 * exp(-offset * offset / (2.0 * sigma * sigma));
        sum += weight * (texture(uImage, vUv + offset * uStep).rgb + texture(uImage, vUv - offset * uStep).rgb);
        total += 2.0 * weight;
    }
    oColor = vec4(sum / total, 1.0);
}
