#pragma once

#include "app/Audio.h"
#include "game/HudCanvas.h"
#include "core/Picking.h"
#include "core/Rng.h"
#include "game/Difficulty.h"
#include "render/RenderTypes.h"
#include "world/World.h"

#include <glm/glm.hpp>

#include <array>
#include <functional>
#include <memory>
#include <string>

// The lost sea park: every attraction is a game of its own with three different rounds.
namespace park {

enum class RideId { Rockets, PirateShip, FerrisWheel, Coaster, GhostHouse, InkCircle, Dragon };
constexpr int kRides = 6; // without the dragon
constexpr int kStops = 7;

// What the player does in one step. Edges are true in exactly one step.
struct Input {
    Ray aim;                  // from the eye through the pointer
    glm::vec2 pointer{0.0f};  // in units of the canvas: 720 is the height of the picture, (0, 0) its top left corner
    bool pressed = false;     // left button
    bool held = false;
    bool released = false;
    bool action = false;      // space bar
    bool actionHeld = false;
    bool left = false;        // A or the arrow, held
    bool right = false;
    bool up = false;          // W
    bool down = false;        // S
    bool dash = false;        // Shift, held
};

// Everything that may be fired from the rules. The empty bodies make a silent one for tests.
class Fx {
public:
    virtual ~Fx() = default;

    // Time. The step that a ride gets is already slowed; seconds here are those of the player.
    virtual void slowMotion(float /*scale*/, float /*seconds*/) {} // 0.05..1, eases back at the end; may be called every step
    virtual void hitStop(float /*seconds*/) {}                     // everything stands still for an instant: 0.04..0.15
    // The picture
    virtual void shake(float /*amount*/) {}                        // 0..1, adds up, dies away in about half a second
    virtual void flash(const glm::vec3& /*color*/, float /*seconds*/) {}
    virtual void impact(float /*seconds*/) {}                      // a frame in black, paper and red as in a fighting comic: 0.06..0.2
    virtual void speedLines(float /*strength*/) {}                 // 0..1, for this step
    virtual void page(float /*share*/) {}                          // 0..1, for this step: the picture turns into an uncoloured printed page
    virtual void dark(float /*share*/, const glm::vec2& /*spot*/ = glm::vec2(-1e4f), float /*radius*/ = 0.0f) {} // for this step: night
                                                                   // but for a round light at spot; canvas units
    virtual void word(const char* /*text*/, const glm::vec3& /*where*/, ImU32 /*color*/, float /*size*/ = 1.0f) {} // BOOM! in a jagged star
    // Rules that all rides share
    virtual void score(int /*points*/, const glm::vec3& /*where*/) {} // shows them there; hits in a row are worth more
    virtual void miss() {}                                         // ends such a row
    virtual void hurt(const glm::vec3& /*where*/) {}               // one of the hearts; without any the ride is lost
    // Particles, see render/ParticleSystem.h
    virtual void explosion(const glm::vec3& /*p*/, float /*size*/) {}
    virtual void splash(const glm::vec3& /*p*/, float /*size*/) {}
    virtual void sparks(const glm::vec3& /*p*/, const glm::vec3& /*direction*/, int /*count*/) {}
    virtual void shatter(const glm::vec3& /*p*/, float /*radius*/, int /*count*/, const glm::vec3& /*color*/, float /*chip*/ = 1.0f) {}
    virtual void trail(const glm::vec3& /*p*/, float /*size*/) {}  // red-hot
    virtual void puff(const glm::vec3& /*p*/, const glm::vec3& /*velocity*/, float /*size*/) {}
    virtual void streak(const glm::vec3& /*from*/, const glm::vec3& /*to*/, float /*seconds*/) {}
    virtual void foam(const glm::vec3& /*p*/, float /*size*/) {}
    virtual void firework(const glm::vec3& /*p*/, const glm::vec3& /*color*/) {} // bursts there
    // The sea
    virtual void ripple(const glm::vec3& /*p*/, float /*radius*/, float /*strength*/) {} // negative pushes down
    virtual void whirlpool(const glm::vec3& /*center*/, float /*radius*/, float /*strength*/) {} // for this step; 0..1
    virtual void bigWave(const glm::vec3& /*from*/, const glm::vec3& /*direction*/, float /*width*/, float /*reach*/) {}
    // Sound
    virtual void sound(Sound /*sound*/, float /*volume*/ = 1.0f) {}
    virtual void soundAt(Sound /*sound*/, const glm::vec3& /*p*/, float /*volume*/ = 1.0f) {}
};

// What a ride works with.
struct Stage {
    World& world;
    Fx& fx;
    Rng& rng;
    // The place of the ride: origin on the sea, +Y up, +Z towards the railway and the middle of the park. About 28 units
    // around the origin belong to it; the ground is open water, 18 units deep.
    glm::mat4 pad{1.0f};
    std::function<float(const glm::vec2&)> waterHeight; // of the swell
    float time = 0.0f; // that has passed for the world
    Difficulty difficulty = Difficulty::Normal;

