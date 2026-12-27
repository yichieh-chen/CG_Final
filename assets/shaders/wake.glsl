// The wakes of the sailing boats: foam that spreads behind them and dissolves. Needs common.glsl.

const int MAX_WAKES = 4;
uniform int uWakeCount = 0;
uniform vec4 uWakes[MAX_WAKES]; // stern x and z, and the velocity

// A pixel covers along world units in the direction away and across units beside it: lines are drawn at least that
// wide, and fainter instead of thinner, or far wakes would be rows of dots.
float wakeFoam(vec2 xz, vec2 away, float along, float across)
{
    float foam = 0.0;
    for (int i = 0; i < uWakeCount; ++i) {
        float speed = length(uWakes[i].zw);
        vec2 ahead = uWakes[i].zw / max(speed, 0.01);
        vec2 way = xz - uWakes[i].xy;
        float behind = -dot(way, ahead);
        float beside = abs(dot(way, vec2(-ahead.y, ahead.x)));
        float age = behind / max(speed, 0.5); // seconds since the boat was here
        if (behind < -13.0 || age > 6.0 || beside > 12.0)
            continue;
        // It lies still in the water, so its noise does not travel with the boat.
        float tear = valueNoise(1.3 * xz) + 0.5 * valueNoise(3.1 * xz);
        float left = (1.0 - smoothstep(0.5, 6.0, age)) * smoothstep(1.0, 3.0, speed);
        float turned = dot(away, vec2(-ahead.y, ahead.x));
        float grown = 0.5 * length(vec2(turned * along, sqrt(max(1.0 - turned * turned, 0.0)) * across));
        // Two waves run away from the bow at a fixed angle, and churned water stays behind the rudder.
        float arm = max(abs(beside - 0.9 - 0.24 * (behind + 12.5)) - grown, 0.0);
        float line = 1.0 - smoothstep(0.2, 0.75, arm + 0.6 * tear * (1.4 - left));
        float width = 1.1 + 0.05 * behind;
        float trail = step(0.0, behind) * (1.0 - smoothstep(0.7, 1.3, max(beside - grown, 0.0) / width + 0.8 * tear * (1.3 - left)));
        foam = max(foam, max(step(0.35, left * line) * 0.5 / (0.5 + grown), step(0.35, left * trail) * width / (width + grown)));
    }
    return foam;
}
