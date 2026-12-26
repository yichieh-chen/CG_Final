#pragma once

#include "core/Models.h"
#include "core/Rng.h"
#include "game/BossLogic.h"

// The face of the boss: what it looks at, and the mood that lids, brows, pupils and jaw show.
// Without any drawing, so that a test can watch it through whole fights.
class BossFace {
public:
    // prey is what it watches, in world space.
    void update(const BossLogic& boss, const BossLogic::Events& events, const glm::vec3& prey, float dt);
    void hurt(); // it screws up its eyes for a moment

    const models::BossPose& pose() const { return m_pose; }
    float eyesOpen() const;                 // share of the irises that the lids leave free
    float dazed() const { return m_dazed; } // 0..1, while its weak spots are open
    float anger() const { return m_anger; } // 0..2, follows the phases

private:
    void lookAt(const BossLogic& boss, const glm::vec3& prey, float dt);
    float blink(float dt); // 0 = open, 1 = shut

    models::BossPose m_mood; // before blinking and flinching
    models::BossPose m_pose;
    float m_time = 0.0f;
    float m_roar = 0.0f;    // seconds left
    float m_flinch = 0.0f;  // 1 right after a hit
    float m_flinchIn = 0.0f; // seconds until it may flinch again
    float m_blinkIn = 1.0f;
    float m_dazed = 0.0f;
    float m_anger = 0.0f;
    Rng m_random{31};
};
