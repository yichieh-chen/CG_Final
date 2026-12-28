#include "app/TourStops.h"

#include "core/Models.h"
#include "render/WaterSim.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

namespace tour {

namespace {

// Items of the grading sheet
constexpr const char* kSpline = "BASIC SPLINE SYSTEM";
constexpr const char* kWaterSurface = "WATER SURFACE";
constexpr const char* kShaders = "REALLY COOL SHADERS";
constexpr const char* kHacks = "HACK RENDERING AND PERFORMANCE TRICKS";
constexpr const char* kComic = "NON-PHOTOREALISTIC RENDERING";
constexpr const char* kTexturing = "VERY ADVANCED TEXTURING";
constexpr const char* kParametric = "PARAMETRIC INSTANCING";
constexpr const char* kSweep = "SWEEP OBJECTS";
constexpr const char* kSubdivision = "SUBDIVISION";
constexpr const char* kModeling = "OTHER MODELING METHODS";
constexpr const char* kAnimation = "ANIMATION TECHNIQUES";
constexpr const char* kCool = "SOMETHING COOL";
constexpr const char* kArtistic = "ARTISTIC POINTS";
constexpr const char* kGame = "MAKE IT A GAME";

const Gauge kSpeed{"SPEED", 50.0f, [](const Targets& t) { return t.world.train.speed(); }};
const Gauge kDrawCalls{"DRAW CALLS", 3000.0f, [](const Targets& t) { return static_cast<float>(t.stats.drawCalls); }, true};
const Gauge kTriangles{"THOUSAND TRIANGLES", 2200.0f, [](const Targets& t) { return 0.001f * static_cast<float>(t.stats.triangles); }, true};
const Gauge kRailSamples{"POINTS ON THE RAILS", 800.0f, [](const Targets& t) { return static_cast<float>(t.stage.railSamples()); }, true};

// Spaces in which a camera can move

glm::mat4 engine(const Targets& t)
{
    return t.world.train.carPose(t.world.track, 0).body;
}

glm::mat4 firstCar(const Targets& t)
{
    return t.world.train.carPose(t.world.track, 1).body;
}

glm::mat4 middleOfBirds(const Targets& t)
{
    const std::vector<Gull>& gulls = t.world.flock.gulls();
    glm::vec3 sum(0.0f);
    for (const Gull& gull : gulls)
        sum += gull.position;
    return glm::translate(glm::mat4(1.0f), sum / static_cast<float>(std::max<size_t>(gulls.size(), 1)));
}

// Level with the sea, with Z in the given direction.
glm::mat4 facing(const glm::vec3& place, const glm::vec3& direction)
{
    return glm::rotate(glm::translate(glm::mat4(1.0f), place), std::atan2(direction.x, direction.z), glm::vec3(0.0f, 1.0f, 0.0f));
}

bool anArmReaches(const Targets& t)
{
    const std::vector<Tentacle>& arms = t.stage.boss().tentacles();
    return std::any_of(arms.begin(), arms.end(), [](const Tentacle& arm) { return arm.reaching() > 0.0f; });
}

// Z points to the middle of the world, and there is the track.
glm::mat4 inFrontOfBoss(const Targets& t)
{
    const glm::vec3& home = t.stage.boss().logic().home();
    return facing(home, -home);
}

// Z points to where the wave of the boss runs.
glm::mat4 waveFront(const Targets& t)
{
    const BossLogic::Wave& wave = t.stage.boss().logic().wave();
    const glm::vec2 front = wave.origin + wave.travelled * wave.direction;
    return facing({front.x, 0.0f, front.y}, {wave.direction.x, 0.0f, wave.direction.y});
}

// Where the track is broken. Z points to the middle of the world.
glm::mat4 gap(const Targets& t)
{
    const glm::vec3& place = t.stage.boss().logic().repairTarget();
    return facing(place, -place);
}

// The arc length of the point that was pulled back.
float mendedPlace(const Targets& t)
{
    const std::vector<ControlPoint>& points = t.world.track.points();
    const glm::vec3& target = t.stage.boss().logic().repairTarget();
    size_t nearest = 0;
    for (size_t i = 1; i < points.size(); ++i) {
        if (glm::distance(points[i].position, target) < glm::distance(points[nearest].position, target))
            nearest = i;
    }
    return t.world.track.arcLengthAt(static_cast<float>(nearest));
}

float smooth(float from, float to, float x)
{
    const float t = glm::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

std::string capitals(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

// The stops, in the order of the tour

Stop opening()
{
    Stop stop{"GUIDED TOUR", "Every model, picture and sound here is made by code.", kArtistic, 7.0f, 3.0f};
    stop.headline = "SEA TRAIN";
    stop.trainAt = 362.0f;
    stop.speed = 18.0f; // it stays in the picture
    stop.shots = {{0.0f, View::World, {{0.0f, {-40.0f, 33.0f, 0.0f}, 190.0f, 4.5f, 158.0f}, {7.0f, {-34.0f, 32.0f, 0.0f}, 178.0f, 4.0f, 142.0f}}}};
    return stop;
}

// A star of ten points, so that corners and bends are easy to see. The hand adds one more point and
// pulls it out.
constexpr int kStarPoints = 10;
constexpr int kPointBefore = 2;
const glm::vec3 kPointHome{81.0f, 20.0f, -7.0f};

std::vector<ControlPoint> star()
{
    std::vector<ControlPoint> points;
    for (int i = 0; i < kStarPoints; ++i) {
        const float angle = glm::radians(-90.0f + 36.0f * static_cast<float>(i));
        const float radius = i % 2 ? 62.0f : 108.0f;
        points.push_back({{radius * std::cos(angle), i % 2 ? 16.0f : 24.0f, radius * std::sin(angle)}});
    }
    return points;
}

glm::vec3 pulledPoint(float seconds)
{
    return kPointHome + smooth(1.1f, 2.3f, seconds) * glm::vec3(52.0f, 0.0f, 24.0f);
}

Stop curves()
{
    Stop stop{"FOUR KINDS OF SPLINES", "The same points, four rules: from hard corners to soft bends.", kSpline, 10.5f, 7.6f};
    stop.shots = {{0.0f, View::Top, {{0.0f, {0.0f, 0.0f, 16.0f}, 0.0f, 0.0f, 152.0f}, {10.5f, {4.0f, 0.0f, 15.0f}, 0.0f, 0.0f, 144.0f}}}};
    stop.cues = {
        {0.0f, "TOP VIEW", Tone::Plain, [](Targets& t) {
             t.world.track.setPoints(star());
             t.view.controlPoints = true;
         }},
        {0.7f, "ADD AND MOVE POINTS", Tone::Plain, [](Targets& t) { t.view.selectedPoint = t.world.track.insertAfter(kPointBefore); }},
        {3.0f, "LINEAR: C0", Tone::Off, [](Targets& t) {
             t.view.selectedPoint = -1;
             t.world.track.setCurveType(CurveType::Linear);
         }},
        {4.9f, "CARDINAL: C1", Tone::Plain, [](Targets& t) { t.world.track.setCurveType(CurveType::Cardinal); }},
        {6.8f, "CUBIC B-SPLINE: C2", Tone::On, [](Targets& t) { t.world.track.setCurveType(CurveType::BSpline); }},
        {8.7f, "INTERPOLATING: C2", Tone::On, [](Targets& t) { t.world.track.setCurveType(CurveType::Interpolating); }},
    };
    stop.animate = [](Targets& t, float seconds) {
        if (seconds > 0.8f && seconds < 2.4f)
            t.world.track.setPoint(kPointBefore + 1, {pulledPoint(seconds)});
    };
    stop.marks = [](const Targets&, float seconds) {
        Marks marks;
        if (seconds < 3.0f)
            marks.hand = Hand{pulledPoint(seconds), seconds > 0.8f && seconds < 2.4f};
        return marks;
    };
    return stop;
}

Stop arcLength()
{
    Stop stop{"EVEN SPEED BY ARC LENGTH", "The points are far apart or close, but the speed stays the same.", kSpline, 8.0f, 6.6f};
    stop.track = "uneven_flat.txt";
    stop.trainAt = 10.0f;
    stop.cars = 2;
    stop.shots = {{0.0f, View::World, {{0.0f, {76.0f, 2.0f, 79.0f}, -14.0f, 32.0f, 74.0f}, {4.0f, {70.0f, 2.0f, 80.0f}, 2.0f, 32.0f, 76.0f}, {8.0f, {30.0f, 2.0f, 90.0f}, 8.0f, 32.0f, 86.0f}}}};
    stop.cues = {
        {0.0f, "ARC LENGTH OFF", Tone::Off, [](Targets& t) {
             t.view.controlPoints = true;
             t.world.train.useArcLength = false;
         }},
        {4.4f, "ARC LENGTH ON", Tone::On, [](Targets& t) { t.world.train.useArcLength = true; }},
    };
    stop.gauges = {kSpeed};
    return stop;
}

Stop gravity()
{
    Stop stop{"WHEELS AND GRAVITY", "Every wheel stands on the rails. Downhill the train gets faster.", kSpline, 10.0f, 6.0f};
    stop.track = "big_drop.txt";
    stop.trainAt = 188.0f;
    stop.speed = 12.0f;
    stop.gravity = true;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 0.5f, 0.0f}, 60.0f, 6.0f, 15.0f}, {2.8f, {0.0f, 0.5f, -5.0f}, 78.0f, 9.0f, 16.0f}}, engine},
        {2.8f, View::World, {{2.8f, {-26.0f, 40.0f, 58.0f}, 22.0f, 6.0f, 62.0f}, {5.4f, {-14.0f, 26.0f, 68.0f}, 14.0f, 9.0f, 66.0f}}},
        {5.4f, View::World, {{5.4f, {0.0f, 2.0f, 0.0f}, 24.0f, 14.0f, 13.0f}, {7.3f, {0.0f, 2.0f, -2.0f}, 40.0f, 18.0f, 15.0f}}, firstCar},
        {7.3f, View::Train, {{7.3f, {}, 0.0f, -14.0f, 0.0f}, {8.6f, {}, 0.0f, -34.0f, 0.0f}, {10.0f, {}, 0.0f, -8.0f, 0.0f}}},
    };
    stop.cues = {
        {0.0f, "WHEELS ROLL AND STEER", Tone::Plain},
        {2.8f, "GRAVITY", Tone::On},
        {5.4f, "HANDS UP!", Tone::On, nullptr, kAnimation},
        {7.3f, "TRAIN VIEW", Tone::Plain, nullptr, kSpline},
    };
    stop.gauges = {kSpeed};
    return stop;
}

