#include "park/ParkMode.h"

#include "park/Solid.h"

#include "app/Audio.h"
#include "render/ParticleSystem.h"
#include "render/PostProcess.h"
#include "render/Water.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace park;

namespace {

constexpr float kCardTime = 3.2f;
constexpr float kHandOverTime = 6.5f;
constexpr int kExtraAfter = 2; // defeats in a row, then there is a heart more
constexpr float kStopSpeed = 6.0f;
constexpr float kTravelSpeed = 44.0f;
constexpr float kDashSpeed = 74.0f;
constexpr float kRideInk = 62.0f;   // radius of the colour around a restored ride
constexpr float kTrainInk = 24.0f;
constexpr float kTrailStep = 26.0f;
constexpr size_t kMostTrail = 34;
constexpr float kLane = 5.6f;
constexpr float kPopupLife = 1.1f;
const glm::vec3 kTitleColor{1.0f, 0.75f, 0.1f};

float wrapped(float s, float length)
{
    return length > 0.0f ? s - length * std::floor(s / length) : 0.0f;
}

int starsFor(float quality) { return quality >= 0.8f ? 3 : quality >= 0.5f ? 2 : 1; }

const std::shared_ptr<const MeshData>& bottleMesh()
{
    static const std::shared_ptr<const MeshData> mesh = [] {
        MeshData bottle = models::lathe({{0.0f, -1.3f}, {0.95f, -1.3f}, {1.05f, -1.0f}, {1.05f, 0.35f}, {0.45f, 0.85f}, {0.42f, 1.35f}, {0.6f, 1.4f}, {0.6f, 1.65f}, {0.0f, 1.65f}}, 12,
                                        glm::vec3(1.0f));
        return std::make_shared<const MeshData>(std::move(bottle));
    }();
    return mesh;
}

glm::vec3 inkColor(int i)
{
    constexpr std::array<glm::vec3, 5> kColors{{{1.0f, 0.18f, 0.12f}, {1.0f, 0.62f, 0.05f}, {0.05f, 0.75f, 0.65f}, {0.62f, 0.15f, 0.95f}, {1.0f, 0.15f, 0.5f}}};
    return kColors[static_cast<size_t>(i) % kColors.size()];
}

} // namespace

// Fires the effects of the rides. Holds what lasts longer than a step.
class ParkMode::LiveFx final : public Fx {
public:
    explicit LiveFx(ParkMode& mode) : m_mode(mode) {}

    GameContext* context = nullptr; // of the step
    float slow = 1.0f;
    float slowFor = 0.0f;
    float stopFor = 0.0f;
    float trauma = 0.0f;
    glm::vec4 flashNow{0.0f};
    float flashFade = 1.0f;
    float impactFor = 0.0f;
    float lines = 0.0f, pageNow = 0.0f, darkNow = 0.0f, darkRadius = 0.0f;
    glm::vec2 darkSpot{0.0f};
    bool hurtNow = false;
    bool stirred = false;

    void beginStep()
    {
        lines = pageNow = darkNow = 0.0f;
        stirred = hurtNow = false;
    }
    // Once per step, with the time of the player. Returns how fast the world runs.
    float advance(float dt)
    {
        trauma = std::max(trauma - 1.9f * dt, 0.0f);
        flashNow.a = std::max(flashNow.a - dt * flashFade, 0.0f);
        impactFor = std::max(impactFor - dt, 0.0f);
        slowFor -= dt;
        if (slowFor <= 0.0f)
            slow = std::min(slow + 3.5f * dt, 1.0f);
        stopFor -= dt;
        return stopFor > 0.0f ? 0.0f : slow;
    }
    void clear()
    {
        slow = 1.0f;
        slowFor = stopFor = trauma = impactFor = 0.0f;
        flashNow.a = 0.0f;
        beginStep();
    }

    void slowMotion(float scale, float seconds) override
    {
        slow = glm::clamp(scale, 0.05f, 1.0f);
        slowFor = seconds;
    }
    void hitStop(float seconds) override { stopFor = std::max(stopFor, std::min(seconds, 0.2f)); }
    void shake(float amount) override { trauma = std::min(trauma + amount, 1.0f); }
    void flash(const glm::vec3& color, float seconds) override
    {
        flashNow = glm::vec4(color, 0.85f);
        flashFade = 0.85f / std::max(seconds, 0.03f);
    }
    void impact(float seconds) override { impactFor = std::max(impactFor, seconds); }
    void speedLines(float strength) override { lines = std::max(lines, strength); }
    void page(float share) override { pageNow = std::max(pageNow, share); }
    void dark(float share, const glm::vec2& spot, float radius) override
    {
        darkNow = share;
        darkSpot = spot;
        darkRadius = radius;
    }
    void word(const char* text, const glm::vec3& where, ImU32 color, float size) override
    {
        m_mode.m_popups.push_back({where, text, color, size, 0.0f, true, m_mode.m_rng.range(-0.18f, 0.18f)});
    }
    void score(int points, const glm::vec3& where) override { m_mode.addScore(points, where); }
    void miss() override { m_mode.m_row = 0; }
    void hurt(const glm::vec3& where) override
    {
        if (hurtNow)
            return; // one heart in one step
        hurtNow = true;
        m_mode.m_row = 0;
        --m_mode.m_hearts;
        shake(0.6f);
        flash({0.85f, 0.04f, 0.1f}, 0.3f);
        soundAt(Sound::Explosion, where, 0.7f);
    }

