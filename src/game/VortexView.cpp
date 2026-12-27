#include "game/VortexView.h"

#include "app/Audio.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace vortexview {

namespace {

constexpr float kTwoPi = 6.28318531f;
constexpr glm::vec3 kHeartColor{1.0f, 0.24f, 0.06f};
constexpr float kBeats = 1.5f; // per second

glm::vec3 onWater(const glm::vec2& p, float y = 0.0f)
{
    return {p.x, y, p.y};
}

// A number between 0 and 1 for things that come again and again.
float scatter(float n)
{
    const float x = std::sin(n * 12.9898f) * 43758.547f;
    return x - std::floor(x);
}

// Two beats, then a pause.
float beat(float time)
{
    const float t = time * kBeats - std::floor(time * kBeats);
    const auto knock = [](float since) { return since < 0.0f ? 0.0f : std::exp(-9.0f * since) * std::min(since / 0.05f, 1.0f); };
    return std::min(1.5f * (knock(t) + 0.7f * knock(t - 0.28f)), 1.0f);
}

void add(World& world, ModelId model, const glm::mat4& transform, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false)
{
    world.props.push_back({model, transform, tint, 0.0f, emissive});
}

void addHeart(World& world, const Vortex& vortex, const glm::vec3& viewer)
{
    const glm::vec3 heart = vortex.heart();
    const float bottom = -6.5f * vortex.strength(); // further down the funnel is narrower than the column
    const float carried = heart.y - 2.6f - bottom;
    if (carried > 1.0f) {
        const float width = 0.5f + 0.5f * vortex.strength();
        glm::mat4 spout = glm::translate(glm::mat4(1.0f), {heart.x, bottom, heart.z});
        spout = glm::rotate(spout, std::remainder(3.0f * vortex.turn(), kTwoPi), glm::vec3(0.0f, 1.0f, 0.0f));
        add(world, ModelId::WaterSpout, glm::scale(spout, {width, carried, width}));
    }
    if (vortex.health() <= 0.0f)
        return;
    const float hurt = 1.0f - vortex.health(); // it beats harder
    const float knock = beat(world.time);
    const float size = (0.35f + 0.65f * vortex.strength()) * (1.0f + (0.10f + 0.10f * hurt) * knock + 0.10f * vortex.flash());
    glm::mat4 m = glm::translate(glm::mat4(1.0f), heart);
    m = glm::rotate(m, std::atan2(viewer.x - heart.x, viewer.z - heart.z) + 0.35f * std::sin(1.7f * world.time), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, 0.12f * std::sin(2.3f * world.time + 1.0f) + 0.05f * vortex.flash(), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 glow = (0.85f + 0.4f * knock) * glm::mix(glm::vec3(1.0f), glm::vec3(1.3f, 1.2f, 1.1f), hurt) + 1.5f * vortex.flash();
    add(world, ModelId::VortexHeart, glm::scale(m, glm::vec3(size)), glm::vec4(glow, 1.0f), true);
}

// Barrels, planks and lifebuoys on spirals into the middle: slow at the rim, faster and faster further in.
void addFlotsam(GameContext& context, const Vortex& vortex)
{
    constexpr int kPieces = 9;
    constexpr float kPeriod = 13.0f;   // radians of the whirlpool from the rim to the throat
    constexpr float kWinding = 6.2f;
    constexpr float kInmost = 0.2f;    // of the radius
    constexpr std::array<ModelId, 3> kModels{ModelId::Barrel, ModelId::Planks, ModelId::Lifebuoy};
    const Whirlpool& pool = context.water.whirlpool;
    const auto height = [&](const glm::vec2& p) { return pool.height(p) + sineWaveHeight(context.water.settings, p, context.world.time); };
    for (int i = 0; i < kPieces; ++i) {
        const float laps = vortex.turn() / kPeriod + static_cast<float>(i) / kPieces;
        const float lap = std::floor(laps);
        const float t = laps - lap;
        const float number = static_cast<float>(i) + 31.0f * lap;
        const float r = 1.03f - (1.03f - kInmost) * t;
        const float angle = kTwoPi * scatter(number) + kWinding * std::log(r);
        const glm::vec2 out(std::cos(angle), std::sin(angle));
        const glm::vec2 p = pool.center + r * pool.rim() * out;

        constexpr float kStep = 0.8f;
        const float y = height(p);
        const glm::vec3 up = glm::normalize(glm::vec3(y - height(p + glm::vec2(kStep, 0.0f)), kStep, y - height(p + glm::vec2(0.0f, kStep))));
        const glm::vec3 ahead = glm::normalize(glm::cross(glm::vec3(out.x, 0.0f, out.y), up));
        const glm::mat4 frame(glm::vec4(glm::cross(up, ahead), 0.0f), glm::vec4(up, 0.0f), glm::vec4(ahead, 0.0f), glm::vec4(onWater(p, y + 0.25f), 1.0f));
        const float wobble = 0.35f * std::sin(3.1f * context.world.time + 2.0f * number);
        const glm::mat4 turned = glm::rotate(glm::rotate(frame, 5.0f * scatter(number + 0.5f) + 0.8f * t * kWinding, glm::vec3(0.0f, 1.0f, 0.0f)), wobble, glm::vec3(0.0f, 0.0f, 1.0f));
        const float size = glm::smoothstep(0.0f, 0.06f, t) * glm::smoothstep(1.0f, 0.9f, t) * glm::smoothstep(0.15f, 0.6f, vortex.strength()) * (0.85f + 0.3f * scatter(number + 0.8f));
        if (size > 0.02f)
            add(context.world, kModels[static_cast<size_t>(i) % kModels.size()], glm::scale(turned, glm::vec3(size)));
    }
}

void emitSpray(GameContext& context, const Vortex& vortex, float dt)
{
    const Whirlpool& pool = context.water.whirlpool;
    const float clock = 97.0f * vortex.turn(); // differs from step to step
    const float a = kTwoPi * scatter(clock);
    const glm::vec2 out(std::cos(a), std::sin(a));
    const float r = pool.rim() * (0.75f + 0.4f * scatter(clock + 0.3f));
    const glm::vec2 p = pool.center + r * out;
    if (context.tick && scatter(clock + 0.6f) < pool.strength)
        context.particles.steamPuff(onWater(p, 0.6f), onWater(glm::vec2(out.y, -out.x), 1.5f), 0.32f + 0.4f * scatter(clock + 0.9f));
    constexpr float kPause = 0.25f;
    if (std::floor(vortex.age() / kPause) != std::floor((vortex.age() - dt) / kPause))
        context.water.addDrop(pool.center + 1.05f * pool.rim() * out, 3.5f, -1.6f * std::max(pool.strength, 0.3f));
}

// Thin lines fly from the train into the funnel.
void emitPull(GameContext& context, const Vortex& vortex)
{
    if (vortex.grip() < 0.25f || !context.tick)
        return;
    const World& world = context.world;
    const float clock = 131.0f * vortex.turn();
    if (scatter(clock) > 0.7f)
        return;
    const int car = static_cast<int>(scatter(clock + 0.2f) * static_cast<float>(world.train.carCount()));
    const glm::mat4 body = world.train.carPose(world.track, car).body;
    const glm::vec3 from(body * glm::vec4(3.4f * vortex.place().side, 1.0f + 6.0f * scatter(clock + 0.4f), 10.0f * scatter(clock + 0.7f) - 5.0f, 1.0f));
    context.particles.streak(from, glm::mix(from, vortex.heart() - glm::vec3(0.0f, 4.0f, 0.0f), 0.8f), 0.4f);
}

} // namespace

void show(GameContext& context, const Vortex& vortex, const glm::vec3& viewer, float dt)
{
    if (!vortex.there()) {
        clear(context);
        return;
    }
    Whirlpool& pool = context.water.whirlpool;
    pool.center = vortex.place().center;
    pool.radius = Vortex::kRadius;
    pool.strength = vortex.strength();
    pool.turn = vortex.turn();
    pool.glow = vortex.health() > 0.0f ? vortex.strength() * (0.7f + 0.3f * beat(context.world.time)) : 0.0f;
    const bool sucks = vortex.health() > 0.0f; // the fountain after the burst has to get away
    context.particles.whirl = {onWater(pool.center, -4.0f), sucks ? 2.6f * pool.radius : 0.0f, 17.0f * pool.strength};
    addHeart(context.world, vortex, viewer);
    addFlotsam(context, vortex);
    emitSpray(context, vortex, dt);
    emitPull(context, vortex);
}

void playEvents(GameContext& context, const Vortex& vortex, const Vortex::Events& events)
{
    const glm::vec2& center = vortex.place().center;
    if (events.opened) {
        context.water.addDrop(center, 12.0f, -2.0f);
        context.world.flock.scare(onWater(center), 90.0f);
        for (int i = 0; i < 10; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 10.0f;
            context.particles.splash(onWater(center + 9.0f * glm::vec2(std::cos(a), std::sin(a))), 1.4f);
        }
    }
    if (events.torn)
        context.audio.playAt(Sound::Splash, vortex.heart(), 0.8f);
}

void hurt(GameContext& context, const glm::vec3& position)
{
    context.particles.shatter(position, 1.6f, 9, 1.4f * kHeartColor);
    context.particles.sparks(position, {0.0f, 1.0f, 0.0f}, 4);
}

void burst(GameContext& context, const Vortex& vortex)
{
    const glm::vec3 heart = vortex.heart();
    ParticleSystem& particles = context.particles;
    particles.whirl = {};
    particles.explosion(heart, 4.2f);
    particles.shatter(heart, 3.2f, 90, 1.6f * kHeartColor);
    for (const float height : {0.0f, 6.0f, 12.0f}) // the water shoots up from the depth
        particles.splash(onWater(vortex.place().center, height), 6.0f);
    for (int i = 0; i < 12; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / 12.0f;
        const glm::vec2 out(std::cos(a), std::sin(a));
        particles.splash(onWater(vortex.place().center + 8.0f * out), 2.6f);
    }
    context.water.addDrop(vortex.place().center, 13.0f, 4.0f);
    context.audio.playAt(Sound::Explosion, heart, 1.1f);
    context.audio.playAt(Sound::Splash, heart, 1.6f);
}

void clear(GameContext& context)
{
    context.water.whirlpool = Whirlpool();
    context.particles.whirl = {};
}

} // namespace vortexview
