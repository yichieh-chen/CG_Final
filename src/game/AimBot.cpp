#include "game/AimBot.h"

#include <cmath>
#include <limits>

GameInput aimBotInput(const SeaTrainRules& rules, const glm::vec3& eye, const std::optional<glm::vec3>& boss)
{
    const glm::vec3 gun = Turret::pivot(rules.gunCar());
    const glm::vec3 barrel = rules.turret().direction(rules.gunCar());

    // Lower is more urgent. Turning the gun costs time, so prefer what is near the barrel.
    float best = std::numeric_limits<float>::max();
    const glm::vec3 forward(rules.gunCar()[2]);
    // Nothing to shoot at: it keeps an eye on the boss or looks ahead.
    glm::vec3 target = boss ? *boss : gun + 200.0f * glm::vec3(forward.x, -0.1f, forward.z);
    bool found = false;
    const auto consider = [&](const glm::vec3& point, float urgency) {
        const glm::vec3 d = point - gun;
        const float cost = urgency + glm::length(d) / 100.0f + std::acos(glm::clamp(glm::dot(glm::normalize(d), barrel), -1.0f, 1.0f));
        if (cost < best && rules.canPointAt(point)) {
            best = cost;
            target = point;
            found = true;
        }
    };
    for (const SeaTrainRules::Projectile& ink : rules.ink()) {
        const glm::vec3 p = ink.motion.position;
        if (ink.age > 0.4f && glm::distance(p, gun) > 25.0f)
            consider(p, -2.0f);
    }
    for (const ballistics::Motion& threat : rules.threats()) {
        if (glm::distance(threat.position, gun) > 25.0f)
            consider(threat.position, -2.0f);
    }
    if (rules.heart())
        consider(*rules.heart(), -4.0f); // the train is an easy target as long as it beats
    for (const FishSchool& school : rules.schools()) {
        for (const FishSchool::Fish& fish : school.fish()) {
            if (fish.inAir() && fish.timer > 0.5f) // a person waits until they hang in the air
                consider(fish.motion.position, -1.0f);
        }
    }
    for (const SeaTrainRules::Monster& monster : rules.monsters()) {
        if (monster.alive() && monster.position.y > -6.0f)
            consider(monster.center(), 0.0f);
    }
    for (const Bonuses::Item& bonus : rules.bonuses().items())
        consider(bonus.center(), -1.2f);
    for (const SeaTrainRules::Treasure& treasure : rules.treasures()) {
        if (!treasure.onRails)
            consider(treasure.position + glm::vec3(0.0f, 2.0f, 0.0f), 1.0f);
    }
    if (boss)
        consider(*boss, -1.0f);

    GameInput input;
    input.aim = {eye, glm::normalize(target - eye)};
    input.fire = found && rules.targetLocked() && rules.onTarget();
    const float cycle = std::fmod(rules.roundTime(), 15.0f);
    constexpr float kPatience = 2.0f; // the gun may reach the heart a little later
    const bool stuck = rules.heldFor() > kPatience && rules.heart() && !rules.canPointAt(*rules.heart());
    input.dash = stuck || (cycle > 8.0f && cycle < 9.6f);
    return input;
}