    void explosion(const glm::vec3& p, float size) override { context->particles.explosion(p, size); }
    void splash(const glm::vec3& p, float size) override
    {
        context->particles.splash(p, size);
        ripple(p, 2.0f + 1.5f * size, -1.5f * size);
    }
    void sparks(const glm::vec3& p, const glm::vec3& direction, int count) override { context->particles.sparks(p, direction, count); }
    void shatter(const glm::vec3& p, float radius, int count, const glm::vec3& color, float chip) override { context->particles.shatter(p, radius, count, color, chip); }
    void trail(const glm::vec3& p, float size) override { context->particles.trail(p, size); }
    void puff(const glm::vec3& p, const glm::vec3& velocity, float size) override { context->particles.steamPuff(p, velocity, size); }
    void streak(const glm::vec3& from, const glm::vec3& to, float seconds) override { context->particles.streak(from, to, seconds); }
    void foam(const glm::vec3& p, float size) override { context->particles.foam(p, size); }
    void firework(const glm::vec3& p, const glm::vec3& color) override
    {
        ParticleSystem& particles = context->particles;
        particles.explosion(p, 0.7f);
        particles.shatter(p, 1.5f, 34, color, 0.8f);
        for (int i = 0; i < 26; ++i) { // spokes of light
            const float z = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / 26.0f;
            const float a = 2.39996f * static_cast<float>(i);
            const glm::vec3 way(std::sqrt(1.0f - z * z) * std::cos(a), z, std::sqrt(1.0f - z * z) * std::sin(a));
            particles.streak(p + 2.0f * way, p + 17.0f * way, 0.55f);
            particles.shatter(p + 9.0f * way, 0.4f, 2, color, 0.7f);
        }
        soundAt(Sound::Explosion, p, 0.35f);
    }

    void ripple(const glm::vec3& p, float radius, float strength) override { context->water.addDrop({p.x, p.z}, radius, strength); }
    void whirlpool(const glm::vec3& center, float radius, float strength) override
    {
        Whirlpool& pool = context->water.whirlpool;
        pool.center = {center.x, center.z};
        pool.radius = radius;
        pool.strength = strength;
        pool.turn += 0.05f;
        pool.glow = 0.6f * strength;
        stirred = true;
    }
    void bigWave(const glm::vec3& from, const glm::vec3& direction, float width, float reach) override
    {
        context->water.addWavefront({from.x, from.z}, glm::normalize(glm::vec2(direction.x, direction.z)), width, 7.0f, reach);
    }
    void sound(Sound sound, float volume) override { context->audio.play(sound, volume); }
    void soundAt(Sound sound, const glm::vec3& p, float volume) override { context->audio.playAt(sound, p, volume); }

private:
    ParkMode& m_mode;
};

ParkMode::ParkMode(const World& world) : m_terrain(world.sites), m_planner(world), m_fx(std::make_unique<LiveFx>(*this)), m_battle(world), m_lastRoute(m_planner.lastRide())
{
    const auto restored = [this](RideId id) { return m_stars[static_cast<size_t>(id)] > 0; };
    for (int i = 0; i < kStops; ++i)
        m_rides[static_cast<size_t>(i)] = makeRide(static_cast<RideId>(i), restored);
}

ParkMode::~ParkMode() = default;

int ParkMode::restoredCount() const
{
    return static_cast<int>(std::count_if(m_stars.begin(), m_stars.begin() + kRides, [](int stars) { return stars > 0; }));
}

void ParkMode::go(Phase phase)
{
    m_phase = phase;
    m_phaseTime = 0.0f;
    m_keptPressed = m_keptAction = m_keptReleased = false;
    m_onwards = m_again = m_go = m_toMap = m_skip = m_film = m_unfolds = false;
}

void ParkMode::enter(GameContext& context)
{
    m_wantsTitle = m_paused = m_single = m_auto = false;
    World& world = context.world;
    m_fx->context = &context;
    world.train.setCarCount(2);
    world.train.usePhysics = false;
    world.train.useArcLength = true;
    m_chosen.clear();
    m_route = {};
    showMap(context);
    m_shot.cut = true;
}

void ParkMode::enterRide(GameContext& context, RideId ride)
{
    enter(context);
    m_single = true;
    if (ride == RideId::Dragon)
        m_stars.fill(2);
    m_chosen = {ride};
    m_route = m_planner.plan(m_chosen);
    if (!m_route.points.empty()) {
        context.world.track.setCurveType(CurveType::BSpline);
        context.world.track.setPoints(m_route.points);
        m_terrain.follow(context.world.track);
        context.world.train.place(context.world.track, m_route.start + m_route.stops.front().place);
    }
    m_nextStop = 0;
    beginRide(context, ride);
    m_shot = m_rides[static_cast<size_t>(ride)]->shot(stageOf(context, ride));
}

void ParkMode::enterBattle(GameContext& context)
{
    enter(context);
    m_single = true;
    for (size_t i = 0; i < kRides; ++i) {
        m_stars[i] = 2;
        m_restored[i] = 1.0f;
    }
    m_dragonStars = 2;
    handOver(context);
}

void ParkMode::playOpening(GameContext& context)
{
    m_fx->context = &context;
    m_popups.clear();
    m_fx->clear();
    m_opening.begin(context, m_planner, m_terrain);
    go(Phase::Opening);
    m_shot.cut = true;
}

void ParkMode::updateOpening(GameContext& context, const Input& input, float dt, float slowed)
{
    const bool key = m_opening.time() > Opening::kDeaf && (input.pressed || input.action);
    if (!key && !m_skip && m_opening.update(context, *m_fx, m_terrain, dt, slowed, m_aspect))
        return;
    const bool finished = !key && !m_skip;
    if (finished && m_trail.empty())
        m_trail = m_opening.trail(); // the first colour that comes back
    m_opening.stop(context, m_terrain, finished);
    const std::vector<RideId> chosen = m_chosen;
    showMap(context);
    m_chosen = chosen;
    m_unfolds = finished;
    if (!finished) {
        m_fx->flash(glm::vec3(1.0f, 0.93f, 0.75f), 0.25f);
        m_shot.cut = true;
    }
}

