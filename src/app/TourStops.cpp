#include "app/TourStops.h"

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
constexpr const char* kSweep = "SWEEP OBJECTS";
constexpr const char* kParametric = "PARAMETRIC INSTANCING";
constexpr const char* kSubdivision = "SUBDIVISION";
constexpr const char* kAnimation = "ANIMATION TECHNIQUES";
constexpr const char* kCool = "SOMETHING COOL";
constexpr const char* kArtistic = "ARTISTIC POINTS";
constexpr const char* kGame = "MAKE IT A GAME";

const Gauge kSpeed{"SPEED", 50.0f, [](const Targets& t) { return t.world.train.speed(); }};
const Gauge kDrawCalls{"DRAW CALLS", 3000.0f, [](const Targets& t) { return static_cast<float>(t.stats.drawCalls); }};
const Gauge kTriangles{"THOUSAND TRIANGLES", 3000.0f, [](const Targets& t) { return 0.001f * static_cast<float>(t.stats.triangles); }};
const Gauge kRailSamples{"POINTS ON THE RAILS", 800.0f, [](const Targets& t) { return static_cast<float>(t.stage.railSamples()); }};

// Spaces in which a camera can move
glm::mat4 engine(const World& world)
{
    return world.train.carPose(world.track, 0).body;
}

glm::mat4 firstCar(const World& world)
{
    return world.train.carPose(world.track, 1).body;
}

glm::mat4 middleOfBirds(const World& world)
{
    glm::vec3 sum(0.0f);
    for (const Gull& gull : world.flock.gulls())
        sum += gull.position;
    return glm::translate(glm::mat4(1.0f), sum / static_cast<float>(std::max<size_t>(world.flock.gulls().size(), 1)));
}

glm::mat4 bossHead(const World& world)
{
    for (const Prop& prop : world.props) {
        if (prop.model == ModelId::BossHead)
            return prop.transform;
    }
    return engine(world); // it is not there
}

float smooth(float from, float to, float x)
{
    const float t = glm::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

Stop opening()
{
    Stop stop{"SEA TRAIN", "A roller coaster on the sea. Models, pictures and sounds are all made by code.", kArtistic, 7.5f, 3.0f};
    stop.trainAt = 120.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {-30.0f, 14.0f, 20.0f}, -10.0f, 3.0f, 150.0f}, {7.5f, {-20.0f, 22.0f, 10.0f}, -28.0f, 12.0f, 165.0f}}}};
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
    return kPointHome + smooth(1.2f, 2.6f, seconds) * glm::vec3(52.0f, 0.0f, 24.0f);
}

Stop curves()
{
    Stop stop{"FOUR KINDS OF CURVES", "The same points, four rules: from hard corners to soft bends.", kSpline, 11.0f, 8.0f};
    stop.shots = {{0.0f, View::Top, {{0.0f, {0.0f, 0.0f, 24.0f}, 0.0f, 0.0f, 152.0f}, {11.0f, {4.0f, 0.0f, 22.0f}, 0.0f, 0.0f, 142.0f}}}};
    stop.cues = {
        {0.0f, "TOP VIEW", Tone::Plain, [](Targets& t) {
             t.world.track.setPoints(star());
             t.view.controlPoints = true;
         }},
        {0.8f, "ADD AND MOVE POINTS", Tone::Plain, [](Targets& t) { t.view.selectedPoint = t.world.track.insertAfter(kPointBefore); }},
        {3.4f, "LINEAR: C0", Tone::Off, [](Targets& t) { t.world.track.setCurveType(CurveType::Linear); }},
        {5.2f, "CARDINAL: C1", Tone::Plain, [](Targets& t) { t.world.track.setCurveType(CurveType::Cardinal); }},
        {7.0f, "CUBIC B-SPLINE: C2", Tone::On, [](Targets& t) { t.world.track.setCurveType(CurveType::BSpline); }},
        {9.0f, "INTERPOLATING: C2", Tone::On, [](Targets& t) { t.world.track.setCurveType(CurveType::Interpolating); }},
    };
    stop.animate = [](Targets& t, float seconds) {
        if (seconds > 0.9f && seconds < 2.7f)
            t.world.track.setPoint(kPointBefore + 1, {pulledPoint(seconds)});
    };
    stop.hand = [](float seconds) -> std::optional<Hand> {
        if (seconds > 3.4f)
            return std::nullopt;
        return Hand{pulledPoint(seconds), seconds > 0.9f && seconds < 2.7f};
    };
    return stop;
}

