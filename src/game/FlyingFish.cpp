#include "game/FlyingFish.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kLeapTime = 1.5f;
constexpr float kLeapLength = 32.0f;
constexpr float kLeapSpeed = kLeapLength / kLeapTime;
constexpr float kLeapDelay = 0.2f;     // between one fish and the next
constexpr float kFileSpacing = 4.5f;   // each leaves the water this far behind the one before
constexpr float kFileWidth = 3.5f;     // to either side
constexpr float kToMiddle = 4.0f;      // from the start of a row to the middle of what is in the air during it
constexpr float kSwimTime = 1.7f;
constexpr float kSwimDepth = 1.9f;
constexpr float kApproachTime = 2.4f;
constexpr float kApproachDepth = 9.0f; // too deep to be seen
constexpr float kAttackDelay = 0.24f;
constexpr float kAttackGravity = 16.0f;
constexpr float kAttackReach = 95.0f;
constexpr float kPatience = 6.0f;      // seconds without a good place before they leave
constexpr float kArea = 185.0f;        // that has ripples

using Fish = FishSchool::Fish;

glm::vec2 flat(const glm::vec3& v)
{
    return {v.x, v.z};
}

glm::vec3 level(const glm::vec2& v, float y)
{
    return {v.x, y, v.y};
}

glm::vec2 heading(float yaw)
{
    return {std::sin(yaw), std::cos(yaw)};
}

// Seen from high above, a leap must be higher to look as high.
float leapHeight(float gunHeight)
{
    return 9.0f + 0.15f * std::max(gunHeight - 18.0f, 0.0f);
}

bool openWater(const Terrain& terrain, const glm::vec2& p)
{
    return std::max(std::abs(p.x), std::abs(p.y)) < kArea && terrain.height(p.x, p.y) < -3.0f;
}

// As it will be if it keeps its speed.
Train trainIn(const World& world, float seconds)
{
    Train train = world.train;
    train.nudge(world.track, seconds * train.speed());
    return train;
}

struct Glimpse {
    glm::mat4 car{1.0f};
    glm::vec3 gun{0.0f};

    bool sees(const glm::vec3& p, const Terrain& terrain) const
    {
        return Turret::clearsRoof(car, glm::normalize(p - gun)) && terrain.clearLine(gun, p);
    }
};

Glimpse gunIn(const World& world, float seconds)
{
    const Train train = trainIn(world, seconds);
    const glm::mat4 car = train.carPose(world.track, train.carCount() - 1).body;
    return {car, Turret::pivot(car)};
}

} // namespace

glm::vec2 FishSchool::Way::at(float t) const
{
    const float b = std::clamp(t / time, 0.0f, 1.0f), a = 1.0f - b;
    return a * a * (1.0f + 2.0f * b) * from + b * b * (1.0f + 2.0f * a) * to + a * b * time * (a * leave - b * arrive);
}

FishSchool::FishSchool(std::uint32_t seed, int rows) : m_rng(seed), m_rows(rows), m_giveUpAt(kPatience)
{
}

bool FishSchool::over() const
{
    return std::none_of(m_fish.begin(), m_fish.end(), [](const Fish& fish) { return fish.active(); });
}

glm::vec3 FishSchool::stage() const
{
    return level(m_way.to + kToMiddle * glm::normalize(m_way.arrive), 4.0f);
}

void FishSchool::remove(size_t index, bool shot)
{
    m_fish[index].state = shot ? Fish::State::Shot : Fish::State::Gone;
    m_shot += shot ? 1 : 0;
}

