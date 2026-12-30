#include "common.glsl"
#include "style.glsl"
#include "water_surface.glsl"
#include "whirlpool.glsl"
#include "whirlpool_color.glsl"
#include "water_wall.glsl"
#include "storm_sea.glsl"
#include "wake.glsl"
#include "beam.glsl"

in vec3 vWorld;
in vec2 vFlat;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;

// Waves that are only a few pixels long look like grain. The small ones come from levels of the height map which are
// this much coarser than the pixels ask for; close to the camera, where a texel covers many pixels, that changes nothing.
const float CHOP_BIAS = 1.2;
// The finest chop would tear what is mirrored and the lines of light on the bottom to shreds: bend by less of it.
const float CALM_CHOP = 0.4;

uniform mat4 uViewProjection;
uniform vec3 uEye;
uniform vec3 uForward;
uniform mat4 uInvViewProjection;
uniform float uFloorY;
uniform vec2 uViewport;
uniform vec3 uSunDir;
uniform float uRefractiveIndex;
uniform float uSwellHeight; // where all sine waves meet
uniform vec2 uPixelSize;    // of a pixel in the world: a constant part, and a part that grows with the distance
uniform int uSceneReflection;
uniform int uSceneRefraction;
uniform int uUnderwater;
uniform samplerCube uSky;
uniform sampler2D uReflection;
uniform sampler2D uRefraction;
uniform sampler2D uRefractionDepth;

float fresnel(float cosIncident, float eta) // eta = index on our side / index beyond
{
    float g2 = 1.0 / (eta * eta) - 1.0 + cosIncident * cosIncident;
    if (g2 <= 0.0)
        return 1.0; // total internal reflection
    float g = sqrt(g2);
    float a = (g - cosIncident) / (g + cosIncident);
    float b = (cosIncident * (g + cosIncident) - 1.0) / (cosIncident * (g - cosIncident) + 1.0);
    return 0.5 * a * a * (1.0 + b * b);
}

vec3 scenePoint(vec2 uv)
{
    float depth = texture(uRefractionDepth, uv).r;
    vec4 world = uInvViewProjection * vec4(vec3(uv, depth) * 2.0 - 1.0, 1.0);
    vec3 point = world.xyz / world.w;
    if (depth == 1.0 && uUnderwater == 0)
        point.y = uFloorY; // past the end of the floor
    return point;
}

// Screen position of a world point, pulled back softly so that it stays on the screen.
vec2 screenUv(vec3 point, vec2 uv)
{
    vec4 clip = uViewProjection * vec4(point, 1.0);
    vec2 offset = clip.xy / max(clip.w, 0.1) * 0.5 + 0.5 - uv;
    vec2 room = mix(uv, 1.0 - uv, step(0.0, offset));
    return uv + offset * room / (room + abs(offset) + 1e-5);
}

// A step whose edge is one pixel wide at any distance.
float flatStep(float edge, float x)
{
    float w = clamp(fwidth(x), mix(0.3, 1e-4, uComic.x), 1e4); // finite also where a branch leaves the derivative undefined
    return smoothstep(edge - w, edge + w, x);
}

// What a pixel covers of the calm sea, in world units.
struct Footprint {
    vec2 away;    // horizontal unit vector from the eye to the point
    float along;  // size in that direction, stretched where the view is flat
    float across;
};

Footprint footprint(vec3 ray, float distanceToEye)
{
    float across = uPixelSize.x + uPixelSize.y * distanceToEye;
    float slant = uPixelSize.y > 0.0 ? max(abs(ray.y), 1e-4) : 1.0;
    return Footprint(normalize(ray.xz + vec2(1e-6, 0.0)), across / slant, across);
}

// How far one moves along a horizontal unit vector from one pixel to the next.
float pixelStep(Footprint pixel, vec2 direction)
{
    float a = dot(direction, pixel.away);
    return length(vec2(a * pixel.along, sqrt(max(1.0 - a * a, 0.0)) * pixel.across));
}