void ParkMode::leave(GameContext& context)
{
    m_fx->context = &context;
    m_opening.stop(context, m_terrain, false);
    if (m_battle.active())
        m_battle.stop(context);
    if (!m_inBattle && (m_phase == Phase::Ride || m_phase == Phase::Card || m_phase == Phase::Lost)) {
        Stage stage = stageOf(context, m_ride);
        m_rides[static_cast<size_t>(m_ride)]->end(stage);
    }
    m_fx->clear();
    context.post.look = {};
    context.post.outlineFadeStart = PostSettings().outlineFadeStart;
    context.post.outlineFadeEnd = PostSettings().outlineFadeEnd;
    context.post.dashStrength = 0.0f;
    context.water.whirlpool = {};
    context.world.train.cruiseSpeed = 25.0f;
    context.world.train.lean = 0.0f;
    context.world.props.clear();
    context.world.dynamicMeshes.clear();
    context.world.ink.clear();
    m_popups.clear();
    m_inBattle = m_paused = m_wantsTitle = false;
    go(Phase::Map);
}

Stage ParkMode::stageOf(const GameContext& context, RideId ride)
{
    const WaterSettings& water = context.water.settings;
    const float time = context.world.time;
    return {context.world, *m_fx, m_rng, padOf(ride), [&water, time](const glm::vec2& p) { return sineWaveHeight(water, p, time); }, time, m_difficulty};
}

void ParkMode::showMap(GameContext& context)
{
    World& world = context.world;
    m_opening.stop(context, m_terrain, false);
    if (m_battle.active())
        m_battle.stop(context);
    if (!m_inBattle && (m_phase == Phase::Ride || m_phase == Phase::Card)) { // left in the middle
        Stage stage = stageOf(context, m_ride);
        m_rides[static_cast<size_t>(m_ride)]->end(stage);
    }
    m_inBattle = false;
    world.train.boost = 0.0f;
    go(Phase::Map);
    m_chosen.clear();
    m_bottles.clear();
    m_popups.clear();
    m_fx->clear();
    world.train.running = false;
    world.train.lean = 0.0f;
    world.ink.clear();
    context.water.whirlpool = {};
    world.weather.goTo(m_trips == 0 ? Weather::Mood::Sunset : Weather::Mood::Dusk);
    context.audio.setMusic(Audio::Music::Calm);
}

void ParkMode::choose(GameContext& context, RideId ride)
{
    if (ride == RideId::Dragon && !dragonOpen()) {
        context.audio.play(Sound::Splash, 0.4f);
        return;
    }
    const auto found = std::find(m_chosen.begin(), m_chosen.end(), ride);
    if (found != m_chosen.end()) {
        m_chosen.erase(found);
    } else {
        if (ride == RideId::Dragon || (!m_chosen.empty() && m_chosen.front() == RideId::Dragon))
            m_chosen.clear(); // the train goes there alone
        if (m_chosen.size() == 3)
            m_chosen.erase(m_chosen.begin());
        m_chosen.push_back(ride);
    }
    context.audio.play(Sound::Pickup, 0.6f);
    if (dragonWaits() && !m_chosen.empty() && ride == RideId::Dragon)
        m_route = m_lastRoute;
    else
        m_route = m_planner.plan(m_chosen);
    if (m_route.points.empty())
        return;
    World& world = context.world;
    world.track.setCurveType(CurveType::BSpline);
    world.track.setPoints(m_route.points);
    m_terrain.follow(world.track);
    world.train.place(world.track, m_route.start);
}

void ParkMode::depart(GameContext& context)
{
    if (m_chosen.empty() || m_route.points.empty())
        return;
    if (m_chosen.front() == RideId::Dragon && dragonWaits()) {
        handOver(context);
        return;
    }
    ++m_trips;
    m_nextStop = 0;
    m_bottlesTaken = 0;
    scatterBottles();
    context.world.train.place(context.world.track, m_route.start);
    context.world.train.running = true;
    context.audio.play(Sound::Whistle);
    if (m_chosen.front() == RideId::Dragon)
        context.world.weather.goTo(Weather::Mood::Storm);
    go(Phase::Travel);
    m_shot = travelShot(context.world);
    m_shot.cut = true;
}

// Every stretch between two stops has a pattern of its own.
void ParkMode::scatterBottles()
{
    m_bottles.clear();
    float from = 40.0f;
    int pattern = m_trips;
    for (const Route::Stop& stop : m_route.stops) {
        int lane = m_rng.uniform() < 0.5f ? -1 : 1;
        int i = 0;
        for (float s = from; s < stop.place - 45.0f; s += 13.0f, ++i) {
            switch (pattern % 3) {
            case 0: // long rows
                if (i % 5 == 4) {
                    lane = -lane;
                    continue;
                }
                m_bottles.push_back({s, lane});
                break;
            case 1: // a slalom around rocks
                m_bottles.push_back({s, i % 4 < 2 ? lane : -lane});
                m_bottles.push_back({s, i % 4 < 2 ? -lane : lane, true});
                s += 9.0f;
                break;
            default: // straight through the middle, then a choice
                m_bottles.push_back({s, i % 6 < 3 ? 0 : lane});
                if (i % 6 == 5)
                    lane = -lane;
            }
        }
        from = stop.place + 40.0f;
        ++pattern;
    }
}

float ParkMode::travelled(const World& world) const
{
    return wrapped(world.train.position() - m_route.start, m_route.length);
}

