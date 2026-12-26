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
};

// One set of rules. A new kind of play is a new class; track, water and rendering stay as they are.
class GameMode {
public:
    virtual ~GameMode() = default;

    virtual void enter(GameContext& context) = 0;
    virtual void leave(GameContext& context) = 0;
    virtual void update(GameContext& context, const GameInput& input, float dt) = 0; // fixed 60 Hz
    virtual void drawHud(const GameContext& context, float width, float height) = 0; // Dear ImGui calls only
};