Stop arcLength()
{
    Stop stop{"EVEN SPEED", "Some points lie far apart, some close together. The train must not care.", kSpline, 8.5f, 7.0f};
    stop.track = "uneven_flat.txt";
    stop.trainAt = 10.0f;
    stop.cars = 2;
    stop.shots = {{0.0f, View::World, {{0.0f, {22.0f, 0.0f, 90.0f}, 14.0f, 40.0f, 114.0f}, {8.5f, {22.0f, 0.0f, 90.0f}, -6.0f, 36.0f, 108.0f}}}};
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
    Stop stop{"WHEELS, RODS AND GRAVITY", "Every wheel stands on the rails. Downhill the train gets faster and the riders cheer.", kSpline, 10.5f, 6.2f};
    stop.track = "big_drop.txt";
    stop.trainAt = 188.0f;
    stop.speed = 12.0f;
    stop.gravity = true;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 0.5f, 0.0f}, 60.0f, 6.0f, 15.0f}, {3.0f, {0.0f, 0.5f, -5.0f}, 78.0f, 9.0f, 16.0f}}, engine},
        {3.0f, View::World, {{3.0f, {-26.0f, 40.0f, 58.0f}, 22.0f, 6.0f, 62.0f}, {5.4f, {-14.0f, 26.0f, 68.0f}, 14.0f, 9.0f, 66.0f}}},
        {5.4f, View::World, {{5.4f, {0.0f, 2.0f, 0.0f}, 24.0f, 14.0f, 13.0f}, {7.4f, {0.0f, 2.0f, -2.0f}, 40.0f, 18.0f, 15.0f}}, firstCar},
        {7.4f, View::Train, {{7.4f, {}, 0.0f, 0.0f, 0.0f}, {8.7f, {}, 0.0f, -16.0f, 0.0f}, {10.5f, {}, 0.0f, -4.0f, 0.0f}}},
    };
    stop.cues = {
        {0.0f, "WHEELS ROLL AND STEER", Tone::Plain, nullptr},
        {3.0f, "GRAVITY", Tone::On, nullptr},
        {7.4f, "TRAIN VIEW", Tone::Plain, nullptr},
    };
    stop.gauges = {kSpeed};
    return stop;
}

// The hand draws a heart around the main island, seen from above.
constexpr float kPenDown = 0.7f;
constexpr float kPenUp = 4.4f;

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
    Stop stop{"DRAW YOUR OWN TRACK", "One line with the mouse becomes a smooth track, and the train goes on it.", kCool, 9.5f, 7.6f};
    stop.track = "reset.txt";
    stop.trainAt = 0.0f;
    stop.shots = {
        {0.0f, View::Top, {{0.0f, {0.0f, 0.0f, 22.0f}, 0.0f, 0.0f, 148.0f}}},
        {5.4f, View::World, {{5.4f, {0.0f, 0.0f, 0.0f}, 0.0f, 60.0f, 230.0f}, {9.5f, {0.0f, 10.0f, 6.0f}, -16.0f, 32.0f, 180.0f}}},
    };
    stop.cues = {
        {0.0f, "DRAW A LINE", Tone::Plain, [](Targets& t) { t.sketch.start(); }},
        {kPenUp, "A TRACK!", Tone::On, nullptr},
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
    stop.hand = [](float seconds) -> std::optional<Hand> {
        if (seconds > 5.4f)
            return std::nullopt;
        return Hand{penAt(seconds), seconds > kPenDown && seconds < kPenUp};
    };
    return stop;
}

