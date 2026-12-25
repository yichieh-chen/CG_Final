#pragma once

#include "game/GameMode.h"

#include <optional>

// The final act: a giant creature rises, raises waves that break the track,
// and the player reconnects it by dragging a glowing control point.
// SeaTrainMode owns one, calls it once per step while it is active, and does
// scoring and the train's health itself from the values returned.
class BossFight {
public:
    void start(GameContext& context);
    void stop(GameContext& context); // removes everything it added and restores the player's track
    bool active() const { return m_active; }

    struct StepResult {
        bool trainFell = false;     // the train ran into the gap; the boss puts it back before the gap
        bool trackRepaired = false; // this step
        bool defeated = false;      // the dissolve animation has finished
    };
    // Appends its props and dynamic meshes to context.world; the caller clears those lists first.
    StepResult update(GameContext& context, const GameInput& input, float dt);

    // Tests a cannonball; returns true when it hit and was used up.
    bool hit(GameContext& context, const glm::vec3& position, float radius, int damage);

    float healthFraction() const;              // 0..1
    bool trackBroken() const;
    std::optional<glm::vec3> hint() const;     // where the player should look: weak spot or the glowing point
    bool capturingMouse() const;               // the player is dragging the point, so do not fire

private:
    bool m_active = false;
};
