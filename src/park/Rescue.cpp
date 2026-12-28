#include "park/Rescue.h"

#include "core/ModelKit.h"
#include "park/Route.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace park {

namespace {

using models::kit::place;
using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kTwoPi = 6.28318531f;
constexpr float kFlight = 1.35f;      // seconds of a rocket
constexpr float kDamage = 0.02f;      // of one of them, share of the dragon's health
constexpr float kOpenFor = 6.0f;      // its weak spots after a salvo
constexpr float kTied = 5.5f;
constexpr float kDashTime = 10.0f;
constexpr float kFirstAid = 0.2f;     // that the wheel brings to the train
constexpr int kGondolas = 3;
constexpr float kOrbit = 13.5f;       // of the gondolas around the second car
constexpr float kCatchReach = 17.0f;  // from a car to a bomb that a gondola goes for
constexpr float kPitch = Train::kCarLength + Train::kCarGap;
const glm::vec3 kRed(0.86f, 0.06f, 0.05f), kCream(0.95f, 0.86f, 0.66f), kGold(1.0f, 0.62f, 0.08f), kTeal(0.03f, 0.55f, 0.5f), kIron(0.05f, 0.045f, 0.07f),
    kViolet(0.42f, 0.07f, 0.8f);

MeshPtr keep(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

const MeshPtr& rocketMesh() // along +Z
{
    static const MeshPtr mesh = [] {
        MeshData all = models::lathe({{0.0f, -2.6f}, {0.7f, -2.6f}, {1.0f, -2.0f}, {1.05f, 1.2f}}, 14, kRed);
        all.append(models::lathe({{1.06f, 1.2f}, {0.95f, 2.0f}, {0.5f, 3.1f}, {0.0f, 3.6f}}, 14, kCream));
        all.append(models::cylinder(1.12f, 1.12f, 0.5f, 14, kGold), place({0.0f, -0.6f, 0.0f}));
        for (int i = 0; i < 3; ++i)
            all.append(models::kit::bevelBox({0.14f, 1.0f, 0.75f}, 0.05f, kGold), glm::rotate(glm::mat4(1.0f), kTwoPi * static_cast<float>(i) / 3.0f, {0.0f, 1.0f, 0.0f}) * place({0.0f, -2.2f, 1.4f}));
        MeshData turned;
        turned.append(all, models::kit::alongZ());
        return keep(std::move(turned));
    }();
    return mesh;
}

const MeshPtr& ballMesh()
{
    static const MeshPtr mesh = keep(models::sphere(1.7f, 16, kIron));
    return mesh;
}

const MeshPtr& ghostMesh() // looks along +Z
{
    static const MeshPtr mesh = [] {
        MeshData all = models::lathe({{0.0f, -2.6f}, {1.1f, -3.0f}, {1.9f, -3.4f}, {1.75f, -1.2f}, {1.7f, 0.8f}, {1.35f, 2.0f}, {0.75f, 2.7f}, {0.0f, 2.95f}}, 16, {0.72f, 0.95f, 0.92f});
        for (const float side : {-1.0f, 1.0f}) {
            all.append(models::kit::ellipsoid({0.34f, 0.55f, 0.25f}, 10, kIron), place({0.62f * side, 1.0f, 1.5f}));
            all.append(models::kit::ellipsoid({0.45f, 0.45f, 1.0f}, 10, {0.72f, 0.95f, 0.92f}), place({1.8f * side, 0.1f, 0.9f}));
        }
        all.append(models::kit::ellipsoid({0.5f, 0.65f, 0.25f}, 10, kIron), place({0.0f, -0.35f, 1.65f}));
        return keep(std::move(all));
    }();
    return mesh;
}

const MeshPtr& gondolaMesh()
{
    static const MeshPtr mesh = [] {
        MeshData all = models::lathe({{0.0f, -2.2f}, {1.5f, -2.1f}, {2.3f, -1.2f}, {2.45f, 0.0f}, {2.2f, 0.0f}, {2.0f, -1.0f}, {0.0f, -1.5f}}, 18, kTeal);
        all.append(models::lathe({{2.7f, 1.9f}, {2.75f, 2.1f}, {1.4f, 2.9f}, {0.0f, 3.4f}, {0.0f, 1.9f}}, 18, kRed));
        all.append(models::lathe({{2.3f, -0.15f}, {2.6f, -0.05f}, {2.6f, 0.15f}, {2.3f, 0.2f}, {2.3f, -0.15f}}, 18, kGold));
        for (int i = 0; i < 4; ++i) {
            const float a = kTwoPi * (static_cast<float>(i) + 0.5f) / 4.0f;
            all.append(models::cylinder(0.13f, 0.13f, 2.1f, 6, kCream), place({2.15f * std::cos(a), 0.0f, 2.15f * std::sin(a)}));
        }
        return keep(std::move(all));
    }();
    return mesh;
}

const MeshPtr& cartMesh() // of the coaster; origin on the rail plane
{
    static const MeshPtr mesh = [] {
        MeshData all = models::kit::bevelBox({1.9f, 0.9f, 3.0f}, 0.4f, kRed);
        MeshData placed;
        placed.append(all, place({0.0f, 2.2f, 0.0f}));
        placed.append(models::kit::bevelBox({1.95f, 0.22f, 3.05f}, 0.1f, kGold), place({0.0f, 2.4f, 0.0f}));
        placed.append(models::kit::ellipsoid({1.5f, 0.85f, 1.5f}, 14, kCream), place({0.0f, 2.3f, 2.6f}));
        for (const float z : {-1.0f, 0.7f})
            placed.append(models::kit::bevelBox({1.4f, 1.1f, 0.25f}, 0.1f, kIron), place({0.0f, 3.4f, z}));
        for (const float x : {-2.3f, 2.3f})
            for (const float z : {-1.8f, 1.8f})
                placed.append(models::cylinder(0.75f, 0.75f, 0.4f, 12, kIron), place({x + 0.2f, 0.95f, z}, {0.0f, 0.0f, 90.0f}));
        return keep(std::move(placed));
    }();
    return mesh;
}

const MeshPtr& ropeMesh() // a ring around the neck, radius 1
{
    static const MeshPtr mesh = [] {
        constexpr int kSteps = 40;
        std::vector<glm::vec3> points;
        for (int i = 0; i <= kSteps; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / kSteps;
            points.push_back({std::cos(a), 0.035f * std::sin(5.0f * a), std::sin(a)});
        }
        return keep(models::kit::tube(points, std::vector<float>(points.size(), 0.1f), 8, kViolet));
    }();
    return mesh;
}

glm::vec3 muzzleOf(RideId ride)
{
    constexpr std::array<glm::vec3, kRides> kFrom{{{0.0f, 22.0f, 4.0f}, {0.0f, 13.0f, 20.0f}, {0.0f, 40.0f, 6.0f}, {0.0f, 36.0f, 8.0f}, {0.0f, 24.0f, 12.0f}, {0.0f, 42.0f, 6.0f}}};
    return glm::vec3(padOf(ride) * glm::vec4(kFrom[static_cast<size_t>(ride)], 1.0f));
}

glm::vec3 headOf(const BossFight& boss) { return glm::vec3(boss.logic().headTransform() * glm::vec4(0.0f, 20.0f, 3.0f, 1.0f)); }

glm::mat4 facing(const glm::vec3& at, const glm::vec3& way)
{
    const glm::vec3 z = glm::normalize(way);
    const glm::vec3 x = glm::normalize(glm::cross(std::abs(z.y) > 0.98f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f), z));
    glm::mat4 m(glm::vec4(x, 0.0f), glm::vec4(glm::cross(z, x), 0.0f), glm::vec4(z, 0.0f), glm::vec4(at, 1.0f));
    return m;
}

float smooth(float t) { return glm::smoothstep(0.0f, 1.0f, t); }

} // namespace

