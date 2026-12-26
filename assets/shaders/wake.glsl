// The wakes of the sailing boats: foam that spreads behind them and dissolves. Needs common.glsl.

const int MAX_WAKES = 4;
uniform int uWakeCount = 0;
uniform vec4 uWakes[MAX_WAKES]; // stern x and z, and the velocity

float wakeFoam(vec2 xz)
{
    float foam = 0.0;
    for (int i = 0; i < uWakeCount; ++i) {
        float speed = length(uWakes[i].zw);
        vec2 ahead = uWakes[i].zw / max(speed, 0.01);
        vec2 way = xz - uWakes[i].xy;
        float behind = -dot(way, ahead);
        float across = abs(dot(way, vec2(-ahead.y, ahead.x)));
        float age = behind / max(speed, 0.5); // seconds since the boat was here
        if (behind < -13.0 || age > 6.0 || across > 12.0)
            continue;
        // It lies still in the water, so its noise does not travel with the boat.
        float tear = valueNoise(1.3 * xz) + 0.5 * valueNoise(3.1 * xz);
        float left = smoothstep(6.0, 0.5, age) * smoothstep(1.0, 3.0, speed);
        // Two waves run away from the bow at a fixed angle, and churned water stays behind the rudder.
        float arm = abs(across - 0.9 - 0.24 * (behind + 12.5));
        float line = smoothstep(0.75, 0.2, arm + 0.6 * tear * (1.4 - left));
        float trail = step(0.0, behind) * smoothstep(1.3, 0.7, across / (1.1 + 0.05 * behind) + 0.8 * tear * (1.3 - left));
        foam = max(foam, step(0.35, left * max(line, trail)));
    }
    return foam;
}
