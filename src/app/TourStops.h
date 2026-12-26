#pragma once

#include "app/Camera.h"
#include "game/SeaTrainRules.h"
#include "game/Settings.h"
#include "render/PerformanceTricks.h"
#include "render/PostProcess.h"
#include "render/SceneRenderer.h"
#include "render/Showcase.h"
#include "render/Water.h"
#include "render/WorldRenderer.h"
#include "ui/SketchTool.h"
#include "world/World.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

// The guided tour as a table: for each stop the words, the scene, the camera moves and the switches
// that go on and off by themselves. The class Tour plays it.
namespace tour {

// What only the application can do for the tour. Tests have a stage of their own, without OpenGL.
class Stage {
public:
    virtual ~Stage() = default;

    virtual void simulate(float dt) = 0; // one fixed step of the world
    virtual void mute(bool on) = 0;      // no new sounds, for time that is skipped
    virtual void clearParticles() = 0;
    virtual void setQuality(Quality quality) = 0;
    virtual int railSamples() const = 0;
    virtual PassView shownView() const = 0;

    virtual void playAct(SeaTrainRules::Act act) = 0; // the computer player takes the gun
    virtual bool bossAttacks() const = 0;             // its arms go up
    virtual void stopPlaying() = 0;

    virtual void throwStone(const glm::vec3& where, float size) = 0; // into the sea
    virtual void explode(const glm::vec3& where) = 0;
    virtual void shatterCreature() = 0; // of the showcase
};

// What the stops may look at and change, in the way of EditorPanel::Targets.
struct Targets {
    World& world;
    Camera& camera;
    bool& chaseView; // while playing: the view from behind the gun instead of the camera
    WaterSettings& water;
    PostSettings& post;
    WorldViewSettings& view;
    ShowcaseSettings& showcase;
    SketchTool& sketch;
    bool& headlight;
    bool& shadows;
    bool& parallax;
    std::vector<PerformanceTrick> tricks;
    const Settings& settings; // of the player
    const SceneStats& stats;  // of the last picture
    Stage& stage;
};

enum class Tone { Plain, Off, On };

// Something that happens at a moment of a stop.
struct Cue {
    float at = 0.0f;  // seconds since the stop has begun
    std::string tag{}; // stands large in the corner until the next one; empty: the last one stays
    Tone tone = Tone::Plain;
    std::function<void(Targets&)> act{};
};

// A place on the way of the camera. Angles in degrees, because they are tuned by hand; yaw 0 looks along -Z.
struct CameraKey {
    float at = 0.0f;
    glm::vec3 target{0.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float distance = 0.0f; // top view: half the height of the picture
};

enum class View { World, Top, Train, Gun }; // Gun: from behind it, while the computer plays

// The camera glides on a smooth curve through the keys, or stands still at a single one. In the view
// from the train only the angles count.
struct Shot {
    float at = 0.0f;
    View view = View::World;
    std::vector<CameraKey> keys{};
    glm::mat4 (*space)(const World&) = nullptr; // in which the keys are, for example that of a car; null: the world
};

// A number that changes, drawn with the line that it has taken so far.
struct Gauge {
    const char* label = "";
    float full = 1.0f; // top of the scale
    float (*value)(const Targets&) = nullptr;
};

// Words at a place of the scene.
struct Label {
    glm::vec3 at{0.0f};
    std::string text;
};

// The drawn hand that moves a point or draws a line.
struct Hand {
    glm::vec3 at{0.0f};
    bool down = false;
};

struct Stop {
    // What is written
    const char* title = "";
    const char* look = ""; // one short sentence: what to look at
    const char* item = ""; // of the grading sheet
    float seconds = 0.0f;
    float picture = 0.0f; // the best moment for a picture

    // The scene at its beginning. All effects are on, whatever the last stop has switched.
    const char* track = "archipelago.txt";
    float trainAt = 200.0f; // arc length, before the warm-up
    float speed = 25.0f;
    int cars = 4;
    bool gravity = false;
    Weather::Mood mood = Weather::Mood::Sunset;
    std::optional<SeaTrainRules::Act> act{}; // a round of the computer player instead
    // Skipped, so that steam, waves and birds are there already: at least so long, and then until the
    // moment has come, but no longer than the limit.
    float warmUp = 2.0f;
    std::function<bool(const Targets&)> ready{};
    float warmUpLimit = 0.0f;

    // What happens
    std::vector<Shot> shots{};
    std::vector<Cue> cues{};
    std::function<void(Targets&, float seconds)> animate{}; // every step
    std::function<std::optional<Hand>(float seconds)> hand{};
    std::vector<Gauge> gauges{};
    std::function<std::vector<Label>(const Targets&, float seconds)> labels{};
};

std::vector<Stop> stops(const std::vector<PerformanceTrick>& tricks); // one stop shows them all

const Shot& shotAt(const Stop& stop, float seconds);
CameraPose poseAt(const Shot& shot, float seconds, const World& world);

} // namespace tour
