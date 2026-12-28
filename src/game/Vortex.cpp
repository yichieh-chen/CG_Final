#include "game/Vortex.h"

#include "game/Turret.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {

constexpr float kStirred = 0.22f; // strength when it begins to open
constexpr float kLean = 0.30f;       // radians; it also turns the gun down towards the heart
constexpr float kCatchFrom = 40.0f;  // the pull begins that far before the train is stuck
constexpr float kLetGo = 45.0f;      // behind that place it ends
constexpr float kTearSpeed = 20.0f;  // extra speed that is too much for the pull: that of a dash
constexpr float kTearTime = 0.3f;
constexpr float kLowestHeart = 3.0f; // above the sea
constexpr float kHighestHeart = 12.0f;
constexpr float kDeep = -9.0f;       // where the heart comes from

glm::vec2 flat(const glm::vec3& v)
{
    return {v.x, v.z};
}

float smooth(float x)
{
    return glm::smoothstep(0.0f, 1.0f, x);
}

float approach(float value, float target, float step)
{
    return value + glm::clamp(target - value, -step, step);
}

// The coast reaches further out than the radius of an island in some directions.
bool openWater(const World& world, const glm::vec2& p)
{
    constexpr float kArea = 180.0f; // ripples end a little further out
    return std::max(std::abs(p.x), std::abs(p.y)) < kArea &&
           std::none_of(world.sites.begin(), world.sites.end(), [&](const IslandSite& site) {
               return glm::distance(p, flat(site.position)) < 1.3f * site.params.radius + Vortex::kRadius;
           }) &&
           std::none_of(world.buildings.begin(), world.buildings.end(), [&p](const Building& b) { return glm::distance(p, b.at) < b.reach + Vortex::kRadius; });
}

// No hill in between, and the gun not in a tunnel.
bool inSight(const World& world, const glm::vec3& gun, const glm::vec3& heart)
{
    const glm::vec2 line = flat(heart) - flat(gun);
    return std::none_of(world.sites.begin(), world.sites.end(), [&](const IslandSite& site) {
        const float t = glm::clamp(glm::dot(flat(site.position) - flat(gun), line) / std::max(glm::dot(line, line), 1.0f), 0.0f, 1.0f);
        return glm::distance(flat(gun) + t * line, flat(site.position)) < site.params.radius && glm::mix(gun.y, heart.y, t) < site.params.height + 4.0f;
    });
}

float angleBetween(const glm::vec2& a, const glm::vec2& b)
{
    return std::acos(glm::clamp(glm::dot(a, b) / std::max(glm::length(a) * glm::length(b), 1e-3f), -1.0f, 1.0f));
}

glm::mat4 gunCar(const World& world, Train train, float distance, float lean)
{
    train.nudge(world.track, distance);
    train.lean = lean;
    return train.carPose(world.track, train.carCount() - 1).body;
}

bool inReach(const glm::mat4& car, const glm::vec3& heart)
{
    const std::optional<ballistics::Solution> shot = ballistics::solve(Turret::pivot(car), heart);
    return shot && Turret::clearsRoof(car, shot->direction, -0.03f); // with a little to spare
}

} // namespace

std::optional<Vortex::Place> Vortex::findPlace(const World& world, const glm::vec3& boss, float delay)
{
    const Track& track = world.track;
    const Train& train = world.train;
    const float way = delay * train.speed();
    const glm::mat4 carNow = gunCar(world, train, 0.0f, 0.0f);
    const glm::mat4 carThen = gunCar(world, train, way, 0.0f); // when it opens
    std::vector<glm::vec2> low; // stretches of the track that the spray would reach
    for (float s = 0.0f; s < track.length(); s += 4.0f) {
        const glm::vec3 p = track.frameAt(s).position;
        if (p.y < 14.0f)
            low.push_back(flat(p));
    }

    std::optional<Place> best;
    float lowest = std::numeric_limits<float>::max();
    // How far the engine still has to go when the whirlpool has opened. The best ones come first, which saves
    // most of the work: whatever cannot be better than the best place so far is left out.
    for (const float ahead : {33.0f, 40.0f, 26.0f, 47.0f, 54.0f, 61.0f, 68.0f, 75.0f}) {
        const float hold = train.position() + way + ahead;
        for (const float side : {-1.0f, 1.0f}) {
            std::vector<glm::mat4> cars; // the one with the gun while the train creeps forwards
            for (const float along : {20.0f, 10.0f, 30.0f, 0.0f, 40.0f}) { // from the engine to the middle of the whirlpool
                const Frame frame = track.frameAt(hold + along);
                const glm::vec2 right(frame.right.x, frame.right.z);
                if (glm::length(right) < 0.6f)
                    continue;
                for (float beside = 27.0f; beside <= 57.0f; beside += 5.0f) {
                    float cost = 0.6f * (beside - 27.0f) + 0.2f * std::abs(ahead - 33.0f);
                    const glm::vec2 center = flat(frame.position) + side * beside * glm::normalize(right);
                    if (cost >= lowest || !openWater(world, center))
                        continue;
                    if (cars.empty()) {
                        for (const float crept : {-22.0f, -12.0f, 0.0f}) // the pull stops it a little sooner
                            cars.push_back(gunCar(world, train, way + ahead + crept, side * kLean));
                    }
                    const auto aside = [&](const glm::mat4& car) { return angleBetween(center - flat(Turret::pivot(car)), flat(glm::vec3(car[2]))); };
                    const glm::vec2 gun = flat(Turret::pivot(cars[1]));
                    cost += 30.0f * std::max(aside(cars[1]) - 0.8f, 0.0f) + 40.0f * std::max(aside(carThen) - 0.9f, 0.0f)
                          + 15.0f * std::max(aside(carNow) - 0.9f, 0.0f) + 12.0f * std::max(angleBetween(center - gun, flat(boss) - gun) - 0.6f, 0.0f)
                          + 2.0f * std::max(48.0f - glm::distance(center, flat(boss)), 0.0f);
                    for (const glm::vec2& p : low)
                        cost += glm::distance(p, center) < kRadius + 6.0f ? 8.0f : 0.0f;
                    // The heart is as low as the gun allows.
                    glm::vec3 heart(center.x, kLowestHeart, center.y);
                    while (heart.y <= kHighestHeart && cost < lowest && !(inReach(cars[0], heart) && inReach(cars[1], heart))) {
                        heart.y += 1.5f;
                        cost += 2.2f;
                    }
                    if (heart.y > kHighestHeart || cost >= lowest
                        || !std::all_of(cars.begin(), cars.end(), [&](const glm::mat4& car) { return inSight(world, Turret::pivot(car), heart); }))
                        continue;
                    cost += (inReach(cars[2], heart) ? 0.0f : 8.0f) + (inSight(world, Turret::pivot(carThen), heart) ? 0.0f : 10.0f);
                    if (cost < lowest) {
                        lowest = cost;
                        best = Place{center, heart.y, hold, side};
                    }
                }
            }
        }
    }
    return best;
}

