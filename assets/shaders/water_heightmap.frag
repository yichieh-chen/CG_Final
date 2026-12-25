in vec2 vUv;
out vec4 fragSurface; // height about 0 and its gradient per tile width

uniform sampler2DArray uFrames;
uniform float uFrame;

const float MEAN = 0.486; // of the image sequence
const float SCALE = 2.5;  // brightest crests end up near 1

float heightAt(vec2 uv)
{
    float count = float(textureSize(uFrames, 0).z);
    float first = floor(uFrame);
    return mix(texture(uFrames, vec3(uv, mod(first, count))).r,
               texture(uFrames, vec3(uv, mod(first + 1.0, count))).r, uFrame - first);
}

void main()
{
    vec2 e = 1.0 / vec2(textureSize(uFrames, 0).xy);
    // Sobel: averages out the 8-bit steps of the images.
    float a = heightAt(vUv + vec2(-e.x, -e.y));
    float b = heightAt(vUv + vec2(0.0, -e.y));
    float c = heightAt(vUv + vec2(e.x, -e.y));
    float d = heightAt(vUv + vec2(-e.x, 0.0));
    float f = heightAt(vUv + vec2(e.x, 0.0));
    float g = heightAt(vUv + vec2(-e.x, e.y));
    float h = heightAt(vUv + vec2(0.0, e.y));
    float i = heightAt(vUv + vec2(e.x, e.y));
    vec2 gradient = vec2(c + 2.0 * f + i - a - 2.0 * d - g, g + 2.0 * h + i - a - 2.0 * b - c) / (8.0 * e);
    fragSurface = vec4((heightAt(vUv) - MEAN) * SCALE, gradient * SCALE, 0.0);
}