void FishSchool::step(const World& world, const WaterSettings& water, const Terrain& terrain, float dt)
{
    using State = Fish::State;
    m_splashes.clear();
    m_age += dt;
    if (m_age >= m_planAt && m_row <= m_rows)
        planRow(world, terrain);
    for (size_t i = 0; i < m_fish.size(); ++i) {
        Fish& fish = m_fish[i];
        fish.timer += dt;
        if (fish.state == State::Hidden && m_age > m_giveUpAt) {
            fish.state = State::Gone;
        } else if (fish.state == State::Swimming) {
            if (m_age < fish.leapAt)
                swim(fish, world, water, dt);
            else
                leaveWater(fish, i, world);
        } else if (fish.inAir()) {
            fish.motion.advance(dt);
            const glm::vec3 p = fish.motion.position;
            if (fish.motion.velocity.y > 0.0f || p.y > kWaterLevel + sineWaveHeight(water, flat(p), world.time))
                continue;
            m_splashes.push_back({fish.motion, false});
            const bool again = fish.state == State::Leaping && fish.leapAt > m_age;
            fish.state = fish.state == State::Attacking ? State::Gone : again ? State::Swimming : State::Hidden;
            fish.timer = 0.0f;
            fish.depth = 0.0f;
            fish.way.from = flat(p);
            fish.way.leave = flat(fish.motion.velocity);
            fish.way.time = fish.leapAt - m_age;
        }
    }
}

void FishSchool::swim(Fish& fish, const World& world, const WaterSettings& water, float dt)
{
    const glm::vec2 p = fish.way.at(fish.timer);
    // Down after a dive or up from the deep, and up again just before the leap.
    const float settle = std::exp(-(fish.depth > kSwimDepth ? 2.5f : 9.0f) * fish.timer);
    const float rise = 1.0f - std::exp(-9.0f * (fish.leapAt - m_age));
    const float depth = glm::mix(kSwimDepth, fish.depth, settle) * rise;
    const glm::vec3 position = level(p, kWaterLevel + sineWaveHeight(water, p, world.time) - depth);
    fish.motion = {position, (position - fish.motion.position) / dt, 0.0f};
}

void FishSchool::leaveWater(Fish& fish, size_t index, const World& world)
{
    fish.state = attacking() ? Fish::State::Attacking : Fish::State::Leaping;
    fish.timer = 0.0f;
    fish.motion = fish.leap;
    if (attacking()) {
        // At one of the cars near the gun, where it will be if the train keeps its speed: a dash or the brakes dodge it.
        const int last = world.train.carCount() - 1;
        const int car = last - static_cast<int>(index) % std::min(last + 1, 3);
        const glm::vec3 from = fish.leap.position;
        const float far = glm::distance(from, trainIn(world, 1.8f).carPose(world.track, car).center);
        const float time = glm::clamp(far / 30.0f, 1.4f, 2.6f);
        fish.motion = ballistics::toss(from, trainIn(world, time).carPose(world.track, car).center, time, kAttackGravity);
        if (far > kAttackReach) {
            fish.state = Fish::State::Gone;
            return;
        }
    }
    m_splashes.push_back({fish.motion, true});
}

