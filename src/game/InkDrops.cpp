#include "game/InkDrops.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace ink {

namespace {

// Outer radius of the whole cluster.
constexpr float kReach = SeaTrainRules::kInkHitRadius;

} // namespace

void addDrop(std::vector<Metaball>& balls, const SeaTrainRules::Projectile& drop)
{
    constexpr int kSatellites = 6;
    const glm::vec3& velocity = drop.motion.velocity;
    // Sideways speed stays the same during the flight, so it tells the drops apart.
    const float phase = 1.7f * velocity.x + 2.3f * velocity.z;
    const float grown = glm::smoothstep(0.0f, 0.35f, drop.age); // squeezed out of the monster's mouth
    const float t = 3.0f * drop.age + phase;

    const glm::vec3 back = -glm::normalize(velocity);
    const glm::vec3 side = glm::normalize(glm::cross(back, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-4f, 0.0f, 0.0f));
    const glm::vec3 over = glm::cross(side, back);
    balls.push_back({drop.motion.position, grown * (SeaTrainRules::kInkRadius + 0.12f * std::sin(9.0f * drop.age))});
    for (int i = 0; i < kSatellites; ++i) {
        const float f = static_cast<float>(i);
        const float a = f * glm::two_pi<float>() / static_cast<float>(kSatellites) + t;
        const float radius = 0.7f + 0.12f * static_cast<float>(i * 2 % 5);
        // Out to the edge and back in, each at its own pace.
        const float swing = 0.5f + 0.5f * std::sin(1.7f * t + 2.1f * f);
        const float distance = glm::mix(1.1f, kReach - radius, swing);
        const glm::vec3 direction = glm::normalize(std::cos(a) * side + std::sin(a) * over + (0.25f + 0.5f * std::sin(2.0f * a + f)) * back);
        balls.push_back({drop.motion.position + grown * distance * direction, grown * radius});
    }
}

void addBossPool(std::vector<Metaball>& balls, const glm::vec3& neck, float strength, float time)
{
    constexpr int kBubbles = 16;
    const float up = strength * glm::smoothstep(-32.0f, -10.0f, neck.y); // 0 while the boss is under water
    if (up <= 0.0f)
        return;
    const auto at = [&](float angle, float distance, float height) {
        return glm::vec3(neck.x + distance * std::sin(angle), height, neck.z + distance * std::cos(angle));
    };
    for (int i = 0; i < kBubbles; ++i) {
        const float f = static_cast<float>(i);
        const float angle = f * glm::two_pi<float>() / static_cast<float>(kBubbles) + 0.10f * std::sin(0.7f * time + f);
        const float beat = 1.1f * time + 2.4f * f;
        const float distance = 15.5f + 1.6f * std::sin(0.6f * beat + 1.0f);
        const float radius = 2.5f + 0.7f * std::sin(5.1f * f);
        balls.push_back({at(angle, distance, up * (2.4f * std::sin(beat) - 1.0f) - 4.0f * (1.0f - up)), radius * up});
        // Now and then a bubble tears loose and falls back.
        constexpr float kLeap = 0.75f; // of the time between two leaps
        const float leap = std::fmod(0.45f * time + 0.37f * f, 1.0f) / kLeap;
        if (i % 3 == 0 && leap < 1.0f)
            balls.push_back({at(angle, distance + 1.5f * leap, up * 32.0f * leap * (1.0f - leap)), up * (1.4f - 0.35f * leap)});
    }
}

} // namespace ink
