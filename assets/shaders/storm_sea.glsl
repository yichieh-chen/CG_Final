// What the storm does to the sea: rings of raindrops and the mirror image of lightning.
// Needs common.glsl and uTime.

uniform float uRain; // 0..1
uniform vec4 uBolt;  // where it hits the sea, and how high above it begins

// In every cell of a grid one drop falls after another, each at another place. Two thin circles
// grow around it and vanish. 0..1 = how much of the pixel a line covers.
float rainRings(vec2 xz, float distanceToEye)
{
    const float CELL = 5.0; // world units
    const float RATE = 1.3; // drops per second
    const float REACH = 130.0;
    vec2 p = xz / CELL;
    vec2 dx = dFdx(p);
    vec2 dy = dFdy(p);
    float pixel = length(abs(dx) + abs(dy));
    if (uRain == 0.0 || distanceToEye > REACH || pixel > 0.1) // too small to be seen
        return 0.0;

    vec2 cell = floor(p);
    float clock = uTime * RATE + 9.0 * hash12(cell);
    float drop = floor(clock);
    float age = 1.5 * (clock - drop); // above 1: a pause
    vec2 fromDrop = p - cell - 0.3 - 0.4 * vec2(hash12(cell + 0.37 * drop), hash12(cell - 0.61 * drop));
    float d = length(fromDrop);
    float nearest = min(abs(d - 0.28 * sqrt(age)), abs(d - 0.15 * sqrt(age)));
    // Pixels count across the line, so that it is equally thin all around at a flat angle.
    vec2 across = fromDrop / max(d, 1e-4);
    float line = 1.0 - smoothstep(0.6, 1.6, nearest / max(abs(dot(across, dx)) + abs(dot(across, dy)), 1e-5));
    float far = max(smoothstep(0.4 * REACH, REACH, distanceToEye), smoothstep(0.04, 0.1, pixel));
    return uRain * line * max(1.0 - age, 0.0) * (1.0 - far);
}

// Broken by the waves: 1 where the reflected ray passes close to the bolt.
float boltGlint(vec3 world, vec3 reflected)
{
    vec2 toBolt = uBolt.xz - world.xz;
    float away = length(toBolt);
    float level = max(length(reflected.xz), 1e-4);
    float aside = dot(reflected.xz, toBolt) / max(level * away, 1e-4); // cosine of the angle to it, seen from above
    float height = away * reflected.y / level;
    return smoothstep(0.9985, 0.9992, aside) * step(height, uBolt.w);
}
