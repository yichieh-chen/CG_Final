#include "game/FishView.h"

#include "app/Audio.h"
#include "core/Models.h"
#include "render/ParticleSystem.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace fishview {

namespace {

constexpr glm::vec3 kTeal{0.05f, 0.30f, 0.46f};
constexpr glm::vec3 kCoral{0.95f, 0.16f, 0.09f};
constexpr glm::vec3 kPale{0.90f, 0.70f, 0.55f};
constexpr glm::vec3 kShine{1.5f, 1.45f, 1.4f}; // in the air they are lighter than the sea at dusk
constexpr glm::vec3 kAngry{3.6f, 0.75f, 0.6f}; // they flash in this tint while they fly at the train
constexpr glm::vec3 kShadow{0.05f, 0.09f, 0.20f}; // times the colours of a fish that is still under water

struct Wings {
    float raise = 0.0f; // radians
    float fold = 0.0f;  // 1 = along the body
};

// A dark shape under water. The change at the surface is a short fade.
glm::vec3 tintOf(const FishSchool::Fish& fish)
{
    const float change = glm::smoothstep(0.0f, 0.2f, fish.timer);
    if (!fish.inAir())
        return glm::mix(kShine, kShadow, change);
    const bool attacking = fish.state == FishSchool::Fish::State::Attacking;
    const float anger = attacking ? 0.5f + 0.5f * std::sin(20.0f * fish.timer) : 0.0f;
    return glm::mix(kShadow, glm::mix(kShine, kAngry, anger), change);
}

// They beat fast on the way up, glide over the top and fold before the fish dives.
Wings wingsOf(const FishSchool::Fish& fish, float phase)
{
    if (!fish.inAir())
        return {0.12f, 1.0f};
    const float beat = std::sin(42.0f * fish.timer + phase);
    if (fish.state == FishSchool::Fish::State::Attacking)
        return {0.4f + 0.5f * beat, 1.0f - glm::smoothstep(0.0f, 0.15f, fish.timer)};
    const ballistics::Motion& m = fish.motion;
    const float left = (m.velocity.y + std::sqrt(std::max(m.velocity.y * m.velocity.y + 2.0f * m.gravity * m.position.y, 0.0f))) / m.gravity;
    const float strength = 0.08f + 0.55f * std::exp(-2.5f * fish.timer);
    return {0.42f + strength * beat, 1.0f - glm::smoothstep(0.0f, 0.15f, fish.timer) * glm::smoothstep(0.0f, 0.22f, left)};
}

} // namespace

void addProps(World& world, const FishSchool& school)
{
    const auto add = [&](ModelId model, const glm::mat4& transform, const glm::vec4& tint) {
        Prop prop;
        prop.model = model;
        prop.transform = transform;
        prop.tint = tint;
        world.props.push_back(prop);
    };
    for (size_t i = 0; i < school.fish().size(); ++i) {
        const FishSchool::Fish& fish = school.fish()[i];
        if (!fish.inAir() && fish.state != FishSchool::Fish::State::Swimming)
            continue;
        const float phase = 2.0f * static_cast<float>(i);
        const glm::vec3 forward = glm::normalize(fish.motion.velocity);
        glm::mat4 body = glm::inverse(glm::lookAt(fish.motion.position, fish.motion.position - forward, glm::vec3(0.0f, 1.0f, 0.0f)));
        if (fish.inAir())
            body = glm::rotate(body, 0.3f * std::sin(3.0f * fish.timer + phase), glm::vec3(0.0f, 0.0f, 1.0f));
        else
            body = glm::rotate(body, 0.16f * std::sin(24.0f * fish.timer + phase), glm::vec3(0.0f, 1.0f, 0.0f));
        body = glm::scale(body, glm::vec3(FishSchool::kScale));
        const glm::vec4 tint(tintOf(fish), 1.0f);
        add(ModelId::FlyingFish, body, tint);
        const Wings wings = wingsOf(fish, phase);
        for (const float side : {-1.0f, 1.0f})
            add(ModelId::FlyingFishWing, body * models::fishWingPose(side, wings.raise, wings.fold), tint);
    }
}

void emitTrails(GameContext& context, const FishSchool& school, int step)
{
    constexpr float kVisible = -4.0f; // height from which a swimming fish leaves a trail
    for (size_t i = 0; i < school.fish().size(); ++i) {
        const FishSchool::Fish& fish = school.fish()[i];
        const glm::vec3& p = fish.motion.position;
        const int turn = step + static_cast<int>(i);
        if (fish.state == FishSchool::Fish::State::Swimming && p.y > kVisible) {
            const glm::vec3 surface(p.x, sineWaveHeight(context.water.settings, {p.x, p.z}, context.world.time), p.z);
            if (turn % 4 == 0)
                context.water.addDrop({p.x, p.z}, 1.8f, -0.5f);
            if (turn % 2 == 0)
                context.particles.foam(surface, 0.7f);
        } else if (fish.state == FishSchool::Fish::State::Attacking && turn % 2 == 0) {
            context.particles.trail(p - 3.5f * glm::normalize(fish.motion.velocity), 0.9f); // tells danger from play
        } else if (fish.state == FishSchool::Fish::State::Leaping && fish.timer < 0.7f && turn % 3 == 0) {
            context.particles.spray(p, 0.3f * fish.motion.velocity, 1);
        }
    }
}

void leap(GameContext& context, const glm::vec3& position, const glm::vec3& velocity)
{
    context.water.addDrop({position.x, position.z}, 2.4f, -1.6f);
    context.particles.splash(position, 1.4f);
    context.particles.spray(position, 0.55f * velocity, 12);
    context.audio.playAt(Sound::FishLeap, position, 0.8f);
}

void dive(GameContext& context, const glm::vec3& position)
{
    context.water.addDrop({position.x, position.z}, 2.4f, -1.6f);
    context.particles.splash(position, 1.6f);
    context.audio.playAt(Sound::Splash, position, 0.35f);
}

void burst(GameContext& context, const glm::vec3& position)
{
    context.particles.shatter(position, 1.8f, 14, kTeal);
    context.particles.shatter(position, 2.2f, 12, kCoral, 1.3f);
    context.particles.shatter(position, 1.4f, 7, kPale);
    context.particles.sparks(position, glm::vec3(0.0f, 1.0f, 0.0f), 6);
}

} // namespace fishview