void Vortex::enter(Stage stage)
{
    m_stage = stage;
    m_age = 0.0f;
}

void Vortex::stir(const Place& place, int heartHealth)
{
    *this = Vortex();
    m_place = place;
    m_fullHealth = m_health = std::max(heartHealth, 1);
    enter(Stage::Stirring);
}

void Vortex::close()
{
    if (m_stage == Stage::Gone || m_stage == Stage::Closing)
        return;
    m_closeFrom = m_strength;
    enter(Stage::Closing);
}

void Vortex::stop(World& world)
{
    world.train.lean = 0.0f;
    *this = Vortex();
}

glm::vec3 Vortex::heart() const
{
    const float risen = m_stage == Stage::Stirring ? 0.0f : smooth(m_strength);
    return {m_place.center.x, glm::mix(kDeep, m_place.height + 0.5f * std::sin(2.3f * m_turn), risen), m_place.center.y};
}

float Vortex::creep() const
{
    return 1.0f - kMostHeld * m_grip;
}

Vortex::Events Vortex::update(World& world, float covered, float dt)
{
    if (m_stage == Stage::Gone)
        return {};
    Events events = advance(dt);
    if (m_stage == Stage::Gone)
        world.train.lean = 0.0f;
    else
        pull(world, covered, dt, events);
    return events;
}

Vortex::Events Vortex::advance(float dt)
{
    Events events;
    if (m_stage == Stage::Gone)
        return events;
    m_age += dt;
    m_flash = std::max(m_flash - 7.0f * dt, 0.0f);
    m_turn += (0.7f + 1.1f * m_strength) * dt;
    switch (m_stage) {
    case Stage::Stirring:
        m_strength = kStirred * smooth(m_age / kStirTime);
        if (m_age >= kStirTime) {
            enter(Stage::Open);
            events.opened = true;
        }
        break;
    case Stage::Open:
        m_strength = glm::mix(kStirred, 1.0f, smooth(m_age / kOpenTime));
        if (m_health <= 0 || m_lost || m_age >= kLongest) {
            close();
            events.closing = true;
        }
        break;
    case Stage::Closing:
        m_strength = m_closeFrom * (1.0f - smooth(m_age / kCloseTime));
        if (m_age >= kCloseTime)
            *this = Vortex();
        break;
    case Stage::Gone: break;
    }
    return events;
}

// It grows on the last stretch before the place where the train is stuck.
void Vortex::pull(World& world, float covered, float dt, Events& events)
{
    Train& train = world.train;
    const float left = std::remainder(m_place.holdAt - train.position(), world.track.length());
    const float near = left > 0.0f ? 1.0f - glm::smoothstep(6.0f, kCatchFrom, left) : 1.0f - glm::smoothstep(0.6f * kLetGo, kLetGo, -left);
    const bool pulls = m_stage == Stage::Open && !m_lost && m_health > 0;
    m_grip = approach(m_grip, pulls ? near * m_strength : 0.0f, (pulls ? 1.6f : 4.0f) * dt);
    if (pulls && m_grip > 0.35f) {
        events.caught = !m_caught;
        m_caught = true;
        m_heldFor += dt;
        m_pulling = train.boost > kTearSpeed ? m_pulling + dt : 0.0f;
        if (m_pulling > kTearTime) {
            m_lost = true;
            events.torn = true;
        }
    }
    if (m_grip > 0.0f)
        train.nudge(world.track, (creep() - 1.0f) * covered);
    const float shake = 0.10f * std::sin(23.0f * m_turn) + 0.06f * std::sin(9.0f * m_turn);
    train.lean = m_place.side * kLean * m_grip * (1.0f + shake);
}

Vortex::Hit Vortex::hit(const glm::vec3& position, float radius)
{
    if (!beating() || m_strength < 0.3f || glm::distance(position, heart()) > kHitRadius + radius)
        return Hit::Miss;
    m_flash = 1.0f;
    return --m_health > 0 ? Hit::Heart : Hit::Burst;
}
