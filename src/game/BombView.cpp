#include "game/BombView.h"

#include "app/Audio.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace bombview {

namespace {

constexpr glm::vec3 kInkColor{0.45f, 0.06f, 0.85f};
constexpr glm::vec3 kRingGlow{1.25f, 0.07f, 0.06f};
constexpr glm::vec3 kFillGlow{0.50f, 0.015f, 0.04f};

glm::vec2 flat(const glm::vec3& v)
{
    return {v.x, v.z};
}

// The middle and the axes of a marked place. On the sea it floats on the swell.
glm::mat4 frameOf(const InkBombs::Bomb& bomb, const WaterSettings& water, float time)
{
    glm::vec3 center = bomb.target.position + 0.5f * bomb.target.up;
    glm::vec3 up = bomb.target.up;
    if (!bomb.target.onTrack) {
        constexpr float kSide = 3.0f;
        const auto height = [&](float x, float z) { return sineWaveHeight(water, flat(bomb.target.position) + glm::vec2(x, z), time); };
        const float slopeX = (height(kSide, 0.0f) - height(-kSide, 0.0f)) / (2.0f * kSide);
        const float slopeZ = (height(0.0f, kSide) - height(0.0f, -kSide)) / (2.0f * kSide);
        up = glm::normalize(glm::vec3(-slopeX, 1.0f, -slopeZ));
        center = bomb.target.position + glm::vec3(0.0f, height(0.0f, 0.0f) + 0.4f, 0.0f);
    }
    const glm::vec3 side = glm::normalize(glm::cross(up, std::abs(up.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
    const float turn = 1.5f * bomb.age;
    const glm::vec3 x = std::cos(turn) * side + std::sin(turn) * glm::cross(up, side);
    return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(up, 0.0f), glm::vec4(glm::cross(x, up), 0.0f), glm::vec4(center, 1.0f));
}

} // namespace

void playEvents(GameContext& context, const std::vector<InkBombs::Event>& events)
{
    using Type = InkBombs::Event::Type;
    ParticleSystem& particles = context.particles;
    for (const InkBombs::Event& event : events) {
        const glm::vec3& p = event.position;
        switch (event.type) {
        case Type::Spat:
            particles.shatter(p, 1.8f, 14, kInkColor);
            context.audio.playAt(Sound::InkBomb, p);
            break;
        case Type::Splashed:
            particles.splash(p, 2.6f);
            particles.shatter(p, 2.0f, 16, kInkColor);
            context.water.addDrop(flat(p), 5.0f, -5.0f);
            context.audio.playAt(Sound::Splash, p, 0.8f);
            break;
        case Type::HitRails:
            particles.shatter(p, 2.4f, 34, kInkColor);
            particles.sparks(p, {0.0f, 1.0f, 0.0f}, 8);
            context.audio.playAt(Sound::Splash, p, 0.6f);
            break;
        case Type::HitTrain: // the rules report it, as they do for thrown ink
            break;
        }
    }
}

void emitTrails(GameContext& context, const InkBombs& bombs, float dt)
{
    constexpr float kPause = 0.04f;
    for (const InkBombs::Bomb& bomb : bombs.flying()) {
        if (std::floor(bomb.age / kPause) != std::floor((bomb.age - dt) / kPause))
            context.particles.shatter(bomb.motion.at(-0.1f), 1.0f, 1, kInkColor);
    }
}

// Red rings around the places where the bombs come down; they fill up until it happens.
void addTargetRings(GameContext& context, const InkBombs& bombs)
{
    World& world = context.world;
    const auto add = [&](ModelId model, const glm::mat4& transform, const glm::vec3& glow) {
        world.props.push_back({model, transform, glm::vec4(glow, 0.0f), 0.0f, true}); // no ink lines
    };
    for (const InkBombs::Bomb& bomb : bombs.flying()) {
        const glm::mat4 frame = frameOf(bomb, context.water.settings, world.time);
        const float radius = InkBombs::kRingRadius * (1.0f + 0.7f * std::exp(-12.0f * bomb.age)); // drops into its place
        const float left = bomb.flight - bomb.age;
        const float blink = left < 0.7f ? 1.5f + 0.7f * std::sin(38.0f * bomb.age) : 1.0f;
        add(ModelId::TargetRing, glm::scale(frame, glm::vec3(radius)), kRingGlow * blink);
        const float fill = std::max(0.84f * radius * bomb.progress(), 0.8f);
        add(ModelId::Marker, glm::scale(frame, glm::vec3(fill, 0.35f, fill)), kFillGlow * blink);
    }
}

} // namespace bombview