const char* Rescue::cry(RideId ride)
{
    constexpr const char* kCries[] = {"ROCKET SALVO!", "BROADSIDE!", "GONDOLA GUARD!", "FULL STEAM!", "GHOSTS, GET IT!", "INK ROPES!", ""};
    return kCries[static_cast<size_t>(ride)];
}

const char* Rescue::deed(RideId ride)
{
    constexpr const char* kDeeds[] = {"hits hard and opens its weak spots", "hits hard and opens its weak spots", "stops 3 bombs and patches the train", "free dash, and the rails mend themselves",
                                      "it freezes with its mouth open", "ties it down, mouth open", ""};
    return kDeeds[static_cast<size_t>(ride)];
}

void Rescue::start(const std::array<bool, kRides>& restored, std::uint32_t turn)
{
    *this = Rescue();
    // Attack and defence take turns.
    for (const RideId ride : {RideId::Rockets, RideId::FerrisWheel, RideId::GhostHouse, RideId::PirateShip, RideId::Coaster, RideId::InkCircle}) {
        if (restored[static_cast<size_t>(ride)])
            m_order.push_back(ride);
    }
    m_turn = turn;
    m_meter = 0.35f;
}

void Rescue::call()
{
    if (ready())
        m_called = true;
}

void Rescue::launch(RideId ride, int count, bool show, const glm::vec3& head)
{
    const glm::vec3 from = muzzleOf(ride);
    const glm::vec3 way = head - from;
    const glm::vec3 side = glm::normalize(glm::cross(way, glm::vec3(0.0f, 1.0f, 0.0f)));
    for (int i = 0; i < count; ++i) {
        const float across = count > 1 ? 2.0f * static_cast<float>(i) / static_cast<float>(count - 1) - 1.0f : 0.0f;
        Shot shot;
        shot.from = ride;
        shot.start = from + 3.0f * across * side;
        const float high = ride == RideId::Rockets ? 55.0f : ride == RideId::PirateShip ? 24.0f : 38.0f;
        shot.bend = glm::vec3(0.0f, high + m_rng.range(-6.0f, 10.0f), 0.0f) + (ride == RideId::PirateShip ? 6.0f : 34.0f) * across * side;
        shot.off = glm::vec3(m_rng.range(-5.0f, 5.0f), m_rng.range(-4.0f, 9.0f), m_rng.range(-5.0f, 5.0f));
        shot.at = shot.start;
        shot.wait = (ride == RideId::GhostHouse ? 0.12f : 0.2f) * static_cast<float>(i);
        shot.flight = kFlight;
        shot.last = i + 1 == count;
        shot.show = show;
        m_shots.push_back(shot);
    }
}

