#include "game/BossFight.h"

#include "app/Audio.h"
#include "game/InkDrops.h"
#include "game/Turret.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"
#include "render/WaterSim.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace {

using State = BossLogic::State;

constexpr float kTwoPi = 6.28318531f;
constexpr float kTentacleSpread[] = {0.72f, -0.72f, 1.45f, -1.45f, 2.25f, -2.25f}; // the front ones slam
constexpr float kArmsDown = 1.1f;   // seconds after the slam
constexpr float kSwim = 22.0f;      // how far a front arm moves to be in reach of the rails
constexpr float kSlamSeconds = 0.5f; // about; from the end of the warning to the blow

const glm::vec3 kSkin(0.014f, 0.160f, 0.260f);
const glm::vec3 kBelly(0.880f, 0.690f, 0.350f);
const glm::vec3 kFin(0.870f, 0.130f, 0.045f);
const glm::vec3 kWood(0.30f, 0.16f, 0.08f);
const glm::vec3 kSteel(0.42f, 0.45f, 0.50f);

const glm::vec4 kPointGlow(3.4f, 1.9f, 0.25f, 1.0f);
const glm::vec4 kTargetGlow(0.25f, 1.9f, 1.7f, 1.0f);
const glm::vec4 kWeakGlow(3.2f, 0.75f, 0.12f, 1.0f);
const glm::vec3 kDangerGlow(1.25f, 0.07f, 0.06f);
const glm::vec3 kFillGlow(0.50f, 0.015f, 0.04f);
constexpr float kRingRadius = InkBombs::kRingRadius;
constexpr glm::vec3 kInkColor{0.45f, 0.06f, 0.85f};
// The skin and the eyes in the three phases.
const std::array<glm::vec3, 3> kSkinTint{{{1.0f, 1.0f, 1.0f}, {1.25f, 0.76f, 0.92f}, {1.6f, 0.48f, 0.74f}}};
const std::array<glm::vec3, 3> kEyeTint{{{1.0f, 1.0f, 1.0f}, {1.15f, 0.62f, 0.50f}, {1.35f, 0.30f, 0.30f}}};

glm::vec2 flat(const glm::vec3& v)
{
    return {v.x, v.z};
}

glm::vec3 onWater(const glm::vec2& p)
{
    return {p.x, 0.0f, p.y};
}

glm::vec3 transformed(const glm::mat4& m, const glm::vec3& p)
{
    return glm::vec3(m * glm::vec4(p, 1.0f));
}

glm::mat4 ball(const glm::vec3& center, float radius)
{
    return glm::scale(glm::translate(glm::mat4(1.0f), center), glm::vec3(radius));
}

void add(World& world, ModelId model, const glm::mat4& transform, const glm::vec4& tint, bool emissive, float dissolve = 0.0f)
{
    world.props.push_back({model, transform, tint, dissolve, emissive});
}

// Between the colours of the phases; anger is 0 in the first and 2 in the last.
glm::vec4 heated(const std::array<glm::vec3, 3>& tints, float anger)
{
    const int step = glm::clamp(static_cast<int>(anger), 0, 1);
    const auto i = static_cast<size_t>(step);
    return glm::vec4(glm::mix(tints[i], tints[i + 1], anger - static_cast<float>(step)), 1.0f);
}

void ringOfDrops(Water& water, const glm::vec3& center, float radius, int count, float size, float strength)
{
    for (int i = 0; i < count; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(count);
        water.addDrop(flat(center) + radius * glm::vec2(std::sin(a), std::cos(a)), size, strength);
    }
}

} // namespace

void BossFight::start(GameContext& context, float health)
{
    stop(context);
    m_logic.start(context.world, health);
    m_effectTimer = 0.0f;
    m_flash = 0.0f;
    m_face = BossFace();
    m_lastRing = false;
    growTentacles();
    context.audio.playAt(Sound::BossRoar, m_logic.home(), 0.7f);
}