// For a faster camera: the train is a second ahead, so that it dives when the camera is there.
Stop quickRide()
{
    Stop stop = gravity();
    stop.trainAt += 12.0f;
    return stop;
}

// The hand draws a heart around the main island, seen from above.
constexpr float kPenDown = 0.6f;
constexpr float kPenUp = 4.0f;
constexpr float kTrackDone = 5.1f; // the control points have come up and were seen

glm::vec3 heart(float share)
{
    const float a = glm::pi<float>() - glm::two_pi<float>() * share; // from the tip, where the train will then be in front
    const float x = 16.0f * std::pow(std::sin(a), 3.0f);
    const float y = 13.0f * std::cos(a) - 5.0f * std::cos(2.0f * a) - 2.0f * std::cos(3.0f * a) - std::cos(4.0f * a);
    return {6.2f * x, 0.0f, -6.2f * y - 24.0f};
}

// A real hand shakes a little. The tool has to cope with that.
glm::vec3 penAt(float seconds)
{
    const float shaking = smooth(kPenDown, kPenDown + 0.4f, seconds) * (1.0f - smooth(kPenUp - 0.2f, kPenUp, seconds));
    const glm::vec3 off(1.8f * std::sin(11.0f * seconds) + 0.9f * std::sin(31.0f * seconds), 0.0f,
                        1.6f * std::sin(13.0f * seconds + 2.0f) + 0.9f * std::sin(37.0f * seconds));
    return heart(0.985f * smooth(kPenDown, kPenUp, seconds)) + shaking * off;
}

Stop drawnTrack()
{
    Stop stop{"DRAW YOUR OWN TRACK", "One line with the mouse becomes a smooth track for the train.", kCool, 8.5f, 6.8f};
    stop.track = "reset.txt";
    stop.trainAt = 0.0f;
    stop.shots = {
        {0.0f, View::Top, {{0.0f, {0.0f, 0.0f, 22.0f}, 0.0f, 0.0f, 148.0f}}},
        {kTrackDone, View::World, {{kTrackDone, {0.0f, 0.0f, 22.0f}, 0.0f, 85.0f, 317.0f}, {6.7f, {4.0f, 5.0f, 14.0f}, 6.0f, 42.0f, 172.0f}, {8.5f, {8.0f, 7.0f, 12.0f}, 12.0f, 34.0f, 150.0f}}}, // the map tilts
    };
    stop.cues = {
        {0.0f, "DRAW A LINE", Tone::Plain, [](Targets& t) { t.sketch.start(t.world); }},
        {kPenUp, "A TRACK!", Tone::On, [](Targets& t) { t.view.controlPoints = true; }},
        {kTrackDone, "", Tone::On, [](Targets& t) { t.view.controlPoints = false; }},
    };
    stop.animate = [](Targets& t, float seconds) {
        if (!t.sketch.active())
            return;
        const glm::vec3 pen = penAt(seconds);
        t.sketch.update(t.world, {{pen.x, 200.0f, pen.z}, {0.0f, -1.0f, 0.0f}}, seconds > kPenDown && seconds < kPenUp);
    };
    stop.marks = [](const Targets&, float seconds) {
        Marks marks;
        if (seconds < kTrackDone)
            marks.hand = Hand{penAt(seconds), seconds > kPenDown && seconds < kPenUp};
        return marks;
    };
    return stop;
}

