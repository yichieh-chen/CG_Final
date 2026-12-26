#include "app/TourStops.h"

#include "core/Models.h"
#include "render/WaterSim.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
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
const Gauge kDrawCalls{"DRAW CALLS", 3000.0f, [](const Targets& t) { return static_cast<float>(t.stats.drawCalls); }};
const Gauge kTriangles{"THOUSAND TRIANGLES", 2200.0f, [](const Targets& t) { return 0.001f * static_cast<float>(t.stats.triangles); }};
const Gauge kRailSamples{"POINTS ON THE RAILS", 800.0f, [](const Targets& t) { return static_cast<float>(t.stage.railSamples()); }};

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

glm::mat4 bossHead(const Targets& t)
{
    return t.stage.boss().logic().headTransform();
}

// Where the wave of the boss breaks the track. Z points from the boss to there.
glm::mat4 breakingPoint(const Targets& t)
{
    const BossLogic& boss = t.stage.boss().logic();
    const BossLogic::Wave& wave = boss.wave();
    glm::vec3 place = boss.repairTarget();
    if (wave.running && !boss.trackBroken()) {
        const glm::vec2 end = wave.origin + wave.reach * wave.direction;
        place = {end.x, 12.0f, end.y};
    }
    const glm::vec3 away = place - boss.home();
    return glm::rotate(glm::translate(glm::mat4(1.0f), place), std::atan2(away.x, away.z), glm::vec3(0.0f, 1.0f, 0.0f));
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
    stop.trainAt = 380.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {-40.0f, 26.0f, 0.0f}, 190.0f, 5.0f, 150.0f}, {7.0f, {-34.0f, 27.0f, 0.0f}, 178.0f, 4.0f, 138.0f}}}};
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
    Stop stop{"FOUR KINDS OF CURVES", "The same points, four rules: from hard corners to soft bends.", kSpline, 10.5f, 7.6f};
    stop.shots = {{0.0f, View::Top, {{0.0f, {0.0f, 0.0f, 24.0f}, 0.0f, 0.0f, 152.0f}, {10.5f, {4.0f, 0.0f, 22.0f}, 0.0f, 0.0f, 142.0f}}}};
    stop.cues = {
        {0.0f, "TOP VIEW", Tone::Plain, [](Targets& t) {
             t.world.track.setPoints(star());
             t.view.controlPoints = true;
         }},
        {0.7f, "ADD AND MOVE POINTS", Tone::Plain, [](Targets& t) { t.view.selectedPoint = t.world.track.insertAfter(kPointBefore); }},
        {3.0f, "LINEAR: C0", Tone::Off, [](Targets& t) { t.world.track.setCurveType(CurveType::Linear); }},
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
    Stop stop{"EVEN SPEED", "Points are far apart or close. Arc length keeps the speed even.", kSpline, 8.0f, 6.6f};
    stop.track = "uneven_flat.txt";
    stop.trainAt = 10.0f;
    stop.cars = 2;
    stop.shots = {{0.0f, View::World, {{0.0f, {22.0f, 0.0f, 90.0f}, 14.0f, 40.0f, 114.0f}, {8.0f, {22.0f, 0.0f, 90.0f}, -6.0f, 36.0f, 108.0f}}}};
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
        {7.3f, View::Train, {{7.3f, {}, 0.0f, 0.0f, 0.0f}, {8.6f, {}, 0.0f, -16.0f, 0.0f}, {10.0f, {}, 0.0f, -4.0f, 0.0f}}},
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

// The hand draws a heart around the main island, seen from above.
constexpr float kPenDown = 0.6f;
constexpr float kPenUp = 4.0f;

glm::vec3 heart(float share)
{
    const float a = glm::two_pi<float>() * share;
    const float x = 16.0f * std::pow(std::sin(a), 3.0f);
    const float y = 13.0f * std::cos(a) - 5.0f * std::cos(2.0f * a) - 2.0f * std::cos(3.0f * a) - std::cos(4.0f * a);
    return {6.2f * x, 0.0f, -6.2f * y - 24.0f};
}

glm::vec3 penAt(float seconds)
{
    return heart(0.985f * smooth(kPenDown, kPenUp, seconds));
}

std::vector<ControlPoint> heartTrack()
{
    constexpr int kPoints = 20;
    std::vector<ControlPoint> points;
    for (int i = 0; i < kPoints; ++i) {
        const float share = static_cast<float>(i) / static_cast<float>(kPoints);
        points.push_back({heart(share) + glm::vec3(0.0f, 18.0f + 7.0f * std::sin(4.0f * glm::pi<float>() * share), 0.0f)});
    }
    return points;
}

Stop drawnTrack()
{
    Stop stop{"DRAW YOUR OWN TRACK", "One line with the mouse becomes a smooth track for the train.", kCool, 8.5f, 6.8f};
    stop.track = "reset.txt";
    stop.trainAt = 0.0f;
    stop.shots = {
        {0.0f, View::Top, {{0.0f, {0.0f, 0.0f, 22.0f}, 0.0f, 0.0f, 148.0f}}},
        {4.9f, View::World, {{4.9f, {0.0f, 0.0f, 0.0f}, 0.0f, 60.0f, 230.0f}, {8.5f, {0.0f, 10.0f, 6.0f}, -16.0f, 32.0f, 180.0f}}},
    };
    stop.cues = {
        {0.0f, "DRAW A LINE", Tone::Plain, [](Targets& t) { t.sketch.start(); }},
        {kPenUp, "A TRACK!", Tone::On},
    };
    stop.animate = [](Targets& t, float seconds) {
        if (!t.sketch.active())
            return;
        const glm::vec3 pen = penAt(seconds);
        t.sketch.update(t.world, {{pen.x, 200.0f, pen.z}, {0.0f, -1.0f, 0.0f}}, seconds > kPenDown && seconds < kPenUp);
        if (t.sketch.active() && seconds > kPenUp + 0.1f) { // it did not take the line: show what should have come out
            t.sketch.cancel();
            t.world.track.setPoints(heartTrack());
        }
    };
    stop.marks = [](const Targets&, float seconds) {
        Marks marks;
        if (seconds < 4.9f)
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
    Stop stop{"MIRROR, GLASS AND LENS", "The sea mirrors the land, shows its ground and bends the light.", kWaterSurface, 9.5f, 8.8f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 6.0f, 20.0f}, 6.0f, 5.0f, 110.0f}, {4.2f, {0.0f, 6.0f, 20.0f}, -4.0f, 5.0f, 104.0f}}},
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

