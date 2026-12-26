// What the wind does to models that carry weights in their uv. Shared by the scene and the shadow pass,
// so that shadows move with the trees. Needs common.glsl: uMood.w is 0 = still, 1 = breeze, 2 = storm.
//   x  0 at the foot of a trunk to 1 at its top and in the whole crown; -1 for the cloth of a flag
//   y  the direction of a frond in 1/64 turns, plus the way along it from 0 to just below 1

uniform float uTime;

const vec2 WIND = vec2(0.984, 0.177); // over the sea, as kWindDirection in world/Weather.h

// Moves a point in the world and turns its normal.
void sway(mat4 model, vec2 weight, inout vec3 point, inout vec3 normal)
{
    vec3 root = model[3].xyz;
    vec3 wind = vec3(WIND.x, 0.0, WIND.y);
    float force = uMood.w;
    float storm = max(force - 1.0, 0.0);
    float phase = 6.283 * hash12(root.xz);
    // Gusts are broad patches of noise that travel with the wind, so they run over an island as one wave.
    vec2 place = vec2(dot(root.xz, WIND), dot(root.xz, vec2(-WIND.y, WIND.x)));
    float gust = smoothstep(0.25, 0.75, valueNoise(vec2(0.024 * place.x - 0.6 * uTime, 0.013 * place.y + 7.0)));

    float direction = 6.283 / 64.0 * floor(weight.y);
    float along = fract(weight.y);
    vec3 outward = normalize(mat3(model) * vec3(sin(direction), 0.0, cos(direction)));

    if (weight.x < 0.0) { // cloth, as long as the scale of the model: waves run from the pole to its end
        vec3 side = vec3(-outward.z, 0.0, outward.x);
        float wave = 7.0 * along - 9.0 * uTime + phase;
        float reach = 0.13 * min(force, 1.5);
        point += side * length(model[1].xyz) * reach * along * sin(wave);
        normal = normalize(normal - outward * dot(side, normal) * reach * (sin(wave) + 7.0 * along * cos(wave)));
        return;
    }

    // The trunk is a rod held at its foot. It leans more and more towards the top, which comes down a little.
    float height = max(point.y - root.y, 0.0);
    float lean = force * (0.02 + 0.05 * gust + 0.018 * sin(1.9 * uTime + phase)) + 0.08 * storm;
    float bend = lean * sqrt(weight.x);
    point += height * bend * wind;
    point.y -= 0.56 * height * bend * bend;
    normal.y -= 1.5 * bend * dot(wind, normal);

    // Fronds bob from the stem to the tip, each at a time of its own, and stream with the wind. In a storm they flutter as well.
    float reach = 0.5 * height * along * along;
    float beat = 2.9 * uTime + phase + 2.4 * floor(weight.y) - 1.5 * along;
    float bob = (0.05 + 0.07 * gust) * force * sin(beat) + 0.05 * storm * sin(3.7 * beat);
    point.y += reach * bob;
    point += reach * (0.12 * force * (0.3 + gust) + 0.45 * storm) * wind;
    normal -= outward * 2.0 * along * bob * normal.y;
    normal = normalize(normal);
}