void BossFight::growTentacles()
{
    m_tentacles.clear();
    m_tentacleHome = m_logic.home();
    for (size_t i = 0; i < std::size(kTentacleSpread); ++i) {
        const float direction = m_logic.yaw() + kTentacleSpread[i];
        const glm::vec3 root = m_tentacleHome + glm::vec3(21.0f * std::sin(direction), -10.0f, 21.0f * std::cos(direction));
        const float longer = i < kFrontTentacles ? 8.0f : 0.0f;
        m_tentacles.emplace_back(root, direction, m_random.range(50.0f, 58.0f) + longer, m_random.range(2.9f, 3.4f), m_random.range(0.0f, kTwoPi));
    }
    m_strikes.fill({});
    for (size_t i = 0; i < kFrontTentacles; ++i)
        m_strikes[i].rest = m_tentacles[i].root();
    m_aimed = false;
}

void BossFight::stop(GameContext& context)
{
    if (!active() && m_tentacles.empty())
        return;
    m_logic.stop(context.world);
    m_tentacles.clear();
    World& world = context.world;
    world.dynamicMeshes.clear();
    world.props.erase(std::remove_if(world.props.begin(), world.props.end(),
                                     [](const Prop& p) { return (p.model >= ModelId::BossHead && p.model <= ModelId::BossBrow) || p.model == ModelId::Marker; }),
                      world.props.end());
}

BossFight::StepResult BossFight::update(GameContext& context, const GameInput& input, float dt)
{
    if (!active())
        return {};
    World& world = context.world;
    const float swell = sineWaveHeight(context.water.settings, flat(m_logic.home()), world.time);
    const BossLogic::Events events = m_logic.update(world, input, swell, dt);
    playEvents(context, events);

    StepResult result;
    result.trainFell = events.trainFell;
    result.trackRepaired = events.trackRepaired;
    result.defeated = events.finished;
    for (const InkBombs::Event& bomb : events.bombs) {
        if (bomb.type == InkBombs::Event::Type::HitTrain)
            result.bombHits.push_back(bomb.position);
    }
    if (events.finished) {
        stop(context);
        return result;
    }

    if (m_tentacleHome != m_logic.home())
        growTentacles();

    m_flash = std::max(m_flash - 5.0f * dt, 0.0f);
    m_hurtSoundIn -= dt;
    m_face.update(m_logic, events, Turret::pivot(world.train.carPose(world.track, world.train.carCount() - 1).body), dt);
    m_eyesOpen = m_face.eyesOpen();
    moveTentacles(context, dt);
    if (m_logic.state() == State::Rising || m_logic.state() == State::Diving || m_logic.state() == State::Dying)
        emitUpheaval(context, dt);
    if (m_logic.wave().running)
        emitWave(context);
    if (m_logic.brakingTrain()) {
        const TrainCarPose engine = world.train.carPose(world.track, 0);
        for (const float side : {-2.5f, 2.5f})
            context.particles.sparks(transformed(engine.frontBogie, {side, 0.0f, 0.0f}), -glm::vec3(engine.body[2]), 1);
    }
    m_trailIn -= dt;
    if (m_trailIn <= 0.0f) {
        m_trailIn = 0.04f;
        for (const InkBombs::Bomb& bomb : bombs())
            context.particles.shatter(bomb.motion.at(-0.1f), 1.0f, 1, kInkColor);
    }
    addHead(world);
    addTargetRings(world, context.water.settings);
    if (m_logic.trackBroken())
        addRepairMarkers(world);
    return result;
}