Stop waves()
{
    Stop stop{"THREE KINDS OF WAVES", "Sine waves lift the sea, a height map adds detail, and a stone makes rings.", kWaterSurface, 10.0f, 7.4f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {20.0f, 0.0f, 84.0f}, 16.0f, 14.0f, 62.0f}, {10.0f, {20.0f, 0.0f, 78.0f}, -4.0f, 17.0f, 60.0f}}}};
    stop.cues = {
        {0.0f, "FLAT", Tone::Off, [](Targets& t) { t.water.sineWaves = t.water.heightMap = t.water.waveEquation = false; }},
        {1.8f, "SINE WAVES", Tone::On, [](Targets& t) { t.water.sineWaves = true; }},
        {4.0f, "+ HEIGHT MAP", Tone::On, [](Targets& t) { t.water.heightMap = true; }},
        {6.0f, "+ WAVE EQUATION", Tone::On, [](Targets& t) {
             t.water.waveEquation = true;
             t.stage.throwStone({12.0f, 0.0f, 92.0f}, 2.0f);
         }},
        {7.0f, "", Tone::On, [](Targets& t) { t.stage.throwStone({38.0f, 0.0f, 78.0f}, 1.5f); }},
    };
    return stop;
}

Stop mirror()
{
    Stop stop{"MIRROR, GLASS AND LENS", "The sea mirrors the land, shows its ground and bundles the sunlight.", kWaterSurface, 10.5f, 9.5f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 6.0f, 20.0f}, 6.0f, 5.0f, 110.0f}, {4.4f, {0.0f, 6.0f, 20.0f}, -4.0f, 5.0f, 104.0f}}},
        {4.4f, View::World, {{4.4f, {44.0f, -4.0f, 28.0f}, 60.0f, 38.0f, 42.0f}, {10.5f, {42.0f, -4.0f, 32.0f}, 40.0f, 44.0f, 38.0f}}},
    };
    stop.cues = {
        {0.0f, "REFLECTION OFF", Tone::Off, [](Targets& t) {
             t.water.sineAmplitude = 0.35f; // a calm sea is the better mirror
             t.water.heightMapStrength = 0.35f;
             t.water.sceneReflection = false;
         }},
        {2.0f, "REFLECTION ON", Tone::On, [](Targets& t) { t.water.sceneReflection = true; }},
        {4.4f, "REFRACTION OFF", Tone::Off, [](Targets& t) { t.water.sceneRefraction = t.water.caustics = false; }},
        {6.4f, "REFRACTION ON", Tone::On, [](Targets& t) { t.water.sceneRefraction = true; }},
        {8.4f, "+ CAUSTICS", Tone::On, [](Targets& t) { t.water.caustics = true; }},
    };
    return stop;
}

Stop comic()
{
    Stop stop{"DRAWN LIKE A COMIC", "Flat colours, dots in the shade, ink lines around it all, speed lines in a dash.", kComic, 9.5f, 7.0f};
    stop.trainAt = 655.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {0.0f, 1.0f, -10.0f}, 44.0f, 8.0f, 34.0f}, {5.4f, {0.0f, 1.0f, -10.0f}, 34.0f, 8.0f, 32.0f}, {9.5f, {0.0f, 1.0f, -8.0f}, 18.0f, 8.0f, 30.0f}}, engine}};
    stop.cues = {
        {0.0f, "INK LINES OFF", Tone::Off, [](Targets& t) { t.post.outline = false; }},
        {2.6f, "INK LINES ON", Tone::On, [](Targets& t) { t.post.outline = true; }},
        {5.8f, "SPEED LINES", Tone::On, nullptr},
    };
    stop.animate = [](Targets& t, float seconds) {
        const float dash = smooth(5.8f, 6.4f, seconds) * (1.0f - smooth(8.4f, 9.2f, seconds));
        t.post.dashStrength = dash;
        t.world.train.boost = 25.0f * dash;
    };
    return stop;
}