// The way of the leader to the start of the next row, in the given time: the best of many places around
// the gun as it will be while the fish are in the air.
std::optional<FishSchool::Way> FishSchool::findWay(const World& world, const Terrain& terrain, float in, bool hidden)
{
    constexpr size_t kTries = 160;
    constexpr float kFastest = 55.0f;
    constexpr float kOutOfSight = 2.0f; // cost of a moment in which the gun cannot reach them
    const std::array<Glimpse, 3> glimpses{{gunIn(world, in + 0.3f), gunIn(world, in + 1.2f), gunIn(world, in + 2.1f)}};
    const Glimpse& middle = glimpses[1];
    const float ahead = std::atan2(middle.car[2].x, middle.car[2].z);
    const float wanted = m_row == m_rows ? 40.0f : 65.0f - 20.0f * static_cast<float>(m_row) / static_cast<float>(std::max(m_rows - 1, 1));
    const float targetHeight = 0.6f * leapHeight(middle.gun.y);

    struct Try {
        Way way;
        float cost = 0.0f;
    };
    std::vector<Try> tries(kTries);
    for (Try& attempt : tries) {
        const float angle = m_rng.range(0.25f, 1.6f) * (m_rng.uniform() < 0.5f ? -1.0f : 1.0f);
        const float distance = m_rng.range(28.0f, 120.0f);
        const glm::vec2 sight = heading(ahead + angle);
        const glm::vec2 direction = heading(ahead + m_rng.range(-0.9f, 0.9f));
        Way& way = attempt.way;
        way.to = flat(middle.gun) + distance * sight - kToMiddle * direction;
        way.arrive = kLeapSpeed * direction;
        way.from = hidden ? way.to - 52.0f * direction + 16.0f * sight : m_way.to + kLeapTime * m_way.arrive;
        way.leave = hidden ? way.arrive : m_way.arrive;
        way.time = in;
        const float fromBehind = glm::dot(direction, sight); // a leap is seen best from the side
        const float speed = glm::distance(way.from, way.to) / in;
        attempt.cost = std::abs(distance - wanted) / 8.0f + 3.0f * std::max(std::abs(angle) - 1.1f, 0.0f) + 5.0f * fromBehind * fromBehind
            + (speed > kFastest ? 1000.0f : std::max(speed - 30.0f, 0.0f) / 5.0f);
    }
    std::sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.cost < b.cost; });

    std::optional<Way> best;
    float bestCost = 1000.0f;
    for (const Try& attempt : tries) {
        if (attempt.cost >= bestCost)
            break;
        const Way& way = attempt.way;
        const glm::vec2 direction = way.arrive / kLeapSpeed;
        bool open = true;
        for (float x = -24.0f; open && x < 38.0f; x += 10.0f)
            open = openWater(terrain, way.to + x * direction);
        for (float t = 0.0f; open && t < 0.9f * in; t += 0.15f * in)
            open = openWater(terrain, way.at(t));
        const glm::vec3 target = level(way.to + kToMiddle * direction, targetHeight);
        if (!open || !middle.sees(target, terrain))
            continue;
        float cost = attempt.cost;
        for (const Glimpse& glimpse : glimpses)
            cost += glimpse.sees(target, terrain) ? 0.0f : kOutOfSight;
        if (cost < bestCost) {
            bestCost = cost;
            best = way;
        }
    }
    return best;
}

void FishSchool::planRow(const World& world, const Terrain& terrain)
{
    const bool hidden = std::none_of(m_fish.begin(), m_fish.end(), [](const Fish& fish) { return fish.inAir(); });
    const float in = hidden ? kApproachTime : kSwimTime;
    const std::optional<Way> way = findWay(world, terrain, in, hidden);
    if (!way) {
        m_planAt = m_age + 0.25f;
        return;
    }
    m_way = *way;
    m_rowBegins = m_age + in;
    ++m_row;
    m_planAt = m_rowBegins + kLeapTime - 0.1f;
    m_giveUpAt = m_planAt + kPatience;

    const glm::vec2 direction = glm::normalize(way->arrive);
    const glm::vec2 side(direction.y, -direction.x);
    const float mean = leapHeight(gunIn(world, in).gun.y);
    for (size_t i = 0; i < m_fish.size(); ++i) {
        Fish& fish = m_fish[i];
        const auto place = static_cast<float>(i);
        const glm::vec2 offset = -kFileSpacing * place * direction + kFileWidth * std::sin(2.4f * place) * side;
        const float height = m_rng.range(0.8f, 1.2f) * mean;
        const glm::vec3 to = level(way->to + offset, kWaterLevel);
        fish.leapAt = m_rowBegins + place * (attacking() ? kAttackDelay : kLeapDelay);
        fish.leap = ballistics::toss(to, to + level(kLeapTime * way->arrive, 0.0f), kLeapTime, 8.0f * height / (kLeapTime * kLeapTime));
        fish.way.to = way->to + offset;
        fish.way.arrive = way->arrive;
        if (fish.state == Fish::State::Hidden) {
            fish.state = Fish::State::Swimming;
            fish.timer = 0.0f;
            fish.depth = kApproachDepth;
            fish.way.from = way->from + offset;
            fish.way.leave = way->leave;
            fish.way.time = fish.leapAt - m_age;
            fish.motion = {level(fish.way.from, -kApproachDepth), level(fish.way.leave, 0.0f), 0.0f};
        }
    }
}