void BossFight::playEvents(GameContext& context, const BossLogic::Events& events)
{
    Water& water = context.water;
    ParticleSystem& particles = context.particles;
    Audio& audio = context.audio;
    const glm::vec3& home = m_logic.home();

    if (events.roar)
        audio.playAt(Sound::BossRoar, home);
    if (events.dived)
        audio.playAt(Sound::Splash, home, 1.5f);
    if (events.slam || events.trackBroken)
        context.world.flock.scare(events.slam ? home : m_logic.repairTarget(), 90.0f);
    if (events.slam) {
        audio.playAt(Sound::Splash, home, 1.5f);
        water.addDrop(flat(home), 14.0f, -7.0f);
        water.addWavefront(m_logic.wave().origin, m_logic.wave().direction, 6.0f, 5.0f);
        for (size_t i = 0; i < kFrontTentacles; ++i) {
            if (m_strikes[i].aimed) {
                const glm::vec3& p = m_strikes[i].rail;
                particles.sparks(p, {0.0f, 1.0f, 0.0f}, 24);
                particles.shatter(p, 3.0f, 24, kWood);
                for (const float side : {-1.0f, 1.0f})
                    particles.steamPuff(p, 9.0f * side * glm::vec3(std::cos(m_logic.yaw()), 0.3f, -std::sin(m_logic.yaw())), 1.6f);
                audio.playAt(Sound::Explosion, p, 0.6f);
                continue;
            }
            for (const float along : {0.45f, 0.7f, 0.95f}) {
                const glm::vec3 p = m_tentacles[i].point(along);
                particles.splash({p.x, 0.0f, p.z}, 1.8f);
                water.addDrop(flat(p), 4.0f, -3.0f);
            }
        }
    }
    if (events.trackBroken) {
        const glm::vec3 p = m_logic.repairTarget();
        audio.playAt(Sound::TrackBreak, p);
        particles.splash({p.x, 0.0f, p.z}, glm::clamp(p.y / 6.0f, 2.5f, 7.0f)); // the crest reaches the rails
        particles.splash(p, 2.5f);
        particles.explosion(p, 2.2f);
        particles.shatter(p, 7.0f, 90, kWood);
        particles.shatter(p, 7.0f, 40, kSteel);
        ringOfDrops(water, p, 6.0f, 6, 3.0f, 2.5f);
    }
    if (events.trackRepaired || events.trackHealed) {
        const glm::vec3 p = m_logic.repairTarget();
        audio.playAt(Sound::TrackRepair, p, events.trackRepaired ? 1.0f : 0.5f);
        for (const glm::vec3& direction : {glm::vec3(1, 1, 0), glm::vec3(-1, 1, 0), glm::vec3(0, 1, 1), glm::vec3(0, 1, -1)})
            particles.sparks(p, glm::normalize(direction), events.trackRepaired ? 25 : 6);
    }
    if (events.trainFell) {
        const glm::vec3 p = m_logic.fallPosition();
        particles.explosion(p, 3.0f);
        particles.splash({p.x, 0.0f, p.z}, 3.0f);
        water.addDrop(flat(p), 6.0f, -5.0f);
        audio.playAt(Sound::Splash, p);
    }
    if (events.died)
        audio.playAt(Sound::MonsterDown, home, 1.5f);
    playBombs(context, events.bombs);
}

void BossFight::playBombs(GameContext& context, const std::vector<InkBombs::Event>& events)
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

// Foam where the sea is stirred up; pixels that break off while the boss dissolves.
void BossFight::emitUpheaval(GameContext& context, float dt)
{
    const glm::vec3& home = m_logic.home();
    const float progress = m_logic.stateProgress();
    const bool dying = m_logic.state() == State::Dying;

    const float before = m_effectTimer;
    m_effectTimer += dt;
    const auto every = [&](float period) { return std::floor(m_effectTimer / period) != std::floor(before / period); };
    if (every(0.12f) && progress < 0.85f) {
        const float a = m_random.range(0.0f, kTwoPi);
        const float r = m_random.range(10.0f, 24.0f);
        const glm::vec3 p = home + r * glm::vec3(std::sin(a), 0.0f, std::cos(a));
        context.particles.splash(p, m_random.range(0.9f, 2.0f));
        context.water.addDrop(flat(p), 4.0f, m_random.range(-3.0f, 3.0f));
    }
    if (every(0.9f) && progress < 0.8f)
        context.water.addDrop(flat(home), 12.0f, dying ? -3.0f : 5.0f);
    if (!dying)
        return;

    if (progress > 0.10f && progress < 0.85f) {
        const glm::mat4 head = m_logic.headTransform();
        const glm::vec3 colors[] = {kSkin * 1.6f, kSkin * 2.5f, kFin, kBelly};
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 local(m_random.range(-11.0f, 11.0f), m_random.range(2.0f, 34.0f), m_random.range(-12.0f, 18.0f));
            context.particles.shatter(transformed(head, local), 3.5f, 14, colors[i]);
        }
        const auto arm = static_cast<size_t>(m_random.next() % static_cast<std::uint32_t>(m_tentacles.size()));
        context.particles.shatter(m_tentacles[arm].point(m_random.range(0.2f, 1.0f)), 2.0f, 6, kSkin * 1.8f);
    }
    if (every(1.3f) && progress < 0.75f)
        context.particles.explosion(transformed(m_logic.headTransform(), {m_random.range(-8.0f, 8.0f), m_random.range(12.0f, 30.0f), 8.0f}), 3.0f);
    constexpr float kLastRing = 0.8f;
    if (progress >= kLastRing && !m_lastRing) {
        m_lastRing = true;
        ringOfDrops(context.water, home, 16.0f, 20, 5.0f, 4.0f);
        context.water.addDrop(flat(home), 16.0f, -9.0f);
        context.particles.splash(home, 5.0f);
    }
}

