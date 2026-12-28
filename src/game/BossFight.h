#pragma once

#include "game/BossFace.h"
#include "game/BossLogic.h"
#include "game/GameMode.h"
#include "game/Tentacle.h"
#include "game/Terrain.h"

#include <array>
#include <optional>
#include <vector>

// The final act: a giant creature rises, raises waves that break the track,
// and the player reconnects it by dragging a glowing control point.
// SeaTrainMode owns one, calls it once per step while it is active, and does
// scoring and the train's health itself from the values returned.
class BossFight {
public:
    void start(GameContext& context, float health, bool exact = false); // see BossLogic::start()
    void stop(GameContext& context); // removes everything it added and restores the player's track
    void retreat() { m_logic.retreat(); }
    bool active() const { return m_logic.state() != BossLogic::State::Inactive; }

    struct StepResult {
        bool trainFell = false;     // the train ran into the gap; the boss puts it back before the gap
        bool trackRepaired = false; // by the player, this step
        bool newPhase = false;      // it has become angrier
        bool tornLoose = false;     // the train, from the whirlpool
        bool defeated = false;      // the dissolve animation has finished
        std::vector<glm::vec3> bombHits; // where bombs hit the train
    };
    // Appends its props and dynamic meshes to context.world; the caller clears those lists first.
    StepResult update(GameContext& context, const Terrain& terrain, const GameInput& input, float dt);

    // Tests a bullet. Returns the points that it is worth, or 0 when it missed everything.
    int hit(GameContext& context, const glm::vec3& position, float radius, float damage);
    // Help from outside: a hit by something larger than the gun, and what BossLogic offers.
    void blast(GameContext& context, const glm::vec3& position, float damage);
    BossLogic& rules() { return m_logic; }
    float fullHealth() const { return m_logic.fullHealth(); }
    void addInk(std::vector<Metaball>& ink, float time) const;
    const std::vector<InkBombs::Bomb>& bombs() const { return m_logic.bombs().flying(); }

    float healthFraction() const;              // 0..1
    bool trackBroken() const;
    std::optional<glm::vec3> hint() const;     // where the player should look: weak spot or the glowing point
    std::optional<glm::vec3> focus() const;    // where the view should lead: the hint or its goal, else the head
    bool capturingMouse() const;               // the player is dragging the point, so do not fire
    const BossLogic& logic() const { return m_logic; }
    const std::vector<Tentacle>& tentacles() const { return m_tentacles; }

private:
    void growTentacles();
    void playEvents(GameContext& context, const BossLogic::Events& events);
    void emitWave(GameContext& context);
    void emitUpheaval(GameContext& context, float dt);
    void enrage(GameContext& context);
    void aimTentacles(const World& world, const Terrain& terrain);
    void moveTentacles(GameContext& context, const Terrain& terrain, float dt);
    // Lets a front arm rear up over its place on the rails, come down on it and let go.
    void updateStrike(GameContext& context, size_t arm, float dt, TentaclePose& pose, float& direction, float& rate);
    void addHead(World& world);
    void addRepairMarkers(World& world);

    BossLogic m_logic;
    BossFace m_face;
    std::vector<Tentacle> m_tentacles;
    struct Strike {
        bool aimed = false;
        glm::vec3 rest{0.0f};  // root of the arm when it has nothing to hit
        glm::vec3 base{0.0f};  // and close enough to its place on the rails
        float s = 0.0f;        // of that place on the track
        glm::vec3 rail{0.0f};
        glm::vec3 raised{0.0f}; // where the hand waits above it
        float share = 0.0f;    // of the inverse kinematics
        float height = 1.0f;   // 1 = raised, 0 = on the rail
    };
    static constexpr size_t kFrontTentacles = 4;   // the ones that slam
    static constexpr size_t kHoldingTentacles = 2; // on to the rails, against the recoil of the bombs
    std::array<Strike, kFrontTentacles> m_strikes;
    bool m_aimed = false; // for this attack
    glm::vec3 m_tentacleHome{0.0f}; // where the boss was when they grew
    float m_effectTimer = 0.0f;
    float m_flash = 0.0f;    // after a hit
    float m_hurtSoundIn = 0.0f; // bullets hit faster than it can cry out
    float m_eyesOpen = 0.0f; // share of the irises that can be seen
    bool m_lastRing = false; // the ripples that end the fight
    Rng m_random{5};
};