Stop waves()
{
    Stop stop{"THREE KINDS OF WAVES", "Sine waves, a height map, and stones that make real rings.", kWaterSurface, 9.0f, 7.0f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {20.0f, 0.0f, 84.0f}, 16.0f, 14.0f, 62.0f}, {9.0f, {20.0f, 0.0f, 78.0f}, -4.0f, 17.0f, 60.0f}}}};
    stop.cues = {
        {0.0f, "FLAT", Tone::Off, [](Targets& t) { t.water.sineWaves = t.water.heightMap = t.water.waveEquation = false; }},
        {1.6f, "SINE WAVES", Tone::On, [](Targets& t) { t.water.sineWaves = true; }},
        {3.6f, "+ HEIGHT MAP", Tone::On, [](Targets& t) { t.water.heightMap = true; }},
        {5.4f, "+ WAVE EQUATION", Tone::On, [](Targets& t) {
             t.water.waveEquation = true;
             t.stage.throwStone({12.0f, 0.0f, 92.0f}, 2.0f);
         }},
        {6.4f, "", Tone::On, [](Targets& t) { t.stage.throwStone({38.0f, 0.0f, 78.0f}, 1.5f); }},
    };
    return stop;
}

Stop mirror()
{
    Stop stop{"REFLECTION AND REFRACTION", "The sea mirrors the land, shows its ground and bends the light.", kWaterSurface, 9.5f, 8.8f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {73.0f, 6.0f, 39.0f}, 34.0f, 2.4f, 68.0f}, {4.2f, {66.0f, 6.0f, 37.0f}, 28.0f, 2.6f, 76.0f}}},
        {4.2f, View::World, {{4.2f, {44.0f, -4.0f, 28.0f}, 60.0f, 38.0f, 42.0f}, {9.5f, {42.0f, -4.0f, 32.0f}, 40.0f, 44.0f, 38.0f}}},
    };
    stop.cues = {
        {0.0f, "MIRRORS ONLY THE SKY", Tone::Off, [](Targets& t) {
             t.water.sineAmplitude = 0.35f; // a calm sea is the better mirror
             t.water.heightMapStrength = 0.35f;
             t.water.sceneReflection = false;
         }},
        {1.8f, "REFLECTION ON", Tone::On, [](Targets& t) { t.water.sceneReflection = true; }},
        {4.2f, "REFRACTION OFF", Tone::Off, [](Targets& t) { t.water.sceneRefraction = t.water.caustics = false; }},
        {5.8f, "REFRACTION ON", Tone::On, [](Targets& t) { t.water.sceneRefraction = true; }},
        {7.6f, "+ CAUSTICS", Tone::On, [](Targets& t) { t.water.caustics = true; }},
    };
    return stop;
}

// The attack of the last phase, without a dragon and without a train to hold.
Stop whirlpool()
{
    Stop stop{"A HOLE IN THE SEA", "The sea turns into a funnel. A heart beats in the middle of it.", kWaterSurface, 8.0f, 6.0f};
    const glm::vec3 hole{88.0f, 0.0f, 72.0f};
    stop.track = "three_tunnels.txt";
    stop.boats = false;
    stop.waits = true; // or the heart would burst before one has looked at it
    stop.trainAt = 850.0f;
    stop.speed = 12.0f;
    stop.warmUp = 1.8f; // it is about to open
    stop.shots = {{0.0f, View::World, {{0.0f, hole, 40.0f, 64.0f, 62.0f}, {2.2f, hole, 34.0f, 54.0f, 56.0f}, {5.0f, hole, 20.0f, 20.0f, 41.0f}, {8.0f, hole + glm::vec3(0.0f, 1.0f, 0.0f), 6.0f, 18.0f, 43.0f}}}};
    stop.cues = {
        {0.0f, "WHIRLPOOL", Tone::Plain, [hole](Targets& t) { t.stage.openWhirlpool(hole); }},
        {6.8f, "THE HEART BURSTS", Tone::Off},
    };
    return stop;
}

Stop comic()
{
    Stop stop{"DRAWN LIKE A COMIC", "Flat colours, dots in the shade, ink lines and speed lines.", kComic, 9.5f, 7.4f};
    stop.trainAt = 655.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {0.0f, 1.0f, -10.0f}, 44.0f, 8.0f, 34.0f}, {5.4f, {0.0f, 1.0f, -10.0f}, 34.0f, 8.0f, 32.0f}, {9.5f, {0.0f, 1.0f, -8.0f}, 18.0f, 8.0f, 30.0f}}, engine}};
    stop.cues = {
        {0.0f, "NO COMIC", Tone::Off, [](Targets& t) { t.post.outline = t.post.bands = t.post.dots = false; }},
        {1.8f, "+ FLAT BANDS", Tone::On, [](Targets& t) { t.post.bands = true; }},
        {3.2f, "+ HALFTONE DOTS", Tone::On, [](Targets& t) { t.post.dots = true; }},
        {4.6f, "+ INK LINES", Tone::On, [](Targets& t) { t.post.outline = true; }},
        {6.4f, "+ SPEED LINES", Tone::On},
    };
    stop.animate = [](Targets& t, float seconds) {
        const float dash = smooth(6.4f, 7.0f, seconds) * (1.0f - smooth(8.7f, 9.3f, seconds));
        t.post.dashStrength = dash;
        t.world.train.boost = 25.0f * dash;
    };
    return stop;
}