// Spray along the moving crest.
void BossFight::emitWave(GameContext& context)
{
    const BossLogic::Wave& wave = m_logic.wave();
    const glm::vec2 center = wave.origin + wave.travelled * wave.direction;
    const glm::vec2 side(wave.direction.y, -wave.direction.x);
    for (int i = 0; i < 3; ++i) {
        const float offset = 45.0f * m_random.range(-1.0f, 1.0f) * m_random.uniform();
        const glm::vec3 p = onWater(center + offset * side) + glm::vec3(0.0f, m_random.range(3.0f, 5.5f), 0.0f);
        const glm::vec3 velocity = 0.9f * WaterSim::kWaveSpeed * onWater(wave.direction) + glm::vec3(0.0f, m_random.range(1.0f, 5.0f), 0.0f);
        context.particles.steamPuff(p, velocity, m_random.range(0.9f, 1.9f));
    }
}

// Gives each front arm a place on the rails to hit: within its reach, close to the train, but free
// from the moment it comes down until it has let go again.
void BossFight::aimTentacles(const World& world)
{
    const Track& track = world.track;
    const float length = track.length();
    const float speed = world.train.speed();
    const float warning = m_logic.stateTime() / m_logic.stateProgress();
    const float nose = world.train.position() + 5.0f + speed * (warning - m_logic.stateTime() + kSlamSeconds);
    const float ahead = speed * (kArmsDown + 0.6f) + 8.0f;
    const float behind = static_cast<float>(world.train.carCount()) * (Train::kCarLength + Train::kCarGap) + 12.0f;
    for (size_t i = 0; i < kFrontTentacles; ++i) {
        const float reach = m_tentacles[i].reach();
        const float outward = m_logic.yaw() + kTentacleSpread[i];
        Strike& strike = m_strikes[i];
        strike.aimed = false;
        float lowest = 200.0f;
        for (float s = 0.0f; s < length; s += 2.0f) {
            const Frame frame = track.frameAt(s);
            const glm::vec2 way = flat(frame.position) - flat(strike.rest);
            const float height = frame.position.y - strike.rest.y;
            const float turn = std::abs(std::remainder(std::atan2(way.x, way.y) - outward, kTwoPi));
            const float free = std::remainder(s - nose, length); // positive in front of the train
            if ((free > 0.0f ? free < ahead : -free < behind) || turn > 1.3f || frame.up.y < 0.7f)
                continue;
            // The arm swims so close that it can still arch over the rails.
            const float room = std::sqrt(std::max(0.64f * reach * reach - height * height, 0.09f * reach * reach));
            const float swim = glm::clamp(glm::length(way) - room, 0.0f, kSwim);
            if (glm::length(glm::vec2(glm::length(way) - swim, height)) > 0.95f * reach)
                continue;
            float cost = std::abs(free) + 15.0f * turn + 0.5f * swim;
            for (size_t other = 0; other < i; ++other) {
                if (m_strikes[other].aimed)
                    cost += 20.0f * std::max(18.0f - glm::distance(m_strikes[other].rail, frame.position), 0.0f);
            }
            for (const IslandSite& site : world.sites) { // behind a hill or in a tunnel
                const float t = glm::clamp(glm::dot(flat(site.position) - flat(strike.rest), way) / glm::dot(way, way), 0.0f, 1.0f);
                if (glm::distance(flat(site.position), flat(strike.rest) + t * way) < site.params.radius + 9.0f)
                    cost += 1000.0f;
            }
            if (cost < lowest) {
                lowest = cost;
                strike.aimed = true;
                strike.s = s;
                // On the far rail, so that the tip hangs down behind it.
                const float across = glm::dot(onWater(way), frame.right) > 0.0f ? 3.0f : -3.0f;
                strike.rail = frame.position + 1.4f * frame.up + across * frame.right;
                strike.base = strike.rest + swim * onWater(glm::normalize(way));
            }
        }
        if (!strike.aimed)
            continue;
        const glm::vec3 up = strike.rail - strike.base + glm::vec3(0.3f * (strike.base.x - strike.rail.x), 20.0f, 0.3f * (strike.base.z - strike.rail.z));
        strike.raised = strike.base + up * std::min(0.94f * reach / glm::length(up), 1.0f);
    }
}