// Coverage of a line, where x is the distance from its middle. A line thinner than a pixel becomes fainter
// instead of breaking up into dots.
float thinLine(float x, float halfWidth, float pixel)
{
    float drawn = max(halfWidth, 0.5 * pixel);
    return halfWidth / drawn * (1.0 - smoothstep(drawn - 0.5 * pixel, drawn + 0.5 * pixel, x));
}

// The swell without the waves that are too short for the pixels here: height, slopes and the second
// derivative along the direction of travel. Unlike the drawn surface it goes on to the horizon.
vec4 visibleSwell(vec2 xz, vec2 travel, Footprint pixel)
{
    vec4 sum = vec4(0.0);
    // Six waves repeat to the eye when one sees many of them at once: gusts break the pattern.
    float gust = mix(1.0, 0.2 + valueNoise(xz * 0.012 - 0.04 * uTime * travel), smoothstep(uSwellFade.x, uSwellFade.y, length(xz - uSeaCenter)));
    for (int i = 0; i < WAVE_COUNT; ++i) {
        vec2 k = uWaves[i].xy;
        float number = length(k);
        float phase = dot(k, xz) - uWaves[i].z * uTime;
        float amplitude = uWaves[i].w * (1.0 - smoothstep(0.8, 2.4, number * pixelStep(pixel, k / number)));
        float forward = dot(k, travel);
        sum += amplitude * vec4(sin(phase), k * cos(phase), -forward * forward * sin(phase));
    }
    return gust * sum;
}

// Foam strokes along the crests of the swell: thicker where the crest is higher, torn into pieces.
float swellCrest(vec4 swell, vec2 travel, Footprint pixel)
{
    float fromCrest = abs(dot(swell.yz, travel) / min(swell.w, -1e-3)); // world units
    float height = swell.x / max(uSwellHeight, 0.2);
    float size = pixelStep(pixel, travel);
    vec2 p = mat2(travel.x, -travel.y, travel.y, travel.x) * vFlat + vec2(-0.6 * uTime, 0.0);
    float tear = 0.7 * valueNoise(p * vec2(0.7, 0.18)) + 0.3 * mix(valueNoise(p * vec2(2.6, 1.3)), 0.5, smoothstep(0.1, 0.4, size));
    float width = 0.5 * smoothstep(0.15, 0.7, height) * smoothstep(0.42, 0.62, tear + 0.25 * height);
    fromCrest += (0.3 * valueNoise(p * 2.7) - 0.15) * (1.0 - smoothstep(0.1, 0.3, size)); // a ragged edge up close
    return thinLine(fromCrest, width, size) * step(swell.w, 0.0) * (1.0 - smoothstep(0.5, 1.6, size));
}

// Strokes for the far sea: x covers the light ones, y the dark ones. Every cell of a grid that lies still in the
// world holds one, which always lies level in the picture and has a width in pixels.
vec2 cellStrokes(vec2 xz, float level, float grown, float share, Footprint pixel)
{
    float size = exp2(level);
    vec2 cell = floor(xz / size);
    float kind = hash12(cell + 17.0 * level);
    float random = hash12(cell.yx + 17.0 * level + 5.3);
    float reach = 0.2 + 0.2 * random; // half the length, in cells
    float angle = 40.0 * random;
    vec2 fromMiddle = xz - size * (cell + 0.5 + 0.8 * (0.5 - reach) * vec2(cos(angle), sin(angle)));
    float u = dot(fromMiddle, vec2(-pixel.away.y, pixel.away.x)) / (reach * size); // -1 to 1 from end to end
    float v = dot(fromMiddle, pixel.away) / pixel.along - 5.0 * uPixelScale * (fract(7.0 * random) - 0.5) * u * u; // slightly bent
    float glimmer = 0.6 + 0.4 * sin(uTime * (0.4 + random) + 40.0 * kind);
    float thickness = 1.5 * uPixelScale * grown * glimmer * max(1.0 - u * u, 0.0);
    return vec2(thinLine(abs(v), thickness * smoothstep(0.0, 0.1, share - kind), 1.0),
                thinLine(abs(v), thickness * smoothstep(0.0, 0.1, kind - 0.75), 1.0));
}

