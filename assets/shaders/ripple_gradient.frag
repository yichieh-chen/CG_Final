in vec2 vUv;
out vec4 fragSurface; // height, dh/dx, dh/dz

uniform sampler2D uState; // height, previous height
uniform float uTexelSize; // world units
uniform float uPart; // of the next step has gone by

// Until then the water moves on as it did in the last step.
float heightAt(ivec2 p)
{
    vec2 state = texelFetch(uState, clamp(p, ivec2(0), textureSize(uState, 0) - 1), 0).rg;
    return state.r + uPart * (state.r - state.g);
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