void BossFight::updateStrike(GameContext& context, size_t arm, float dt, TentaclePose& pose, float& direction, float& rate)
{
    const World& world = context.world;
    Strike& strike = m_strikes[arm];
    Tentacle& tentacle = m_tentacles[arm];
    const State state = m_logic.state();
    const float progress = m_logic.stateProgress();
    const bool warns = state == State::Telegraph && progress > 0.45f;
    const bool holds = state == State::Strike || (state == State::Recover && m_logic.stateTime() < kArmsDown);
    if (strike.aimed && state != State::Telegraph) {
        // It lets go early when the train is quicker than expected.
        const float left = std::remainder(strike.s - world.train.position() - 5.0f, world.track.length());
        const bool close = left > -40.0f && left < 6.0f + 0.5f * world.train.speed();
        strike.aimed = holds && !close;
    }
    const glm::vec3 before = tentacle.root();
    tentacle.moveRoot(strike.aimed ? strike.base : strike.rest, (strike.aimed ? 1.2f * kSwim : 0.4f * kSwim) * dt);
    if (tentacle.root() != before && std::floor(8.0f * m_logic.stateTime()) != std::floor(8.0f * (m_logic.stateTime() - dt))) {
        context.water.addDrop(flat(before), 3.5f, -2.0f);
        context.particles.splash({before.x, 0.0f, before.z}, 0.6f);
    }

    if (strike.aimed && (warns || holds)) {
        strike.share = std::min(strike.share + 1.6f * dt, 1.0f);
        const float fall = std::min(progress / 0.9f, 1.0f);
        strike.height = state == State::Strike ? 1.0f - fall * fall * fall : state == State::Recover ? 0.0f : 1.0f;
    } else {
        strike.share = std::max(strike.share - 1.4f * dt, 0.0f);
        strike.height = std::min(strike.height + 2.2f * dt, 1.0f);
    }
    if (strike.share <= 0.0f) {
        tentacle.reachFor(glm::vec3(0.0f), 0.0f);
        if (strike.aimed) { // rears up, already turned to its place
            const glm::vec3 way = strike.rail - tentacle.root();
            direction = std::atan2(way.x, way.z);
        }
        return;
    }
    glm::vec3 goal = glm::mix(strike.rail, strike.raised, strike.height);
    if (state == State::Telegraph)
        goal += 0.5f * progress * std::sin(41.0f * m_logic.stateTime()) * glm::vec3(std::cos(direction), 0.0f, -std::sin(direction));
    tentacle.reachFor(goal, glm::smoothstep(0.0f, 1.0f, strike.share));
    if (strike.aimed) {
        const glm::vec3 way = strike.rail - tentacle.root();
        direction = std::atan2(way.x, way.z);
        pose = tentacle.archTo(goal);
        rate = holds ? 12.0f : 4.0f;
    }
}