// The strokes keep about the same distance in the picture: two sizes of cells take turns, and while the strokes
// of one dwindle, those of the other grow.
vec2 farStrokes(vec2 xz, float distanceToEye, float spacing, float share, Footprint pixel)
{
    float octave = 0.5 * log2(spacing * spacing * distanceToEye * pixel.along / uPixelScale);
    float level = floor(octave);
    float turn = octave - level;
    return max(cellStrokes(xz, level, 1.0 - turn, share, pixel), cellStrokes(xz, level + 1.0, turn, share, pixel));
}

// Distance from the lines of a net whose meshes have about size 1.
float net(vec2 p)
{
    vec2 cell = floor(p);
    float nearest = 8.0;
    float second = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 other = cell + vec2(x, y);
            float d = distance(p, other + vec2(hash12(other), hash12(other + 71.7)));
            second = min(second, max(nearest, d));
            nearest = min(nearest, d);
        }
    }
    return second - nearest;
}

// The front of the big wave in flat bands: dark violet at the foot, then the colour of the sea, and clear below
// the crest. sunBehind is 1 where the sun shines through.
vec3 wallFront(vec3 color, Wall wall, float sunBehind)
{
    float front = uWallShare.x * smoothstep(-0.05, 0.12, wall.ahead) * smoothstep(0.1, 0.6, wall.ends);
    // The water stands still while the wave runs through it: what is drawn on it climbs up the front.
    vec2 p = vec2(wall.along, dot(vFlat, uWallDirection));
    p.x += 0.8 * valueNoise(p * vec2(0.25, 0.2));
    float tongues = 0.6 * valueNoise(p * vec2(0.8, 0.10)) + 0.4 * valueNoise(p * vec2(2.1, 0.16)) - 0.5;
    float level = wall.level + 0.30 * tongues * smoothstep(0.02, 0.3, wall.level);

    // Dots lead from the sea ahead of the wave to its dark foot, and from there to the next band.
    vec3 foot = WATER_DEEP * vec3(0.55, 0.45, 0.72);
    color = mix(color, foot, front * comicDots(gl_FragCoord.xy, 7.0, 0.8 * (1.0 - smoothstep(1.2, 2.3, wall.ahead))));
    vec3 face = mix(foot, mix(WATER_DEEP, WATER_SHALLOW, 0.20), flatStep(0.34, level));
    face = mix(face, foot, comicDots(gl_FragCoord.xy, 7.0, 0.9 * (1.0 - smoothstep(0.22, 0.62, level))));
    face = mix(face, mix(WATER_DEEP, WATER_SHALLOW, 0.55), flatStep(0.60, level));
    face = mix(face, mix(1.1 * WATER_SHALLOW, vec3(1.10, 0.42, 0.15), sunBehind), flatStep(0.78, level));
    float strokes = valueNoise(p * vec2(2.6, 0.08) + 9.0) - 1.1 * abs(wall.level - 0.4);
    face = mix(face, 1.3 * face + vec3(0.045, 0.014, 0.05), 0.8 * flatStep(0.58, strokes));
    return mix(color, face, front * flatStep(0.14, level));
}

// The foam of the big wave, 0..1: a torn lip on the crest that opens to a net and runs out in streaks. When the
// wave has broken, the net spreads over the rest of it and dissolves.
float wallFoam(Wall wall)
{
    float broken = 1.0 - uWallShare.x;
    // Down the wall, along the level sea once it has broken.
    float fromCrest = mix((1.0 - wall.level) * uWallHeight.x, abs(wall.ahead) * uWallSize.x, broken);
    vec2 p = vec2(wall.along, sign(wall.ahead) * fromCrest + 1.2 * uTime);
    p += 0.7 * vec2(valueNoise(0.6 * p), valueNoise(0.6 * p + 31.0));

    float fingers = 0.65 * valueNoise(vec2(0.3 * wall.along, 0.5 * uTime)) + 0.35 * valueNoise(vec2(0.9 * wall.along, 0.8 * uTime));
    float reach = mix(0.4, 1.5, fingers * fingers) * (wall.ahead > 0.0 ? 1.0 : 0.6) + broken; // in widths
    float left = max(wall.ends - abs(wall.ahead) / reach, 0.0) * uWallShare.y;
    float lines = mix(0.9, 0.5, broken) * left * left - net(p * vec2(0.62, 0.20));
    return 0.95 * flatStep(0.0, lines) * smoothstep(0.08, 0.16, left);
}

