// A vortex in the sea, the attack of the boss in its last phase. Needs common.glsl.

uniform vec4 uWhirlpool;     // centre x and z, radius, strength 0..1
uniform float uWhirlpoolTurn; // radians that it has turned so far

// Like a surface sample: vec3(height, dh/dx, dh/dz), to be added to the other waves.
vec3 whirlpoolSurface(vec2 xz)
{
    return vec3(0.0);
}

// The colour of the water with the darker funnel and the foam that circles it.
vec3 whirlpoolColor(vec3 color, vec2 xz)
{
    return color;
}
