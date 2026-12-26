// The big wave of the boss. The simulation carries it as a smooth hump that slowly sinks; here it gets back
// its height and a steep front.

uniform vec2 uWallCrest;     // a point on the crest
uniform vec2 uWallDirection; // in which it runs
uniform vec3 uWallSize;      // width of the hump, half the length of the crest, height
uniform float uWallGain;     // makes up for what the damping has taken
uniform float uWallShare;    // 0 = there is no such wave

const float WALL_LEAN = 0.95; // how far the crest hangs over, per unit of height

// Across and along the wave, in widths and half lengths.
vec2 wallPlace(vec2 xz)
{
    vec2 from = xz - uWallCrest;
    return vec2(dot(from, uWallDirection) / uWallSize.x, dot(from, vec2(-uWallDirection.y, uWallDirection.x)) / uWallSize.y);
}

// 1 on the wave, 0 away from it
float wallShare(vec2 xz)
{
    if (uWallShare == 0.0)
        return 0.0;
    vec2 at = abs(wallPlace(xz));
    return uWallShare * (1.0 - smoothstep(2.2, 3.0, at.x)) * (1.0 - smoothstep(0.8, 1.1, at.y));
}

vec2 wallShift(float share, float height) { return WALL_LEAN * share * max(height, 0.0) * uWallDirection; }

// The slope of the surface after the shift, where hump is the slope of the wave alone.
vec2 leanSlope(vec2 slope, vec2 hump, float share)
{
    float lean = WALL_LEAN * share;
    return slope - hump * lean * dot(uWallDirection, slope) / max(1.0 + lean * dot(uWallDirection, hump), 0.15);
}