Stop rock()
{
    Stop stop{"ROCK WITH DEPTH", "The wall is flat. A texture gives it depth, and the lamp paints its light on it.", kTexturing, 9.0f, 7.4f};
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
    Stop stop{"PIXELS, INK AND GLOW", "The monster falls apart, the ink flows together, and bright things glow.", kShaders, 9.0f, 3.4f};
    const glm::vec3 stand = Showcase::kCenter;
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {{0.0f, View::World, {{0.0f, stand + glm::vec3(7.0f, 7.0f, 0.0f), 216.0f, 6.0f, 36.0f}, {9.0f, stand + glm::vec3(7.0f, 7.0f, 0.0f), 196.0f, 8.0f, 34.0f}}}};
    stop.cues = {
        {0.0f, "METABALL INK", Tone::On, [](Targets& t) { t.showcase.visible = true; }},
        {2.4f, "PIXEL SHATTER", Tone::On, [](Targets& t) { t.stage.shatterCreature(); }},
        {5.6f, "BLOOM OFF", Tone::Off, [](Targets& t) { t.post.bloom = false; }},
        {7.2f, "BLOOM ON", Tone::On, [](Targets& t) { t.post.bloom = true; }},
    };
    stop.animate = [stand](Targets& t, float seconds) { moveInk(t.world, stand + glm::vec3(16.0f, 8.0f, 0.0f), seconds); };
    return stop;
}

std::string capitals(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

Stop lessWork(const std::vector<PerformanceTrick>& tricks)
{
    Stop stop{"SAME PICTURE, LESS WORK", "Each trick takes away triangles or draw calls. The picture stays as it is.", kHacks, 10.5f, 6.6f};
    stop.trainAt = 60.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {10.0f, 12.0f, 10.0f}, -20.0f, 14.0f, 175.0f}, {10.5f, {10.0f, 12.0f, 10.0f}, -6.0f, 12.0f, 165.0f}}}};
    stop.cues = {{0.0f, "ALL TRICKS OFF", Tone::Off, [](Targets& t) {
                      for (const PerformanceTrick& trick : t.tricks)
                          *trick.on = false;
                  }}};
    constexpr float kFirst = 1.6f;
    constexpr float kLast = 7.0f;
    for (size_t i = 0; i < tricks.size(); ++i) {
        const float at = kFirst + (kLast - kFirst) * static_cast<float>(i) / static_cast<float>(tricks.size());
        stop.cues.push_back({at, "+ " + capitals(tricks[i].name), Tone::On, [i](Targets& t) { *t.tricks[i].on = true; }});
    }
    stop.cues.push_back({kLast + 0.6f, "QUALITY: LOW", Tone::Plain, [](Targets& t) { t.stage.setQuality(Quality::Low); }});
    stop.cues.push_back({kLast + 1.9f, "QUALITY: HIGH", Tone::Plain, [](Targets& t) { t.stage.setQuality(Quality::High); }});
    stop.gauges = {kDrawCalls, kTriangles};
    return stop;
}