// At dusk, when the headlight shows the stone best.
Stop rock()
{
    Stop stop{"ROCK WITH DEPTH", "The wall is flat. Textures alone make it look rough and deep.", kTexturing, 9.5f, 6.8f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 44.0f;
    stop.speed = 4.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {
        {0.0f, View::Train, {{0.0f, {}, 0.0f, 0.0f, 0.0f}}},
        // From near by, along the wall that the headlight meets
        {3.2f, View::World, {{3.2f, {-5.2f, 3.1f, 20.6f}, 142.0f, -2.0f, 9.6f}, {9.5f, {-5.2f, 3.1f, 20.6f}, 126.0f, -2.0f, 8.8f}}, engine, nullptr, true},
    };
    const auto flatWall = [](Targets& t) { t.rockRelief = t.parallax = false; };
    stop.cues = {
        {0.0f, "HEADLIGHT OFF", Tone::Off, [](Targets& t) { t.headlight = false; }},
        {1.4f, "HEADLIGHT ON", Tone::On, [](Targets& t) { t.headlight = true; }},
        {3.2f, "FLAT WALL", Tone::Off, [flatWall](Targets& t) {
             t.world.train.place(t.world.track, 86.0f);
             flatWall(t);
         }},
        {4.6f, "+ NORMAL MAP", Tone::On, [](Targets& t) { t.rockRelief = true; }},
        {6.0f, "+ PARALLAX", Tone::On, [](Targets& t) { t.parallax = true; }},
        {7.6f, "FLAT WALL", Tone::Off, flatWall},
        {8.3f, "ALL ON", Tone::On, [](Targets& t) { t.rockRelief = t.parallax = true; }},
    };
    return stop;
}

// Six drops that circle around each other and melt into one surface.
void moveInk(World& world, const glm::vec3& middle, float seconds)
{
    world.ink.clear();
    for (int i = 0; i < 6; ++i) {
        const float k = static_cast<float>(i);
        const float angle = 0.9f * seconds + 1.05f * k;
        const float radius = 2.5f + 2.0f * std::sin(0.8f * seconds + 1.7f * k);
        world.ink.push_back({middle + glm::vec3(radius * std::cos(angle), 1.6f * std::sin(1.3f * seconds + 2.1f * k), radius * std::sin(angle)), 1.7f});
    }
}

constexpr float kLookAtSun = 5.4f;

Stop shaders()
{
    Stop stop{"PIXELS, INK AND GLOW", "A monster falls apart, drops of ink melt, and the sun glows.", kShaders, 9.0f, 3.4f};
    const glm::vec3 stand = Showcase::kCenter;
    stop.track = "three_tunnels.txt";
    stop.boats = false;
    stop.trainAt = 380.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, stand + glm::vec3(8.0f, 6.0f, 0.0f), 0.0f, 5.0f, 34.0f}, {kLookAtSun, stand + glm::vec3(8.0f, 6.0f, 0.0f), 16.0f, 8.0f, 32.0f}}},
        {kLookAtSun, View::World, {{kLookAtSun, {0.0f, 47.0f, 0.0f}, 207.0f, -5.0f, 122.0f}, {9.0f, {0.0f, 47.0f, 0.0f}, 200.0f, -5.0f, 118.0f}}},
    };
    stop.cues = {
        {0.0f, "METABALL INK", Tone::On, [](Targets& t) { t.showcase.visible = true; }},
        {2.2f, "PIXEL SHATTER", Tone::On, [](Targets& t) { t.stage.shatterCreature(); }},
        {kLookAtSun, "SKY SHADER", Tone::Plain, [](Targets& t) {
             t.showcase.visible = false;
             t.world.ink.clear();
             t.post.bloom = false;
             t.post.bloomStrength = 1.1f;
         }},
        {6.2f, "+ BLOOM", Tone::On, [](Targets& t) { t.post.bloom = true; }},
        {7.2f, "BLOOM OFF", Tone::Off, [](Targets& t) { t.post.bloom = false; }},
        {7.9f, "BLOOM ON", Tone::On, [](Targets& t) { t.post.bloom = true; }},
    };
    stop.animate = [stand](Targets& t, float seconds) {
        if (seconds < kLookAtSun)
            moveInk(t.world, stand + glm::vec3(16.0f, 7.0f, 2.0f), seconds);
    };
    return stop;
}

// The same without the sun.
Stop pixels()
{
    Stop stop = shaders();
    stop.title = "PIXELS AND INK";
    stop.look = "A monster falls apart into pixels. Drops of ink melt into one.";
    stop.seconds = kLookAtSun;
    return stop;
}

Stop lessWork(const std::vector<PerformanceTrick>& tricks)
{
    Stop stop{"SAME PICTURE, LESS WORK", "Every trick saves triangles or draw calls. Watch the numbers.", kHacks, 9.5f, 6.6f};
    stop.trainAt = 60.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {10.0f, 12.0f, 10.0f}, -20.0f, 14.0f, 175.0f}, {9.5f, {10.0f, 12.0f, 10.0f}, -6.0f, 12.0f, 165.0f}}}};
    stop.cues = {{0.0f, "ALL TRICKS OFF", Tone::Off, [](Targets& t) {
                      for (const PerformanceTrick& trick : t.tricks)
                          *trick.on = false;
                  }}};
    constexpr float kFirst = 1.6f;
    constexpr float kLast = 6.4f;
    for (size_t i = 0; i < tricks.size(); ++i) {
        const float at = kFirst + (kLast - kFirst) * static_cast<float>(i) / static_cast<float>(tricks.size());
        stop.cues.push_back({at, i == 0 ? "ONE BY ONE" : "", Tone::On, [i](Targets& t) { *t.tricks[i].on = true; }});
    }
    stop.cues.push_back({kLast + 0.4f, "QUALITY: LOW", Tone::Plain, [](Targets& t) { t.stage.setQuality(Quality::Low); }});
    stop.cues.push_back({kLast + 1.7f, "QUALITY: HIGH", Tone::Plain, [](Targets& t) { t.stage.setQuality(Quality::High); }});
    stop.gauges = {kDrawCalls, kTriangles};
    stop.marks = [](const Targets& t, float) {
        Marks marks;
        for (const PerformanceTrick& trick : t.tricks)
            marks.checks.push_back({capitals(trick.name), *trick.on});
        return marks;
    };
    return stop;
}

Stop sweep()
{
    Stop stop{"SWEPT ALONG THE CURVE", "A flat shape moves along the track: rails, tunnel, whale ribs.", kModeling, 8.5f, 3.6f};
    stop.trainAt = 28.0f; // it comes when the tunnel has been seen
    stop.shots = {
        {0.0f, View::World, {{0.0f, {-60.0f, 22.0f, 82.0f}, -30.0f, 40.0f, 50.0f}, {4.6f, {-68.0f, 19.0f, 77.0f}, -40.0f, 36.0f, 46.0f}}},
        {4.6f, View::World, {{4.6f, {-100.0f, 13.0f, 44.0f}, 16.0f, 14.0f, 40.0f}, {8.5f, {-98.0f, 14.0f, 46.0f}, 4.0f, 16.0f, 40.0f}}},
    };
    stop.cues = {
        {0.0f, "EVEN SPACING", Tone::Off, [](Targets& t) {
             t.view.samplePoints = true;
             t.view.adaptiveRails = false;
         }},
        {2.2f, "ADAPTIVE SPACING", Tone::On, [](Targets& t) { t.view.adaptiveRails = true; }},
        {4.6f, "TUNNEL AND RIBS", Tone::Plain, [](Targets& t) { t.view.samplePoints = false; }, kSweep},
    };
    stop.gauges = {kRailSamples};
    return stop;
}

const glm::vec3 kBuildingSite{8.0f, 0.0f, 150.0f};

std::string numbered(const char* name, float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%s %.0f", name, static_cast<double>(value));
    return text;
}

std::shared_ptr<const MeshData> shared(MeshData mesh)
{
    return std::make_shared<const MeshData>(std::move(mesh));
}

BuiltModel builtPalm(const models::PalmParams& params, const glm::mat4& place)
{
    models::Palm palm = models::palm(params);
    return {shared(std::move(palm.mesh)), place, BuiltModel::Surface::Palm, palm.crown};
}