Stop rock()
{
    Stop stop{"ROCK WITH DEPTH", "The tunnel wall is flat. Only its texture makes it look deep.", kTexturing, 9.0f, 7.4f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 82.0f;
    stop.speed = 4.0f;
    stop.shots = {
        {0.0f, View::Train, {{0.0f, {}, 58.0f, -6.0f, 0.0f}, {5.0f, {}, 46.0f, 0.0f, 0.0f}}},
        {5.0f, View::Train, {{5.0f, {}, 14.0f, -6.0f, 0.0f}, {9.0f, {}, 6.0f, -4.0f, 0.0f}}},
    };
    stop.cues = {
        {0.0f, "PARALLAX OFF", Tone::Off, [](Targets& t) { t.parallax = false; }},
        {2.4f, "PARALLAX ON", Tone::On, [](Targets& t) { t.parallax = true; }},
        {5.0f, "HEADLIGHT OFF", Tone::Off, [](Targets& t) { t.headlight = false; }},
        {6.6f, "HEADLIGHT ON", Tone::On, [](Targets& t) { t.headlight = true; }},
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

Stop shaders()
{
    Stop stop{"PIXELS, INK AND GLOW", "A monster falls apart, drops of ink melt, and the sun glows.", kShaders, 9.0f, 3.4f};
    const glm::vec3 stand = Showcase::kCenter;
    stop.track = "three_tunnels.txt";
    stop.trainAt = 380.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, stand + glm::vec3(8.0f, 6.0f, 0.0f), -14.0f, 5.0f, 34.0f}, {5.2f, stand + glm::vec3(8.0f, 6.0f, 0.0f), 8.0f, 8.0f, 32.0f}}},
        {5.2f, View::World, {{5.2f, {0.0f, 40.0f, 0.0f}, 207.0f, -4.0f, 120.0f}, {9.0f, {0.0f, 40.0f, 0.0f}, 200.0f, -4.0f, 116.0f}}},
    };
    stop.cues = {
        {0.0f, "METABALL INK", Tone::On, [](Targets& t) { t.showcase.visible = true; }},
        {2.2f, "PIXEL SHATTER", Tone::On, [](Targets& t) { t.stage.shatterCreature(); }},
        {5.2f, "BLOOM OFF", Tone::Off, [](Targets& t) { t.post.bloom = false; }},
        {6.6f, "BLOOM ON", Tone::On, [](Targets& t) { t.post.bloom = true; }},
    };
    stop.animate = [stand](Targets& t, float seconds) { moveInk(t.world, stand + glm::vec3(16.0f, 7.0f, 2.0f), seconds); };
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
    stop.trainAt = 40.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {-60.0f, 18.0f, 84.0f}, -30.0f, 40.0f, 70.0f}, {4.6f, {-72.0f, 14.0f, 74.0f}, -40.0f, 36.0f, 64.0f}}},
        {4.6f, View::World, {{4.6f, {-94.0f, 14.0f, 52.0f}, 50.0f, 12.0f, 44.0f}, {8.5f, {-98.0f, 16.0f, 46.0f}, 36.0f, 8.0f, 34.0f}}},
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

