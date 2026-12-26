// What the wind does to palms and flags. Shared by the scene and the shadow pass, so that shadows move
// with the trees. Needs common.glsl: uMood.w is 0 = still, 1 = breeze, 2 = storm.
// The uv of a model that sways tells how:
//   x  palm: 0 at the foot of the trunk to 1 at its top and in the whole crown; flag: -1
//   y  trunk: 0; crown: number of the frond, from 1, plus the way along it, from 0 to just below 1
//      flag: the way along the cloth from the pole

uniform float uTime;
uniform vec3 uCrown; // where the fronds of a palm begin, in the coordinates of its model

const vec3 WIND = vec3(0.984, 0.0, 0.177); // over the sea, as kWindDirection in world/Weather.h
const vec3 UP = vec3(0.0, 1.0, 0.0);

// 0..1. Gusts are broad patches of noise that travel with the wind, so they run over an island as one wave.
float gustAt(vec2 xz)
{
    vec2 place = vec2(dot(xz, WIND.xz), dot(xz, vec2(-WIND.z, WIND.x)));
    return smoothstep(0.25, 0.75, valueNoise(vec2(0.024 * place.x - 0.6 * uTime, 0.013 * place.y + 7.0)));
}

// v turned around the axis a, by as many radians as a is long.
vec3 turned(vec3 v, vec3 a)
{
    float angle = max(length(a), 1e-5);
    vec3 axis = a / angle;
    return mix(dot(axis, v) * axis, v, cos(angle)) + sin(angle) * cross(axis, v);
}

void swayPalm(mat4 model, vec2 weight, inout vec3 point, inout vec3 normal)
{
    vec3 root = model[3].xyz;
    vec3 crown = (model * vec4(uCrown, 1.0)).xyz;
    float force = uMood.w;
    float storm = max(force - 1.0, 0.0);
    float gust = gustAt(root.xz);
    float phase = 6.283 * hash12(root.xz);

    // The trunk is a rod held at its foot: it leans more and more towards the top, which comes down a little.
    float lean = force * (0.02 + 0.05 * gust + 0.018 * sin(1.9 * uTime + phase)) + 0.08 * storm;
    float bend = lean * sqrt(weight.x);
    vec3 shift = (crown.y - root.y) * weight.x * (bend * WIND - 0.56 * bend * bend * UP);
    vec3 turn = 1.5 * bend * cross(UP, WIND);

    if (weight.y >= 1.0) {
        // A frond turns around the top of the trunk, the further out the more: it bends and keeps its length.
        // It bobs at a time of its own, streams with the wind and flutters at its tip.
        float number = floor(weight.y);
        float along = fract(weight.y);
        float beat = (2.6 + 0.8 * fract(0.618 * number)) * uTime + phase + 2.4 * number - 1.5 * along;
        float bob = force * (0.07 + 0.08 * gust) * sin(beat) + (0.03 * force + 0.05 * storm) * along * sin(3.7 * beat);
        float stream = 0.10 * force * (0.3 + gust) + 0.5 * storm * (0.6 + 0.4 * gust);
        vec3 arm = point - crown;
        vec3 pulled = along * cross(normalize(arm + 1e-4), stream * WIND + bob * UP);
        point = crown + turned(arm, turn + pulled);
        turn += 2.0 * pulled; // the slope of a curve whose points turn in proportion to their distance
    }
    point += shift;
    normal = turned(normal, turn);
}

void swayFlag(mat4 model, float along, inout vec3 point, inout vec3 normal)
{
    vec3 root = model[3].xyz;
    vec3 side = normalize(model[0].xyz);
    vec3 outward = normalize(model[2].xyz);
    float force = uMood.w;
    // Without wind the cloth hangs down along the pole.
    float droop = 1.4 * exp(-2.0 * force * (0.6 + 0.4 * gustAt(root.xz)));
    // Waves run from the pole to the end and grow on their way. A storm adds shorter and faster ones.
    vec2 number = vec2(7.0, 11.0);
    vec2 wave = number * along - vec2(9.0, 19.0) * uTime + root.x;
    vec2 height = vec2(0.13 * min(force, 1.0), 0.07 * max(force - 1.0, 0.0));
    float swing = dot(height, sin(wave));
    float slope = swing + along * dot(height * number, cos(wave));
    vec3 shift = swing * side + (cos(droop) - 1.0) * outward - (sin(droop) + 0.6 * dot(height, cos(wave))) * UP;
    point += along * length(model[2].xyz) * shift;
    normal = normalize(normal - slope * dot(side, normal) * outward);
}

// Moves a point in the world and turns its normal.
void sway(mat4 model, vec2 weight, inout vec3 point, inout vec3 normal)
{
    if (weight.x < 0.0)
        swayFlag(model, weight.y, point, normal);
    else
        swayPalm(model, weight, point, normal);
}