    // Everything that a difficulty changes in a ride goes through this one.
    template <typename T>
    T pick(T easy, T normal, T hard) const { return difficulty == Difficulty::Easy ? easy : difficulty >= Difficulty::Hard ? hard : normal; }
    template <typename T>
    T pick(T easy, T normal, T hard, T hell) const { return difficulty == Difficulty::Hell ? hell : pick(easy, normal, hard); }
    glm::vec3 at(const glm::vec3& local) const { return glm::vec3(pad * glm::vec4(local, 1.0f)); }
    glm::vec3 along(const glm::vec3& local) const { return glm::mat3(pad) * local; }
};

// Where the camera is; the change from one to the next is smooth unless cut is set.
struct Shot {
    glm::vec3 eye{0.0f, 20.0f, 60.0f};
    glm::vec3 target{0.0f};
    float fov = 0.9f;  // vertical, radians
    float roll = 0.0f;
    bool cut = false;
    float follow = 6.0f; // how fast the camera gets there, per second of the player
};
PassView viewOf(const Shot& shot, float aspect);

struct Round {
    const char* name; // in capitals, short
    const char* how;  // one line that tells what to do; see hud::Canvas::keyLine for keys
};

class Attraction {
public:
    virtual ~Attraction() = default;

    virtual RideId id() const = 0;
    virtual const char* name() const = 0;     // in capitals
    virtual const char* verb() const = 0;     // what one does there, two or three words, for the map
    virtual ImU32 color() const = 0;          // its own one, from hud::
    virtual std::array<Round, 3> rounds() const = 0;

    // Rounds are played one after another: begin(0), update()..., begin(1), ... The mode shows a card before each one.
    // In that time only time passes: update() is not called.
    virtual void begin(Stage& stage, int round) = 0;
    virtual void update(Stage& stage, const Input& input, float dt) = 0; // dt is slowed with the world
    virtual bool over() const = 0;            // the round is done, its last effects included
    virtual float quality() const = 0;        // 0..1, how well all rounds so far have been played
    virtual void end(Stage&) {}               // gives back what it has changed in the world; also after a loss

    virtual Shot shot(const Stage& stage) const = 0;
    // The building itself, always there. restored: 0 = a grey ruin that stands still, 1 = lit and moving. Keep it below 30 props.
    virtual void addBuilding(World& world, const Stage& stage, float restored) const = 0;
    virtual void addActors(World&, const Stage&) const {} // while a round is played
    virtual void drawHud(const hud::Canvas&, const Stage&) const {} // c.u is one unit of Input::pointer
    virtual bool hidesPointer() const { return false; } // draws a crosshair or a hand of its own
    // A good player, for tests, pictures and the video. It sees what a person sees, and needs time to react.
    virtual Input autoplay(const Stage& stage, const PassView& view) = 0;
};

std::unique_ptr<Attraction> makeRockets();
std::unique_ptr<Attraction> makePirateShip();
std::unique_ptr<Attraction> makeFerrisWheel();
std::unique_ptr<Attraction> makeCoaster();
std::unique_ptr<Attraction> makeGhostHouse();
std::unique_ptr<Attraction> makeInkCircle();
std::unique_ptr<Attraction> makeDragon(std::function<bool(RideId)> restored);
std::unique_ptr<Attraction> makeRide(RideId id, const std::function<bool(RideId)>& restored);

// Helpers for the rides.
Prop meshProp(const std::shared_ptr<const MeshData>& mesh, const glm::mat4& transform, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false);
Input aimAt(const PassView& view, const glm::vec3& target); // the pointer lies on it; no buttons
glm::vec2 onCanvas(const PassView& view, const glm::vec3& point); // where Input::pointer would be; far outside when behind the eye

} // namespace park