void BossFight::moveTentacles(GameContext& context, float dt)
{
    const State state = m_logic.state();
    const bool wave = m_logic.attack() == BossLogic::Attack::Wave;
    if (state != State::Telegraph)
        m_aimed = false;
    else if (wave && !m_aimed && m_logic.stateProgress() > 0.1f) {
        m_aimed = true;
        aimTentacles(context.world);
    }
    const glm::vec2 toTarget = m_logic.wave().direction;
    const glm::vec3 skin(heated(kSkinTint, m_face.anger()));
    for (size_t i = 0; i < m_tentacles.size(); ++i) {
        const bool front = i < kFrontTentacles;
        float direction = m_logic.yaw() + kTentacleSpread[i];
        TentaclePose pose{1.0f, 0.12f, 0.35f, 2.6f, 0.36f};
        float rate = 2.2f;
        switch (state) {
        case State::Rising:
            pose.emerge = m_logic.stateProgress() > 0.25f + 0.08f * static_cast<float>(i) ? 1.0f : 0.0f;
            rate = 1.6f;
            break;
        case State::Diving:
            pose = {0.0f, 0.3f, 0.6f, 1.2f, 0.2f};
            rate = 3.5f;
            break;
        case State::Telegraph:
            pose = front && wave ? TentaclePose{1.0f, -0.30f, -0.45f, 1.3f, 0.14f} : TentaclePose{1.0f, 0.3f, 0.6f, 2.2f, 0.5f};
            rate = 3.5f;
            break;
        case State::Strike:
        case State::Recover:
            if (state == State::Recover && (m_logic.stateTime() > 1.1f || !wave)) {
                if (m_logic.weakSpotsOpen())
                    pose = {1.0f, 0.35f, 0.75f, 1.9f, 0.22f}; // worn out
                break;
            }
            if (!wave) { // braces itself against the recoil
                pose = {1.0f, 0.55f - 0.15f * m_logic.recoil(), 0.25f, 1.2f, 0.12f};
                rate = 6.0f;
            } else if (front) {
                pose = {1.0f, 0.80f, 0.95f, -0.15f, 0.05f};
                rate = 9.0f;
                if (state == State::Recover)
                    direction = std::atan2(toTarget.x, toTarget.y) + 0.6f * kTentacleSpread[i];
            }
            break;
        case State::Dying:
            if (m_logic.stateProgress() < 0.25f) {
                pose = {1.0f, 0.0f, 0.2f, 1.2f, 1.1f};
                rate = 4.0f;
            } else {
                pose = {0.0f, 0.9f, 0.9f, 0.3f, 0.2f};
                rate = 1.1f;
            }
            break;
        default: break;
        }
        if (front)
            updateStrike(context, i, dt, pose, direction, rate);
        m_tentacles[i].update(pose, direction, rate, dt);
        MeshData mesh = m_tentacles[i].mesh();
        for (Vertex& v : mesh.vertices)
            v.color *= skin;
        context.world.dynamicMeshes.push_back(std::move(mesh));
    }
}

