#include "game/SeaTrainRules.h"

#include <cmath>
#include <utility>

namespace {

constexpr float kCruiseSpeed = 24.0f;
constexpr float kThrottle = 12.0f;
constexpr float kBrake = -14.0f;
constexpr float kDashBoost = 28.0f;
constexpr float kDashUse = 0.45f; // energy per second
constexpr float kDashRecharge = 0.11f;
constexpr float kDashStart = 0.25f; // least energy to begin a dash

constexpr float kReloadTime = 1.0f / 12.0f;
constexpr float kSpread = 0.009f; // radians, about
constexpr float kShellLife = 3.0f;
constexpr float kShellRadius = 1.0f;
constexpr float kThreatReach = 7.0f; // around something that the boss has thrown
constexpr float kBossDamage = 0.25f; // of one bullet
constexpr float kTreasureRadius = 5.0f;
constexpr float kFarAim = 320.0f;

constexpr float kTreasureActTime = 34.0f;
constexpr float kBossActTime = 130.0f;

constexpr float kRiseTime = 1.3f;
constexpr float kRiseDepth = 18.0f;
constexpr float kTelegraphTime = 1.0f;
constexpr float kDissolveTime = 1.2f;
constexpr float kLeaveTime = 1.4f;
constexpr float kMonsterStay = 16.0f;
constexpr float kLoseSight = 185.0f;
constexpr float kInkGravity = 16.0f;

constexpr float kFirstBonus = 9.0f; // seconds after the start of the first act
constexpr float kBossBonus = 14.0f; // and of the last one
constexpr float kNextBossBonus = 26.0f;
constexpr int kBossBonuses = 3;
constexpr int kGoodReach = 5; // seconds during which the gun can point at a good place for one

constexpr float kInkDamage = 0.08f; // shares of the train's health on Normal
constexpr float kBombDamage = 0.1f;
constexpr float kFishDamage = 0.03f;
constexpr float kFallDamage = 0.2f;
constexpr float kRailRepair = 0.05f;
constexpr float kComboTime = 6.0f;

constexpr float kCarPitch = Train::kCarLength + Train::kCarGap;
constexpr float kSpawnLimit = 185.0f; // keeps targets inside the area that has ripples

float approach(float value, float target, float step)
{
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

// Shortest distance from a point to the segment a-b.
float segmentDistance(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 ab = b - a;
    const float t = glm::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return glm::distance(p, a + t * ab);
}

template <class T, class F> void eraseIf(std::vector<T>& items, const F& test)
{
    items.erase(std::remove_if(items.begin(), items.end(), test), items.end());
}

// From a to b along the track, in (-length/2, length/2].
float arcDelta(const Track& track, float a, float b)
{
    return std::remainder(b - a, track.length());
}

float gunPosition(const Train& train)
{
    return train.position() - static_cast<float>(train.carCount() - 1) * kCarPitch;
}

float yawTowards(const glm::vec3& from, const glm::vec3& to)
{
    return std::atan2(to.x - from.x, to.z - from.z);
}

} // namespace

SeaTrainRules::SeaTrainRules(const World& world) : m_terrain(world.sites)
{
    updateCars(world);
}

void SeaTrainRules::start(World& world, std::uint32_t seed, Difficulty difficulty)
{
    m_difficulty = difficulty;
    m_rng = Rng(Rng(seed).next()); // the streams of neighbouring seeds are one stream, shifted: rounds would repeat
    m_turret.reset();
    m_monsters.clear();
    m_treasures.clear();
    m_shells.clear();
    m_ink.clear();
    m_threats.clear();
    m_heart.reset();
    m_heldFor = 0.0f;
    m_schools.clear();
    m_schoolPlace.reset();
    m_bonuses.start(m_rng.next());
    m_shots.clear();
    m_events.clear();
    m_outcome = Outcome::Lost;
    m_roundTime = m_endingIn = 0.0f;
    m_health = m_energy = m_armour = 1.0f;
    m_bossTime = kBossActTime;
    m_railRepair = kRailRepair;
    m_terrain.build(world.buildings);
    m_dashing = false;
    m_reload = 0.0f;
    m_score = m_combo = m_shotsHit = m_shotsFree = m_treasuresTaken = m_monstersBeaten = m_fishShot = 0;
    m_bonusesTaken = m_bonusesSeen = 0;
    m_comboLeft = 0.0f;
    m_nextId = m_seaTreasuresAdded = 0;
    m_nextSeaTreasure = 0.0f;
    m_nextRailTreasure = 2.5f;
    m_nextBonusTry = 0.0f;
    m_schoolSide = m_rng.uniform() < 0.5f ? -1.0f : 1.0f;

    world.train.cruiseSpeed = kCruiseSpeed;
    world.train.boost = 0.0f;
    updateCars(world);
    beginAct(Act::Treasure);
}

void SeaTrainRules::fightBoss(float seconds, float armour, float railRepair)
{
    m_events.clear(); // of the first act
    m_bossTime = seconds;
    m_armour = armour;
    m_railRepair = railRepair;
    beginAct(Act::Boss);
}

void SeaTrainRules::updateCars(const World& world)
{
    m_terrain.follow(world.track);
    m_cars.clear();
    for (int car = 0; car < world.train.carCount(); ++car)
        m_cars.push_back(world.train.carPose(world.track, car));
}

void SeaTrainRules::step(World& world, const WaterSettings& water, const GameInput& input, const BossLink& boss, float dt)
{
    updateCars(world);
    m_actTime += dt;
    if (m_act == Act::Results) {
        m_dashing = false;
        world.train.boost = approach(world.train.boost, -0.5f * kCruiseSpeed, 20.0f * dt);
        return;
    }
    m_roundTime += dt;
    m_comboLeft -= dt;
    if (m_comboLeft <= 0.0f)
        m_combo = 0;

    m_threats = boss.threats;
    m_heart = boss.heart;
    m_heldFor = boss.heldFor;
    updateDrive(world, input, dt);
    updateGun(world, input, boss, dt);
    if (boss.dying)
        forgiveShells();
    updateShells(boss, dt);
    updateTreasures(world, water, dt);
    updateWaves(world, dt);
    updateMonsters(world, water, dt);
    updateFish(world, water, dt);
    updateInk(dt);
    updateBonuses(world, water, boss, dt);
    updateAct(world, boss, dt);
}

void SeaTrainRules::updateDrive(World& world, const GameInput& input, float dt)
{
    const bool lost = ending() && m_outcome == Outcome::Lost;
    const bool wasDashing = m_dashing;
    m_dashing = input.dash && !lost && m_energy > (m_dashing ? 0.0f : kDashStart);
    m_energy = glm::clamp(m_energy + (m_dashing ? -kDashUse : kDashRecharge) * dt, 0.0f, 1.0f);
    if (m_dashing && !wasDashing)
        m_events.push_back({Event::Type::Dash, m_cars.front().center});

    float boost = 0.0f;
    if (lost)
        boost = -kCruiseSpeed;
    else if (m_dashing)
        boost = kDashBoost;
    else if (input.accelerate != input.brake)
        boost = input.accelerate ? kThrottle : kBrake;
    world.train.boost = approach(world.train.boost, boost, 60.0f * dt);
}

SeaTrainRules::Target SeaTrainRules::findTarget(const Ray& aim, const BossLink& boss) const
{
    // Something solid that the crosshair rests on.
    float nearest = kFarAim;
    if (const auto t = intersectPlane(aim, glm::vec3(0.0f, kWaterLevel, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)))
        nearest = std::min(nearest, *t);
    constexpr float kMarch = 3.0f;
    for (float t = 15.0f; t < nearest; t += kMarch) { // the first stretch may cross the hill of a tunnel
        if (m_terrain.solid(aim.at(t)))
            nearest = t;
    }
    Target best;
    best.motion.position = aim.at(nearest);

    // Bodies count from a little outside, which forgives small misses.
    const auto consider = [&](const glm::vec3& center, float radius) {
        const auto t = intersectSphere(aim, center, radius);
        if (!t || *t > nearest)
            return;
        nearest = *t;
        best.motion = {center, glm::vec3(0.0f), 0.0f};
        best.locked = true;
    };
    for (const Treasure& treasure : m_treasures) {
        if (!treasure.onRails)
            consider(treasure.position + glm::vec3(0.0f, 2.0f, 0.0f), 1.5f * kTreasureRadius);
    }
    for (const Bonuses::Item& bonus : m_bonuses.items())
        consider(bonus.center(), 1.2f * Bonuses::kRadius);
    for (const Monster& monster : m_monsters) {
        if (monster.alive())
            consider(monster.center(), 1.15f * kMonsterRadius);
    }
    if (boss.center && !boss.dying)
        consider(*boss.center, boss.radius);
    if (boss.center && best.motion.position == *boss.center)
        best.motion.position = aim.at(nearest); // it is large: shoot the part the player points at

    // What flies is small and fast, so it wins over what is behind it and gets a wider margin.
    float closest = 1.0f;
    const auto considerFlying = [&](const ballistics::Motion& motion, float margin) {
        const glm::vec3 d = motion.position - aim.origin;
        const float along = glm::dot(d, aim.direction);
        const float offset = glm::length(d - along * aim.direction) / (margin + 0.04f * along);
        if (along > 0.0f && offset < closest) {
            closest = offset;
            best.motion = motion;
            best.locked = true;
        }
    };
    for (const Projectile& ink : m_ink)
        considerFlying(ink.motion, 3.0f);
    for (const ballistics::Motion& threat : boss.threats)
        considerFlying(threat, 3.0f);
    if (boss.heart)
        considerFlying({*boss.heart, glm::vec3(0.0f), 0.0f}, 5.0f);
    for (const FishSchool& school : m_schools) {
        for (const FishSchool::Fish& fish : school.fish()) {
            const float flight = glm::distance(fish.motion.position, Turret::pivot(gunCar())) / ballistics::kShellSpeed;
            if (fish.inAir() && fish.motion.at(flight).y > kWaterLevel) // it will not have dived before the bullet arrives
                considerFlying(fish.motion, 4.0f);
        }
    }
    return best;
}

void SeaTrainRules::updateGun(const World& world, const GameInput& input, const BossLink& boss, float dt)
{
    const glm::mat4& car = gunCar();
    const Target target = findTarget(input.aim, boss);
    const ballistics::Solution shot = ballistics::intercept(m_turret.muzzle(car), target.motion);
    m_turret.turnTowards(car, shot.direction, dt);
    m_locked = target.locked;
    m_onTarget = glm::dot(m_turret.direction(car), shot.direction) > 0.9998f;
    m_tooLow = !Turret::clearsRoof(car, shot.direction, 0.02f);

    m_reload -= dt;
    const bool wanted = (input.fire || input.firePressed) && !input.mouseOverUi && !boss.holdFire;
    const glm::vec3 muzzle = m_turret.muzzle(car);
    // In a tunnel the bullets would only hit the hill.
    if (!wanted || m_reload > 0.0f || ending() || m_terrain.solid(muzzle) || world.track.length() <= 0.0f) {
        m_reload = std::max(m_reload, 0.0f);
        return;
    }
    m_reload += kReloadTime; // keeps the rate exact although steps do not divide it evenly
    const glm::vec3 scatter(m_rng.range(-1.0f, 1.0f), m_rng.range(-1.0f, 1.0f), m_rng.range(-1.0f, 1.0f));
    const glm::vec3 direction = glm::normalize(m_turret.direction(car) + kSpread * scatter);
    const glm::vec3 side = glm::normalize(glm::cross(direction, glm::vec3(0.0f, 1.0f, 0.0f))); // it never points straight up
    const bool fan = spreadShot();
    for (const float turn : {0.0f, -kFan, kFan}) {
        if (fan || turn == 0.0f)
            m_shells.push_back({{{muzzle, ballistics::kShellSpeed * glm::normalize(direction + turn * side), ballistics::kShellGravity}, 0.0f}, m_shots.size(), fan});
    }
    m_shots.push_back(false);
    m_turret.kick();
    m_events.push_back({Event::Type::Shot, muzzle, direction});
}

bool SeaTrainRules::canPointAt(const glm::vec3& target) const
{
    const glm::mat4& car = gunCar();
    const glm::vec3 pivot = Turret::pivot(car);
    const auto shot = ballistics::solve(pivot, target);
    if (!shot || !Turret::clearsRoof(car, shot->direction))
        return false;
    ballistics::Motion path{pivot, ballistics::kShellSpeed * shot->direction, ballistics::kShellGravity};
    constexpr int kSteps = 16;
    for (int i = 1; i < kSteps; ++i) {
        if (m_terrain.solid(path.at(shot->time * static_cast<float>(i) / kSteps)))
            return false;
    }
    return true;
}

void SeaTrainRules::updateShells(const BossLink& boss, float dt)
{
    eraseIf(m_shells, [&](Shell& shell) {
        const glm::vec3 before = shell.motion.position;
        const glm::vec3 velocity = shell.motion.velocity;
        shell.motion.advance(dt);
        shell.age += dt;
        const glm::vec3 now = shell.motion.position;

        for (size_t i = 0; i < m_ink.size(); ++i) {
            const glm::vec3 ink = m_ink[i].motion.position;
            if (segmentDistance(ink, before, now) < kInkHitRadius) {
                countHit(shell);
                award(Event::Type::InkShot, ink, 75);
                m_ink.erase(m_ink.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        if (shootFish(before, now)) {
            countHit(shell);
            return true;
        }
        // A fan is for many small targets: a large one feels only the first of its bullets.
        const bool first = !m_shots[shell.shot];
        for (Monster& monster : m_monsters) {
            if (monster.alive() && segmentDistance(monster.center(), before, now) < kMonsterRadius) {
                if (first)
                    hitMonster(monster, velocity);
                else
                    m_events.push_back({Event::Type::ShellExploded, before});
                countHit(shell);
                return true;
            }
        }
        for (size_t i = 0; i < m_bonuses.items().size(); ++i) {
            if (segmentDistance(m_bonuses.items()[i].center(), before, now) < Bonuses::kRadius) {
                countHit(shell);
                takeBonus(i);
                return true;
            }
        }
        for (size_t i = 0; i < m_treasures.size(); ++i) {
            const Treasure& treasure = m_treasures[i];
            const glm::vec3 center = treasure.position + glm::vec3(0.0f, 2.0f, 0.0f);
            if (!treasure.onRails && segmentDistance(center, before, now) < kTreasureRadius) {
                countHit(shell);
                ++m_treasuresTaken;
                award(Event::Type::TreasureTaken, center, 100);
                m_treasures.erase(m_treasures.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        if (const int points = boss.hit ? boss.hit(now, kShellRadius, first ? kBossDamage : 0.0f) : 0) {
            const bool small = std::any_of(m_threats.begin(), m_threats.end(), [&](const ballistics::Motion& threat) {
                return glm::distance(threat.position, now) < kThreatReach;
            });
            if (first || small)
                award(Event::Type::BossHit, now, points);
            countHit(shell);
            return true;
        }
        if (now.y < kWaterLevel) {
            const float t = before.y / std::max(before.y - now.y, 1e-4f);
            m_events.push_back({Event::Type::ShellSplash, glm::mix(before, now, glm::clamp(t, 0.0f, 1.0f))});
            return true;
        }
        if (m_terrain.solid(now)) {
            m_events.push_back({Event::Type::ShellExploded, before});
            return true;
        }
        return shell.age > kShellLife;
    });
}

void SeaTrainRules::countHit(const Shell& shell)
{
    m_shotsHit += m_shots[shell.shot] ? 0 : 1;
    m_shots[shell.shot] = true;
}

// Who goes on shooting while the beaten boss falls apart must not lose the rank by it.
void SeaTrainRules::forgiveShells()
{
    for (const Shell& shell : m_shells) {
        m_shotsFree += m_shots[shell.shot] ? 0 : 1;
        m_shots[shell.shot] = true;
    }
}

void SeaTrainRules::hitMonster(Monster& monster, const glm::vec3& shellVelocity)
{
    const glm::vec3 direction = glm::normalize(shellVelocity);
    const glm::vec3 spot = monster.center() - 0.7f * kMonsterRadius * direction;
    monster.flash = 1.0f;
    monster.tilt = std::min(monster.tilt + 0.12f, 0.45f);
    const glm::vec2 flat(direction.x, direction.z);
    monster.push = 4.0f * flat / std::max(glm::length(flat), 0.1f);
    if (--monster.health > 0) {
        award(Event::Type::MonsterHit, spot, 12, direction);
        return;
    }
    monster.state = Monster::State::Dying;
    monster.timer = 0.0f;
    ++m_monstersBeaten;
    award(Event::Type::MonsterBeaten, monster.center(), 300, direction);
}

bool SeaTrainRules::shootFish(const glm::vec3& from, const glm::vec3& to)
{
    for (FishSchool& school : m_schools) {
        for (size_t i = 0; i < school.fish().size(); ++i) {
            const FishSchool::Fish& fish = school.fish()[i];
            if (!fish.inAir() || segmentDistance(fish.motion.position, from, to) > FishSchool::kHitRadius)
                continue;
            school.remove(i, true);
            ++m_fishShot;
            award(Event::Type::FishShot, fish.motion.position, 75, fish.motion.velocity);
            if (school.shot() == FishSchool::kFish)
                award(Event::Type::SchoolBeaten, fish.motion.position, 500);
            return true;
        }
    }
    return false;
}

// A place in open water beside the track ahead, which the gun can see from the
// track and which is far enough out to be reached from a high stretch.
std::optional<glm::vec3> SeaTrainRules::findSeaSpot(const World& world, float nearest, float farthest, float farthestAhead)
{
    constexpr int kTries = 24;
    constexpr float kTrackClearance = 14.0f;
    const Track& track = world.track;
    const float ahead = std::min(farthestAhead, 0.4f * track.length());
    for (int attempt = 0; attempt < kTries; ++attempt) {
        const Frame frame = track.frameAt(gunPosition(world.train) + m_rng.range(0.45f, 1.0f) * ahead);
        const glm::vec2 side(frame.tangent.z, -frame.tangent.x);
        const float lateral = m_rng.range(nearest, farthest) + 1.3f * std::max(frame.position.y - 12.0f, 0.0f);
        const float sign = m_rng.uniform() < 0.5f ? -1.0f : 1.0f;
        if (glm::length(side) < 0.4f || lateral > 150.0f)
            continue;
        const glm::vec2 flat = glm::vec2(frame.position.x, frame.position.z) + sign * lateral * glm::normalize(side);
        const glm::vec3 spot(flat.x, 0.0f, flat.y);
        if (std::max(std::abs(flat.x), std::abs(flat.y)) > kSpawnLimit)
            continue;

        bool open = world.boats.awayFromBuoys(flat, 14.0f) &&
                    std::none_of(world.buildings.begin(), world.buildings.end(), [&flat](const Building& b) { return glm::distance(flat, b.at) < b.reach + 6.0f; });
        for (const glm::vec2& d : {glm::vec2(0.0f), glm::vec2(8.0f, 0.0f), glm::vec2(-8.0f, 0.0f), glm::vec2(0.0f, 8.0f), glm::vec2(0.0f, -8.0f)})
            open = open && m_terrain.height(flat.x + d.x, flat.y + d.y) < -4.0f;
        for (const Monster& other : m_monsters)
            open = open && glm::distance(other.position, spot) > 30.0f;
        for (const Treasure& other : m_treasures)
            open = open && glm::distance(other.position, spot) > 16.0f;
        for (const Bonuses::Item& other : m_bonuses.items())
            open = open && glm::distance(other.position, spot) > 25.0f;
        for (float s = 0.0f; open && s < track.length(); s += 5.0f) {
            const glm::vec3 p = track.frameAt(s).position;
            open = p.y > 22.0f || glm::distance(glm::vec2(p.x, p.z), flat) > kTrackClearance;
        }
        const glm::vec3 gun = frame.position + 9.0f * frame.up;
        if (open && m_terrain.clearLine(gun, spot + glm::vec3(0.0f, 6.0f, 0.0f)))
            return spot;
    }
    return std::nullopt;
}

void SeaTrainRules::addRailTreasure(const World& world)
{
    const Train& train = world.train;
    // Ahead of the locomotive, but not on top of the last car of a train that fills a short loop.
    const float room = world.track.length() - static_cast<float>(train.carCount()) * kCarPitch - 15.0f;
    Treasure treasure;
    treasure.id = m_nextId++;
    treasure.onRails = true;
    treasure.param = world.track.paramAt(train.position() + std::min(m_rng.range(70.0f, 100.0f), std::max(room, 15.0f)));
    m_treasures.push_back(treasure);
}

void SeaTrainRules::updateTreasures(const World& world, const WaterSettings& water, float dt)
{
    m_nextSeaTreasure -= dt;
    if (m_act == Act::Treasure && m_seaTreasuresAdded < kSeaTreasures && m_nextSeaTreasure <= 0.0f) {
        if (const auto spot = findSeaSpot(world, 26.0f, 60.0f)) {
            Treasure treasure;
            treasure.id = m_nextId++;
            treasure.position = *spot;
            m_treasures.push_back(treasure);
            ++m_seaTreasuresAdded;
            m_nextSeaTreasure = 1.9f;
        } else {
            m_nextSeaTreasure = 0.4f;
        }
    }
    m_nextRailTreasure -= dt;
    const bool gap = world.gapBegin != world.gapEnd;
    if (m_nextRailTreasure <= 0.0f && !gap && !ending()) {
        addRailTreasure(world);
        m_nextRailTreasure = m_act == Act::Treasure ? 4.5f : 9.0f;
    }

    const glm::vec3 gun = Turret::pivot(gunCar());
    eraseIf(m_treasures, [&](Treasure& treasure) {
        treasure.age += dt;
        if (!treasure.onRails) {
            const glm::vec2 xz(treasure.position.x, treasure.position.z);
            treasure.position.y = sineWaveHeight(water, xz, world.time) - 0.4f;
            return treasure.age > 5.0f && glm::distance(treasure.position, gun) > kLoseSight;
        }
        const Frame frame = world.track.frameAtParam(treasure.param);
        treasure.position = frame.position + (2.6f + 0.5f * std::sin(3.0f * treasure.age)) * frame.up;
        const float ahead = arcDelta(world.track, world.train.position() + 3.0f, world.track.arcLengthAt(treasure.param));
        if (ahead > 0.0f || ahead < -12.0f)
            return treasure.age > 30.0f;
        if (ending())
            return true;
        ++m_treasuresTaken;
        m_health = std::min(m_health + m_railRepair, 1.0f);
        m_energy = std::min(m_energy + 0.3f, 1.0f);
        award(Event::Type::TreasureTaken, treasure.position, 50);
        return true;
    });
}

void SeaTrainRules::updateWaves(const World& world, float dt)
{
    if (m_act != Act::Monsters || ending())
        return;
    const auto alive = std::count_if(m_monsters.begin(), m_monsters.end(), [](const Monster& m) { return m.alive(); });
    const bool rested = m_waves.resting();
    const Waves::Call call = m_waves.step(dt, static_cast<int>(alive), static_cast<int>(m_schools.size()));
    if (m_waves.resting() && !rested)
        m_bonuses.callIn(0.0f);
    if (call == Waves::Call::Monster && !addMonster(world))
        m_waves.postpone(call);
    if (call == Waves::Call::School) {
        m_schools.emplace_back(m_rng.next(), 2, m_schoolSide);
        m_schoolSide = -m_schoolSide;
    }
}

bool SeaTrainRules::addMonster(const World& world)
{
    const auto spot = findSeaSpot(world, 36.0f, 68.0f);
    if (!spot)
        return false;
    Monster monster;
    monster.id = m_nextId++;
    monster.position = *spot;
    monster.health = settings().monsterHealth;
    monster.attackIn = settings().attackPause * m_rng.range(0.8f, 1.8f);
    monster.yaw = yawTowards(monster.position, Turret::pivot(gunCar()));
    m_monsters.push_back(monster);
    m_events.push_back({Event::Type::MonsterRose, monster.position});
    return true;
}

void SeaTrainRules::updateMonsters(const World& world, const WaterSettings& water, float dt)
{
    const glm::vec3 gun = Turret::pivot(gunCar());
    eraseIf(m_monsters, [&](Monster& monster) {
        using State = Monster::State;
        monster.timer += dt;
        monster.age += dt;
        monster.flash = std::max(monster.flash - 5.0f * dt, 0.0f);
        monster.tilt *= std::exp(-4.0f * dt);
        monster.push *= std::exp(-2.5f * dt);
        const glm::vec2 xz = glm::vec2(monster.position.x, monster.position.z) + monster.push * dt;
        if (m_terrain.height(xz.x, xz.y) < -4.0f) {
            monster.position.x = xz.x;
            monster.position.z = xz.y;
        }
        monster.position.y = sineWaveHeight(water, {monster.position.x, monster.position.z}, world.time);
        const float turn = std::remainder(yawTowards(monster.position, gun) - monster.yaw, 6.2831853f);
        monster.yaw += turn * std::min(4.0f * dt, 1.0f);

        const auto enter = [&](State state) {
            monster.state = state;
            monster.timer = 0.0f;
        };
        const float distance = glm::distance(monster.position, gun);
        switch (monster.state) {
        case State::Rising: {
            const float t = std::min(monster.timer / kRiseTime, 1.0f);
            monster.position.y -= kRiseDepth * (1.0f - t) * (1.0f - t);
            if (t >= 1.0f)
                enter(State::Swimming);
            break;
        }
        case State::Swimming:
            monster.attackIn -= dt;
            if (monster.age > kMonsterStay || distance > kLoseSight || ending())
                enter(State::Leaving);
            else if (monster.attackIn <= 0.0f && distance < 0.95f * kLoseSight)
                enter(State::Telegraph);
            break;
        case State::Telegraph:
            if (monster.timer > kTelegraphTime) {
                throwInk(world, monster);
                enter(State::Swimming);
                monster.attackIn = settings().attackPause * m_rng.range(2.6f, 4.0f);
            }
            break;
        case State::Dying:
            monster.dissolve = std::min(monster.timer / kDissolveTime, 1.0f);
            if (monster.timer < kDissolveTime)
                return false;
            if (!ending() && !(m_bonuses.due() && leaveBonus(world, monster.position, kGoodReach))) {
                Treasure drop;
                drop.id = m_nextId++;
                drop.position = monster.position;
                m_treasures.push_back(drop);
            }
            return true;
        case State::Leaving:
            monster.position.y -= kRiseDepth * monster.timer / kLeaveTime;
            return monster.timer > kLeaveTime;
        }
        return false;
    });
}

void SeaTrainRules::throwInk(const World& world, Monster& monster)
{
    const auto car = static_cast<float>(m_rng.next() % static_cast<std::uint32_t>(world.train.carCount()));
    const glm::vec3 from = monster.center() + 4.0f * glm::vec3(std::sin(monster.yaw), 0.0f, std::cos(monster.yaw));
    // Aims where the car will be if the train keeps its speed, so that a dash or the brakes dodge it.
    const float s = world.train.position() - 3.0f - car * kCarPitch;
    const float time = glm::clamp(glm::distance(from, world.track.frameAt(s).position) / 42.0f, 1.7f, 3.4f) / settings().inkSpeed;
    const Frame goal = world.track.frameAt(s + world.train.speed() * time);
    const ballistics::Motion flight = ballistics::toss(from, goal.position + 4.0f * goal.up, time, kInkGravity);
    m_ink.push_back({flight, 0.0f});
    monster.tilt = 0.3f;
    m_events.push_back({Event::Type::InkThrown, from, glm::normalize(flight.velocity)});
}

bool SeaTrainRules::touchesTrain(const glm::vec3& position, float radius) const
{
    constexpr float kHalfWidth = 3.3f;
    return std::any_of(m_cars.begin(), m_cars.end(), [&](const TrainCarPose& car) {
        const glm::vec3 half = 4.0f * glm::vec3(car.body[2]);
        return segmentDistance(position, car.center - half, car.center + half) < kHalfWidth + radius;
    });
}

void SeaTrainRules::updateFish(const World& world, const WaterSettings& water, float dt)
{
    constexpr float kBodyRadius = 1.5f;
    eraseIf(m_schools, [&](FishSchool& school) {
        const bool there = school.coming();
        school.step(world, water, m_terrain, dt);
        if (school.coming() && !there)
            m_events.push_back({Event::Type::SchoolCame, school.stage()});
        for (const FishSchool::Splash& splash : school.splashes())
            m_events.push_back({splash.leaving ? Event::Type::FishLeapt : Event::Type::FishDived, splash.motion.position, splash.motion.velocity});
        for (size_t i = 0; i < school.fish().size(); ++i) {
            const FishSchool::Fish& fish = school.fish()[i];
            if (fish.state != FishSchool::Fish::State::Attacking)
                continue;
            const glm::vec3 p = fish.motion.position;
            if (touchesTrain(p, kBodyRadius)) {
                school.remove(i, false);
                hurtTrain(Event::Type::FishHitTrain, p, kFishDamage);
            } else if (m_terrain.solid(p)) {
                school.remove(i, false);
            }
        }
        if (school.over() && school.shot() == FishSchool::kFish)
            m_schoolPlace = school.stage();
        return school.over();
    });
}

void SeaTrainRules::updateInk(float dt)
{
    eraseIf(m_ink, [&](Projectile& ink) {
        ink.motion.advance(dt);
        ink.age += dt;
        const glm::vec3 p = ink.motion.position;
        if (touchesTrain(p, kInkRadius)) {
            hurtTrain(Event::Type::TrainHit, p, kInkDamage);
            return true;
        }
        if (p.y < kWaterLevel || m_terrain.solid(p)) {
            m_events.push_back({Event::Type::InkSplash, p});
            return true;
        }
        return ink.age > 10.0f;
    });
}

// For how many of the coming seconds the gun can reach a place, if the train keeps its speed. None when that begins
// too late: the player should see at once what has come.
int SeaTrainRules::secondsInReach(const World& world, const glm::vec3& target) const
{
    constexpr int kSeconds = 10;
    constexpr int kSoon = 3;
    constexpr float kFarthest = 170.0f;
    int count = 0;
    for (int i = 0; i < kSeconds; ++i) {
        Train train = world.train;
        train.nudge(world.track, (static_cast<float>(i) + 0.5f) * train.speed());
        const glm::mat4 car = train.carPose(world.track, train.carCount() - 1).body;
        const glm::vec3 gun = Turret::pivot(car);
        const bool clear = Turret::clearsRoof(car, glm::normalize(target - gun)) && m_terrain.clearLine(gun, target);
        count += clear && glm::distance(gun, target) < kFarthest ? 1 : 0;
        if (i + 1 == kSoon && count == 0)
            return 0;
    }
    return count;
}

bool SeaTrainRules::leaveBonus(const World& world, const glm::vec3& position, int seconds)
{
    Bonuses::Item place;
    place.position = position;
    if (secondsInReach(world, place.center()) < seconds)
        return false;
    const Bonuses::Kind kind = m_bonuses.add(m_nextId++, position, m_health).kind;
    ++m_bonusesSeen;
    m_events.push_back({Event::Type::BonusCame, position, glm::vec3(0.0f), 0, kind});
    if (m_act == Act::Boss && --m_bossBonuses > 0)
        m_bonuses.callIn(kNextBossBonus);
    return true;
}

void SeaTrainRules::takeBonus(size_t index)
{
    const Bonuses::Item bonus = m_bonuses.items()[index];
    m_bonuses.take(index);
    ++m_bonusesTaken;
    if (bonus.kind == Bonuses::Kind::Repair)
        m_health = std::min(m_health + Bonuses::kRepair, 1.0f);
    award(Event::Type::BonusTaken, bonus.center(), 100);
    m_events.back().bonus = bonus.kind;
}

void SeaTrainRules::updateBonuses(const World& world, const WaterSettings& water, const BossLink& boss, float dt)
{
    constexpr float kLeaveBehind = 2.0f; // so long a beaten enemy may leave one behind, then one comes by itself
    constexpr float kFromBoss = 45.0f;
    m_bonuses.step(dt);
    eraseIf(m_bonuses.items(), [&](Bonuses::Item& bonus) {
        bonus.position.y = sineWaveHeight(water, {bonus.position.x, bonus.position.z}, world.time) - 0.4f;
        if (bonus.left() <= 0.0f)
            m_events.push_back({Event::Type::BonusGone, bonus.position, glm::vec3(0.0f), 0, bonus.kind});
        return bonus.left() <= 0.0f;
    });

    m_nextBonusTry -= dt;
    const bool quiet = !ending() && m_threats.empty() && world.gapBegin == world.gapEnd;
    if (!quiet || !m_bonuses.due() || m_nextBonusTry > 0.0f)
        return;
    m_nextBonusTry = 0.25f;
    if (m_schoolPlace && leaveBonus(world, *std::exchange(m_schoolPlace, std::nullopt), kGoodReach))
        return;
    const float searching = m_bonuses.waited() - kLeaveBehind;
    if (searching < 0.0f)
        return;
    const auto spot = findSeaSpot(world, 28.0f, 55.0f, 190.0f);
    if (spot && !(boss.center && glm::distance(glm::vec2(boss.center->x, boss.center->z), glm::vec2(spot->x, spot->z)) < kFromBoss))
        leaveBonus(world, *spot, std::max(kGoodReach - static_cast<int>(searching), 2));
}

void SeaTrainRules::updateAct(const World& world, const BossLink& boss, float dt)
{
    if (ending()) {
        m_endingIn -= dt;
        if (m_endingIn <= 0.0f) {
            m_endingIn = 0.0f;
            m_monsters.clear();
            m_schools.clear();
            m_ink.clear();
            m_shells.clear();
            m_treasures.clear();
            m_bonuses.items().clear();
            beginAct(Act::Results);
            m_events.push_back({Event::Type::RoundEnded});
        }
        return;
    }
    if (m_health <= 0.0f) {
        beginEnding(Outcome::Lost, 2.5f);
        return;
    }
    switch (m_act) {
    case Act::Treasure:
        if (m_actTime > kTreasureActTime || seaTreasuresLeft() == 0)
            beginAct(Act::Monsters);
        break;
    case Act::Monsters:
        if (m_waves.over() && m_monsters.empty() && m_schools.empty() && m_ink.empty())
            beginAct(Act::Boss);
        break;
    case Act::Boss: {
        // Do not cut off a repair, but do not wait for it forever either.
        const bool gap = world.gapBegin != world.gapEnd;
        if (!boss.dying && m_actTime > (gap ? 1.3f : 1.0f) * m_bossTime)
            beginEnding(Outcome::Escaped, 1.5f);
        break;
    }
    case Act::Results:
        break;
    }
}

void SeaTrainRules::beginAct(Act act)
{
    m_act = act;
    m_actTime = 0.0f;
    if (act == Act::Treasure)
        m_bonuses.callIn(kFirstBonus);
    if (act == Act::Monsters)
        m_waves.start();
    if (act == Act::Boss) {
        m_bonuses.callIn(kBossBonus);
        m_bossBonuses = kBossBonuses;
    }
    m_events.push_back({Event::Type::ActStarted});
}

void SeaTrainRules::beginEnding(Outcome outcome, float delay)
{
    m_outcome = outcome;
    m_endingIn = delay;
    if (outcome != Outcome::Lost)
        m_score += static_cast<int>(std::lround(1500.0f * m_health + 1500.0f * accuracy()));
}

void SeaTrainRules::bossDefeated()
{
    if (m_act != Act::Boss || ending())
        return;
    award(Event::Type::BossHit, Turret::pivot(gunCar()), 1500);
    beginEnding(Outcome::Won, 2.0f);
}

void SeaTrainRules::trainFell(const glm::vec3& position)
{
    hurtTrain(Event::Type::TrainFell, position, kFallDamage);
}

void SeaTrainRules::bombHit(const glm::vec3& position)
{
    hurtTrain(Event::Type::TrainHit, position, kBombDamage);
}

void SeaTrainRules::trackRepaired(const glm::vec3& position)
{
    award(Event::Type::TrackRepaired, position, 400);
}

void SeaTrainRules::award(Event::Type type, const glm::vec3& position, int points, const glm::vec3& direction)
{
    ++m_combo;
    m_comboLeft = kComboTime;
    const int total = points * multiplier() * (doubleScore() ? 2 : 1);
    m_score += total;
    m_events.push_back({type, position, direction, total});
}

void SeaTrainRules::hurtTrain(Event::Type type, const glm::vec3& position, float damage)
{
    m_events.push_back({type, position});
    if (ending())
        return;
    m_combo = 0;
    m_health = std::max(m_health - damage / (m_armour * settings().trainHealth), 0.0f);
}

std::vector<SeaTrainRules::Event> SeaTrainRules::takeEvents()
{
    return std::exchange(m_events, {});
}

float SeaTrainRules::comboTime() const
{
    return m_combo > 0 ? glm::clamp(m_comboLeft / kComboTime, 0.0f, 1.0f) : 0.0f;
}

float SeaTrainRules::accuracy() const
{
    const int counted = static_cast<int>(m_shots.size()) - m_shotsFree;
    return counted > 0 ? static_cast<float>(m_shotsHit) / static_cast<float>(counted) : 0.0f;
}

int SeaTrainRules::seaTreasuresLeft() const
{
    const auto floating = std::count_if(m_treasures.begin(), m_treasures.end(), [](const Treasure& t) { return !t.onRails; });
    return kSeaTreasures - m_seaTreasuresAdded + static_cast<int>(floating);
}