// An island that comes up from the sea, a lighthouse that gets its height and stripes, and palms
// that grow step by step: all of it from numbers and rules.
const glm::vec3 kBuildingSite{8.0f, 0.0f, 150.0f};
constexpr float kTowerFrom = 2.4f;
constexpr float kPalmsFrom = 4.6f;
constexpr float kPalmStep = 0.22f; // seconds for a step of the L-system

float islandShare(float seconds) { return smooth(0.3f, 2.0f, seconds); }
float towerShare(float seconds) { return smooth(kTowerFrom, kTowerFrom + 1.6f, seconds); }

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

void build(World& world, float seconds)
{
    const models::Island island = models::island(builtIsland(seconds));
    const glm::mat4 site = glm::translate(glm::mat4(1.0f), kBuildingSite);
    MeshData mesh;
    mesh.append(island.mesh, site);
    if (seconds >= kTowerFrom)
        mesh.append(models::lighthouse(builtTower(seconds)), glm::translate(site, glm::vec3(-5.0f, island.height(-5.0f, -4.0f) - 0.4f, -4.0f)));
    const int steps = palmSteps(seconds);
    constexpr glm::vec2 kPalms[] = {{6.0f, 8.0f}, {13.0f, 2.0f}, {-12.0f, 9.0f}};
    for (size_t i = 0; steps > 0 && i < std::size(kPalms); ++i) {
        models::PalmParams params;
        params.height = 15.0f;
        params.seed = 11 + static_cast<unsigned>(i);
        params.steps = steps;
        mesh.append(models::palm(params), glm::translate(site, glm::vec3(kPalms[i].x, island.height(kPalms[i].x, kPalms[i].y) - 0.2f, kPalms[i].y)));
    }
    world.dynamicMeshes.assign(1, std::move(mesh));
}

