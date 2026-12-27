#pragma once

#include "core/Picking.h"

class Audio;
struct World;
class Water;
class ParticleSystem;
struct PostSettings;
struct Settings;

// What a mode may touch. It never draws; it changes the world and fires effects.
struct GameContext {
    World& world;
    Water& water;
    ParticleSystem& particles;
    PostSettings& post;
    Audio& audio;
    Settings& settings; // of the player
    bool tick = true;   // this step completes a sixtieth of a second: what is thrown all the time is thrown only then
};

struct GameInput {
    Ray aim;                     // from the eye through the mouse pointer
    bool fire = false;           // held
    bool firePressed = false;    // this step
    bool grabReleased = false;
    bool vertical = false;       // Ctrl: drag height instead of the horizontal plane
    bool accelerate = false;
    bool brake = false;
    bool dash = false;
    bool mouseOverUi = false;
    // For the rides of the park
    glm::vec2 pointer{0.0f};     // 720 is the height of the picture, (0, 0) its top left corner
    bool action = false;         // space bar, this step
    bool actionHeld = false;
    bool left = false;           // held
    bool right = false;
};

// One set of rules. A new kind of play is a new class; track, water and rendering stay as they are.
class GameMode {
public:
    virtual ~GameMode() = default;

    virtual void enter(GameContext& context) = 0;
    virtual void leave(GameContext& context) = 0;
    virtual void update(GameContext& context, const GameInput& input, float dt) = 0; // at most 1/60 s
    virtual void drawHud(const GameContext& context, float width, float height) = 0; // Dear ImGui calls only
};