// Three families on stands in the sea, a row for each: all members of a row come from one function, and
// their numbers stand over them.
struct Family {
    struct Member {
        BuiltModel model;
        std::string numbers;
        float top = 0.0f; // where they stand, above its origin
    };
    float from = 0.0f; // seconds
    std::vector<Check> letters; // what the numbers mean
    std::vector<Member> members;
};
constexpr int kMembers = 6;
constexpr float kStandTop = 1.8f;
constexpr float kPalmRow = 2.9f; // seconds
constexpr float kRockRow = 5.6f;

std::vector<Family> makeFamilies()
{
    constexpr float kBetween = 14.4f;
    const auto place = [](int member, float row) {
        const float x = kBetween * (static_cast<float>(member) - 0.5f * static_cast<float>(kMembers - 1));
        return glm::translate(glm::mat4(1.0f), kBuildingSite + glm::vec3(x, kStandTop, row));
    };
    const auto text = [](const char* format, auto... values) {
        char line[48];
        std::snprintf(line, sizeof(line), format, values...);
        return std::string(line);
    };
    const auto real = [](float value) { return static_cast<double>(value); };

    const models::LighthouseParams towers[kMembers] = {
        {13.0f, 2.0f, 2}, {17.0f, 3.4f, 3, 0x2E6FA8}, {21.0f, 2.4f, 9}, {25.0f, 3.9f, 4, 0x2E6FA8}, {30.0f, 2.8f, 6}, {34.0f, 4.4f, 7, 0x2E6FA8}};
    const models::PalmParams palms[kMembers] = {
        {6.0f, 0.0f, 5, 11}, {8.0f, 0.5f, 7, 12}, {10.0f, 0.1f, 12, 13}, {12.0f, 0.6f, 6, 14}, {14.0f, 0.2f, 9, 15}, {16.0f, 0.4f, 14, 16}};
    const models::RockParams rocks[kMembers] = {{1.8f, 0.0f, 3}, {2.3f, 0.6f, 4}, {2.8f, 0.2f, 5}, {3.3f, 0.7f, 6}, {3.8f, 0.4f, 7}, {4.3f, 0.1f, 8}};

    std::vector<Family> families = {
        {0.3f, {{"H = HEIGHT", true}, {"R = RADIUS", true}, {"S = STRIPES", true}}, {}},
        {kPalmRow, {{"H = HEIGHT", true}, {"L = LEAN", true}, {"F = FRONDS", true}}, {}},
        {kRockRow, {{"S = SIZE", true}, {"R = ROUGHNESS", true}}, {}},
    };
    for (int i = 0; i < kMembers; ++i) {
        const models::LighthouseParams& tower = towers[i];
        families[0].members.push_back({{shared(models::lighthouse(tower)), place(i, -17.0f)},
                                       text("H%.0f R%.1f S%d", real(tower.height), real(tower.radius), tower.stripes), tower.height});
        const models::PalmParams& palm = palms[i];
        families[1].members.push_back({builtPalm(palm, place(i, -1.0f)), text("H%.0f L%.1f F%d", real(palm.height), real(palm.lean), palm.fronds),
                                       1.1f * palm.height + (i % 2 == 0 ? 0.0f : 5.5f)}); // or the plates would overlap
        const models::RockParams& rock = rocks[i];
        const glm::mat4 lifted = glm::translate(place(i, 14.0f), glm::vec3(0.0f, 0.5f * rock.size, 0.0f));
        families[2].members.push_back({{shared(models::rock(rock)), lifted, BuiltModel::Surface::Rock}, text("S%.1f R%.1f", real(rock.size), real(rock.roughness)), rock.size});
    }
    return families;
}

// How far a member has grown.
float grown(const Family& family, size_t member, float seconds)
{
    const float from = family.from + 0.12f * static_cast<float>(member);
    return smooth(from, from + 0.4f, seconds);
}

Stop families()
{
    Stop stop{"ONE RULE, MANY SHAPES", "One function makes all shapes of a row. Only its numbers differ.", kParametric, 8.4f, 2.2f};
    stop.track = "three_tunnels.txt";
    stop.boats = false;
    stop.trainAt = 330.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, kBuildingSite + glm::vec3(0.0f, 15.0f, -17.0f), 0.0f, 9.0f, 86.0f},
                                       {2.4f, kBuildingSite + glm::vec3(0.0f, 15.0f, -17.0f), 0.0f, 9.0f, 82.0f},
                                       {3.4f, kBuildingSite + glm::vec3(0.0f, 7.0f, -1.0f), 0.0f, 13.0f, 74.0f},
                                       {5.1f, kBuildingSite + glm::vec3(0.0f, 7.0f, -1.0f), 0.0f, 13.0f, 72.0f},
                                       {6.4f, kBuildingSite + glm::vec3(0.0f, 4.0f, 12.0f), 0.0f, 19.0f, 62.0f},
                                       {7.1f, kBuildingSite + glm::vec3(0.0f, 4.0f, 12.0f), 0.0f, 19.0f, 63.0f},
                                       {8.4f, kBuildingSite + glm::vec3(0.0f, 9.0f, 0.0f), 0.0f, 18.0f, 88.0f}}}};
    stop.cues = {
        {0.0f, "6 LIGHTHOUSES", Tone::Plain},
        {kPalmRow, "6 PALMS", Tone::Plain},
        {kRockRow, "6 ROCKS", Tone::Plain},
    };
    const auto rows = std::make_shared<std::vector<Family>>(); // made when they are first seen
    const auto stand = std::make_shared<std::shared_ptr<const MeshData>>();
    stop.animate = [rows, stand](Targets& t, float seconds) {
        if (rows->empty()) {
            *rows = makeFamilies();
            *stand = shared(models::lathe({{8.0f, kSeaFloorY - 3.0f}, {6.2f, -1.4f}, {6.6f, -1.2f}, {6.6f, -0.3f}, {6.2f, 0.0f}}, 24, {0.52f, 0.47f, 0.42f}));
        }
        t.world.built.clear();
        for (const Family& family : *rows)
            for (size_t i = 0; i < family.members.size(); ++i) {
                const float size = grown(family, i, seconds);
                if (size <= 0.0f)
                    continue;
                BuiltModel model = family.members[i].model;
                glm::vec3 foot(model.transform[3]);
                foot.y = kStandTop;
                t.world.built.push_back({*stand, glm::translate(glm::mat4(1.0f), foot), BuiltModel::Surface::Rock});
                model.transform = glm::scale(model.transform, glm::vec3(size));
                t.world.built.push_back(std::move(model));
            }
    };
    stop.marks = [rows](const Targets&, float seconds) {
        Marks marks;
        const Family* shown = nullptr;
        for (const Family& family : *rows)
            if (seconds >= family.from)
                shown = &family;
        if (!shown)
            return marks;
        marks.checks = shown->letters;
        for (size_t i = 0; i < shown->members.size(); ++i) {
            const Family::Member& member = shown->members[i];
            if (grown(*shown, i, seconds) >= 1.0f)
                marks.labels.push_back({glm::vec3(member.model.transform[3]) + glm::vec3(0.0f, member.top, 0.0f), member.numbers});
        }
        return marks;
    };
    return stop;
}