Stop fromRules()
{
    Stop stop{"AN ISLAND FROM NUMBERS", "Numbers shape the island. A rule lets the palms grow.", kParametric, 9.0f, 8.4f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 380.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, kBuildingSite + glm::vec3(0.0f, 8.0f, 0.0f), 24.0f, 12.0f, 66.0f}, {9.0f, kBuildingSite + glm::vec3(2.0f, 10.0f, 0.0f), -12.0f, 9.0f, 54.0f}}}};
    stop.cues = {
        {0.0f, "ISLAND", Tone::Plain},
        {kTowerFrom, "LIGHTHOUSE", Tone::Plain},
        {kPalmsFrom, "L-SYSTEM", Tone::Plain, nullptr, kModeling},
    };
    stop.animate = [](Targets& t, float seconds) { build(t.world, seconds); };
    stop.marks = [](const Targets&, float seconds) {
        char text[96];
        glm::vec3 above(0.0f, 14.0f, 0.0f);
        if (seconds < kTowerFrom) {
            const models::IslandParams island = builtIsland(seconds);
            std::snprintf(text, sizeof(text), "RADIUS %.0f  HEIGHT %.0f", static_cast<double>(island.radius), static_cast<double>(island.height));
        } else if (seconds < kPalmsFrom) {
            const models::LighthouseParams tower = builtTower(seconds);
            std::snprintf(text, sizeof(text), "HEIGHT %.0f  STRIPES %d", static_cast<double>(tower.height), tower.stripes);
            above = {-5.0f, 12.0f + tower.height, -4.0f};
        } else {
            const int steps = palmSteps(seconds);
            const char* rule = steps <= models::kPalmTrunkSteps ? "T > F+T" : steps == models::kPalmTrunkSteps + 1 ? "T > CROWN" : "L > SvL";
            std::snprintf(text, sizeof(text), "STEP %d  RULE %s", steps, rule);
            above = {8.0f, 25.0f, 5.0f};
        }
        Marks marks;
        marks.labels.push_back({kBuildingSite + above, text});
        return marks;
    };
    return stop;
}

Stop subdivision()
{
    Stop stop{"SMOOTHER STEP BY STEP", "Each step cuts every triangle into four and rounds the shape.", kSubdivision, 7.5f, 6.0f};
    const glm::vec3 stand = Showcase::kCenter;
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, stand + glm::vec3(0.0f, 4.0f, 0.0f), 16.0f, 9.0f, 62.0f}, {7.5f, stand + glm::vec3(0.0f, 4.0f, 0.0f), -10.0f, 11.0f, 60.0f}}}};
    stop.cues = {
        {0.0f, "LEVELS 0 TO 3", Tone::Plain, [](Targets& t) { t.showcase.visible = t.showcase.compareLevels = true; }},
        {2.8f, "+ WIREFRAME", Tone::On, [](Targets& t) { t.showcase.wireframe = true; }},
    };
    return stop;
}

Stop animation()
{
    Stop stop{"BIRDS, FIRE AND SPRAY", "The birds fly as a flock. Fire, steam and spray are particles.", kAnimation, 8.5f, 3.0f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.warmUp = 6.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 0.0f, 0.0f}, -10.0f, 4.0f, 44.0f}, {4.6f, {0.0f, 0.0f, 0.0f}, 16.0f, 8.0f, 54.0f}}, middleOfBirds},
        {4.6f, View::World, {{4.6f, {30.0f, 8.0f, 84.0f}, 10.0f, 8.0f, 60.0f}, {8.5f, {24.0f, 8.0f, 84.0f}, -6.0f, 10.0f, 64.0f}}},
    };
    stop.cues = {
        {0.0f, "FLOCK OF 36 BIRDS", Tone::Plain},
        {2.3f, "BANG!", Tone::Off, [](Targets& t) { t.stage.explode(glm::vec3(middleOfBirds(t)[3]) + glm::vec3(-8.0f, -4.0f, 6.0f)); }},
        {4.6f, "PARTICLES", Tone::Plain, [](Targets& t) { t.stage.throwStone({14.0f, 0.0f, 96.0f}, 2.2f); }},
        {5.7f, "", Tone::Plain, [](Targets& t) { t.stage.explode({44.0f, 12.0f, 80.0f}); }},
        {6.9f, "", Tone::Plain, [](Targets& t) { t.stage.throwStone({24.0f, 0.0f, 100.0f}, 3.0f); }},
    };
    return stop;
}

Stop weather()
{
    Stop stop{"FROM DUSK TO STORM", "The lighthouse turns its beams. Then the storm comes.", kCool, 8.0f, 2.4f};
    stop.trainAt = 380.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {{0.0f, View::World, {{0.0f, {-40.0f, 26.0f, 0.0f}, 190.0f, 5.0f, 150.0f}, {8.0f, {-30.0f, 28.0f, 0.0f}, 172.0f, 3.0f, 135.0f}}}};
    stop.cues = {
        {0.0f, "DUSK", Tone::Plain},
        {2.6f, "STORM", Tone::Plain, [](Targets& t) { t.world.weather.goTo(Weather::Mood::Storm); }},
    };
    return stop;
}

