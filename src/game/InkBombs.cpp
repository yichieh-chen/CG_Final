#include "game/InkBombs.h"

#include "render/RenderTypes.h"

#include <cstddef>

namespace {

constexpr float kGravity = 20.0f; // for high arcs: 18 to 27 units above the straight line
constexpr float kShortestFlight = 2.7f;
constexpr float kFlightStep = 0.12f; // each one of a salvo flies a little longer than the one before
constexpr float kCarReach = 3.0f + InkBombs::kRadius;
constexpr float kNearRing = 6.0f; // only there a bomb can hit: the ring does not lie

constexpr size_t kPairs = InkBombs::kSalvo / 2; // one for a car and one for the sea beside it
// In this order there is time both to fall behind all of them and to dash past them.
constexpr std::array<int, kPairs> kCars{1, 2, 0};
// To the side of the car and along the track.
constexpr std::array<glm::vec2, kPairs> kBesideCar{{{15.0f, 8.0f}, {24.0f, 30.0f}, {14.0f, 18.0f}}};

constexpr float flightTime(int number)
{
    return kShortestFlight + kFlightStep * static_cast<float>(number);
}

float segmentDistance(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 ab = b - a;
    const float t = glm::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return glm::distance(p, a + t * ab);
}

bool openWater(const World& world, const glm::vec2& p)
{
    return std::none_of(world.sites.begin(), world.sites.end(), [&](const IslandSite& site) {
        return glm::distance(p, glm::vec2(site.position.x, site.position.z)) < site.params.radius;
    });
}

} // namespace

void InkBombs::clear()
{
    m_spat = kSalvo;
    m_bombs.clear();
    m_remains.clear();
    m_events.clear();
}

void InkBombs::aim(const World& world, const glm::vec3& mouth, float pause)
{
    constexpr float kStep = 1.0f / 60.0f;
    Train train = world.train; // drives ahead
    float now = 0.0f;
    for (int number = 0; number < kSalvo; ++number) {
        for (const float landing = pause * static_cast<float>(number) + flightTime(number); now < landing; now += kStep)
            train.update(world.track, kStep);
        const size_t pair = static_cast<size_t>(number) / 2;
        const glm::mat4 car = train.carPose(world.track, kCars[pair] % train.carCount()).body;
        const glm::vec3 rails(car[3]);
        Place& place = m_salvo[static_cast<size_t>(number)];
        if (number % 2 == 0) {
            const glm::vec3 up(car[1]);
            place = {rails + 1.2f * up, up, true};
            continue;
        }
        const auto beside = [&](float side) {
            const glm::vec3 p = rails + side * kBesideCar[pair].x * glm::vec3(car[0]) + kBesideCar[pair].y * glm::vec3(car[2]);
            return glm::vec2(p.x, p.z);
        };
        const float side = glm::dot(glm::vec3(car[0]), mouth - rails) < 0.0f ? -1.0f : 1.0f; // where the player looks
        glm::vec2 p = beside(side);
        if (!openWater(world, p))
            p = beside(-side);
        if (!openWater(world, p))
            p = glm::mix(glm::vec2(rails.x, rails.z), glm::vec2(mouth.x, mouth.z), 0.6f);
        place = {{p.x, kWaterLevel, p.y}, {0.0f, 1.0f, 0.0f}, false};
    }
    m_spat = 0;
}

void InkBombs::spit(const glm::vec3& mouth)
{
    if (toSpit() == 0)
        return;
    throwAt(mouth, m_salvo[static_cast<size_t>(m_spat)], flightTime(m_spat));
    ++m_spat;
}

void InkBombs::throwAt(const glm::vec3& from, const Place& place, float flight)
{
    Bomb bomb;
    bomb.motion.position = from;
    bomb.motion.velocity = (place.position - from) / flight + glm::vec3(0.0f, 0.5f * kGravity * flight, 0.0f);
    bomb.motion.gravity = kGravity;
    bomb.target = place;
    bomb.flight = flight;
    m_bombs.push_back(bomb);
    m_events.push_back({Event::Type::Spat, from});
}

void InkBombs::burst(const Bomb& bomb)
{
    m_remains.push_back({bomb.motion.position, 0.35f * bomb.motion.velocity, false, 0.0f});
}

void InkBombs::burstAll()
{
    for (const Bomb& bomb : m_bombs)
        burst(bomb);
    m_bombs.clear();
}

std::vector<InkBombs::Event> InkBombs::update(const World& world, float dt)
{
    std::vector<Event> events;
    events.swap(m_events);
    for (Remains& r : m_remains)
        r.age += dt;
    m_remains.erase(std::remove_if(m_remains.begin(), m_remains.end(), [](const Remains& r) { return r.age > (r.stain ? kStainTime : kBurstTime); }), m_remains.end());
    if (m_bombs.empty())
        return events;

    std::vector<TrainCarPose> cars;
    for (int car = 0; car < world.train.carCount(); ++car)
        cars.push_back(world.train.carPose(world.track, car));
    for (size_t i = 0; i < m_bombs.size();) {
        Bomb& bomb = m_bombs[i];
        bomb.age += dt;
        bomb.flash = std::max(bomb.flash - 6.0f * dt, 0.0f);
        bomb.motion.position = bomb.motion.at(dt);
        bomb.motion.velocity.y -= bomb.motion.gravity * dt;
        const glm::vec3& p = bomb.motion.position;
        const bool hitsTrain = glm::distance(p, bomb.target.position) < kNearRing && std::any_of(cars.begin(), cars.end(), [&](const TrainCarPose& car) {
            const glm::vec3 half = 4.0f * glm::vec3(car.body[2]);
            return segmentDistance(p, car.center - half, car.center + half) < kCarReach;
        });
        if (!hitsTrain && bomb.age < bomb.flight) {
            ++i;
            continue;
        }
        if (hitsTrain) {
            events.push_back({Event::Type::HitTrain, p});
            burst(bomb);
        } else if (bomb.target.onTrack) {
            events.push_back({Event::Type::HitRails, bomb.target.position});
            burst(bomb);
        } else {
            events.push_back({Event::Type::Splashed, bomb.target.position});
            m_remains.push_back({bomb.target.position, glm::vec3(0.0f), true, 0.0f});
        }
        m_bombs.erase(m_bombs.begin() + static_cast<std::ptrdiff_t>(i));
    }
    return events;
}

InkBombs::Hit InkBombs::hit(const glm::vec3& position, float radius)
{
    for (size_t i = 0; i < m_bombs.size(); ++i) {
        Bomb& bomb = m_bombs[i];
        if (glm::distance(bomb.motion.position, position) > kHitRadius + radius)
            continue;
        bomb.flash = 1.0f;
        if (--bomb.health > 0)
            return Hit::Damaged;
        burst(bomb);
        m_bombs.erase(m_bombs.begin() + static_cast<std::ptrdiff_t>(i));
        return Hit::Burst;
    }
    return Hit::Miss;
}