// An island that comes up from the sea, a lighthouse that gets its height and stripes, and palms
// that grow step by step: all of it from numbers and rules.
constexpr float kTowerFrom = 1.9f;
constexpr float kPalmsFrom = 3.6f;
constexpr float kPalmStep = 0.2f; // seconds for a step of the L-system

float islandShare(float seconds) { return smooth(0.2f, 1.7f, seconds); }
float towerShare(float seconds) { return smooth(kTowerFrom, kTowerFrom + 1.4f, seconds); }

models::IslandParams builtIsland(float seconds)
{
    models::IslandParams params;
    params.radius = 24.0f;
    params.height = 9.0f;
    params.seed = 5;
    params.resolution = 48;
    params.radius *= 0.35f + 0.65f * islandShare(seconds);
    params.height *= 0.15f + 0.85f * islandShare(seconds);
    return params;
}

models::LighthouseParams builtTower(float seconds)
{
    models::LighthouseParams params;
    params.height = 6.0f + 22.0f * towerShare(seconds);
    params.radius = 2.0f + 1.6f * towerShare(seconds);
    params.stripes = 1 + static_cast<int>(std::lround(4.0f * towerShare(seconds)));
    return params;
}

int palmSteps(float seconds)
{
    return std::clamp(static_cast<int>((seconds - kPalmsFrom) / kPalmStep) + 1, 0, models::kPalmSteps);
}

// The models of the island, and the numbers that they were made from: what has its size is not made again.
struct Workshop {
    float islandShare = -1.0f;
    float towerShare = -1.0f;
    int palmSteps = -1;
    models::Island island;
    BuiltModel ground;
    BuiltModel tower;
    std::vector<BuiltModel> palms;

    void build(World& world, float seconds)
    {
        const auto place = [this](float x, float z, float sink) {
            return glm::translate(glm::mat4(1.0f), kBuildingSite + glm::vec3(x, island.height(x, z) - sink, z));
        };
        if (const float share = tour::islandShare(seconds); share != islandShare) {
            islandShare = share;
            island = models::island(builtIsland(seconds));
            ground = {shared(island.mesh), glm::translate(glm::mat4(1.0f), kBuildingSite), BuiltModel::Surface::Ground};
            towerShare = -1.0f; // it stands on the ground
            palmSteps = -1;
        }
        world.built.assign(1, ground);
        if (seconds >= kTowerFrom) {
            if (const float share = tour::towerShare(seconds); share != towerShare) {
                towerShare = share;
                tower = {shared(models::lighthouse(builtTower(seconds))), place(-5.0f, -4.0f, 0.4f)};
            }
            world.built.push_back(tower);
        }
        if (const int steps = tour::palmSteps(seconds); steps != palmSteps) {
            palmSteps = steps;
            palms.clear();
            constexpr glm::vec2 kPalms[] = {{6.0f, 8.0f}, {13.0f, 2.0f}, {-12.0f, 9.0f}};
            for (size_t i = 0; steps > 0 && i < std::size(kPalms); ++i) {
                models::PalmParams params;
                params.height = 15.0f;
                params.seed = 11 + static_cast<unsigned>(i);
                params.steps = steps;
                palms.push_back(builtPalm(params, place(kPalms[i].x, kPalms[i].y, 0.2f)));
            }
        }
        world.built.insert(world.built.end(), palms.begin(), palms.end());
    }
};

Stop fromRules()
{
    Stop stop{"AN ISLAND FROM NUMBERS", "Numbers shape the island. A rule lets the palms grow.", kParametric, 7.2f, 6.8f};
    stop.track = "three_tunnels.txt";
    stop.boats = false;
    stop.trainAt = 380.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, kBuildingSite + glm::vec3(-4.0f, 5.0f, 0.0f), -10.0f, 12.0f, 66.0f}, {7.2f, kBuildingSite + glm::vec3(-4.0f, 10.0f, 0.0f), -40.0f, 9.0f, 72.0f}}}};
    stop.cues = {
        {0.0f, "ISLAND", Tone::Plain},
        {kTowerFrom, "LIGHTHOUSE", Tone::Plain},
        {kPalmsFrom, "L-SYSTEM", Tone::Plain, nullptr, kModeling},
    };
    const auto workshop = std::make_shared<Workshop>();
    stop.animate = [workshop](Targets& t, float seconds) { workshop->build(t.world, seconds); };
    stop.marks = [](const Targets&, float seconds) {
        const models::IslandParams island = builtIsland(seconds);
        Marks marks;
        marks.checks = {{numbered("RADIUS", island.radius), true}, {numbered("HEIGHT", island.height), true}};
        if (seconds >= kTowerFrom) {
            const models::LighthouseParams tower = builtTower(seconds);
            marks.checks.push_back({numbered("TOWER", tower.height), true});
            marks.checks.push_back({numbered("STRIPES", static_cast<float>(tower.stripes)), true});
        }
        if (const int steps = palmSteps(seconds)) {
            const char* rule = steps <= models::kPalmTrunkSteps ? "T > F+T" : steps == models::kPalmTrunkSteps + 1 ? "T > CROWN" : "L > SvL";
            marks.checks.push_back({numbered("PALM STEP", static_cast<float>(steps)), true});
            marks.checks.push_back({std::string("RULE ") + rule, true});
        }
        return marks;
    };
    return stop;
}

Stop subdivision()
{
    Stop stop{"SUBDIVISION STEP BY STEP", "Each step cuts every triangle into four and rounds the shape.", kSubdivision, 7.5f, 6.0f};
    const glm::vec3 stand = Showcase::kCenter;
    stop.track = "three_tunnels.txt";
    stop.boats = false;
    stop.trainAt = 780.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, stand + glm::vec3(0.0f, 6.5f, 0.0f), 0.0f, 8.0f, 56.0f}, {2.2f, stand + glm::vec3(0.0f, 6.5f, 0.0f), 0.0f, 8.0f, 54.0f}, {4.4f, stand + glm::vec3(-18.0f, 8.5f, 0.0f), 10.0f, 7.0f, 40.0f}, {7.2f, stand + glm::vec3(18.0f, 8.5f, 0.0f), -6.0f, 7.0f, 40.0f}}}};
    stop.cues = {
        {0.0f, "LEVELS 0 TO 3", Tone::Plain, [](Targets& t) { t.showcase.visible = t.showcase.compareLevels = true; }},
        {2.4f, "+ WIREFRAME", Tone::On, [](Targets& t) { t.showcase.wireframe = true; }},
    };
    return stop;
}

// Right of the train and ahead of it; the height is that over the sea.
glm::vec3 besideEngine(const Targets& t, float right, float ahead, float height)
{
    const glm::vec3 place(engine(t) * glm::vec4(-right, 0.0f, ahead, 1.0f));
    return {place.x, height, place.z};
}