void BossFight::addHead(World& world)
{
    const glm::mat4 head = m_logic.headTransform();
    const float dissolve = m_logic.state() == State::Dying ? glm::smoothstep(0.08f, 0.85f, m_logic.stateProgress()) : 0.0f;
    const glm::vec4 skin = heated(kSkinTint, m_face.anger()) * glm::vec4(glm::vec3(1.0f + 2.5f * m_flash), 1.0f);
    const models::BossParts parts = models::bossParts(m_face.pose());
    add(world, ModelId::BossHead, head, skin, false, dissolve);
    add(world, ModelId::BossJaw, head * parts.jaw, skin, false, dissolve);

    // The weak spots glow, so that nobody takes them for eyes that are merely open.
    const float weak = m_face.dazed();
    const float pulse = 1.0f + 0.35f * std::sin(9.0f * world.time);
    const glm::vec4 eyes = glm::mix(heated(kEyeTint, m_face.anger()), glm::vec4(3.4f * pulse, 1.5f * pulse, 0.5f, 1.0f), weak);
    for (size_t i = 0; i < 2; ++i) {
        if (m_eyesOpen > 0.0f) {
            add(world, ModelId::BossEye, head * parts.eyes[i], eyes, true, dissolve);
            add(world, ModelId::BossPupil, head * parts.pupils[i], glm::vec4(1.0f), true, dissolve);
        }
        add(world, ModelId::BossLid, head * parts.upperLids[i], skin, false, dissolve);
        add(world, ModelId::BossLid, head * parts.lowerLids[i], skin, false, dissolve);
        add(world, ModelId::BossBrow, head * parts.brows[i], skin, false, dissolve);
    }
    if (weak > 0.0f) {
        const glm::mat4 throat = glm::translate(head, glm::vec3(0.0f, 17.0f, 11.0f));
        add(world, ModelId::Marker, glm::scale(throat, glm::vec3(4.4f, 2.6f, 3.0f) * weak * (0.65f + 0.35f * pulse)), kWeakGlow, true);
    }
}