void ParkMode::beginRide(GameContext& context, RideId ride)
{
    m_ride = ride;
    m_inBattle = false;
    m_round = 0;
    const bool easy = m_difficulty == Difficulty::Easy;
    m_mostHearts = (ride == RideId::Dragon ? 5 : 3) + (easy ? 1 : 0) + (losses() >= kExtraAfter ? 1 : 0);
    m_hearts = m_mostHearts;
    m_rideScore = 0;
    m_row = 0;
    m_popups.clear();
    World& world = context.world;
    world.train.running = false;
    world.train.lean = m_lean = 0.0f;
    context.audio.setMusic(ride == RideId::Dragon ? Audio::Music::Boss : Audio::Music::Battle);
    beginRound(context);
}

void ParkMode::beginRound(GameContext& context)
{
    Stage stage = stageOf(context, m_ride);
    m_rides[static_cast<size_t>(m_ride)]->begin(stage, m_round);
    context.audio.play(Sound::Whistle, 0.6f);
    go(Phase::Card);
}

void ParkMode::finishRide(GameContext& context)
{
    const size_t i = static_cast<size_t>(m_ride);
    Stage stage = stageOf(context, m_ride);
    const float quality = m_rides[i]->quality();
    m_rides[i]->end(stage);
    losses() = 0;
    if (m_ride != RideId::Dragon)
        m_stars[i] = std::max(m_stars[i], starsFor(quality));
    else
        m_dragonStars = std::max(m_dragonStars, starsFor(quality));
    m_rideScore = 10 * static_cast<int>(std::lround(1000.0f * quality)); // every ride counts the same
    m_score += m_rideScore;
    if (m_ride == RideId::Dragon) { // it has fled to the railway
        handOver(context);
        return;
    }
    m_fx->flash(glm::vec3(1.0f, 0.93f, 0.75f), 0.5f);
    m_fx->shake(0.7f);
    m_fx->splash(glm::vec3(stage.pad[3]), 5.0f);
    context.audio.play(Sound::Win);
    context.audio.setMusic(Audio::Music::Calm);
    go(Phase::Restored);
}

void ParkMode::handOver(GameContext& context)
{
    m_ride = RideId::Dragon;
    m_inBattle = m_dragonHurt = true;
    m_popups.clear();
    m_fx->clear();
    m_battle.prepare(context, m_lastRoute);
    m_terrain.follow(context.world.track);
    context.audio.play(Sound::BossRoar);
    go(Phase::HandOver);
    m_shot = travelShot(context.world);
    m_shot.cut = true;
}

void ParkMode::beginBattle(GameContext& context)
{
    LastBattle::Setup setup;
    setup.difficulty = m_difficulty;
    for (size_t i = 0; i < kRides; ++i)
        setup.restored[i] = m_stars[i] > 0;
    setup.help = losses() >= kExtraAfter;
    setup.seed = ++m_battles;
    m_popups.clear();
    m_fx->clear();
    m_battle.begin(context, setup);
    context.audio.play(Sound::Whistle);
    go(Phase::Battle);
}

void ParkMode::updateBattle(GameContext& context, const GameInput& input, float playerDt, float dt)
{
    const bool gun = m_battle.fromGun();
    m_battle.update(context, *m_fx, input, playerDt, dt);
    if (gun && !m_battle.fromGun())
        m_shot.cut = true;
    if (m_battle.state() == LastBattle::State::Lost) {
        ++losses();
        context.audio.play(Sound::Lose);
        go(Phase::Lost);
    } else if (m_battle.state() == LastBattle::State::Won) {
        losses() = 0;
        m_dragonHurt = false;
        const size_t i = static_cast<size_t>(RideId::Dragon);
        m_stars[i] = std::max(m_stars[i], std::max(m_dragonStars, starsFor(m_battle.quality())));
        m_score += m_battle.rules().score();
        m_fx->flash(glm::vec3(1.0f, 0.93f, 0.75f), 0.8f);
        m_fx->shake(0.7f);
        context.audio.play(Sound::Win);
        context.audio.setMusic(Audio::Music::Calm);
        context.world.weather.goTo(Weather::Mood::Sunset);
        go(Phase::Finale);
    }
}

void ParkMode::nextStop(GameContext& context)
{
    ++m_nextStop;
    if (m_single || m_nextStop >= m_route.stops.size()) {
        m_single = false;
        showMap(context);
        return;
    }
    context.world.train.place(context.world.track, m_route.start + m_route.stops[m_nextStop - 1].place + 4.0f);
    context.world.train.running = true;
    context.audio.play(Sound::Whistle);
    go(Phase::Travel);
}

void ParkMode::goBack()
{
    if (m_phase == Phase::Map)
        m_wantsTitle = true;
    else if (m_phase == Phase::Opening && !m_paused)
        m_skip = true;
    else
        m_paused = !m_paused;
}

void ParkMode::addScore(int points, const glm::vec3& where)
{
    if (points > 0)
        ++m_row;
    const int gained = points * std::min(1 + m_row / 5, 5);
    m_rideScore += gained;
    for (Popup& p : m_popups) {
        if (!p.star && p.age < 0.25f && glm::distance(p.where, where) < 5.0f) {
            p.text = "+" + std::to_string(std::atoi(p.text.c_str() + 1) + gained);
            return;
        }
    }
    m_popups.push_back({where, "+" + std::to_string(gained), hud::kGold, 1.0f, 0.0f, false, 0.0f});
}