void Rescue::begin(Scene& scene, RideId ride)
{
    m_called = false;
    m_meter = 0.0f;
    ++m_turn;
    ++m_calls;
    m_last = ride;
    m_cryAge = 0.0f;
    Fx& fx = scene.fx;
    fx.sound(Sound::PowerUp);
    fx.slowMotion(0.35f, 0.5f);
    fx.word(ride == RideId::GhostHouse ? "BOOO!" : ride == RideId::InkCircle ? "SPLOSH!" : ride == RideId::Coaster ? "TOOT!" : "FIRE!", muzzleOf(ride), hud::kOrange, 0.9f);
    switch (ride) {
    case RideId::Rockets:
        launch(ride, 5, false, headOf(scene.boss));
        break;
    case RideId::PirateShip:
        launch(ride, 6, false, headOf(scene.boss));
        break;
    case RideId::GhostHouse:
        launch(ride, 5, false, headOf(scene.boss));
        break;
    case RideId::InkCircle:
        launch(ride, 3, false, headOf(scene.boss));
        break;
    case RideId::FerrisWheel:
        scene.rules.mend(kFirstAid);
        m_gondolas.clear();
        for (int i = 0; i < kGondolas; ++i) {
            m_gondolas.push_back({kTwoPi * static_cast<float>(i) / kGondolas, false, 0.0f, muzzleOf(ride), muzzleOf(ride)});
            fx.firework(muzzleOf(ride) + glm::vec3(8.0f * static_cast<float>(i - 1), 12.0f, 0.0f), kGold);
        }
        break;
    case RideId::Coaster:
        m_dashLeft = kDashTime;
        m_dashAge = 0.0f;
        fx.sound(Sound::Whistle);
        break;
    case RideId::Dragon:
        break;
    }
}