// Red rings around the places where the bombs come down; they fill up until it happens.
void BossFight::addTargetRings(World& world, const WaterSettings& water)
{
    for (const InkBombs::Bomb& bomb : bombs()) {
        glm::vec3 center = bomb.target.position + 0.5f * bomb.target.up;
        glm::vec3 up = bomb.target.up;
        if (!bomb.target.onTrack) { // it floats on the swell
            constexpr float kSide = 3.0f;
            const auto height = [&](float x, float z) { return sineWaveHeight(water, flat(bomb.target.position) + glm::vec2(x, z), world.time); };
            const float slopeX = (height(kSide, 0.0f) - height(-kSide, 0.0f)) / (2.0f * kSide);
            const float slopeZ = (height(0.0f, kSide) - height(0.0f, -kSide)) / (2.0f * kSide);
            up = glm::normalize(glm::vec3(-slopeX, 1.0f, -slopeZ));
            center = bomb.target.position + glm::vec3(0.0f, height(0.0f, 0.0f) + 0.4f, 0.0f);
        }
        const glm::vec3 side = glm::normalize(glm::cross(up, std::abs(up.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
        const float turn = 1.5f * bomb.age;
        const glm::vec3 x = std::cos(turn) * side + std::sin(turn) * glm::cross(up, side);
        const glm::mat4 place(glm::vec4(x, 0.0f), glm::vec4(up, 0.0f), glm::vec4(glm::cross(x, up), 0.0f), glm::vec4(center, 1.0f));
        const float radius = kRingRadius * (1.0f + 0.7f * std::exp(-12.0f * bomb.age)); // drops into its place
        const float left = bomb.flight - bomb.age;
        const float blink = left < 0.7f ? 1.5f + 0.7f * std::sin(38.0f * bomb.age) : 1.0f;
        add(world, ModelId::TargetRing, glm::scale(place, glm::vec3(radius)), glm::vec4(kDangerGlow * blink, 0.0f), true);
        const float fill = std::max(0.84f * radius * bomb.progress(), 0.8f);
        add(world, ModelId::Marker, glm::scale(place, glm::vec3(fill, 0.35f, fill)), glm::vec4(kFillGlow * blink, 0.0f), true);
    }
}

void BossFight::addInk(std::vector<Metaball>& ink, float time) const
{
    if (!active())
        return;
    const State state = m_logic.state();
    const glm::mat4 head = m_logic.headTransform();
    const float alive = state == State::Dying ? 1.0f - glm::smoothstep(0.08f, 0.85f, m_logic.stateProgress()) : 1.0f;
    ink::addBossPool(ink, glm::vec3(head[3]), alive, time);
    ink::addBombs(ink, m_logic.bombs());
    if (m_logic.attack() == BossLogic::Attack::Bombs && (state == State::Telegraph || state == State::Strike)) {
        const float progress = m_logic.stateProgress();
        const float full = state == State::Telegraph ? glm::smoothstep(0.1f, 1.0f, progress) : 1.0f - 0.8f * progress;
        ink::addMouthful(ink, glm::translate(head, glm::vec3(0.0f, 15.0f, 15.5f)), full, time);
    }
}

void BossFight::addRepairMarkers(World& world)
{
    const glm::vec3 point = m_logic.brokenPoint();
    const glm::vec3 target = m_logic.repairTarget();
    const float pulse = 0.5f + 0.5f * std::sin(7.0f * world.time);
    const float grabbed = m_logic.dragging() ? 1.25f : 1.0f;
    add(world, ModelId::Marker, ball(point, (2.6f + 0.6f * pulse) * grabbed), kPointGlow * (0.8f + 0.5f * pulse), true);
    // Two crossed rings of beads outline the empty slot.
    constexpr int kRingBeads = 14;
    for (int i = 0; i < 2 * kRingBeads; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kRingBeads) + 0.8f * world.time;
        const glm::vec2 p = (4.2f - 0.5f * pulse) * glm::vec2(std::cos(a), std::sin(a));
        const glm::vec3 offset = i < kRingBeads ? glm::vec3(p.x, 0.0f, p.y) : glm::vec3(0.7071f * p.x, p.y, 0.7071f * p.x);
        add(world, ModelId::Marker, ball(target + offset, 0.5f), kTargetGlow, true);
    }
    // Beads run from the point to the slot.
    const float distance = glm::distance(point, target);
    const int beads = static_cast<int>(distance / 3.0f);
    for (int i = 0; i < beads; ++i) {
        const float t = (static_cast<float>(i) + std::fmod(1.5f * world.time, 1.0f)) / static_cast<float>(beads);
        add(world, ModelId::Marker, ball(glm::mix(point, target, t), 0.55f), kTargetGlow, true);
    }
}

int BossFight::hit(GameContext& context, const glm::vec3& position, float radius, float damage)
{
    const BossLogic::Hit result = m_logic.hit(position, radius, damage);
    switch (result) {
    case BossLogic::Hit::Miss:
        return 0;
    case BossLogic::Hit::Bomb:
        context.particles.shatter(position, 1.2f, 8, kInkColor);
        return 10;
    case BossLogic::Hit::BombBurst:
        context.particles.shatter(position, 3.2f, 44, kInkColor);
        context.particles.explosion(position, 2.3f);
        context.audio.playAt(Sound::Explosion, position, 0.6f);
        return 100;
    case BossLogic::Hit::Body:
    case BossLogic::Hit::WeakSpot:
        break;
    }
    m_face.hurt();
    const glm::vec3 outward = glm::normalize(position - m_logic.home() - glm::vec3(0.0f, 15.0f, 0.0f) + glm::vec3(0.0f, 0.01f, 0.0f));
    if (result == BossLogic::Hit::WeakSpot) {
        m_flash = std::max(m_flash, 0.6f);
        context.particles.shatter(position, 2.0f, 9, kFin * 1.5f);
        context.particles.sparks(position, outward, 5);
    } else {
        m_flash = std::max(m_flash, 0.15f);
        context.particles.sparks(position, outward, 5);
    }
    if (m_hurtSoundIn <= 0.0f) {
        const bool weak = result == BossLogic::Hit::WeakSpot;
        m_hurtSoundIn = weak ? 0.3f : 0.45f;
        if (weak)
            context.particles.explosion(position, 1.4f);
        context.audio.playAt(Sound::MonsterHurt, position, weak ? 1.0f : 0.35f);
    }
    return result == BossLogic::Hit::WeakSpot ? 20 : 5;
}

float BossFight::healthFraction() const
{
    return m_logic.healthFraction();
}

bool BossFight::trackBroken() const
{
    return m_logic.trackBroken();
}

std::optional<glm::vec3> BossFight::hint() const
{
    return m_logic.hint();
}

std::optional<glm::vec3> BossFight::focus() const
{
    return m_logic.focus();
}

bool BossFight::capturingMouse() const
{
    return m_logic.capturingMouse();
}