Stop sweep()
{
    Stop stop{"SWEPT ALONG THE CURVE", "Rails, tunnels and whale ribs follow the track, with more points in the bends.", kSweep, 9.5f, 4.0f};
    stop.trainAt = 40.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {-60.0f, 18.0f, 84.0f}, -30.0f, 40.0f, 70.0f}, {5.0f, {-72.0f, 14.0f, 74.0f}, -40.0f, 36.0f, 64.0f}}},
        {5.0f, View::World, {{5.0f, {-94.0f, 14.0f, 52.0f}, 50.0f, 12.0f, 44.0f}, {9.5f, {-98.0f, 16.0f, 46.0f}, 36.0f, 8.0f, 34.0f}}},
    };
    stop.cues = {
        {0.0f, "EVEN SPACING", Tone::Off, [](Targets& t) {
             t.view.samplePoints = true;
             t.view.adaptiveRails = false;
         }},
        {2.4f, "ADAPTIVE SPACING", Tone::On, [](Targets& t) { t.view.adaptiveRails = true; }},
        {5.0f, "TUNNEL AND RIBS", Tone::Plain, [](Targets& t) { t.view.samplePoints = false; }},
    };
    stop.gauges = {kRailSamples};
    return stop;
}

Stop islands()
{
    Stop stop{"ISLANDS FROM NUMBERS", "One function builds every island. The palms grow by the rules of an L-system.", kParametric, 8.5f, 1.8f};
    stop.trainAt = 330.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, {-10.0f, 0.0f, -30.0f}, 14.0f, 34.0f, 300.0f}, {3.0f, {0.0f, 4.0f, -20.0f}, 6.0f, 30.0f, 270.0f}, {8.5f, {10.0f, 16.0f, 14.0f}, -20.0f, 12.0f, 62.0f}}}};
    stop.labels = [](const Targets& t, float seconds) {
        std::vector<Label> labels;
        for (const IslandSite& site : t.world.sites) {
            if (seconds > 4.2f)
                break;
            char text[96];
            std::snprintf(text, sizeof(text), "RADIUS %.0f  HEIGHT %.0f  PALMS %d", static_cast<double>(site.params.radius), static_cast<double>(site.params.height), site.palms);
            labels.push_back({site.position + glm::vec3(0.0f, site.params.height + site.lighthouseHeight + 14.0f, 0.0f), text});
        }
        return labels;
    };
    return stop;
}

Stop subdivision()
{
    Stop stop{"SMOOTHER STEP BY STEP", "Loop subdivision cuts every triangle into four and rounds the shape.", kSubdivision, 8.5f, 6.5f};
    const glm::vec3 stand = Showcase::kCenter;
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.shots = {{0.0f, View::World, {{0.0f, stand + glm::vec3(0.0f, 4.0f, 0.0f), 16.0f, 9.0f, 62.0f}, {8.5f, stand + glm::vec3(0.0f, 4.0f, 0.0f), -10.0f, 11.0f, 60.0f}}}};
    stop.cues = {
        {0.0f, "LEVELS 0 TO 3", Tone::Plain, [](Targets& t) { t.showcase.visible = t.showcase.compareLevels = true; }},
        {3.4f, "+ WIREFRAME", Tone::On, [](Targets& t) { t.showcase.wireframe = true; }},
    };
    return stop;
}

Stop animation()
{
    Stop stop{"EVERYTHING IS ALIVE", "The birds fly as a flock, and a blast scares them. Fire, steam and spray are particles.", kAnimation, 9.5f, 3.4f};
    stop.track = "three_tunnels.txt";
    stop.trainAt = 780.0f;
    stop.warmUp = 6.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 0.0f, 0.0f}, -10.0f, 4.0f, 44.0f}, {5.0f, {0.0f, 0.0f, 0.0f}, 16.0f, 8.0f, 54.0f}}, middleOfBirds},
        {5.0f, View::World, {{5.0f, {30.0f, 8.0f, 84.0f}, 10.0f, 8.0f, 60.0f}, {9.5f, {24.0f, 8.0f, 84.0f}, -6.0f, 10.0f, 64.0f}}},
    };
    stop.cues = {
        {0.0f, "FLOCK OF 36 BIRDS", Tone::Plain, nullptr},
        {2.6f, "BANG!", Tone::Off, [](Targets& t) { t.stage.explode(glm::vec3(middleOfBirds(t.world)[3]) + glm::vec3(-8.0f, -4.0f, 6.0f)); }},
        {5.0f, "PARTICLES", Tone::Plain, [](Targets& t) { t.stage.throwStone({14.0f, 0.0f, 96.0f}, 2.2f); }},
        {6.2f, "", Tone::Plain, [](Targets& t) { t.stage.explode({44.0f, 12.0f, 80.0f}); }},
        {7.6f, "", Tone::Plain, [](Targets& t) { t.stage.throwStone({24.0f, 0.0f, 100.0f}, 3.0f); }},
    };
    return stop;
}

