// The big wave of the boss, a wall of water. The simulation carries it as a smooth hump that slowly sinks;
// here it gets its height back, and an uneven crest that is thrown forwards until it hangs over.

uniform vec2 uWallCrest;     // a point on the crest of the hump
uniform vec2 uWallDirection; // in which it runs
uniform vec2 uWallSize;      // width of the hump, half the length of the crest; 0 = there is no such wave
uniform vec2 uWallHeight;    // as drawn, and what is left in the simulation
uniform float uWallLean;     // how far the crest is thrown, in widths
uniform vec2 uWallShare;     // how much stands of the wall and of its foam, 0..1

struct Wall {
    float ahead; // of the crest, in widths
    float along; // the crest, in world units from its middle
    float ends;  // 1 for most of its length, 0 beyond its ends
    float level; // 1 on the crest, 0 on the calm sea
};

Wall wallAt(vec2 xz)
{
    if (uWallSize.x == 0.0)
        return Wall(0.0, 0.0, 0.0, 0.0);
    vec2 from = xz - uWallCrest;
    float ahead = dot(from, uWallDirection) / uWallSize.x;
    float along = dot(from, vec2(-uWallDirection.y, uWallDirection.x));
    float side = along * along / (uWallSize.y * uWallSize.y);
    float ends = exp(-side * side);
    return Wall(ahead, along, ends, ends * exp(-ahead * ahead));
}

// What has to be added to the simulation: height and slopes, like the other surfaces.
vec3 wallSurface(Wall wall)
{
    if (wall.level < 1e-4)
        return vec3(0.0);
    // The crest has pointed peaks that come and go.
    const vec3 size = vec3(0.08, 0.07, 0.05);
    const vec3 number = vec3(0.07, 0.17, 0.39);
    vec3 phase = number * wall.along + uTime * vec3(0.5, -0.8, 1.3);
    float height = uWallHeight.x * (1.0 + dot(size, 1.0 - 2.0 * abs(sin(phase)))) - uWallHeight.y;
    // Slopes: the derivatives of height * level.
    float side = wall.along / uWallSize.y;
    float along = -2.0 * uWallHeight.x * dot(size * number, sign(sin(phase)) * cos(phase)) - 4.0 * side * side * side / uWallSize.y * height;
    float across = -2.0 * wall.ahead / uWallSize.x * height;
    return wall.level * vec3(height, across * uWallDirection + along * vec2(-uWallDirection.y, uWallDirection.x));
}

// Every point moves forwards by the square of its level, so that the front is hollow and steepest below the crest.
vec2 wallShift(Wall wall)
{
    return uWallLean * uWallSize.x * wall.level * wall.level * uWallDirection;
}

// How much a level part of the surface still looks up after the shift; negative below the crest that hangs over.
float wallUpright(Wall wall)
{
    return 1.0 - 4.0 * uWallLean * wall.ahead * wall.level * wall.level;
}

// Points up, from the slope of all waves together before the shift.
vec3 wallNormal(vec2 slope, float upright)
{
    vec2 side = vec2(-uWallDirection.y, uWallDirection.x);
    vec2 tilt = slope - (1.0 - upright) * dot(slope, side) * side;
    return normalize(vec3(-tilt.x, upright, -tilt.y));
}