void ParkMode::update(GameContext& context, const GameInput& input, float dt)
{
    m_fx->context = &context;
    if (std::exchange(m_toMap, false)) {
        m_paused = m_single = false;
        showMap(context);
    }
    if (m_paused)
        return;
    Input in;
    in.aim = input.aim;
    in.pointer = input.pointer;
    in.pressed = (input.firePressed && !input.mouseOverUi) || std::exchange(m_keptPressed, false);
    in.held = input.fire;
    in.released = input.grabReleased || std::exchange(m_keptReleased, false);
    in.action = input.action || std::exchange(m_keptAction, false);
    in.actionHeld = input.actionHeld;
    in.left = input.left;
    in.right = input.right;
    in.up = input.accelerate;
    in.down = input.brake;
    in.dash = input.dash;

    const float slowed = dt * m_scale;
    m_phaseTime += dt;
    m_worldTime += slowed;
    World& world = context.world;
    const bool stands = m_phase == Phase::Battle && m_scale <= 0.0f; // a hit stop: the dragon has put its own props there
    if (!stands) {
        world.props.clear();
        world.dynamicMeshes.clear();
        world.ink.clear();
    }
    if (m_scale > 0.0f) // in a hit stop the picture stays as it is
        m_fx->beginStep();
    for (Popup& p : m_popups)
        p.age += dt;
    m_popups.erase(std::remove_if(m_popups.begin(), m_popups.end(), [](const Popup& p) { return p.age > kPopupLife; }), m_popups.end());

    switch (m_phase) {
    case Phase::Opening:
        updateOpening(context, in, dt, slowed);
        break;
    case Phase::Map:
        updateMap(context, in);
        break;
    case Phase::Travel:
        updateTravel(context, in, slowed);
        break;
    case Phase::Card:
        if (m_phaseTime > kCardTime || (m_phaseTime > 0.7f && (in.pressed || in.action)))
            go(Phase::Ride);
        break;
    case Phase::Ride:
        if (m_scale > 0.0f) {
            updateRide(context, in, slowed);
        } else { // nothing that is pressed in a hit stop gets lost
            m_keptPressed = in.pressed;
            m_keptAction = in.action;
            m_keptReleased = in.released;
        }
        break;
    case Phase::HandOver:
        if (m_phaseTime > (m_auto ? 3.5f : kHandOverTime) || (m_phaseTime > 1.0f && (in.pressed || in.action)))
            beginBattle(context);
        else
            m_battle.update(context, *m_fx, input, dt, slowed);
        break;
    case Phase::Battle: {
        GameInput now = input;
        now.action = in.action;
        now.firePressed = in.pressed;
        now.grabReleased = in.released;
        if (stands) {
            m_keptPressed = in.pressed;
            m_keptAction = in.action;
            m_keptReleased = in.released;
        } else {
            updateBattle(context, now, dt, slowed);
        }
        break;
    }
    case Phase::Restored:
    case Phase::Finale: {
        if (m_battle.active())
            m_battle.update(context, *m_fx, input, dt, slowed);
        const size_t i = static_cast<size_t>(m_ride);
        m_restored[i] = std::min(m_restored[i] + 0.55f * dt, 1.0f);
        const int before = static_cast<int>((m_phaseTime - dt) / 0.45f), now = static_cast<int>(m_phaseTime / 0.45f);
        if (now != before && (m_phase == Phase::Finale || m_phaseTime < 7.0f)) {
            const int where = m_phase == Phase::Finale ? static_cast<int>(m_rng.uniform() * static_cast<float>(kRides)) : static_cast<int>(m_ride);
            const glm::vec3 p = glm::vec3(padOf(static_cast<RideId>(where))[3]) + glm::vec3(m_rng.range(-22.0f, 22.0f), m_rng.range(34.0f, 58.0f), m_rng.range(-22.0f, 22.0f));
            m_fx->firework(p, inkColor(now));
        }
        const bool wait = m_phaseTime > (m_phase == Phase::Finale ? 12.0f : 5.0f);
        if (m_onwards || (m_auto && wait) || (in.action && m_phaseTime > 1.0f)) {
            if (m_phase == Phase::Finale)
                showMap(context);
            else
                nextStop(context);
        } else if (m_again) {
            beginRide(context, m_ride);
        }
        break;
    }
    case Phase::Lost:
        if (m_battle.active())
            m_battle.update(context, *m_fx, input, dt, slowed);
        if (m_inBattle && (m_again || (in.action && m_phaseTime > 0.8f) || (m_auto && m_phaseTime > 3.0f))) {
            m_battle.prepare(context, m_lastRoute);
            beginBattle(context);
        } else if (m_inBattle && m_onwards) {
            m_single = false;
            showMap(context);
        } else if (m_again || (in.action && m_phaseTime > 0.8f) || (m_auto && m_phaseTime > 3.0f)) {
            beginRide(context, m_ride);
        } else if (m_onwards) {
            nextStop(context);
        }
        break;
    }

    if (!stands)
        addProps(world);
    updateCamera(dt, world);
    updateLook(context, dt);
    m_scale = m_fx->advance(dt);
}

void ParkMode::updateMap(GameContext& context, const Input&)
{
    if (std::exchange(m_film, false)) {
        playOpening(context);
        return;
    }
    if (m_auto && m_phaseTime > 1.2f && !m_clicked) { // somebody who starts on the left
        const size_t wanted = static_cast<size_t>((m_phaseTime - 1.2f) / 0.9f);
        std::vector<RideId> open;
        for (int i = 0; i < kRides && open.size() < 3; ++i) {
            if (m_stars[static_cast<size_t>(i)] == 0)
                open.push_back(static_cast<RideId>(i));
        }
        if (open.empty())
            open = {RideId::Dragon};
        if (m_chosen.size() < open.size() && m_chosen.size() <= wanted)
            m_clicked = open[m_chosen.size()];
        else if (wanted > open.size())
            m_go = true;
    }
    if (m_clicked)
        choose(context, *std::exchange(m_clicked, std::nullopt));
    if (std::exchange(m_go, false))
        depart(context);
}