Stop animation()
{
    Stop stop{"FLOCK AND PARTICLES", "The birds fly as a flock. Fire, steam and spray are particles.", kAnimation, 8.5f, 2.5f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 605.0f;
    stop.warmUp = 6.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 0.0f, 0.0f}, -10.0f, 4.0f, 44.0f}, {4.6f, {0.0f, 0.0f, 0.0f}, 16.0f, 8.0f, 54.0f}}, middleOfBirds},
        {4.6f, View::World, {{4.6f, {0.0f, 3.0f, 2.0f}, -40.0f, 8.0f, 34.0f}, {8.5f, {0.0f, 3.0f, 0.0f}, -58.0f, 8.0f, 38.0f}}, engine},
    };
    stop.cues = {
        {0.0f, "FLOCK OF 36 BIRDS", Tone::Plain},
        {2.3f, "BANG!", Tone::Off, [](Targets& t) { t.stage.explode(glm::vec3(middleOfBirds(t)[3]) + glm::vec3(-8.0f, -4.0f, 6.0f)); }},
        {4.6f, "STEAM", Tone::Plain},
        {5.4f, "+ SPRAY", Tone::Plain, [](Targets& t) { t.stage.throwStone(besideEngine(t, 6.0f, 38.0f, 0.0f), 4.0f); }},
        {6.8f, "+ FIRE", Tone::Plain, [](Targets& t) { t.stage.explode(besideEngine(t, -18.0f, 26.0f, 20.0f)); }},
    };
    return stop;
}

Stop weather()
{
    Stop stop{"FROM DUSK TO STORM", "The lighthouse turns its beams. Then the storm comes.", kCool, 8.0f, 2.4f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {{0.0f, View::World, {{0.0f, {20.0f, 40.0f, 0.0f}, 196.0f, -6.0f, 90.0f}, {8.0f, {16.0f, 42.0f, 0.0f}, 188.0f, -8.0f, 84.0f}}}};
    stop.cues = {
        {0.0f, "DUSK", Tone::Plain},
        {1.2f, "STORM", Tone::Plain, [](Targets& t) { t.world.weather.goTo(Weather::Mood::Storm); }},
        {4.2f, "LIGHTNING", Tone::Plain, [](Targets& t) { t.world.weather.strikeNow(); }},
    };
    // Its thunder needs 3.1 seconds to the camera, and another strike would take the place of it.
    stop.animate = [](Targets& t, float) { t.world.weather.holdLightning(1.0f); };
    return stop;
}

// No island comes in the next four seconds. Its hill would hide the monsters.
bool openSeaAhead(const World& world)
{
    for (float way = 0.0f; way < 100.0f; way += 5.0f) {
        const glm::vec3 p = world.track.frameAt(world.train.position() + way).position;
        for (const IslandSite& site : world.sites) {
            if (glm::distance(glm::vec2(p.x, p.z), glm::vec2(site.position.x, site.position.z)) < site.params.radius + 15.0f)
                return false;
        }
    }
    return true;
}

// A monster or some of the flying fish are in the middle of the picture, not too far away.
bool enemiesInSight(const Targets& t)
{
    const PassView view = t.stage.shownView();
    const auto inSight = [&](ModelId model) {
        return std::count_if(t.world.props.begin(), t.world.props.end(), [&view, model](const Prop& prop) {
            const glm::vec3 seen(view.view * prop.transform[3]);
            const float depth = -seen.z;
            return prop.model == model && depth > 10.0f && depth < 110.0f && std::abs(seen.x) < 0.6f * depth && std::abs(seen.y) < 0.4f * depth;
        });
    };
    return (inSight(ModelId::SeaMonster) >= 1 || inSight(ModelId::FlyingFish) >= 3) && openSeaAhead(t.world);
}

Stop fight()
{
    Stop stop{"DEFEND THE TRAIN", "The computer plays. It shoots monsters, flying fish and ink.", kGame, 7.0f, 5.6f};
    stop.track = "three_tunnels.txt";
    stop.act = SeaTrainRules::Act::Monsters;
    stop.warmUp = 26.9f; // two monsters are close, and four seconds later a school of fish leaps where one can see it
    stop.ready = enemiesInSight;
    stop.warmUpLimit = 60.0f;
    stop.shots = {{0.0f, View::Gun}};
    stop.cues = {{0.0f, "COMPUTER PLAYER", Tone::Plain, [](Targets& t) { t.post.dash = false; }}}; // the lines would hide the monsters
    return stop;
}

// On this track the arms hold on to the rails while the boss spits its bombs, in front of its face.
Stop arms()
{
    Stop stop{"ARMS THAT REACH", "The hand goes to its goal, and every joint of the arm follows.", kAnimation, 7.0f, 1.8f};
    stop.track = "figure8.txt";
    stop.act = SeaTrainRules::Act::Boss;
    stop.mood = Weather::Mood::Storm;
    stop.warmUp = 4.0f;
    stop.ready = [](const Targets& t) { return t.stage.boss().logic().attack() == BossLogic::Attack::Bombs && anArmReaches(t); };
    stop.warmUpLimit = 80.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {5.0f, 10.0f, 23.0f}, -36.0f, 9.0f, 70.0f}, {4.2f, {5.0f, 10.0f, 23.0f}, -31.0f, 8.0f, 66.0f}, {7.0f, {9.0f, 9.0f, 25.0f}, -28.0f, 8.0f, 68.0f}}, inFrontOfBoss}};
    stop.cues = {{0.0f, "INVERSE KINEMATICS", Tone::Plain, [](Targets& t) { t.post.dash = false; }}};
    stop.marks = [](const Targets& t, float) {
        Marks marks;
        for (const Tentacle& arm : t.stage.boss().tentacles()) {
            if (arm.reaching() < 0.1f)
                continue;
            Chain chain;
            for (int ring = 0; ring <= Tentacle::kHand; ring += 5)
                chain.joints.push_back(arm.path()[static_cast<size_t>(ring)].position);
            chain.goal = arm.goal();
            marks.chains.push_back(chain);
            marks.labels.push_back({chain.goal, "GOAL"});
        }
        return marks;
    };
    return stop;
}

