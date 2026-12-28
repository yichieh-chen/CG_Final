#include "game/BonusView.h"

#include "app/Audio.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"
#include "world/World.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace bonusview {

namespace {

constexpr glm::vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr glm::vec3 kCream{0.95f, 0.85f, 0.68f};
constexpr float kHoop = 7.4f; // radius
constexpr float kCatchTime = 0.45f;

ModelId modelOf(Bonuses::Kind kind)
{
    constexpr std::array<ModelId, Bonuses::kKinds> kModels{{ModelId::RepairKit, ModelId::SpreadShot, ModelId::DoubleScore}};
    return kModels[static_cast<size_t>(kind)];
}

void addHoop(World& world, const glm::mat4& transform, const glm::vec3& color)
{
    Prop hoop;
    hoop.model = ModelId::BonusRing;
    hoop.transform = transform;
    hoop.tint = glm::vec4(color, 1.0f);
    hoop.emissive = true;
    world.props.push_back(hoop);
}

} // namespace

glm::vec3 colorOf(Bonuses::Kind kind)
{
    switch (kind) {
    case Bonuses::Kind::Repair: return {0.03f, 0.75f, 0.12f};
    case Bonuses::Kind::Spread: return {0.04f, 0.30f, 1.0f};
    case Bonuses::Kind::Double: break;
    }
    return {1.0f, 0.06f, 0.34f};
}

void addProps(World& world, const Bonuses& bonuses, const glm::vec3& gun)
{
    constexpr float kRiseTime = 0.6f;
    constexpr float kDepth = 11.0f;
    for (const Bonuses::Item& bonus : bonuses.items()) {
        if (bonus.blinksOff())
            continue;
        const float below = 1.0f - glm::smoothstep(0.0f, kRiseTime, bonus.age);
        const glm::vec3 position = bonus.position - glm::vec3(0.0f, kDepth * below, 0.0f);
        const float yaw = std::atan2(gun.x - position.x, gun.z - position.z) + 0.4f * std::sin(1.6f * bonus.age);
        glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), position), yaw, kUp);
        m = glm::rotate(m, 0.12f * std::sin(2.1f * bonus.age), glm::vec3(0.0f, 0.0f, 1.0f));
        Prop prop;
        prop.model = modelOf(bonus.kind);
        prop.transform = glm::scale(m, glm::vec3(Bonuses::kScale));
        world.props.push_back(prop);

        const glm::mat4 around = glm::rotate(glm::translate(glm::mat4(1.0f), position + (bonus.center() - bonus.position)), 2.6f * bonus.age, kUp);
        addHoop(world, glm::scale(around, glm::vec3(kHoop)), 1.4f * colorOf(bonus.kind));
    }
}

void addCatch(World& world, Bonuses::Kind kind, const glm::vec3& position, float age)
{
    if (age >= kCatchTime)
        return;
    const float t = age / kCatchTime;
    const float radius = kHoop * (1.0f + 1.8f * t * (2.0f - t));
    for (const float turn : {0.0f, 1.2f, 2.4f}) { // like the rings of a globe
        const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), position), turn + 3.0f * t, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)));
        addHoop(world, glm::scale(m, glm::vec3(radius, radius, radius * (1.0f - t))), 3.0f * (1.0f - t) * colorOf(kind));
    }
}

void appear(GameContext& context, Bonuses::Kind kind, const glm::vec3& position)
{
    context.water.addDrop({position.x, position.z}, 7.0f, -3.5f);
    context.particles.splash(position, 2.6f);
    context.particles.shatter(position + 4.0f * kUp, 3.0f, 16, colorOf(kind), 0.8f);
    context.audio.playAt(Sound::Splash, position, 0.9f);
}

void burst(GameContext& context, Bonuses::Kind kind, const glm::vec3& position)
{
    context.water.addDrop({position.x, position.z}, 6.0f, -3.0f);
    context.particles.shatter(position, 3.2f, 46, colorOf(kind), 1.2f);
    context.particles.shatter(position, 2.6f, 18, kCream);
    context.particles.sparks(position, kUp, 16);
    context.audio.play(Sound::PowerUp);
}

void sink(GameContext& context, const glm::vec3& position)
{
    context.water.addDrop({position.x, position.z}, 4.0f, -2.0f);
    context.particles.splash(position, 1.2f);
    context.audio.playAt(Sound::Splash, position, 0.4f);
}

} // namespace bonusview
