#include "game/GunView.h"

#include "app/Audio.h"
#include "game/BonusView.h"
#include "render/ParticleSystem.h"

#include <glm/gtc/matrix_transform.hpp>

namespace gunview {

namespace {

constexpr glm::vec3 kTracerColor{1.0f, 0.62f, 0.16f};
constexpr glm::vec3 kCaseColor{0.95f, 0.55f, 0.12f};

} // namespace

void addGun(World& world, const SeaTrainRules& rules)
{
    const glm::mat4& car = rules.gunCar();
    world.props.push_back({ModelId::TurretBase, rules.turret().baseMatrix(car)});
    world.props.push_back({ModelId::TurretBarrel, rules.turret().barrelMatrix(car)});
    world.props.push_back({ModelId::GunBarrels, rules.turret().barrelsMatrix(car)});
}

void addShots(World& world, const SeaTrainRules& rules, int shots)
{
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const auto add = [&](ModelId model, const glm::mat4& transform, const glm::vec4& tint) {
        Prop prop;
        prop.model = model;
        prop.transform = transform;
        prop.tint = tint;
        prop.emissive = true;
        world.props.push_back(prop);
    };
    const auto pointAlong = [&](const glm::vec3& position, const glm::vec3& direction) {
        const glm::vec3 side = std::abs(direction.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : up;
        return glm::inverse(glm::lookAt(position, position - direction, side)); // +Z along the direction
    };
    const float flash = rules.turret().recoil();
    if (flash > 0.35f) {
        const bool fan = rules.spreadShot();
        const glm::vec4 hot = fan ? glm::vec4(1.0f, 2.2f, 3.4f, 1.0f) : glm::vec4(3.0f, 2.2f, 1.0f, 1.0f);
        const glm::vec4 warm = fan ? glm::vec4(0.3f, 0.9f, 3.0f, 1.0f) : glm::vec4(2.4f, 1.2f, 0.3f, 1.0f);
        const float size = flash * (0.8f + 0.35f * std::sin(2.4f * static_cast<float>(shots))) * (fan ? 1.35f : 1.0f);
        const glm::mat4 muzzle = pointAlong(rules.turret().muzzle(rules.gunCar()), rules.turret().direction(rules.gunCar()));
        const glm::mat4 star = glm::rotate(muzzle, 1.3f * static_cast<float>(shots), glm::vec3(0.0f, 0.0f, 1.0f));
        for (const float turn : {0.0f, -0.55f, 0.55f}) { // one tongue for each bullet
            if (fan || turn == 0.0f)
                add(ModelId::Marker, glm::scale(glm::translate(glm::rotate(muzzle, turn, up), {0.0f, 0.0f, 1.0f}), size * glm::vec3(0.6f, 0.6f, 2.0f)), hot);
        }
        add(ModelId::Marker, glm::scale(star, size * glm::vec3(1.7f, 0.3f, 0.35f)), warm);
        add(ModelId::Marker, glm::scale(star, size * glm::vec3(0.3f, 1.7f, 0.35f)), warm);
    }

    for (const SeaTrainRules::Shell& shell : rules.shells()) {
        const glm::mat4 m = pointAlong(shell.motion.position, glm::normalize(shell.motion.velocity));
        const glm::vec3 color = shell.fan ? 2.4f * bonusview::colorOf(Bonuses::Kind::Spread) : 2.2f * kTracerColor;
        add(ModelId::Bullet, glm::scale(m, {1.5f, 1.5f, 1.8f}), glm::vec4(color, 1.0f));
    }
}

bool playEvent(GameContext& context, const SeaTrainRules& rules, const SeaTrainRules::Event& event, int& shots)
{
    using Type = SeaTrainRules::Event::Type;
    ParticleSystem& particles = context.particles;
    Audio& audio = context.audio;
    const glm::vec3& p = event.position;
    const auto ripple = [&](const glm::vec3& where, float radius, float strength) { context.water.addDrop({where.x, where.z}, radius, strength); };
    switch (event.type) {
    case Type::Shot:
        ++shots;
        particles.sparks(p, event.direction, 3);
        particles.shatter(Turret::pivot(rules.gunCar()) + glm::vec3(0.0f, 0.6f, 0.0f), 0.5f, 1, kCaseColor, 0.3f); // the empty case
        if (shots % 4 == 0)
            particles.steamPuff(p + 0.5f * event.direction, 7.0f * event.direction, 0.45f);
        audio.playAt(rules.spreadShot() ? Sound::FanShot : Sound::Gunshot, p, 0.7f);
        break;
    case Type::ShellSplash:
        ripple(p, 2.2f, -1.6f);
        particles.splash(p, 0.7f);
        if (shots % 3 == 0)
            audio.playAt(Sound::Splash, p, 0.3f);
        break;
    case Type::ShellExploded:
        particles.sparks(p, glm::vec3(0.0f, 1.0f, 0.0f), 6);
        particles.steamPuff(p, glm::vec3(0.0f, 3.0f, 0.0f), 0.6f);
        break;
    default:
        return false;
    }
    return true;
}

} // namespace gunview
