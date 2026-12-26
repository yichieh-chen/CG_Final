// A vortex in the sea, the attack of the boss in its last phase: the shape of the surface.
// The colours are in whirlpool_color.glsl; Whirlpool::height() in Water.cpp follows the same formulas.

uniform vec4 uWhirlpool;      // centre x and z, radius of the rim, strength 0..1
uniform float uWhirlpoolTurn; // radians that it has turned so far

const float WHIRL_DEPTH = 11.0;
const float WHIRL_THROAT = 0.09; // squared radius of the steep part, in units of the rim
const float WHIRL_BOWL = 0.45;   // share of the depth that the wide bowl around it has
const float WHIRL_RIDGE = 0.75;  // height of the foam arms
const float WHIRL_LIP = 0.9;     // the water piles up at the rim
const float WHIRL_LIP_WIDTH = 0.17;
const float WHIRL_ARMS = 3.0;
const float WHIRL_PITCH = 7.5;   // the arms are spirals: this many radians of their phase per e-fold of the radius

// The arms run where the sine of this is 1. p = place in units of the rim. Without a jump behind the seam of
// the angle, because the number of arms is whole. The tiny sum gives the very middle an angle as well.
float whirlpoolPhase(vec2 p)
{
    return WHIRL_ARMS * (atan(p.y, p.x + 1e-6) + uWhirlpoolTurn) + WHIRL_PITCH * log(max(length(p), 0.03));
}

// Like a surface sample: vec3(height, dh/dx, dh/dz), to be added to the other waves.
vec3 whirlpoolSurface(vec2 xz)
{
    vec2 p = (xz - uWhirlpool.xy) / uWhirlpool.z;
    float t = dot(p, p);
    if (uWhirlpool.w == 0.0 || t > 2.6)
        return vec3(0.0);

    // The lip, all around the rim.
    float r = sqrt(t);
    float fromRim = (r - 1.0) / WHIRL_LIP_WIDTH;
    float lip = WHIRL_LIP * exp(-fromRim * fromRim);
    vec3 sum = vec3(lip, -2.0 * fromRim / WHIRL_LIP_WIDTH * lip * p / max(r, 1e-3));
    if (t < 1.0) {
        // A funnel as a function of the squared radius: a wide bowl and a steep throat, both level at the rim.
        float edge = (1.0 - t) * (1.0 - t);
        float throat = 1.0 / (1.0 + t / WHIRL_THROAT);
        float profile = WHIRL_BOWL + (1.0 - WHIRL_BOWL) * throat;
        float slope = -2.0 * (1.0 - t) * profile - edge * (1.0 - WHIRL_BOWL) * throat * throat / WHIRL_THROAT;
        sum -= WHIRL_DEPTH * vec3(edge * profile, slope * 2.0 * p);
        // The arms are ridges, highest where t is a third.
        float phase = whirlpoolPhase(p);
        float high = 6.75 * t * edge;
        float higher = 6.75 * (1.0 - t) * (1.0 - 3.0 * t); // its derivative
        vec2 along = (WHIRL_PITCH * p + WHIRL_ARMS * vec2(-p.y, p.x)) / max(t, 1e-3); // of the phase
        sum += WHIRL_RIDGE * vec3(high * sin(phase), higher * sin(phase) * 2.0 * p + high * cos(phase) * along);
    }
    return uWhirlpool.w * vec3(sum.x, sum.yz / uWhirlpool.z);
}

// Draws the vertices of a grid together where the funnel is steep: in the middle they are twice as close.
vec2 whirlpoolGrid(vec2 xz)
{
    vec2 d = xz - uWhirlpool.xy;
    float closer = 0.5 * min(3.0 * uWhirlpool.w, 1.0) * (1.0 - smoothstep(0.0, 1.0, length(d) / (2.2 * uWhirlpool.z)));
    return uWhirlpool.xy + (1.0 - closer) * d;
}
