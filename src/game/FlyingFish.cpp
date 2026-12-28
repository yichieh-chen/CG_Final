#include "game/FlyingFish.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float kLeapTime = 1.5f;
constexpr float kLeapLength = 32.0f;
constexpr float kLeapSpeed = kLeapLength / kLeapTime;
constexpr float kLeapDelay = 0.17f;    // between one fish and the next
constexpr float kFileSpacing = 4.5f;   // each leaves the water this far behind the one before
constexpr float kFileWidth = 3.5f;     // to either side
constexpr float kToMiddle = 4.0f;      // from the start of a row to the middle of what is in the air during it
constexpr float kSwimTime = 1.6f;      // least time between two leaps
constexpr float kSwimDepth = 2.6f;
constexpr float kApproachTime = 2.4f;
constexpr float kApproachDepth = 9.0f; // too deep to be seen
constexpr float kFirstRow = 62.0f;     // wanted distances from the gun
constexpr float kLastRow = 46.0f;
constexpr float kAttackRow = 42.0f;
constexpr float kAttackDelay = 0.24f;
constexpr float kAttackGravity = 16.0f;
constexpr float kAttackReach = 135.0f; // from farther away they do not try
constexpr float kPatience = 8.0f;      // seconds without a good place before they leave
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
    return std::min(9.0f + 0.35f * std::max(gunHeight - 18.0f, 0.0f), 20.0f);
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

FishSchool::FishSchool(std::uint32_t seed, int rows, float side) : m_rng(seed), m_rows(rows), m_side(side)
{
}

bool FishSchool::hidden() const
{
    return std::none_of(m_fish.begin(), m_fish.end(), [](const Fish& fish) { return fish.inAir() || fish.state == Fish::State::Swimming; });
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
        if (fish.state == State::Hidden && m_row <= m_rows && m_age > m_lookingSince + kPatience) {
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
        const float time = glm::clamp(far / 31.0f, 1.4f, 3.0f);
        fish.motion = ballistics::toss(from, trainIn(world, time).carPose(world.track, car).center, time, kAttackGravity);
        if (far > kAttackReach) {
            fish.state = Fish::State::Gone;
            return;
        }
    }
    m_splashes.push_back({fish.motion, true});
}