vec3 skyAt(vec3 direction) { return skyFlash(texture(uSky, direction)); }

// The surface in the realistic style: sky in the waves by Schlick's Fresnel term, the sun on a rough surface, and
// light that shines through the crests. mirrored = the picture of the scene in the calmer surface, seen along reflected.
vec3 realWater(vec3 transmitted, vec3 mirrored, vec3 reflected, vec3 ray, vec3 n, float height, float lost, float pixelAlong)
{
    vec3 r = reflect(ray, n);
    r.y = abs(r.y) + 0.01;
    vec3 sky = min(skyAt(r), vec3(3.0));
    float solid = smoothstep(0.02, 0.10, length(mirrored - skyAt(reflected))); // something else than sky is mirrored
    sky = mix(sky, mirrored, uSceneReflection == 1 ? 0.85 * solid * (1.0 - lost) : 0.0);

    float slope = clamp(0.5 + 0.5 * height / max(uSwellHeight, 0.4), 0.0, 1.0);
    float against = max(dot(ray, normalize(vec3(uSunDir.x, 0.0, uSunDir.z))), 0.0);
    vec3 body = transmitted + WATER_SHALLOW * (0.35 * slope * slope + 0.6 * against * against * against * smoothstep(0.55, 1.0, slope)) * sunlight();

    float facing = max(-dot(ray, n), 0.03 + 0.20 * lost);
    vec3 color = mix(body, sky, 0.02 + 0.98 * pow(1.0 - min(facing, 1.0), 5.0));
    vec3 sun = sunInSky(uSunDir);
    sun = normalize(vec3(sun.x, max(sun.y, 0.02), sun.z));
    float roughness = mix(0.16, 0.42, smoothstep(0.05, 8.0, pixelAlong)); // waves too small to be seen
    color += min(0.05 * microfacets(n, -ray, sun, roughness), 6.0) * vec3(11.0, 5.9, 2.6) * sunIsOut();
    return color + vec3(0.8, 0.9, 1.1) * uMood.z * boltGlint(vWorld, reflected);
}