Stop weather()
{
    Stop stop{"FROM DUSK TO STORM", "The lighthouses sweep their beams through the haze. Then the storm comes.", kCool, 9.0f, 2.8f};
    stop.trainAt = 380.0f;
    stop.mood = Weather::Mood::Dusk;
    stop.shots = {{0.0f, View::World, {{0.0f, {-40.0f, 26.0f, 0.0f}, 190.0f, 5.0f, 150.0f}, {9.0f, {-30.0f, 28.0f, 0.0f}, 172.0f, 3.0f, 135.0f}}}};
    stop.cues = {
        {0.0f, "DUSK", Tone::Plain, nullptr},
        {3.0f, "STORM", Tone::Plain, [](Targets& t) { t.world.weather.goTo(Weather::Mood::Storm); }},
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
        const glm::vec4 clip = view.projection * view.view * prop.transform[3];
        if (clip.w > 10.0f && clip.w < 130.0f && std::abs(clip.x) < 0.6f * clip.w && std::abs(clip.y) < 0.6f * clip.w)
            return true;
    }
    return false;
}

Stop fight()
{
    Stop stop{"DEFEND THE TRAIN", "The computer plays: shoot the monsters and their ink, then dash away.", kGame, 9.0f, 5.0f};
    stop.act = SeaTrainRules::Act::Monsters;
    stop.warmUp = 8.0f;
    stop.ready = enemyInSight;
    stop.warmUpLimit = 20.0f;
    stop.shots = {{0.0f, View::Gun}};
    return stop;
}

Stop boss()
{
    Stop stop{"THE BOSS BREAKS THE TRACK", "Its arms hit the rails, a wave tears the curve, the player pulls the point back.", kGame, 12.0f, 1.8f};
    stop.act = SeaTrainRules::Act::Boss;
    stop.mood = Weather::Mood::Storm;
    stop.warmUp = 4.0f;
    stop.ready = [](const Targets& t) { return t.stage.bossAttacks(); };
    stop.warmUpLimit = 14.0f;
    stop.shots = {
        {0.0f, View::World, {{0.0f, {0.0f, 14.0f, 20.0f}, 50.0f, 6.0f, 80.0f}, {4.0f, {0.0f, 12.0f, 26.0f}, 34.0f, 9.0f, 76.0f}}, bossHead},
        {4.0f, View::Gun},
    };
    stop.cues = {
        {0.0f, "INVERSE KINEMATICS", Tone::Plain, nullptr},
    };
    return stop;
}

Stop ending()
{
    Stop stop{"YOUR TURN!", "Press START, save the train and beat the boss.", kArtistic, 7.0f, 4.0f};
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
            lessWork(tricks), sweep(), islands(), subdivision(), animation(), weather(), fight(), boss(), ending()};
}

const Shot& shotAt(const Stop& stop, float seconds)
{
    size_t i = 0;
    while (i + 1 < stop.shots.size() && stop.shots[i + 1].at <= seconds)
        ++i;
    return stop.shots[i];
}

CameraPose poseAt(const Shot& shot, float seconds, const World& world)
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
        const glm::mat4 space = shot.space(world);
        result.target = glm::vec3(space * glm::vec4(result.target, 1.0f));
        result.yaw += std::atan2(space[2].x, space[2].z);
    }
    return result;
}

} // namespace tour
