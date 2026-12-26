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

namespace {

void addBomb(std::vector<Metaball>& balls, const InkBombs::Bomb& bomb)
{
    struct Tail { float delay; float radius; };
    constexpr Tail kTail[] = {{0.06f, 1.75f}, {0.12f, 1.15f}, {0.18f, 0.75f}, {0.25f, 0.50f}, {0.33f, 0.38f}};
    const float beat = 11.0f * bomb.age + bomb.target.position.x;
    balls.push_back({bomb.motion.position, InkBombs::kRadius * (1.0f + 0.06f * std::sin(beat) + 0.25f * bomb.flash)});
    const glm::vec3 side = glm::normalize(glm::cross(bomb.motion.velocity, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-4f, 0.0f, 0.0f));
    for (const Tail& tail : kTail) {
        if (tail.delay < bomb.age)
            balls.push_back({bomb.motion.at(-tail.delay) + 2.2f * tail.delay * std::sin(beat - 40.0f * tail.delay) * side, tail.radius});
    }
}

// Evenly around a sphere.
glm::vec3 spiralPoint(int i, int count)
{
    const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
    const float a = 2.39996f * static_cast<float>(i);
    const float r = std::sqrt(1.0f - y * y);
    return {r * std::cos(a), y, r * std::sin(a)};
}

void addBurst(std::vector<Metaball>& balls, const InkBombs::Remains& burst)
{
    constexpr int kDrops = 9;
    const float left = 1.0f - burst.age / InkBombs::kBurstTime;
    for (int i = 0; i < kDrops; ++i) {
        const float speed = 9.0f + 1.6f * static_cast<float>(i * 5 % kDrops);
        const glm::vec3 velocity = burst.velocity + speed * spiralPoint(i, kDrops);
        const glm::vec3 fallen(0.0f, 13.0f * burst.age * burst.age, 0.0f);
        balls.push_back({burst.position + velocity * burst.age - fallen, (0.75f + 0.12f * static_cast<float>(i % 4)) * std::sqrt(left)});
    }
}

// Spreads over the water and sinks into it.
void addStain(std::vector<Metaball>& balls, const InkBombs::Remains& stain)
{
    constexpr int kBlobs = 8;
    const float t = stain.age / InkBombs::kStainTime;
    const float spread = 5.2f * std::sqrt(t);
    for (int i = 0; i < kBlobs; ++i) {
        const float a = 2.39996f * static_cast<float>(i) + 0.5f * stain.age;
        const float r = spread * std::sqrt((static_cast<float>(i) + 0.3f) / static_cast<float>(kBlobs));
        const float bob = 0.35f * std::sin(5.0f * stain.age + 1.9f * static_cast<float>(i));
        balls.push_back({stain.position + glm::vec3(r * std::cos(a), bob - 0.4f - 1.6f * t * t, r * std::sin(a)), 1.7f * (1.0f - 0.45f * t)});
    }
}

// Hangs on a car, creeps down its sides and drips off.
void addSplat(std::vector<Metaball>& balls, const InkBombs::Remains& splat)
{
    constexpr int kDrips = 6;
    const float t = splat.age / InkBombs::kSplatTime;
    const float flung = 1.0f - std::exp(-9.0f * splat.age);
    const float size = std::sqrt(1.0f - t);
    balls.push_back({splat.position, 1.9f * size});
    for (int i = 0; i < kDrips; ++i) {
        const float f = static_cast<float>(i);
        const float a = f * glm::two_pi<float>() / static_cast<float>(kDrips) + 0.4f;
        const float away = flung * (2.0f + 0.5f * std::sin(2.3f * f));
        const float fallen = (1.1f + 0.45f * std::sin(4.1f * f)) * splat.age;
        balls.push_back({splat.position + glm::vec3(away * std::cos(a), 0.3f - fallen, away * std::sin(a)), (0.95f + 0.2f * std::sin(3.0f * f)) * size});
    }
}

} // namespace

void addBombs(std::vector<Metaball>& balls, const InkBombs& bombs)
{
    for (const InkBombs::Bomb& bomb : bombs.flying())
        addBomb(balls, bomb);
    for (const InkBombs::Remains& remains : bombs.remains()) {
        switch (remains.kind) {
        case InkBombs::Remains::Kind::Burst: addBurst(balls, remains); break;
        case InkBombs::Remains::Kind::Stain: addStain(balls, remains); break;
        case InkBombs::Remains::Kind::Splat: addSplat(balls, remains); break;
        }
    }
}

void addMouthful(std::vector<Metaball>& balls, const glm::mat4& mouth, float full, float time)
{
    constexpr int kBubbles = 5;
    if (full <= 0.0f)
        return;
    balls.push_back({glm::vec3(mouth[3]), 5.0f * full});
    for (int i = 0; i < kBubbles; ++i) {
        const float a = 1.2566f * static_cast<float>(i) + 5.0f * time;
        const float beat = std::sin(9.0f * time + 2.0f * static_cast<float>(i));
        const glm::vec3 local(4.6f * std::cos(a), 2.4f * std::sin(a) + 0.8f * beat, 2.6f + 1.6f * beat);
        balls.push_back({glm::vec3(mouth * glm::vec4(full * local, 1.0f)), (1.7f + 0.4f * beat) * full});
    }
}

} // namespace ink