void ParkMode::updateTravel(GameContext& context, const Input& input, float dt)
{
    World& world = context.world;
    Train& train = world.train;
    const float gone = travelled(world);
    const Route::Stop& stop = m_route.stops[m_nextStop];
    const float left = stop.place - gone;

    const float wish = (input.dash ? kDashSpeed : input.down ? 0.6f * kTravelSpeed : kTravelSpeed);
    train.boost = 0.0f;
    train.cruiseSpeed = std::min(wish, std::max(1.1f * left, kStopSpeed));
    if (input.dash && left > 60.0f)
        m_fx->speedLines(0.8f);
    int lane = (input.right ? 1 : 0) - (input.left ? 1 : 0);
    if (m_auto) {
        lane = 0;
        for (const Bottle& b : m_bottles) {
            if (!b.gone && !b.rock && b.place > gone - 1.0f && b.place < gone + 14.0f) {
                lane = b.lane;
                break;
            }
        }
    }
    m_lean += (0.42f * static_cast<float>(lane) - m_lean) * std::min(9.0f * dt, 1.0f);
    train.lean = -m_lean; // the x axis of a car points to the left of its driver

    // What the cars touch in the picture; a bottle that they only just miss counts as well.
    constexpr float kBottleReach = 2.3f, kRockReach = 1.4f;
    const std::vector<Solid> cars = trainSolids(world);
    for (Bottle& b : m_bottles) {
        if (b.gone || std::abs(b.place - gone) > 30.0f)
            continue;
        const Frame frame = world.track.frameAt(m_route.start + b.place);
        const glm::vec3 p = frame.position + 5.0f * frame.up + kLane * static_cast<float>(b.lane) * glm::normalize(glm::cross(frame.tangent, frame.up));
        if (std::none_of(cars.begin(), cars.end(), [&](const Solid& car) { return touch(car, p, b.rock ? kRockReach : kBottleReach); }))
            continue;
        b.gone = true;
        if (b.rock) {
            m_fx->explosion(p, 1.2f);
            m_fx->shake(0.5f);
            m_fx->word("OUCH!", p, hud::kRed, 0.8f);
            m_fx->soundAt(Sound::Explosion, p, 0.6f);
            m_row = 0;
        } else {
            ++m_bottlesTaken;
            const int before = m_rideScore;
            addScore(25, p + glm::vec3(0.0f, 3.0f, 0.0f));
            m_score += m_rideScore - before;
            m_rideScore = before;
            m_fx->shatter(p, 1.2f, 16, inkColor(static_cast<int>(b.place)), 1.0f);
            m_fx->soundAt(Sound::Pickup, p, 0.6f);
        }
    }

    const glm::vec3 here = train.carPose(world.track, 0).center;
    const glm::vec3 drop(here.x, here.z, 19.0f);
    if (std::none_of(m_trail.begin(), m_trail.end(), [&](const glm::vec3& t) { return glm::distance(glm::vec2(t), glm::vec2(drop)) < kTrailStep; })) {
        if (m_trail.size() >= kMostTrail)
            m_trail.erase(m_trail.begin());
        m_trail.push_back(drop);
    }
    if (left < 1.5f || left > m_route.length - 5.0f)
        beginRide(context, stop.ride);
}

void ParkMode::updateRide(GameContext& context, const Input& input, float dt)
{
    Attraction& ride = *m_rides[static_cast<size_t>(m_ride)];
    Stage stage = stageOf(context, m_ride);
    ride.update(stage, input, dt);
    if (m_hearts <= 0) {
        ride.end(stage);
        ++losses();
        context.audio.play(Sound::Lose);
        go(Phase::Lost);
        return;
    }
    if (!ride.over())
        return;
    if (++m_round == 3)
        finishRide(context);
    else
        beginRound(context);
}

void ParkMode::addProps(World& world)
{
    GameContext& context = *m_fx->context;
    for (int i = 0; i < kStops; ++i) {
        const RideId id = static_cast<RideId>(i);
        if (id == RideId::Dragon && !dragonOpen() && m_ride != id)
            continue;
        if (m_opening.active()) { // as it was once, and at its end as the player has left it
            const float life = std::max(m_opening.restored(id), m_opening.home() * m_restored[static_cast<size_t>(i)]);
            Stage stage = stageOf(context, id);
            stage.time = m_opening.clock();
            if (id != RideId::Dragon || m_opening.home() > 0.0f)
                m_rides[static_cast<size_t>(i)]->addBuilding(world, stage, life);
            continue;
        }
        if (id == RideId::Dragon && m_inBattle && m_phase != Phase::Finale)
            continue; // the dragon is not at home
        const float t = m_restored[static_cast<size_t>(i)];
        m_rides[static_cast<size_t>(i)]->addBuilding(world, stageOf(context, id), t * t * (3.0f - 2.0f * t));
    }
    if (m_opening.active())
        m_opening.addProps(world);
    if (m_battle.active())
        m_battle.addProps(world, m_phaseTime);
    if (m_phase == Phase::Card || m_phase == Phase::Ride)
        m_rides[static_cast<size_t>(m_ride)]->addActors(world, stageOf(context, m_ride));
    if (m_phase != Phase::Travel)
        return;
    const float gone = travelled(world);
    for (const Bottle& b : m_bottles) {
        if (b.gone || b.place < gone - 10.0f || b.place > gone + 190.0f)
            continue;
        const Frame frame = world.track.frameAt(m_route.start + b.place);
        glm::mat4 m = frame.matrix();
        const glm::vec3 right = glm::normalize(glm::cross(frame.tangent, frame.up));
        m[3] = glm::vec4(frame.position + 5.0f * frame.up + kLane * static_cast<float>(b.lane) * right, 1.0f);
        m = glm::rotate(m, 2.4f * m_worldTime + b.place, glm::vec3(0.0f, 1.0f, 0.0f));
        if (b.rock) {
            Prop rock;
            rock.model = ModelId::Barrel;
            rock.transform = glm::scale(m, glm::vec3(1.3f));
            rock.tint = glm::vec4(0.35f, 0.3f, 0.4f, 1.0f);
            world.props.push_back(rock);
        } else {
            world.props.push_back(meshProp(bottleMesh(), glm::scale(m, glm::vec3(1.25f)), glm::vec4(inkColor(static_cast<int>(b.place)), 1.0f)));
        }
    }
}