void Rescue::update(Scene& scene, float dt)
{
    m_time += dt;
    m_cryAge += dt;
    const BossLogic& logic = scene.boss.logic();
    // What goes for the dragon waits until it is there; the others come at once.
    const bool defends = next() == RideId::FerrisWheel || next() == RideId::Coaster;
    if (m_called && (defends || (logic.up() && !logic.held() && !logic.raging() && m_shots.empty())))
        begin(scene, next());
    updateShots(scene, dt);
    updateGondolas(scene, dt);

    if (m_dashLeft > 0.0f) {
        m_dashLeft -= dt;
        m_dashAge += dt;
        scene.rules.fillEnergy();
        scene.boss.rules().repair();
        const World& world = scene.context.world;
        const Frame behind = world.track.frameAt(world.train.position() + 5.0f);
        if (scene.context.tick)
            scene.fx.sparks(behind.position + 0.6f * behind.up, -behind.tangent, 2);
    }
    if (m_tiedFor > 0.0f) {
        m_tiedAge += dt;
        m_tiedFor = logic.held() ? m_tiedFor - dt : 0.0f;
        if (m_tiedBy == RideId::InkCircle && m_tiedAge < 1.6f)
            scene.fx.slowMotion(0.5f, 0.1f);
    }
}

void Rescue::arrive(Scene& scene, const Shot& shot)
{
    Fx& fx = scene.fx;
    BossLogic& logic = scene.boss.rules();
    if (shot.show) {
        fx.firework(shot.at, m_rng.uniform() < 0.5f ? kGold : kRed);
        return;
    }
    const bool there = logic.up();
    if (!there) { // it has dived away: the sea gets it
        fx.splash({shot.at.x, 0.0f, shot.at.z}, 3.0f);
        fx.soundAt(Sound::Splash, shot.at);
        return;
    }
    switch (shot.from) {
    case RideId::Rockets:
    case RideId::PirateShip:
        scene.boss.blast(scene.context, shot.at, kDamage * scene.boss.fullHealth());
        fx.shake(0.22f);
        logic.daze(shot.last ? kOpenFor : 1.0f);
        if (shot.last) {
            fx.hitStop(0.07f);
            fx.impact(0.08f);
            fx.word(shot.from == RideId::Rockets ? "KA-BOOM!" : "CRUNCH!", headOf(scene.boss) + glm::vec3(0.0f, 12.0f, 0.0f), hud::kRed, 1.3f);
        }
        break;
    case RideId::GhostHouse:
    case RideId::InkCircle:
        if (shot.last && logic.daze(kTied, true)) {
            m_tiedFor = kTied;
            m_tiedAge = 0.0f;
            m_tiedBy = shot.from;
            fx.shake(0.4f);
            fx.word(shot.from == RideId::GhostHouse ? "EEEK!" : "TIED UP!", headOf(scene.boss) + glm::vec3(0.0f, 12.0f, 0.0f), hud::kViolet, 1.2f);
            fx.soundAt(Sound::MonsterHurt, shot.at);
        }
        if (shot.from == RideId::InkCircle)
            fx.shatter(shot.at, 4.0f, 40, kViolet);
        break;
    default:
        break;
    }
}

void Rescue::updateShots(Scene& scene, float dt)
{
    const glm::vec3 head = headOf(scene.boss);
    std::vector<Shot> there;
    for (Shot& shot : m_shots) {
        const float before = shot.age;
        shot.age += dt;
        const float t = (shot.age - shot.wait) / shot.flight;
        if (t <= 0.0f)
            continue;
        if (before <= shot.wait) {
            scene.fx.puff(shot.start, glm::vec3(0.0f, 4.0f, 0.0f), 2.2f);
            if (shot.from != RideId::GhostHouse)
                scene.fx.soundAt(shot.from == RideId::Rockets ? Sound::Whistle : Sound::Explosion, shot.start, 0.5f);
        }
        const float k = std::min(t, 1.0f);
        const float eased = shot.from == RideId::Rockets ? 0.6f * k + 0.4f * k * k : k;
        const glm::vec3 last = shot.at;
        shot.at = glm::mix(shot.start, head + shot.off, eased) + 4.0f * eased * (1.0f - eased) * shot.bend;
        shot.at.y = std::max(shot.at.y, 2.0f);
        if (glm::distance(last, shot.at) > 1e-3f)
            shot.way = shot.at - last;
        if (scene.context.tick) {
            if (shot.from == RideId::Rockets || shot.show)
                scene.fx.trail(shot.at - 2.0f * glm::normalize(shot.way), 1.3f);
            else if (shot.from == RideId::InkCircle)
                scene.fx.shatter(shot.at, 1.2f, 2, kViolet);
            else if (shot.from == RideId::PirateShip)
                scene.fx.puff(shot.at, glm::vec3(0.0f), 0.8f);
        }
        if (t >= 1.0f)
            there.push_back(shot);
    }
    m_shots.erase(std::remove_if(m_shots.begin(), m_shots.end(), [](const Shot& s) { return s.age >= s.wait + s.flight; }), m_shots.end());
    for (const Shot& shot : there)
        arrive(scene, shot);
}

