in vec2 vUv;
out vec4 fragSurface; // height, dh/dx, dh/dz

uniform sampler2D uState;
uniform float uTexelSize; // world units

float heightAt(ivec2 p)
{
    return texelFetch(uState, clamp(p, ivec2(0), textureSize(uState, 0) - 1), 0).r;
}

void main()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    float dx = heightAt(p + ivec2(1, 0)) - heightAt(p - ivec2(1, 0));
    float dz = heightAt(p + ivec2(0, 1)) - heightAt(p - ivec2(0, 1));

    vec2 border = min(vUv, 1.0 - vUv);
    float fade = smoothstep(0.0, 0.1, min(border.x, border.y));
    fragSurface = vec4(vec3(heightAt(p), vec2(dx, dz) / (2.0 * uTexelSize)) * fade, 0.0);
}