Shot ParkMode::travelShot(const World& world) const
{
    const Track& track = world.track;
    const float s = world.train.position();
    const float inside = m_terrain.inTunnel(s - 18.0f, 26.0f, 26.0f, 24.0f);
    const Frame behind = track.frameAt(s - glm::mix(46.0f, 34.0f, inside));
    const Frame ahead = track.frameAt(s + 26.0f);
    Shot shot;
    shot.eye = behind.position + glm::vec3(0.0f, glm::mix(19.0f, 8.5f, inside), 0.0f);
    shot.eye.y = std::max(shot.eye.y, inside > 0.5f ? shot.eye.y : m_terrain.height(shot.eye.x, shot.eye.z) + 5.0f);
    shot.target = ahead.position + glm::vec3(0.0f, 6.0f, 0.0f);
    shot.fov = m_fx->lines > 0.0f ? 1.15f : 0.98f;
    shot.roll = -0.12f * m_lean;
    shot.follow = 7.0f;
    return shot;
}

void ParkMode::updateCamera(float dt, const World& world)
{
    Shot wish;
    switch (m_phase) {
    case Phase::Opening: // it ends with the view of the map
    case Phase::Map:
        wish.eye = {0.0f, 395.0f, 300.0f};
        wish.target = {0.0f, 0.0f, -8.0f};
        wish.fov = 0.82f;
        wish.follow = 3.0f;
        break;
    case Phase::Travel:
    case Phase::HandOver:
        wish = travelShot(world);
        break;
    case Phase::Battle:
        if (m_battle.fromGun())
            return; // see view()
        wish = m_battle.endShot();
        break;
    case Phase::Card:
    case Phase::Ride:
    case Phase::Lost:
        if (m_inBattle) { // the train that stands still
            const glm::vec3 train = world.train.carPose(world.track, 1).center;
            const glm::vec3 side = glm::normalize(glm::vec3(world.train.carPose(world.track, 1).body[2]));
            wish.eye = train + glm::vec3(38.0f * side.x - 14.0f * side.z, 17.0f, 38.0f * side.z + 14.0f * side.x);
            wish.eye.y = std::max(wish.eye.y, m_terrain.height(wish.eye.x, wish.eye.z) + 6.0f);
            wish.target = train;
            wish.follow = 3.0f;
            break;
        }
        wish = m_rides[static_cast<size_t>(m_ride)]->shot(stageOf(*m_fx->context, m_ride));
        if (m_phase == Phase::Card)
            wish.follow = 2.6f;
        break;
    case Phase::Restored: {
        const glm::mat4 pad = padOf(m_ride);
        const float turn = 2.25f + 0.13f * m_phaseTime; // from the open sea: the railway is on the other side
        wish.eye = glm::vec3(pad * glm::vec4(64.0f * std::sin(turn), 23.0f, 64.0f * std::cos(turn), 1.0f));
        // Off the middle: the stars stand on the left.
        const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(pad[3]) - wish.eye, glm::vec3(0.0f, 1.0f, 0.0f)));
        wish.target = glm::vec3(pad[3]) + glm::vec3(0.0f, 19.0f, 0.0f) - 15.0f * right;
        wish.follow = 2.2f;
        break;
    }
    case Phase::Finale: {
        if (m_battle.active() && m_phaseTime < 4.5f) { // the colour spreads from where the dragon went down
            const glm::vec3 from = m_battle.dragon();
            const glm::vec3 out = glm::normalize(glm::vec3(m_shot.eye.x - from.x, 0.0f, m_shot.eye.z - from.z) + glm::vec3(1e-3f, 0.0f, 0.0f));
            wish.eye = from + 150.0f * out + glm::vec3(0.0f, 105.0f, 0.0f);
            wish.target = from - 30.0f * out;
            wish.follow = 1.1f;
            break;
        }
        if (!m_battle.active() && m_phaseTime < 5.0f) { // first what the dragon has given back
            const glm::mat4 pad = padOf(RideId::Dragon);
            wish.eye = glm::vec3(pad * glm::vec4(-46.0f + 5.0f * m_phaseTime, 20.0f, -52.0f, 1.0f));
            wish.target = glm::vec3(pad[3]) + glm::vec3(0.0f, 20.0f, 0.0f);
            wish.follow = 2.2f;
            break;
        }
        const float turn = 0.09f * m_phaseTime;
        wish.eye = {260.0f * std::sin(turn), 120.0f, 260.0f * std::cos(turn)};
        wish.target = {0.0f, 12.0f, 0.0f};
        wish.follow = 1.4f;
        break;
    }
    }
    if (m_phase == Phase::Opening) {
        const Shot& film = m_opening.shot();
        const float t = m_opening.rise();
        m_shot = film;
        m_shot.cut = false;
        m_shot.eye = glm::mix(film.eye, wish.eye, t);
        m_shot.target = glm::mix(film.target, wish.target, t);
        m_shot.fov = glm::mix(film.fov, wish.fov, t);
        return;
    }
    if (m_shot.cut || wish.cut) {
        m_shot = wish;
        m_shot.cut = false;
        return;
    }
    const float blend = 1.0f - std::exp(-wish.follow * dt);
    m_shot.eye += blend * (wish.eye - m_shot.eye);
    m_shot.target += blend * (wish.target - m_shot.target);
    m_shot.fov += blend * (wish.fov - m_shot.fov);
    m_shot.roll += blend * (wish.roll - m_shot.roll);
}