// Where and when to leap next: the best of many places around the gun as it will be while the fish are in the air.
FishSchool::Plan FishSchool::findPlan(const World& world, const Terrain& terrain)
{
    constexpr size_t kMoments = 8;
    constexpr size_t kTries = 40;       // for each moment
    constexpr float kLater = 0.45f;     // from one moment to the next
    constexpr float kFastest = 55.0f;
    constexpr float kOutOfSight = 1.5f; // cost of something that the gun cannot reach
    constexpr float kReach = 2.0f;      // the gun cannot point steeply down
    constexpr float kUnderTrack = 4.0f; // cost of a leap through the supports
    const bool deep = hidden();
    const float dive = deep ? 0.0f : std::max(m_rowBegins + kLeapTime - m_age, 0.0f); // the leader's
    const float shortest = deep ? kApproachTime : kSwimTime;
    const float along = static_cast<float>(m_row) / static_cast<float>(std::max(m_rows - 1, 1));
    const float nearest = m_row == m_rows ? kAttackRow : glm::mix(kFirstRow, kLastRow, along);

    // A row that begins at moment m is seen at m, m + 2 and m + 4: near its beginning, its middle and its end.
    std::array<Glimpse, kMoments + 4> guns;
    for (size_t i = 0; i < guns.size(); ++i)
        guns[i] = gunIn(world, dive + shortest + 0.3f + kLater * static_cast<float>(i));

    std::vector<glm::vec2> rails; // the track seen from above
    for (float s = 0.0f; s < world.track.length(); s += 6.0f)
        rails.push_back(flat(world.track.frameAt(s).position));

    std::vector<std::pair<Plan, size_t>> tries;
    tries.reserve(kMoments * kTries);
    for (size_t m = 0; m < kMoments; ++m) {
        const Glimpse& gun = guns[m + 2];
        const float later = kLater * static_cast<float>(m);
        const float ahead = std::atan2(gun.car[2].x, gun.car[2].z);
        const float wanted = std::max(nearest, kReach * (gun.gun.y - 4.0f));
        for (size_t i = 0; i < kTries; ++i) {
            const float side = m_rng.uniform() < 0.5f ? -1.0f : 1.0f;
            const float angle = m_rng.range(0.3f, 1.8f);
            const float distance = m_rng.range(30.0f, 115.0f);
            const glm::vec2 sight = heading(ahead + side * angle);
            const glm::vec2 direction = heading(ahead + m_rng.range(-0.9f, 0.9f));
            Plan plan;
            plan.in = dive + shortest + later;
            Way& way = plan.way;
            way.time = shortest + later;
            way.to = flat(gun.gun) + distance * sight - kToMiddle * direction;
            way.arrive = kLeapSpeed * direction;
            way.from = deep ? way.to - 0.8f * way.time * way.arrive + 25.0f * sight : m_way.to + kLeapTime * m_way.arrive;
            way.leave = deep ? way.arrive : m_way.arrive;
            const float lengthwise = glm::dot(direction, sight); // a leap is seen best from the side
            const float speed = glm::distance(way.from, way.to) / way.time;
            plan.cost = std::abs(distance - wanted) / 8.0f + 4.0f * std::max(angle - 1.35f, 0.0f) + 5.0f * lengthwise * lengthwise
                + std::max(speed - 30.0f, 0.0f) / 5.0f + 1.8f * later + (deep && side != m_side ? 2.5f : 0.0f);
            if (speed < kFastest)
                tries.emplace_back(plan, m);
        }
    }
    std::sort(tries.begin(), tries.end(), [](const auto& a, const auto& b) { return a.first.cost < b.first.cost; });

    Plan best;
    best.cost = 1000.0f;
    for (const auto& [attempt, m] : tries) {
        if (attempt.cost >= best.cost)
            break;
        const Way& way = attempt.way;
        const glm::vec2 direction = way.arrive / kLeapSpeed;
        const glm::vec2 side = kFileWidth * glm::vec2(direction.y, -direction.x);
        bool open = true;
        for (float x = -26.0f; open && x < 38.0f; x += 9.0f) // the whole file, from its last fish to where the first one dives
            open = openWater(terrain, way.to + x * direction + side) && openWater(terrain, way.to + x * direction - side);
        for (float t = 0.0f; open && t < 0.9f; t += 0.15f)
            open = openWater(terrain, way.at(t * way.time));
        if (!open)
            continue;
        Plan plan = attempt;
        const auto close = [&](const glm::vec2& rail) {
            const glm::vec2 from = rail - way.to;
            return glm::distance(from, glm::clamp(glm::dot(from, direction), -26.0f, 38.0f) * direction) < 7.0f;
        };
        plan.cost += std::any_of(rails.begin(), rails.end(), close) ? kUnderTrack : 0.0f;
        const float height = leapHeight(guns[m + 2].gun.y);
        for (const float share : {0.35f, 0.7f}) {
            const glm::vec3 target = level(way.to + kToMiddle * direction, share * height);
            for (const size_t i : {m, m + 2, m + 4})
                plan.cost += guns[i].sees(target, terrain) ? 0.0f : kOutOfSight;
        }
        if (plan.cost < best.cost)
            best = plan;
    }
    return best;
}

void FishSchool::planRow(const World& world, const Terrain& terrain)
{
    constexpr float kGood = 5.0f;       // cost of a place that they take at once
    constexpr float kImpatience = 2.5f; // more per second
    const Plan plan = findPlan(world, terrain);
    if (plan.cost > kGood + kImpatience * (m_age - m_lookingSince)) {
        m_planAt = m_age + 0.2f;
        return;
    }
    m_way = plan.way;
    m_rowBegins = m_age + plan.in;
    ++m_row;
    m_planAt = m_lookingSince = m_rowBegins + kLeapDelay * static_cast<float>(kFish); // when the last one has left the water

    const glm::vec2 direction = glm::normalize(m_way.arrive);
    const glm::vec2 side(direction.y, -direction.x);
    const float mean = leapHeight(gunIn(world, plan.in).gun.y);
    for (size_t i = 0; i < m_fish.size(); ++i) {
        Fish& fish = m_fish[i];
        const auto place = static_cast<float>(i);
        const glm::vec2 offset = -kFileSpacing * place * direction + kFileWidth * std::sin(2.4f * place) * side;
        const float height = m_rng.range(0.8f, 1.2f) * mean;
        const glm::vec3 to = level(m_way.to + offset, kWaterLevel);
        fish.leapAt = m_rowBegins + place * (attacking() ? kAttackDelay : kLeapDelay);
        fish.leap = ballistics::toss(to, to + level(kLeapTime * m_way.arrive, 0.0f), kLeapTime, 8.0f * height / (kLeapTime * kLeapTime));
        fish.way.to = m_way.to + offset;
        fish.way.arrive = m_way.arrive;
        if (fish.state == Fish::State::Hidden) {
            fish.state = Fish::State::Swimming;
            fish.timer = 0.0f;
            fish.depth = kApproachDepth;
            fish.way.from = m_way.from + offset;
            fish.way.leave = m_way.leave;
            fish.way.time = fish.leapAt - m_age;
            fish.motion = {level(fish.way.from, -kApproachDepth), level(fish.way.leave, 0.0f), 0.0f};
        }
    }
}
