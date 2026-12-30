#include "game/InkBombs.h"

#include "render/RenderTypes.h"

#include <cstddef>

namespace {

constexpr float kGravity = 20.0f; // for high arcs: 18 to 27 units above the straight line
constexpr float kShortestFlight = 2.7f;
constexpr float kFlightStep = 0.12f; // each one of a salvo flies a little longer than the one before
constexpr float kCarRadius = 3.0f;
constexpr float kCarReach = 5.0f; // from its axis to a bomb: a little less than what the picture shows

constexpr size_t kPairs = InkBombs::kSalvo / 2; // one for a car and one for the sea beside it
// In this order there is time both to fall behind all of them and to dash past them.
constexpr std::array<int, kPairs> kCars{1, 2, 0};
// To the side of the car and along the track.
constexpr std::array<glm::vec2, kPairs> kBesideCar{{{15.0f, 8.0f}, {24.0f, 30.0f}, {14.0f, 18.0f}}};

constexpr float flightTime(int number)
{
    return kShortestFlight + kFlightStep * static_cast<float>(number);
}

// The nearest point on the axis of a car.
glm::vec3 nearestOn(const TrainCarPose& car, const glm::vec3& p)
{
    const glm::vec3 along(car.body[2]);
    return car.center + glm::clamp(glm::dot(p - car.center, along), -4.0f, 4.0f) * along;
}

// Body and roof as a box; a bomb may brush it without harm.
bool touches(const TrainCarPose& car, const glm::vec3& p)
{
    const glm::vec3 middle(0.0f, 4.5f, 0.0f), half(2.7f, 3.7f, 5.0f);
    const glm::vec3 local = glm::transpose(glm::mat3(car.body)) * (p - glm::vec3(car.body[3])) - middle;
    return glm::length(glm::max(glm::abs(local) - half, glm::vec3(0.0f))) < 0.85f * InkBombs::kRadius;
}

bool openWater(const World& world, const glm::vec2& p)
{
    return std::none_of(world.sites.begin(), world.sites.end(), [&](const IslandSite& site) {
        return glm::distance(p, glm::vec2(site.position.x, site.position.z)) < site.params.radius;
    }) && std::none_of(world.buildings.begin(), world.buildings.end(), [&p](const Building& b) { return glm::distance(p, b.at) < b.reach; });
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
    bomb.health = toughness;
    m_bombs.push_back(bomb);
    m_events.push_back({Event::Type::Spat, from});
}

void InkBombs::leave(Remains::Kind kind, const glm::vec3& position, const glm::vec3& velocity)
{
    Remains remains;
    remains.kind = kind;
    remains.position = position;
    remains.velocity = velocity;
    m_remains.push_back(remains);
}

void InkBombs::burstAll()
{
    for (const Bomb& bomb : m_bombs)
        leave(Remains::Kind::Burst, bomb.motion.position, 0.35f * bomb.motion.velocity);
    m_bombs.clear();
}

std::vector<InkBombs::Event> InkBombs::update(const World& world, float dt)
{
    std::vector<Event> events;
    events.swap(m_events);
    if (m_bombs.empty() && m_remains.empty())
        return events;

    std::vector<TrainCarPose> cars;
    for (int car = 0; car < world.train.carCount(); ++car)
        cars.push_back(world.train.carPose(world.track, car));
    for (Remains& r : m_remains) {
        r.age += dt;
        if (r.kind == Remains::Kind::Splat && r.car < world.train.carCount())
            r.position = glm::vec3(cars[static_cast<size_t>(r.car)].body * glm::vec4(r.onCar, 1.0f));
    }
    m_remains.erase(std::remove_if(m_remains.begin(), m_remains.end(), [](const Remains& r) { return r.age > r.life(); }), m_remains.end());

    for (size_t i = 0; i < m_bombs.size();) {
        Bomb& bomb = m_bombs[i];
        bomb.age += dt;
        bomb.flash = std::max(bomb.flash - 6.0f * dt, 0.0f);
        bomb.motion.position = bomb.motion.at(dt);
        bomb.motion.velocity.y -= bomb.motion.gravity * dt;
        const glm::vec3& p = bomb.motion.position;
        const glm::vec3& target = bomb.target.position;
        const auto hit = std::find_if(cars.begin(), cars.end(), [&](const TrainCarPose& car) {
            return glm::distance(p, target) < kRingRadius && (exact ? touches(car, p) : glm::distance(p, nearestOn(car, p)) < kCarReach);
        });
        if (hit == cars.end() && bomb.age < bomb.flight) {
            ++i;
            continue;
        }
        if (hit != cars.end()) {
            events.push_back({Event::Type::HitTrain, p});
            leave(Remains::Kind::Burst, p);
            const glm::vec3 axis = nearestOn(*hit, p);
            leave(Remains::Kind::Splat, axis + kCarRadius * glm::normalize(p - axis + glm::vec3(0.0f, 0.01f, 0.0f)));
            m_remains.back().car = static_cast<int>(hit - cars.begin());
            m_remains.back().onCar = glm::vec3(glm::inverse(hit->body) * glm::vec4(m_remains.back().position, 1.0f));
        } else {
            events.push_back({bomb.target.onTrack ? Event::Type::HitRails : Event::Type::Splashed, target});
            leave(bomb.target.onTrack ? Remains::Kind::Burst : Remains::Kind::Stain, target);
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
        leave(Remains::Kind::Burst, bomb.motion.position, 0.35f * bomb.motion.velocity);
        m_bombs.erase(m_bombs.begin() + static_cast<std::ptrdiff_t>(i));
        return Hit::Burst;
    }
    return Hit::Miss;
}