void Rescue::updateGondolas(Scene& scene, float dt)
{
    if (m_gondolas.empty())
        return;
    const World& world = scene.context.world;
    BossLogic& logic = scene.boss.rules();
    const glm::vec3 middle = world.train.carPose(world.track, 1).center;
    for (Gondola& g : m_gondolas) {
        g.turn += 1.5f * dt;
        if (g.leaps)
            continue;
        const glm::vec3 goal = middle + glm::vec3(kOrbit * std::cos(g.turn), 7.0f + 1.5f * std::sin(2.0f * g.turn), kOrbit * std::sin(g.turn));
        const glm::vec3 way = goal - g.at;
        g.at += way * std::min(std::max(3.5f * dt, 90.0f * dt / std::max(glm::length(way), 1.0f)), 1.0f);
        for (const TrainCarPose& car : scene.rules.cars()) { // over the train, not through it
            const glm::vec3 local = glm::transpose(glm::mat3(car.body)) * (g.at - glm::vec3(car.body[3]));
            if (std::abs(local.x) < 6.5f && std::abs(local.z) < 8.5f && local.y > -3.0f && local.y < 13.0f)
                g.at += (13.0f - local.y) * glm::vec3(car.body[1]);
        }
    }
    for (const InkBombs::Bomb& bomb : logic.bombs().flying()) {
        const glm::vec3 p = bomb.motion.position;
        if (!bomb.target.onTrack || bomb.motion.velocity.y > 0.0f)
            continue;
        const bool close = std::any_of(scene.rules.cars().begin(), scene.rules.cars().end(), [&p](const TrainCarPose& car) { return glm::distance(car.center, p) < kCatchReach; });
        const bool taken = std::any_of(m_gondolas.begin(), m_gondolas.end(), [](const Gondola& g) { return g.leaps; });
        if (!close || taken)
            continue;
        const auto nearest = std::min_element(m_gondolas.begin(), m_gondolas.end(), [&p](const Gondola& a, const Gondola& b) { return glm::distance(a.at, p) < glm::distance(b.at, p); });
        nearest->leaps = true;
        nearest->from = nearest->at;
    }
    for (size_t i = 0; i < m_gondolas.size(); ++i) {
        Gondola& g = m_gondolas[i];
        if (!g.leaps)
            continue;
        const std::vector<InkBombs::Bomb>& bombs = logic.bombs().flying();
        const auto bomb = std::min_element(bombs.begin(), bombs.end(), [&g](const InkBombs::Bomb& a, const InkBombs::Bomb& b) { return glm::distance(a.motion.position, g.from) < glm::distance(b.motion.position, g.from); });
        if (bomb == bombs.end()) { // shot meanwhile
            g.leaps = false;
            g.leap = 0.0f;
            continue;
        }
        g.leap = std::min(g.leap + 9.0f * dt, 1.0f);
        const glm::vec3 p = bomb->motion.position;
        g.at = glm::mix(g.from, p, g.leap);
        if (g.leap < 1.0f)
            continue;
        logic.shootDown(p);
        scene.fx.explosion(p, 2.2f);
        scene.fx.shatter(p, 2.0f, 40, kTeal);
        scene.fx.word("CLANG!", p, hud::kTeal, 0.9f);
        scene.fx.soundAt(Sound::WeakHit, p);
        scene.fx.soundAt(Sound::Explosion, p, 0.5f);
        m_gondolas.erase(m_gondolas.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    }
}

void Rescue::salute(Scene& scene, float time, float dt)
{
    m_time += dt;
    m_called = false;
    const int due = static_cast<int>(time / 0.42f);
    if (due > m_saluted && time < 3.6f && !m_order.empty()) {
        m_saluted = due;
        launch(m_order[static_cast<size_t>(due) % m_order.size()], 2, true, headOf(scene.boss) + glm::vec3(0.0f, 10.0f, 0.0f));
    }
    for (Shot& shot : m_shots)
        shot.show = true;
    updateShots(scene, dt);
    updateGondolas(scene, dt);
    m_dashLeft = 0.0f;
    m_tiedFor = std::max(m_tiedFor - dt, 0.0f);
}

void Rescue::addProps(World& world, const BossFight& boss) const
{
    for (const Shot& shot : m_shots) {
        if (shot.age <= shot.wait)
            continue;
        const glm::mat4 m = facing(shot.at, shot.way);
        if (shot.from == RideId::GhostHouse)
            world.props.push_back(meshProp(ghostMesh(), glm::scale(facing(shot.at, {shot.way.x, 0.0f, shot.way.z + 1e-3f}), glm::vec3(1.6f))));
        else if (shot.from == RideId::InkCircle && !shot.show)
            world.props.push_back(meshProp(ropeMesh(), glm::scale(glm::rotate(m, 1.2f, glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(5.0f, 6.0f, 5.0f))));
        else if (shot.from == RideId::PirateShip)
            world.props.push_back(meshProp(ballMesh(), m));
        else
            world.props.push_back(meshProp(rocketMesh(), glm::scale(m, glm::vec3(1.35f))));
    }
    for (const Gondola& g : m_gondolas)
        world.props.push_back(meshProp(gondolaMesh(), glm::rotate(glm::translate(glm::mat4(1.0f), g.at), g.turn, glm::vec3(0.0f, 1.0f, 0.0f))));
    if (m_dashLeft > 0.0f) { // carts of the coaster pull the train
        const float in = 1.0f - smooth(std::min(m_dashAge / 0.5f, 1.0f)) + smooth(std::max(0.5f - m_dashLeft, 0.0f) / 0.5f);
        for (int i = 0; i < 2; ++i) {
            const Frame frame = world.track.frameAt(world.train.position() + 8.2f + 6.8f * static_cast<float>(i));
            glm::mat4 m = frame.matrix();
            m[3] += glm::vec4(26.0f * in * frame.up, 0.0f);
            world.props.push_back(meshProp(cartMesh(), glm::scale(m, glm::vec3(std::max(1.0f - in, 0.05f)))));
        }
    }
    if (m_tiedFor <= 0.0f)
        return;
    const glm::mat4 head = boss.logic().headTransform();
    if (m_tiedBy == RideId::InkCircle) {
        const float tight = 1.0f + 1.4f * (1.0f - smooth(std::min(m_tiedAge / 0.35f, 1.0f)));
        const float size = std::min(m_tiedFor / 0.3f, 1.0f) * tight;
        for (int i = 0; i < 3; ++i) { // around the neck, below the jaw
            const glm::mat4 ring = glm::translate(head, glm::vec3(0.0f, 2.0f + 3.4f * static_cast<float>(i), -4.5f));
            world.props.push_back(meshProp(ropeMesh(), glm::scale(ring, glm::vec3(10.5f, 11.0f, 12.0f) * size)));
        }
        return;
    }
    for (int i = 0; i < 5; ++i) { // dance around its head
        const float a = kTwoPi * static_cast<float>(i) / 5.0f + 2.4f * m_time;
        const glm::vec3 local(19.0f * std::cos(a), 31.0f + 2.5f * std::sin(3.0f * a), 21.0f * std::sin(a) + 2.0f);
        const glm::vec3 at(head * glm::vec4(local, 1.0f));
        world.props.push_back(meshProp(ghostMesh(), glm::scale(facing(at, glm::vec3(at.x - head[3].x, 0.0f, at.z - head[3].z)), glm::vec3(1.6f * std::min(m_tiedFor / 0.3f, 1.0f)))));
    }
}

} // namespace park