void ParkMode::updateLook(GameContext& context, float dt)
{
    PageLook& look = context.post.look;
    const float all = static_cast<float>(restoredCount()) / static_cast<float>(kRides);
    const float won = m_restored[static_cast<size_t>(RideId::Dragon)];
    look.paper = 1.0f - won;
    look.skyInk = std::max(0.62f * all, won);
    look.spots.clear();
    if (m_battle.active()) {
        const glm::vec3 dragon = m_battle.dragon();
        if (m_phase == Phase::Finale && m_phaseTime < 5.0f) {
            look.paper = 1.0f - glm::smoothstep(3.2f, 4.6f, m_phaseTime);
            look.skyInk = std::max(0.62f * all, 1.0f - look.paper);
            look.spots.emplace_back(dragon.x, dragon.z, 58.0f + 26.0f * m_phaseTime * m_phaseTime);
        } else if (m_phase == Phase::Battle) {
            look.spots.emplace_back(dragon.x, dragon.z, 58.0f); // the player has to see both
        }
    }
    for (int i = 0; i < kStops; ++i) {
        const float t = m_restored[static_cast<size_t>(i)];
        if (t > 0.0f) {
            const glm::mat4 pad = padOf(static_cast<RideId>(i));
            look.spots.emplace_back(pad[3].x, pad[3].z, kRideInk * hud::easeOutBack(t));
        }
    }
    const glm::vec3 train = context.world.train.carPose(context.world.track, 0).center;
    if (m_phase == Phase::Opening) {
        std::vector<glm::vec3> home = std::move(look.spots); // of the rides that are back
        home.insert(home.end(), m_trail.begin(), m_trail.end());
        const float skyInk = look.skyInk, paper = look.paper;
        m_opening.look(look, context.world);
        look.skyInk = glm::mix(look.skyInk, skyInk, m_opening.home());
        look.paper = glm::mix(look.paper, paper, m_opening.home());
        for (const glm::vec3& spot : home)
            if (m_opening.home() > 0.0f)
                look.spots.emplace_back(spot.x, spot.y, spot.z * m_opening.home());
    } else
        look.spots.emplace_back(train.x, train.z, m_phase == Phase::Battle ? 52.0f : kTrainInk);
    if (!m_inBattle && (m_phase == Phase::Ride || m_phase == Phase::Card || m_phase == Phase::Lost) && m_restored[static_cast<size_t>(m_ride)] <= 0.0f) {
        const glm::mat4 pad = padOf(m_ride); // the player has to see what is going on
        look.spots.emplace_back(pad[3].x, pad[3].z, m_ride == RideId::Dragon ? 70.0f : 40.0f);
    }
    if (m_phase != Phase::Opening)
        look.spots.insert(look.spots.end(), m_trail.begin(), m_trail.end());
    const bool map = m_phase == Phase::Map || (m_phase == Phase::Opening && m_opening.wide()); // seen from far away it still needs its lines
    context.post.outlineFadeStart = map ? 700.0f : 220.0f;
    context.post.outlineFadeEnd = map ? 1200.0f : 620.0f;
    look.page = m_fx->pageNow;
    look.dark = m_fx->darkNow;
    look.light = {m_fx->darkSpot.x / (720.0f * m_aspect), 1.0f - m_fx->darkSpot.y / 720.0f};
    look.lightRadius = m_fx->darkRadius / 720.0f;
    look.impact = m_fx->impactFor > 0.0f ? 1.0f : 0.0f;
    look.flash = m_fx->flashNow;
    context.post.dashStrength += (m_fx->lines - context.post.dashStrength) * std::min(10.0f * dt, 1.0f);
    if (!m_fx->stirred && !m_battle.fromGun() && context.water.whirlpool.strength > 0.0f)
        context.water.whirlpool.strength = std::max(context.water.whirlpool.strength - 1.2f * dt, 0.0f);
}

PassView ParkMode::view(float aspect) const
{
    Shot shot = m_shot;
    const float t = m_phaseTime;
    const float amount = m_paused ? 0.0f : m_fx->trauma * m_fx->trauma;
    if (m_phase == Phase::Battle && m_battle.fromGun()) {
        PassView gun = m_battle.view(aspect);
        const float turn = 0.022f * amount;
        gun.view = glm::rotate(glm::rotate(glm::mat4(1.0f), turn * std::sin(43.0f * t), glm::vec3(0.0f, 0.0f, 1.0f)), turn * std::sin(57.0f * t), glm::vec3(1.0f, 0.0f, 0.0f)) * gun.view;
        return gun;
    }
    const float reach = 0.035f * glm::distance(shot.eye, shot.target);
    const glm::vec3 off(std::sin(61.0f * t) + std::sin(37.0f * t), std::sin(53.0f * t + 1.0f) + std::sin(29.0f * t), std::sin(47.0f * t + 2.0f));
    shot.eye += 0.6f * amount * reach * off;
    shot.target -= 0.4f * amount * reach * off;
    shot.roll += 0.03f * amount * std::sin(43.0f * t);
    return viewOf(shot, aspect);
}

GameInput ParkMode::autoplay()
{
    m_auto = true;
    if (m_phase == Phase::Battle)
        return m_battle.autoplay();
    GameInput input;
    if (m_phase != Phase::Ride)
        return input;
    const Stage stage = stageOf(*m_fx->context, m_ride);
    const Input in = m_rides[static_cast<size_t>(m_ride)]->autoplay(stage, view(m_aspect));
    input.aim = in.aim;
    input.pointer = in.pointer;
    input.firePressed = in.pressed;
    input.fire = in.held;
    input.grabReleased = in.released;
    input.action = in.action;
    input.actionHeld = in.actionHeld;
    input.left = in.left;
    input.right = in.right;
    input.accelerate = in.up;
    input.brake = in.down;
    input.dash = in.dash;
    return input;
}