// Something to shoot at stands in the middle of the picture, not too far away.
bool enemyInSight(const Targets& t)
{
    const PassView view = t.stage.shownView();
    for (const Prop& prop : t.world.props) {
        if (prop.model != ModelId::SeaMonster && prop.model != ModelId::FlyingFish)
            continue;
        const glm::vec3 seen(view.view * prop.transform[3]);
        const float depth = -seen.z;
        if (depth > 10.0f && depth < 130.0f && std::abs(seen.x) < 0.5f * depth && std::abs(seen.y) < 0.3f * depth)
            return true;
    }
    return false;
}

Stop fight()
{
    Stop stop{"DEFEND THE TRAIN", "The computer plays: shoot the monsters and their ink.", kGame, 7.0f, 5.0f};
    stop.act = SeaTrainRules::Act::Monsters;
    stop.warmUp = 8.0f;
    stop.ready = enemyInSight;
    stop.warmUpLimit = 20.0f;
    stop.shots = {{0.0f, View::Gun}};
    return stop;
}

Stop arms()
{
    Stop stop{"ARMS THAT REACH", "The hand goes to its goal, and every joint of the arm follows.", kAnimation, 7.0f, 1.8f};
    stop.act = SeaTrainRules::Act::Boss;
    stop.mood = Weather::Mood::Storm;
    stop.warmUp = 4.0f;
    stop.ready = [](const Targets& t) { return t.stage.boss().logic().state() == BossLogic::State::Telegraph; };
    stop.warmUpLimit = 20.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {0.0f, 14.0f, 20.0f}, 50.0f, 6.0f, 80.0f}, {7.0f, {0.0f, 12.0f, 26.0f}, 34.0f, 9.0f, 76.0f}}, bossHead}};
    stop.cues = {{0.0f, "INVERSE KINEMATICS", Tone::Plain}};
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
        }
        return marks;
    };
    return stop;
}

Stop brokenTrack()
{
    Stop stop{"THE TRACK BREAKS", "A wave tears the curve. The player pulls the point back.", kCool, 8.0f, 3.4f};
    stop.act = SeaTrainRules::Act::Boss;
    stop.mood = Weather::Mood::Storm;
    stop.warmUp = 4.0f;
    stop.ready = [](const Targets& t) {
        const BossLogic::Wave& wave = t.stage.boss().logic().wave();
        return wave.running && wave.reach - wave.travelled < 1.8f * WaterSim::kWaveSpeed;
    };
    stop.warmUpLimit = 40.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {0.0f, 0.0f, 0.0f}, 40.0f, 14.0f, 62.0f}, {8.0f, {0.0f, 2.0f, 0.0f}, 20.0f, 12.0f, 56.0f}}, breakingPoint}};
    const auto broken = [](const Targets& t) { return t.stage.boss().logic().trackBroken(); };
    stop.cues = {
        {0.0f, "A WAVE COMES", Tone::Plain},
        {0.5f, "BROKEN", Tone::Off, nullptr, nullptr, broken},
        {1.0f, "MENDED", Tone::On, nullptr, nullptr, [broken](const Targets& t) { return !broken(t); }},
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

Stop ending()
{
    Stop stop{"THANK YOU FOR RIDING", "Press START, save the train and beat the boss.", kArtistic, 7.0f, 4.0f};
    stop.headline = "YOUR TURN!";
    stop.track = "three_tunnels.txt";
    stop.trainAt = 380.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {{0.0f, View::World, {{0.0f, {0.0f, 20.0f, 0.0f}, 200.0f, 3.0f, 110.0f}, {7.0f, {0.0f, 24.0f, 0.0f}, 190.0f, 5.0f, 150.0f}}}};
    return stop;
}

} // namespace

std::vector<Stop> stops(const std::vector<PerformanceTrick>& tricks)
{
    return {opening(), curves(), arcLength(), gravity(), drawnTrack(), waves(), mirror(), comic(), rock(), shaders(),
            lessWork(tricks), sweep(), fromRules(), subdivision(), animation(), weather(), fight(), arms(), brokenTrack(), ending()};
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