void main()
{
    vec2 uv = gl_FragCoord.xy / uViewport;
    vec3 toPoint = vWorld - uEye;
    float distanceToEye = length(toPoint);
    vec3 ray = toPoint / distanceToEye;
    Footprint pixel = footprint(ray, distanceToEye);
    Wall wall = wallAt(vFlat);
    mat2 perPixel = mat2(dFdx(vFlat), dFdy(vFlat));
    float level = 1.0 - uWallShare.x * smoothstep(0.0, 0.1, wall.level); // 0 on the steep front of the big wave
    // 1 where whole waves disappear in a pixel, which the steep front never does.
    float lost = smoothstep(1.0, 5.0, pixel.along) * level;
    vec3 ripples = uRippleStrength * texture(uRipples, rippleUv(vFlat)).xyz;
    vec3 detail = combineDetail(texture(uHeightMap, detailUvA(vFlat), CHOP_BIAS).xyz, texture(uHeightMap, detailUvB(vFlat), CHOP_BIAS).xyz);
    vec2 travel = normalize(uWaves[0].xy);
    vec4 swell = visibleSwell(vFlat, travel, pixel);
    vec3 broad = swell.xyz + ripples + whirlpoolSurface(vFlat) + wallSurface(wall);
    float upright = wallUpright(wall);

    float side = uUnderwater == 1 ? -1.0 : 1.0;
    vec3 normal = side * wallNormal(broad.yz + detail.yz, upright);
    float eta = uUnderwater == 1 ? uRefractiveIndex : 1.0 / uRefractiveIndex;
    // Unseen waves turn towards the eye as well: a far sea mirrors less, and more of the higher sky.
    float unseen = 0.22 * lost;
    float cosView = length(vec2(max(-dot(ray, normal), 0.02), unseen));
    float mirror = fresnel(cosView, eta);

    // Reflection. The mirrored image shows a point at the place where the point's
    // mirror image would appear, so follow the bent ray for a typical distance.
    vec3 reflected = reflect(ray, normal);
    reflected.y = side * max(side * reflected.y, 0.02);
    vec3 calmer = side * wallNormal(broad.yz + CALM_CHOP * detail.yz, upright);
    vec3 reflection;
    if (uSceneReflection == 1) {
        vec3 picture = reflect(ray, calmer);
        picture.y = side * max(side * picture.y, 0.02);
        vec2 at = screenUv(vWorld + vec3(picture.x, -picture.y, picture.z) * 15.0, uv);
        reflection = texture(uReflection, vec2(at.x, 1.0 - at.y)).rgb;
    } else {
        reflection = uUnderwater == 1 ? WATER_DEEP : skyAt(reflected);
    }
    vec3 horizon = skyAt(vec3(ray.x, 0.01, ray.z));
    vec3 higherSky = vec3(0.7, 0.45, 0.9) * vec3(horizon.rg, max(horizon.b, 0.5 * horizon.r)); // darker, more violet
    if (uUnderwater == 0)
        reflection = mix(reflection, higherSky, smoothstep(2.0, 20.0, pixel.along));

    vec3 bent = refract(ray, calmer, eta);
    if (dot(bent, bent) < 0.5)
        bent = ray;
    vec3 transmitted;
    float shore = 0.0;
    float murk = 1.0; // 0 where the bottom shows clearly
    if (uSceneRefraction == 1) {
        // Find where the bent ray meets the scene, starting from the straight one.
        vec3 straight = scenePoint(uv);
        float steepness = max(abs(bent.y), 0.15);
        vec3 hit = straight;
        vec2 at = uv;
        for (int i = 0; i < 2; ++i) {
            float drop = clamp(side * (vWorld.y - hit.y), 0.0, 20.0);
            at = screenUv(vWorld + bent * drop / steepness, uv);
            hit = scenePoint(at);
        }
        if (dot(hit - vWorld, uForward) < 0.0) { // in front of the water: not visible through it
            at = uv;
            hit = straight;
        }
        transmitted = texture(uRefraction, at).rgb;
        if (uUnderwater == 0) {
            float depth = max(vWorld.y - hit.y, 0.0);
            float path = depth / steepness;
            vec3 body = mix(WATER_SHALLOW, WATER_DEEP, smoothstep(0.0, 16.0, depth));
            murk = max(1.0 - exp(-0.035 * path - 0.003 * depth * depth), lost);
            if (uStyle == STYLE_REALISTIC) {
                // Water swallows red light first. What it scatters back has its own colour.
                vec3 left = exp(-vec3(0.34, 0.11, 0.085) * path) * (1.0 - lost);
                transmitted = transmitted * left + (1.3 * WATER_DEEP + 0.25 * exp(-0.12 * depth) * WATER_SHALLOW) * (1.0 - left);
            } else {
                transmitted = mix(transmitted, body, murk);
            }
            float lap = 0.9 + 0.5 * sin(uTime * 1.3 + 6.0 * valueNoise(vFlat * 0.15));
            // The distance term keeps foam off wave faces with nothing close behind them.
            float gap = max(vWorld.y - straight.y, 0.2 * distance(straight, vWorld));
            shore = 1.0 - smoothstep(0.6, 0.75, gap / lap + 0.5 * valueNoise(vFlat * 1.7 + uTime * 0.4));
        }
    } else if (uUnderwater == 1) {
        transmitted = skyAt(bent);
    } else {
        // The bent ray as if a bright bottom sent it back up to the sky.
        transmitted = mix(skyAt(vec3(bent.x, -bent.y, bent.z)), WATER_DEEP, 0.7);
    }

    // Over a clear bottom the reflection holds back, so that the light on it can be seen from low cameras too.
    float share = (0.12 + 0.75 * mirror) * mix(0.55, 1.0, smoothstep(0.1, 0.6, murk));
    if (uStyle == STYLE_WOODBLOCK && uUnderwater == 0) { // the sea is printed in shades of one blue
        float bright = dot(reflection, vec3(0.3, 0.6, 0.1));
        reflection = byMood(1.0, 0.75, 0.6) * mix(vec3(0.03, 0.12, 0.27), vec3(0.42, 0.62, 0.62), smoothstep(0.15, 1.3, bright));
        share *= 0.75;
    }
    vec3 color = mix(transmitted, reflection, uUnderwater == 1 ? mirror : share);

    if (uUnderwater == 0) {
        float height = swell.x + ripples.x + detail.x;
        float lean = dot(broad.yz + 0.7 * detail.yz, normalize(uSunDir.xz)); // uphill towards the sun = turned away from it
        float tall = ripples.x - uWallHeight.y * wall.level; // the big wave has foam of its own
        float crest;
        float lace = 1.0; // holes in the foam
        if (uStyle == STYLE_REALISTIC) {
            float fine = 1.0 - smoothstep(0.05, 1.2, pixel.along);
            vec2 micro = texture(uHeightMap, 5.3 * detailUvA(vFlat) + 0.03 * uTime).yz + texture(uHeightMap, 3.1 * detailUvB(vFlat) - 0.02 * uTime).yz;
            vec3 glittering = wallNormal(broad.yz + 1.25 * detail.yz + 0.03 * fine * uHeightMapStrength * micro, upright);
            color = realWater(transmitted, reflection, reflected, ray, glittering, height, lost, pixel.along);
            float holes = 0.55 * valueNoise(vFlat * 1.3 + 0.2 * uTime) + 0.30 * valueNoise(vFlat * 3.7) + 0.15 * valueNoise(vFlat * 11.0);
            lace = smoothstep(0.25, 0.60, holes);
            crest = smoothstep(0.35, 1.0, tall) * smoothstep(0.40, 0.70, holes);
            crest = max(crest, 0.8 * smoothstep(0.60, 1.05, height / max(uSwellHeight, 0.4)) * smoothstep(0.45, 0.75, holes));
        } else {
            // Flat bands that follow the relief: dots in the troughs, one tone for slopes that face the
            // sunset and one for the backs of the waves, a pale band on the crests.
            float dots = 0.55 * (1.0 - smoothstep(0.3, 1.6, pixel.along)); // far away, troughs are smaller than the dots
            dots *= smoothstep(0.2, 0.7, murk) * (1.0 - smoothstep(-1.1, 0.4, height));
            color = mix(color, SHADE_INK, 0.45 * halftone(gl_FragCoord.xy, 7.0, uComic.y * dots));
            float tone = mix(0.25, 1.0, murk); // leaves the web of light on a shallow bottom readable
            color = mix(color, color * (uStyle == STYLE_WOODBLOCK ? vec3(0.50, 0.60, 0.74) : vec3(0.66, 0.60, 0.78)), tone * flatStep(0.10, lean));
            color = mix(color, color * 1.15 + sunlight() * vec3(0.09, 0.027, 0.022), tone * flatStep(0.10, -lean));
            color = mix(color, color * 1.2 + sunlight() * vec3(0.07, 0.020, 0.03), tone * flatStep(0.55, height));
            // Paper-cut glitter: the reflected ray only has to come near the sun's direction, more loosely in height.
            vec3 flatRay = normalize(reflected * vec3(1.0, 0.45, 1.0));
            vec3 flatSun = normalize(sunInSky(uSunDir) * vec3(1.0, 0.45, 1.0));
            float glint = smoothstep(0.9915, 0.9925, dot(flatRay, flatSun));
            color = mix(color, mix(vec3(1.25, 0.72, 0.26), vec3(1.25, 0.42, 0.12), uMood.x), 0.92 * glint * sunIsOut() * (1.0 - lost));
            color = mix(color, vec3(1.6, 1.4, 1.8), 0.9 * uMood.z * boltGlint(vWorld, reflected));
            // Broken foam on tall crests, more of it the taller they are, and a faint line along every ring.
            float patches = valueNoise(vFlat * 0.9 + uTime * 0.5);
            crest = smoothstep(0.35, 0.9, tall) * smoothstep(0.0, 0.1, patches - 0.5 + 0.15 * smoothstep(1.2, 3.0, tall));
            float ridge = 1.0 - flatStep(0.03, length(ripples.yz));
            // Relative to the surroundings: a passing wave leaves the water raised for a while.
            float local = ripples.x - uRippleStrength * textureLod(uRipples, rippleUv(vFlat), 4.0).x;
            crest = max(crest, 0.5 * ridge * flatStep(0.08, local));
            crest = max(crest, swellCrest(swell, travel, pixel));
        }
        // The foam of the big wave replaces the patches around it until it has almost dissolved.
        crest *= 1.0 - smoothstep(0.0, 0.25, uWallShare.y) * smoothstep(0.0, 0.05, wall.level);
        float foam = 0.85 * max(max(lace * shore, crest), lace * wakeFoam(vFlat, pixel.away, pixel.along, pixel.across));
        if (uWallShare.y > 0.0 && abs(wall.ahead) < 4.0) {
            float sunBehind = smoothstep(0.0, 0.8, dot(pixel.away, normalize(uSunDir.xz))) * (1.0 - uMood.y);
            if (uStyle != STYLE_REALISTIC)
                color = wallFront(color, wall, sunBehind);
            foam = max(foam, wallFoam(wall));
        }
        color += beamLight(vWorld, vec3(0.0, 1.0, 0.0)) * (color + vec3(0.30, 0.12, 0.02));
        // The lamps and their cones appear as on a calmer sea, in level strokes. On single waves they would be
        // scattered all over it.
        vec3 calm = wallNormal(0.3 * broad.yz, upright);
        float lamps = beamMirror(vWorld, reflect(ray, calm), calm);
        if (lamps > 0.01)
            color = mix(color, BEAM_COLOR, 0.85 * farStrokes(vFlat - 0.8 * uTime * travel, distanceToEye, 0.75, lamps, pixel).x);
        // The steep front would stretch the rings of the rain.
        foam = max(foam, rainRings(vFlat, distanceToEye) * (1.0 - uWallShare.x * smoothstep(0.0, 0.1, wall.level)));
        color = mix(color, FOAM_COLOR, foam);
        color = whirlpoolColor(color, vFlat, perPixel, lean);

        if (lost > 0.0 && uStyle != STYLE_REALISTIC) {
            // Where the waves are too small to be drawn, a few long strokes stand for them.
            float underSun = smoothstep(0.970, 0.998, dot(pixel.away, normalize(uSunDir.xz))) * (1.0 - uMood.y);
            vec2 place = vFlat - 0.8 * uTime * travel;
            vec2 stroke = farStrokes(place, distanceToEye, 2.0, mix(0.35, 0.9, underSun), pixel);
            if (underSun > 0.0)
                stroke.x = max(stroke.x, farStrokes(place, distanceToEye, 1.0, 1.1 * underSun, pixel).x);
            color = mix(color, SHADE_INK, 0.4 * lost * stroke.y);
            color = mix(color, mix(horizon, vec3(1.25, 0.72, 0.26), underSun), mix(0.7, 0.95, underSun) * lost * stroke.x);
        }
        color = styleFog(color, horizon, distanceToEye);
    } else {
        color = mix(WATER_DEEP, color, exp(-0.03 * distanceToEye));
    }

    fragColor = vec4(color, 1.0);
    // Without the fine detail, which edge detection would turn into noise; far away it would do so with every ripple.
    fragNormal = vec4(side * wallNormal(broad.yz, upright) * 0.5 + 0.5, 1.0 - level * smoothstep(0.3, 1.2, pixel.along));
}
