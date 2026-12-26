#include "game/InkBombs.h"

#include "render/RenderTypes.h"

#include <array>
#include <cstddef>

namespace {

constexpr float kGravity = 24.0f; // for high arcs: about 25 units above the straight line
constexpr float kShortestFlight = 2.7f;
constexpr float kFlightStep = 0.12f; // each one of a salvo flies a little longer than the one before
constexpr float kCarPitch = Train::kCarLength + Train::kCarGap;
constexpr float kCarReach = 3.0f + InkBombs::kRadius;

// To one side of the track and along it.
constexpr std::array<glm::vec2, InkBombs::kSalvo / 2> kBesideTrack{{{15.0f, -4.0f}, {24.0f, 12.0f}, {14.0f, 20.0f}}};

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
    m_bombs.clear();
    m_remains.clear();
    m_events.clear();
}

void InkBombs::throwAt(const glm::vec3& from, const glm::vec3& target, const glm::vec3& up, bool onTrack, float flight)
{
    Bomb bomb;
    bomb.motion.position = from;
    bomb.motion.velocity = (target - from) / flight + glm::vec3(0.0f, 0.5f * kGravity * flight, 0.0f);
    bomb.motion.gravity = kGravity;
    bomb.target = target;
    bomb.up = up;
    bomb.onTrack = onTrack;
    bomb.flight = flight;
    m_bombs.push_back(bomb);
    m_events.push_back({Event::Type::Spat, from});
}

void InkBombs::spit(const World& world, const glm::vec3& mouth, int number, float trainSpeed)
{
    const float flight = kShortestFlight + kFlightStep * static_cast<float>(number);
    const int pair = number / 2;
    // The front cars: braking hard at once keeps the train behind the rings, a dash carries it past them.
    const float s = world.train.position() - 3.0f - static_cast<float>(pair % world.train.carCount()) * kCarPitch + trainSpeed * flight;
    if (number % 2 == 0) {
        const Frame frame = world.track.frameAt(s);
        throwAt(mouth, frame.position + 1.2f * frame.up, frame.up, true, flight);
        return;
    }
    const glm::vec2 place = kBesideTrack[static_cast<size_t>(pair) % kBesideTrack.size()];
    const Frame frame = world.track.frameAt(s + place.y);
    const glm::vec2 rails(frame.position.x, frame.position.z);
    glm::vec2 side(frame.tangent.z, -frame.tangent.x);
    side = glm::length(side) > 0.1f ? glm::normalize(side) : glm::vec2(1.0f, 0.0f);
    if (glm::dot(side, glm::vec2(mouth.x, mouth.z) - rails) < 0.0f)
        side = -side; // between the boss and the train, where the player looks
    glm::vec2 p = rails + place.x * side;
    if (!openWater(world, p))
        p = rails - place.x * side;
    if (!openWater(world, p))
        p = glm::mix(rails, glm::vec2(mouth.x, mouth.z), 0.6f);
    throwAt(mouth, {p.x, kWaterLevel, p.y}, {0.0f, 1.0f, 0.0f}, false, flight);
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
        const bool hitsTrain = std::any_of(cars.begin(), cars.end(), [&](const TrainCarPose& car) {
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
        } else if (bomb.onTrack) {
            events.push_back({Event::Type::HitRails, bomb.target});
            burst(bomb);
        } else {
            events.push_back({Event::Type::Splashed, bomb.target});
            m_remains.push_back({bomb.target, glm::vec3(0.0f), true, 0.0f});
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