Stop brokenTrack()
{
    Stop stop{"THE TRACK BREAKS", "A wave tears the curve. The player pulls the point back.", kCool, 7.0f, 3.0f};
    stop.act = SeaTrainRules::Act::Boss;
    stop.mood = Weather::Mood::Storm;
    stop.warmUp = 4.0f;
    stop.ready = [](const Targets& t) {
        const BossLogic::Wave& wave = t.stage.boss().logic().wave();
        return wave.running && wave.reach - wave.travelled < 1.5f * WaterSim::kWaveSpeed;
    };
    stop.warmUpLimit = 40.0f;
    constexpr float kTrainComes = 4.5f;
    const auto broken = [](const Targets& t) { return t.stage.boss().logic().trackBroken(); };
    const auto mended = [broken](const Targets& t) { return !broken(t); };
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 6.0f, 6.0f}, 60.0f, 14.0f, 64.0f}, {3.0f, {0.0f, 6.0f, 6.0f}, 40.0f, 14.0f, 60.0f}}, waveFront},
        {0.5f, View::World, {{0.5f, {0.0f, 3.0f, 4.0f}, 10.0f, 10.0f, 60.0f}, {kTrainComes, {0.0f, 3.0f, 4.0f}, 20.0f, 10.0f, 56.0f}}, gap, broken},
        {kTrainComes, View::World, {{kTrainComes, {0.0f, 3.0f, 2.0f}, 40.0f, 4.0f, 46.0f}, {7.0f, {0.0f, 2.5f, 2.0f}, 52.0f, 4.0f, 42.0f}}, gap, mended},
    };
    stop.cues = {
        {0.0f, "A WAVE COMES", Tone::Plain},
        {0.5f, "BROKEN", Tone::Off, nullptr, nullptr, broken},
        {1.0f, "MENDED", Tone::On, nullptr, nullptr, mended},
        {kTrainComes, "THE TRAIN IS SAFE", Tone::On, [](Targets& t) { // it is still far away, and the cut hides its jump
             t.world.train.nudge(t.world.track, mendedPlace(t) - 32.0f - t.world.train.position());
         }, nullptr, mended},
    };
    stop.marks = [broken](const Targets& t, float) {
        Marks marks;
        const BossLogic& boss = t.stage.boss().logic();
        if (broken(t))
            marks.hand = Hand{boss.brokenPoint(), boss.dragging()};
        return marks;
    };
    return stop;
}

// A whole round of the computer player comes before it. It begins with the last hit on the boss.
Stop results()
{
    Stop stop{"YOUR SCORE AND YOUR RANK", "The boss is beaten. Now the game counts what you have done.", kGame, 10.6f, 9.8f};
    stop.track = "figure8.txt"; // the train heads for the boss at the end
    stop.act = SeaTrainRules::Act::Treasure;
    stop.warmUp = 60.0f;
    stop.ready = [](const Targets& t) { return t.stage.boss().logic().state() == BossLogic::State::Dying; };
    stop.warmUpLimit = 400.0f;
    stop.shots = {{0.0f, View::Gun}};
    stop.cues = {{0.0f, "", Tone::Plain, [](Targets& t) { t.post.dash = false; }}};
    return stop;
}

Stop ending()
{
    Stop stop{"THANK YOU FOR RIDING", "Press START, save the train and beat the boss.", kArtistic, 7.0f, 4.0f};
    stop.headline = "YOUR TURN!";
    stop.track = "three_tunnels.txt";
    stop.trainAt = 872.0f;
    stop.speed = 12.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {{0.0f, View::World, {{0.0f, {85.0f, 10.0f, 45.0f}, 207.0f, 2.0f, 45.0f}, {7.0f, {74.0f, 13.0f, 41.0f}, 202.0f, 3.0f, 60.0f}}}};
    return stop;
}

// A stop in so many real seconds: its cues, its camera and its hand are faster by the pace, and what
// comes after the end is left out.
Stop brief(Stop stop, float seconds, float pace = 1.0f)
{
    stop.pace = pace;
    stop.seconds = seconds * pace;
    stop.picture = std::min(stop.picture, 0.8f * stop.seconds);
    const auto late = [&stop](const auto& item) { return item.at >= stop.seconds; };
    stop.cues.erase(std::remove_if(stop.cues.begin(), stop.cues.end(), late), stop.cues.end());
    stop.shots.erase(std::remove_if(stop.shots.begin(), stop.shots.end(), late), stop.shots.end());
    return stop;
}

} // namespace

std::vector<Stop> stops(const std::vector<PerformanceTrick>& tricks, Cut cut)
{
    if (cut == Cut::Short) {
        return {
            // real seconds, pace
            brief(opening(), 5.2f),
            brief(drawnTrack(), 7.4f, 1.1f),
            brief(curves(), 8.4f, 1.25f),
            brief(arcLength(), 7.4f),
            brief(quickRide(), 8.2f, 1.2f),
            brief(waves(), 7.4f, 1.2f),
            brief(mirror(), 8.2f, 1.15f),
            brief(whirlpool(), 7.4f),
            brief(comic(), 8.2f, 1.15f),
            brief(rock(), 7.4f, 1.25f),
            brief(pixels(), 5.4f),
            brief(lessWork(tricks), 8.2f, 1.15f),
            brief(sweep(), 7.2f, 1.18f),
            brief(families(), 7.4f, 1.13f),
            brief(fromRules(), 6.2f, 1.15f),
            brief(subdivision(), 6.4f, 1.15f),
            brief(animation(), 7.2f, 1.18f),
            brief(weather(), 8.0f),
            brief(fight(), 6.6f),
            brief(arms(), 6.0f),
            brief(brokenTrack(), 6.6f),
            brief(results(), 10.6f),
            brief(ending(), 5.2f),
        };
    }
    return {opening(), curves(), arcLength(), gravity(), drawnTrack(), waves(), mirror(), whirlpool(), comic(), rock(), shaders(),
            lessWork(tricks), sweep(), families(), fromRules(), subdivision(), animation(), weather(), fight(), arms(), brokenTrack(), ending()};
}

CameraPose poseAt(const Shot& shot, float seconds, const Targets& targets)
{
    const std::vector<CameraKey>& keys = shot.keys;
    const auto pose = [&](size_t i) {
        return CameraPose{keys[i].target, glm::radians(keys[i].yaw), glm::radians(keys[i].pitch), keys[i].distance};
    };
    // Per second at a key: the mean change around it, and none at both ends, for a soft start and stop.
    const auto slope = [&](size_t i) {
        if (i == 0 || i + 1 == keys.size())
            return CameraPose();
        return (pose(i + 1) - pose(i - 1)) * (1.0f / (keys[i + 1].at - keys[i - 1].at));
    };
    size_t i = 0;
    while (i + 2 < keys.size() && keys[i + 1].at <= seconds)
        ++i;
    CameraPose result = pose(i);
    if (keys.size() > 1) {
        const float length = keys[i + 1].at - keys[i].at;
        const float t = glm::clamp((seconds - keys[i].at) / length, 0.0f, 1.0f);
        const float rise = t * t * (3.0f - 2.0f * t);
        result = pose(i) * (1.0f - rise) + pose(i + 1) * rise + slope(i) * (length * t * (1.0f - t) * (1.0f - t)) + slope(i + 1) * (length * t * t * (t - 1.0f));
    }
    if (shot.space) {
        const glm::mat4 space = shot.space(targets);
        result.target = glm::vec3(space * glm::vec4(result.target, 1.0f));
        result.yaw += std::atan2(space[2].x, space[2].z);
    }
    return result;
}

} // namespace tour
