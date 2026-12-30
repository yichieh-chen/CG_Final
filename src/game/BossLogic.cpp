#include "game/BossLogic.h"

#include "game/Turret.h"
#include "render/WaterSim.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace {

struct Phase {
    int attacks;          // it shows at least so many
    float idle;           // seconds before each one
    float telegraph;      // of the wave
    float inhale;         // its mouth fills with ink
    float spitPause;      // between two bombs
    float open;           // how long the weak spots stay open after the wave
    float openAfterBombs; // when there is no track to mend at the same time; also after a whirlpool
    float reaction;       // time that a train at its current speed gets before a new gap
};
constexpr Phase kPhases[] = {
    {1, 2.6f, 2.0f, 1.3f, 0.27f, 9.0f, 6.5f, 11.0f},
    {2, 1.6f, 1.6f, 1.3f, 0.27f, 7.5f, 6.5f, 9.5f},
    {2, 1.0f, 1.3f, 1.0f, 0.20f, 6.5f, 6.0f, 8.5f},
};
constexpr int kPhaseCount = 3;

constexpr float kRiseTime = 4.5f;
constexpr float kDiveTime = 1.6f;
constexpr float kSurfaceTime = 2.6f; // after a dive
constexpr float kSlamTime = 0.5f;
constexpr float kRageTime = 1.8f;
constexpr float kShortestStay = 10.0f; // seconds between coming up and diving again
constexpr float kIdleAfterMove = 0.5f; // of the usual time
constexpr float kLeastOpen = 6.0f;     // it does not take its weak spots away sooner
constexpr float kDyingTime = 5.5f;

constexpr float kHeartPerHealth = 1.0f; // bullets for the heart of a whirlpool per health of the boss
constexpr float kSearchTime = 5.0f;     // for a place where a whirlpool can open
constexpr int kMostThrown = 3;          // bombs at a train that a whirlpool holds
constexpr float kFirstThrow = 0.8f;     // seconds after it has been caught
constexpr float kThrowPause = 1.7f;
constexpr float kThrowFlight = 2.4f;
constexpr float kBurstBonus = 1.0f;     // the weak spots stay open that much longer when the heart has burst

constexpr float kBodyShare = 0.2f; // of the damage on a weak spot

constexpr float kSunk = -48.0f; // hides the whole head
constexpr float kEyeHeight = 25.0f;
constexpr float kMouthHeight = 17.0f; // without its lift
constexpr float kWaveSpeed = WaterSim::kWaveSpeed;
constexpr float kMaxWaveTime = 6.5f; // a longer way starts with a wave that is already under way
constexpr float kWaveStart = 20.0f;  // from the middle of the boss

constexpr float kPutBack = 45.0f;
constexpr float kHealAfterFall = 5.0f;
constexpr float kHealAlways = 40.0f;
constexpr float kThrowTime = 0.4f;
constexpr float kTwoPi = 6.28318531f;

float wrap(float value, float period)
{
    value = std::fmod(value, period);
    return value < 0.0f ? value + period : value;
}

glm::vec2 flat(const glm::vec3& v)
{
    return {v.x, v.z};
}

float trainLength(const Train& train)
{
    return static_cast<float>(train.carCount()) * (Train::kCarLength + Train::kCarGap);
}

float distanceToRay(const Ray& ray, const glm::vec3& p)
{
    const float along = std::max(glm::dot(p - ray.origin, ray.direction), 0.0f);
    return glm::distance(ray.at(along), p);
}

// Radius that covers about the same part of the screen at every distance.
float pointerRadius(const Ray& ray, const glm::vec3& p, float nearRadius, float share, float farRadius)
{
    return glm::clamp(share * glm::distance(ray.origin, p), nearRadius, farRadius);
}

bool insideEllipsoid(const glm::vec3& p, const glm::vec3& center, const glm::vec3& radii, float margin)
{
    return glm::length((p - center) / (radii + margin)) < 1.0f;
}

// Turret::minPitch(), which is too slow for comparing all places.
float lowestPitch(float yaw)
{
    constexpr int kSteps = 72;
    static const std::array<float, kSteps> table = [] {
        std::array<float, kSteps> t{};
        for (int i = 0; i < kSteps; ++i)
            t[static_cast<size_t>(i)] = Turret::minPitch(kTwoPi * static_cast<float>(i) / kSteps);
        return t;
    }();
    const long step = std::lround(yaw / kTwoPi * kSteps);
    return table[static_cast<size_t>((step + kSteps) % kSteps)];
}

// The gun cannot point far down, so the open mouth rises with the track, as far as the neck reaches.
float restingLift(float gunHeight)
{
    return glm::clamp(gunHeight - 20.0f, -3.0f, 6.5f);
}

} // namespace

std::vector<BossLogic::Spot> BossLogic::findSpots(const World& world)
{
    constexpr float kFromTrack = 47.0f;
    constexpr float kFromIsland = 26.0f;
    constexpr float kArea = 168.0f;
    constexpr float kCalmBorder = 145.0f; // ripples fade out beyond
    constexpr float kStep = 7.0f;
    constexpr float kTolerance = 40.0f; // how much worse than the best a spot may be

    std::vector<glm::vec2> path;
    for (float s = 0.0f; s < world.track.length(); s += 4.0f)
        path.push_back(flat(world.track.frameAt(s).position));

    std::vector<Spot> spots;
    float lowest = std::numeric_limits<float>::max();
    for (float x = -kArea; x <= kArea; x += kStep) {
        for (float z = -kArea; z <= kArea; z += kStep) {
            Spot spot{{x, z}, 0.0f};
            float fromTrack = std::numeric_limits<float>::max();
            for (const glm::vec2& q : path)
                fromTrack = std::min(fromTrack, glm::distance(spot.position, q));
            spot.cost = fromTrack < kFromTrack ? 12.0f * (kFromTrack - fromTrack) : fromTrack - kFromTrack;
            for (const IslandSite& site : world.sites) {
                const float fromIsland = glm::distance(spot.position, flat(site.position)) - site.params.radius;
                spot.cost += 12.0f * std::max(kFromIsland - fromIsland, 0.0f);
            }
            for (const Building& b : world.buildings) // its arms need more room than its head
                spot.cost += 12.0f * std::max(b.reach + kFromIsland - glm::distance(spot.position, b.at), 0.0f);
            spot.cost += 2.0f * std::max(std::max(std::abs(x), std::abs(z)) - kCalmBorder, 0.0f);
            lowest = std::min(lowest, spot.cost);
            spots.push_back(spot);
        }
    }
    spots.erase(std::remove_if(spots.begin(), spots.end(), [&](const Spot& s) { return s.cost > lowest + kTolerance; }), spots.end());
    return spots;
}

// It stays `idle` seconds before it announces the attack.
BossLogic::Visit BossLogic::visit(int phase, Attack attack, float up, float idle)
{
    constexpr float kFlight = 2.0f; // about; until the last bomb is down or shot
    constexpr float kHeld = 4.0f;   // about; until the train is free again
    constexpr float kUseful = 6.5f; // of the rest; the train has gone on by then
    const Phase& p = kPhases[phase];
    const float strike = attack == Attack::Wave ? p.telegraph + kSlamTime
                       : attack == Attack::Bombs ? p.inhale + p.spitPause * static_cast<float>(InkBombs::kSalvo) + kFlight
                                                 : Vortex::kStirTime + Vortex::kOpenTime + kHeld;
    const float open = attack == Attack::Wave ? p.open : p.openAfterBombs;
    const float rest = up + idle + strike;
    return {up, rest, rest + std::min(open, kUseful), attack == Attack::Whirlpool ? kHeld : 0.0f};
}

// Where the gun will be during the visit if the train keeps its speed.
std::vector<BossLogic::Glimpse> BossLogic::lookAhead(const World& world, const Visit& visit)
{
    constexpr int kSamples = 13;
    constexpr float kMargin = 1.0f; // the rest may begin sooner
    const float interval = (visit.end - visit.up) / static_cast<float>(kSamples - 1);
    const Train& train = world.train;
    const float gun = train.position() - static_cast<float>(train.carCount() - 1) * (Train::kCarLength + Train::kCarGap);
    const float speed = std::max(train.speed(), 0.8f * train.cruiseSpeed); // it may just have started
    std::vector<Glimpse> glimpses;
    for (int i = 0; i < kSamples; ++i) {
        const float time = visit.up + interval * static_cast<float>(i);
        const float held = glm::clamp(time - (visit.rest - visit.held), 0.0f, visit.held);
        const float driven = time - Vortex::kMostHeld * held;
        const glm::mat4 car = world.track.frameAt(gun + driven * speed).matrix();
        glimpses.push_back({car, Turret::pivot(car), time >= visit.rest - kMargin});
    }
    return glimpses;
}

// The gun cannot point down over the roof of its car, and not back over the cupola.
float BossLogic::outOfReach(const Glimpse& glimpse, const glm::vec2& spot)
{
    constexpr float kMargin = 0.2f; // the train may be faster or slower than now
    const glm::vec3 toMouth = glm::normalize(glm::vec3(spot.x, kMouthHeight + restingLift(glimpse.gun.y), spot.y) - glimpse.gun);
    const glm::vec3 local = glm::transpose(glm::mat3(glimpse.car)) * toMouth;
    const float yaw = std::atan2(local.x, local.z);
    const float lowest = std::max(lowestPitch(yaw - kMargin), lowestPitch(yaw + kMargin));
    return glm::smoothstep(-0.05f, 0.15f, lowest - std::asin(glm::clamp(local.y, -1.0f, 1.0f)));
}

// How badly the player sees and hits a boss at the spot: hidden, far away, too close or out of reach
// when it rests. The direction does not matter, because the view leads there. The numbers balance
// one against the other.
float BossLogic::viewCost(const World& world, const std::vector<Glimpse>& glimpses, const glm::vec2& spot)
{
    float cost = 0.0f;
    for (const Glimpse& glimpse : glimpses) {
        const glm::vec2 eye = flat(glimpse.gun);
        const glm::vec2 line = spot - eye;
        const float distance = std::max(glm::length(line), 1.0f);
        cost += 0.6f * std::max(distance - 80.0f, 0.0f) + 0.5f * std::max(60.0f - distance, 0.0f);
        if (glimpse.rest)
            cost += 200.0f * outOfReach(glimpse, spot);
        for (const IslandSite& site : world.sites) { // about a cone
            const float t = glm::clamp(glm::dot(flat(site.position) - eye, line) / (distance * distance), 0.0f, 1.0f);
            const float fromPeak = glm::distance(eye + t * line, flat(site.position)) / site.params.radius;
            if (glm::mix(glimpse.gun.y, kMouthHeight, t) < 1.2f * (1.0f - fromPeak) * site.params.height)
                cost += 80.0f;
        }
        for (const Building& b : world.buildings) {
            const float t = glm::clamp(glm::dot(b.at - eye, line) / (distance * distance), 0.0f, 1.0f);
            if (glm::distance(eye + t * line, b.at) < b.radius && glm::mix(glimpse.gun.y, kMouthHeight, t) < b.height)
                cost += 80.0f;
        }
    }
    return cost / static_cast<float>(glimpses.size());
}

BossLogic::Spot BossLogic::bestSpot(const World& world, const std::vector<Spot>& spots, const Visit& visit)
{
    const std::vector<Glimpse> glimpses = lookAhead(world, visit);
    Spot best;
    float bestCost = std::numeric_limits<float>::max();
    for (const Spot& spot : spots) {
        const float cost = spot.cost + viewCost(world, glimpses, spot.position);
        if (cost < bestCost) {
            bestCost = cost;
            best = spot;
        }
    }
    return best;
}

glm::vec3 BossLogic::findHome(const World& world, float delay)
{
    const Spot spot = bestSpot(world, findSpots(world), visit(0, Attack::Wave, delay, kPhases[0].idle));
    return {spot.position.x, 0.0f, spot.position.y};
}

float BossLogic::costOfStaying(const World& world, float idle) const
{
    return m_spot.cost + viewCost(world, lookAhead(world, visit(m_phase, nextAttack(), 0.0f, idle)), m_spot.position);
}

// `idle` seconds are left until the next attack from here.
bool BossLogic::wantsToMove(const World& world, float idle) const
{
    constexpr float kWorthIt = 15.0f;
    const Visit next = visit(m_phase, nextAttack(), kDiveTime + kSurfaceTime, kIdleAfterMove * kPhases[m_phase].idle);
    const Spot best = bestSpot(world, m_spots, next);
    const float there = best.cost + viewCost(world, lookAhead(world, next), best.position);
    return there + kWorthIt < costOfStaying(world, idle);
}

// It leaves when the train has passed by, but gives the player time to fight it first.
bool BossLogic::timeToMove(const World& world, float idle, float dt)
{
    m_lookIn -= dt;
    if (m_stay < kShortestStay || m_lookIn > 0.0f)
        return false;
    m_lookIn = 0.25f; // comparing all places in every step would be a waste
    return wantsToMove(world, idle);
}

// The train has gone on to where the gun cannot reach the open mouth any more.
bool BossLogic::leftBehind(const World& world, float dt)
{
    const glm::mat4 car = world.train.carPose(world.track, world.train.carCount() - 1).body;
    m_missedFor = outOfReach({car, Turret::pivot(car), true}, m_spot.position) > 0.5f ? m_missedFor + dt : 0.0f;
    constexpr float kMissed = 1.2f;
    return m_missedFor > kMissed;
}

void BossLogic::dive()
{
    m_moved = true;
    m_diveFrom = m_lift;
    m_openLeft = 0.0f;
    enterState(State::Diving);
}

void BossLogic::surface(const World& world, const Spot& spot, float riseTime)
{
    m_spot = spot;
    m_home = {spot.position.x, 0.0f, spot.position.y};
    const glm::vec3 toTrain = world.train.carPose(world.track, 0).center - m_home;
    m_yaw = std::atan2(toTrain.x, toTrain.z);
    m_pitch = m_roll = m_reach = 0.0f;
    m_lift = kSunk;
    m_stay = 0.0f;
    m_riseTime = riseTime;
    enterState(State::Rising);
}

void BossLogic::start(World& world, float health, bool exact)
{
    stop(world);
    *this = BossLogic();
    m_bombs.exact = exact;
    m_savedPoints = world.track.points();
    m_savedType = world.track.curveType();
    m_health = m_fullHealth = health;
    m_trainPosition = world.train.position();
    world.gapBegin = world.gapEnd = 0.0f;
    m_spots = findSpots(world);
    surface(world, bestSpot(world, m_spots, visit(m_phase, nextAttack(), kRiseTime, kPhases[0].idle)), kRiseTime);
}

void BossLogic::stop(World& world)
{
    if (m_state == State::Inactive)
        return;
    if (m_break.active)
        mendTrack(world);
    const std::vector<ControlPoint>& now = world.track.points();
    const bool same = now.size() == m_savedPoints.size() && world.track.curveType() == m_savedType &&
                      std::equal(now.begin(), now.end(), m_savedPoints.begin(), [](const ControlPoint& a, const ControlPoint& b) {
                          return a.position == b.position && a.up == b.up;
                      });
    if (!same) {
        world.track.setCurveType(m_savedType);
        world.track.setPoints(m_savedPoints);
        world.train.nudge(world.track, 0.0f); // back into the range of the new length
    }
    m_wave.running = false;
    m_bombs.clear();
    m_vortex.stop(world);
    m_dragging = m_hovering = m_holdUntilRelease = m_braking = false;
    m_state = State::Inactive;
}

void BossLogic::enterState(State state)
{
    m_state = state;
    m_stateTime = 0.0f;
}

float BossLogic::telegraphTime() const
{
    switch (m_attack) {
    case Attack::Wave: return kPhases[m_phase].telegraph;
    case Attack::Bombs: return kPhases[m_phase].inhale;
    case Attack::Whirlpool: break;
    }
    return Vortex::kStirTime;
}

float BossLogic::strikeTime() const
{
    switch (m_attack) {
    case Attack::Wave: return kSlamTime;
    case Attack::Bombs: return kPhases[m_phase].spitPause * static_cast<float>(InkBombs::kSalvo);
    case Attack::Whirlpool: break;
    }
    return Vortex::kLongest;
}

float BossLogic::stateProgress() const
{
    float length = 1.0f;
    switch (m_state) {
    case State::Rising: length = m_riseTime; break;
    case State::Diving: length = kDiveTime; break;
    case State::Idle: length = kPhases[m_phase].idle; break;
    case State::Telegraph: length = telegraphTime(); break;
    case State::Strike: length = strikeTime(); break;
    case State::Dying: length = kDyingTime; break;
    default: break;
    }
    return std::min(m_stateTime / length, 1.0f);
}

float BossLogic::phaseEnd() const
{
    return m_fullHealth * static_cast<float>(kPhaseCount - 1 - m_phase) / static_cast<float>(kPhaseCount);
}

float BossLogic::healthFraction() const
{
    return m_state == State::Inactive ? 0.0f : m_health / m_fullHealth;
}

glm::mat4 BossLogic::headTransform() const
{
    const glm::vec3 leaning(m_reach * std::sin(m_yaw), m_lift + m_swell, m_reach * std::cos(m_yaw));
    glm::mat4 m = glm::translate(glm::mat4(1.0f), m_home + leaning);
    m = glm::rotate(m, m_yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, m_pitch, glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::rotate(m, m_roll, glm::vec3(0.0f, 0.0f, 1.0f));
}

glm::vec3 BossLogic::mouth() const
{
    return glm::vec3(headTransform() * glm::vec4(kMouth, 1.0f));
}

std::optional<glm::vec3> BossLogic::hint() const
{
    if (m_break.active)
        return m_break.point;
    if (weakSpotsOpen())
        return mouth();
    return std::nullopt;
}

std::optional<glm::vec3> BossLogic::focus() const
{
    if (m_dragging)
        return m_break.original.position;
    if (const std::optional<glm::vec3> point = hint())
        return point;
    if (m_vortex.stage() == Vortex::Stage::Stirring || m_vortex.beating())
        return glm::max(m_vortex.heart(), glm::vec3(-1e6f, 2.0f, -1e6f)); // still under water at first
    if (!m_bombs.flying().empty()) { // the view goes with them to the places where they come down
        glm::vec3 sum(0.0f);
        for (const InkBombs::Bomb& bomb : m_bombs.flying())
            sum += 0.5f * (bomb.motion.position + bomb.target.position);
        return sum / static_cast<float>(m_bombs.flying().size());
    }
    if (m_state == State::Inactive || m_state == State::Diving)
        return std::nullopt;
    return m_home + glm::vec3(0.0f, 19.0f, 0.0f); // also while it is still coming up
}

void BossLogic::moveHead(const World& world, float swell, float dt)
{
    m_swell = swell;
    if (m_state == State::Rising) {
        const float rest = 1.0f - stateProgress();
        m_lift = kSunk * rest * rest;
        return;
    }

    if (m_state == State::Diving) {
        const float t = stateProgress();
        m_lift = glm::mix(m_diveFrom, kSunk, t * t);
        return;
    }

    float lift = 0.6f * std::sin(1.3f * world.time);
    float reach = 0.0f;
    const glm::vec3 train = world.train.carPose(world.track, 0).center;
    const float below = std::atan2(m_home.y + kEyeHeight - train.y, std::max(glm::distance(flat(train), flat(m_home)), 1.0f));
    float pitch = glm::clamp(0.7f * below, -0.18f, 0.18f) + 0.04f * std::sin(0.9f * world.time);
    float roll = 0.03f * std::sin(0.7f * world.time);
    float rate = 3.0f;
    switch (m_state) {
    case State::Idle:
        if (raging()) {
            lift = 5.0f;
            pitch = -0.20f;
            roll = 0.05f * std::sin(31.0f * world.time);
        }
        break;
    case State::Telegraph: // rears up and trembles
        if (m_attack == Attack::Whirlpool) { // its head begins to circle
            lift = 3.0f;
            reach = -3.0f + 2.5f * std::cos(3.0f * m_stateTime);
            pitch = 0.12f + 0.10f * std::cos(3.0f * m_stateTime);
            roll = 0.22f * std::sin(3.0f * m_stateTime);
            rate = 5.0f;
            break;
        }
        lift = 4.5f;
        reach = m_attack == Attack::Bombs ? -9.0f : -5.0f;
        pitch = m_attack == Attack::Bombs ? -0.40f : -0.26f;
        roll = 0.035f * std::sin(38.0f * world.time) * stateProgress();
        break;
    case State::Strike:
        if (m_attack == Attack::Bombs) { // jerks forward with every bomb
            lift = 2.0f;
            reach = -4.0f + 10.0f * m_recoil;
            pitch = -0.26f + 0.34f * m_recoil;
            rate = 14.0f;
        } else if (m_attack == Attack::Whirlpool) { // stirs the sea, and spits at the train now and then
            const float turn = 2.4f * m_stateTime;
            lift = -1.5f;
            reach = 2.0f * std::cos(turn) + 8.0f * m_recoil;
            pitch = 0.08f + 0.10f * std::cos(turn) + 0.20f * m_recoil;
            roll = 0.20f * std::sin(turn) * (1.0f - m_recoil);
            rate = 6.0f + 8.0f * m_recoil;
        } else { // throws its whole weight at the train
            lift = -10.0f;
            reach = 9.0f;
            pitch = 0.42f;
            rate = 9.0f;
        }
        break;
    case State::Recover:
        if (weakSpotsOpen()) { // dazed: leans out towards the train and sways
            lift = restingLift(Turret::pivot(world.train.carPose(world.track, world.train.carCount() - 1).body).y);
            reach = 3.0f;
            pitch = 0.10f + 0.04f * std::sin(2.1f * world.time);
            roll = 0.11f * std::sin(1.7f * world.time);
        }
        break;
    case State::Dying:
        lift = -9.0f * stateProgress();
        pitch = -0.30f;
        roll = 0.30f * stateProgress();
        rate = 1.6f;
        break;
    default: break;
    }
    const float blend = 1.0f - std::exp(-rate * dt);
    m_lift += (lift - m_lift) * blend;
    m_reach += (reach - m_reach) * blend;
    m_pitch += (pitch - m_pitch) * blend;
    m_roll += (roll - m_roll) * std::min(3.0f * blend, 1.0f);

    if (m_state == State::Dying || (m_state == State::Strike && m_attack == Attack::Wave))
        return;
    const glm::vec3 look = m_state == State::Telegraph && m_attack == Attack::Wave ? world.track.points()[static_cast<size_t>(m_target)].position : train;
    const float wanted = std::atan2(look.x - m_home.x, look.z - m_home.z);
    const float turn = wrap(wanted - m_yaw + 0.5f * kTwoPi, kTwoPi) - 0.5f * kTwoPi;
    constexpr float kTurnRate = 0.9f;
    m_yaw = wrap(m_yaw + glm::clamp(2.5f * turn, -kTurnRate, kTurnRate) * dt, kTwoPi);
}

// The best control point to throw out: far enough ahead of the train, clear of its tail, in open
// water and not too far from the boss.
int BossLogic::choosePoint(const World& world, float trainPosition, bool onCrest) const
{
    const Track& track = world.track;
    const float length = track.length();
    const float speed = std::max(world.train.speed(), 8.0f);
    const float wantedTime = kPhases[m_phase].reaction;
    const int count = static_cast<int>(track.points().size());
    int best = 0;
    float bestCost = std::numeric_limits<float>::max();
    for (int i = 0; i < count; ++i) {
        const float param = static_cast<float>(i);
        const glm::vec3 p = track.frameAtParam(param).position;
        const float ahead = wrap(track.arcLengthAt(param) - 0.5f * kGapLength - nose() - trainPosition, length);
        const float behindTail = length - ahead - nose() - kGapLength - trainLength(world.train);

        float cost = 0.08f * glm::distance(flat(p), flat(m_home)) + 0.25f * std::max(p.y - 30.0f, 0.0f);
        const float time = ahead / speed;
        cost += time < wantedTime ? 12.0f * (wantedTime - time) : 2.0f * (time - wantedTime);
        if (behindTail < 5.0f)
            cost += 1000.0f - behindTail;
        for (const IslandSite& site : world.sites) {
            if (glm::distance(flat(p), flat(site.position)) < site.params.radius + 12.0f && p.y < site.params.height + 14.0f)
                cost += 60.0f;
        }
        if (i == m_lastTarget)
            cost += 10.0f;
        if (onCrest) {
            cost += 0.15f * std::abs(glm::dot(flat(p) - m_wave.origin, m_wave.direction) - m_wave.travelled);
            if (i == m_target)
                cost -= 15.0f;
        }
        if (cost < bestCost) {
            bestCost = cost;
            best = i;
        }
    }
    return best;
}

void BossLogic::launchWave(const World& world)
{
    const glm::vec2 target = flat(world.track.frameAtParam(static_cast<float>(m_target)).position);
    const glm::vec2 home = flat(m_home);
    const float distance = std::max(glm::distance(target, home), 1.0f);
    m_wave.direction = (target - home) / distance;
    const float start = std::max(std::min(kWaveStart, 0.5f * distance), distance - kMaxWaveTime * kWaveSpeed);
    m_wave.origin = home + start * m_wave.direction;
    m_wave.reach = distance - start;
    m_wave.travelled = 0.0f;
    m_wave.running = true;
}

void BossLogic::breakTrack(World& world)
{
    const Track& track = world.track;
    m_target = choosePoint(world, world.train.position(), true);
    m_lastTarget = m_target;

    m_break = Break();
    m_break.active = true;
    m_break.index = m_target;
    m_break.original = track.points()[static_cast<size_t>(m_target)];
    m_break.point = m_break.original.position;
    m_break.healIn = kHealAlways;

    // Up and to one side: the bend shows from every camera, also from straight above.
    const Frame frame = track.frameAtParam(static_cast<float>(m_target));
    glm::vec2 side(frame.tangent.z, -frame.tangent.x);
    side = glm::length(side) > 0.1f ? glm::normalize(side) : m_wave.direction;
    glm::vec2 away = m_wave.direction;
    for (const IslandSite& site : world.sites) {
        const glm::vec2 offset = flat(m_break.point) - flat(site.position);
        if (glm::length(offset) < site.params.radius + 35.0f && glm::length(offset) > 1.0f)
            away = offset;
    }
    for (const Building& b : world.buildings) {
        const glm::vec2 offset = flat(m_break.point) - b.at;
        if (glm::length(offset) < b.reach + 35.0f)
            away = offset;
    }
    if (glm::dot(side, away) < 0.0f)
        side = -side;
    side *= m_random.range(13.0f, 16.0f);
    m_break.thrown = m_break.point + glm::vec3(side.x, m_random.range(14.0f, 17.0f), side.y);

    m_slowFor = std::max(kPhases[m_phase].reaction, kFairSeconds);
    m_dragging = m_hovering = false;
    movePoint(world, m_break.point);
}

// Changes the curve. The train stays at the same place on it, although its arc length may change,
// and the gap stays centred on the control point.
void BossLogic::movePoint(World& world, const glm::vec3& position)
{
    Track& track = world.track;
    m_break.point = position;
    ControlPoint point = m_break.original;
    point.position = position;
    const float param = track.paramAt(world.train.position());
    track.setPoint(m_break.index, point);
    world.train.relabel(track, track.arcLengthAt(param));
    m_trainPosition = world.train.position();

    const float center = track.arcLengthAt(static_cast<float>(m_break.index));
    world.gapBegin = wrap(center - 0.5f * kGapLength, track.length());
    world.gapEnd = wrap(center + 0.5f * kGapLength, track.length());
}

void BossLogic::mendTrack(World& world)
{
    movePoint(world, m_break.original.position);
    world.gapBegin = world.gapEnd = 0.0f;
    m_break.active = false;
    m_slowFor = 0.0f;
    m_holdUntilRelease = m_dragging;
    m_dragging = m_hovering = false;
}

bool BossLogic::dragPoint(World& world, const GameInput& input)
{
    const Ray& ray = input.aim;
    m_hovering = !input.mouseOverUi &&
                 distanceToRay(ray, m_break.point) < pointerRadius(ray, m_break.point, 4.0f, 0.035f, 11.0f);
    if (!input.fire || input.grabReleased)
        m_dragging = false;

    const glm::vec3 target = m_break.original.position;
    const auto grab = [&] {
        // The plane through the point and its target that faces the viewer most directly.
        const glm::vec3 view = glm::normalize(m_break.point - ray.origin);
        const glm::vec3 line = glm::normalize(target - m_break.point);
        const glm::vec3 facing = view - glm::dot(view, line) * line;
        m_dragNormal = glm::length(facing) > 0.05f ? glm::normalize(facing) : view;
        m_dragStartPoint = m_break.point;
        const std::optional<float> t = intersectPlane(ray, m_break.point, m_dragNormal);
        m_dragStartHit = t ? ray.at(*t) : m_break.point;
        m_verticalDrag.begin(m_break.point);
        m_dragVertical = input.vertical;
    };
    if (input.firePressed && m_hovering) {
        m_dragging = true;
        grab();
    }
    if (!m_dragging)
        return false;
    if (input.vertical != m_dragVertical)
        grab();

    glm::vec3 moved = m_break.point;
    if (input.vertical) {
        moved = m_verticalDrag.update(ray, true);
    } else if (const std::optional<float> t = intersectPlane(ray, m_dragStartPoint, m_dragNormal)) {
        moved = m_dragStartPoint + ray.at(*t) - m_dragStartHit;
    }
    // A careless swing of the mouse must not tie the track into a knot.
    constexpr float kMaxDistance = 32.0f;
    const glm::vec3 offset = moved - target;
    if (glm::length(offset) > kMaxDistance)
        moved = target + kMaxDistance * glm::normalize(offset);
    moved.y = std::max(moved.y, std::min(2.0f, target.y));

    if (glm::distance(moved, target) < 4.0f || distanceToRay(ray, target) < pointerRadius(ray, target, 2.5f, 0.022f, 7.0f))
        return true;
    if (moved != m_break.point)
        movePoint(world, moved);
    return false;
}

// Emergency brakes: stretches the way to a new gap over the promised time, however short the loop
// is and however fast the train.
void BossLogic::slowTrain(World& world, float dt)
{
    const float length = world.track.length();
    if (m_slowFor > 0.0f) {
        const float left = wrap(world.gapBegin - nose() - m_trainPosition, length);
        const float allowed = left * std::min(dt / m_slowFor, 1.0f);
        if (m_covered > allowed) {
            world.train.nudge(world.track, allowed - m_covered);
            m_covered = allowed;
            m_braking = world.train.speed() > 1.0f;
        }
        m_slowFor -= dt;
    }
}

bool BossLogic::trainInGap(const World& world) const
{
    const float length = world.track.length();
    return wrap(world.train.position() + nose() - world.gapBegin, length) < wrap(world.gapEnd - world.gapBegin, length);
}

// Every phase opens with the attack that is new in it, and none comes twice in a row but the wave of the first.
void BossLogic::planNext()
{
    constexpr float kOftenest = 0.7f;
    if (m_attacks == 0) {
        m_next = static_cast<Attack>(m_phase);
    } else if (m_phase < kPhaseCount - 1) {
        m_next = m_phase == 1 && m_attack == Attack::Wave ? Attack::Bombs : Attack::Wave;
    } else {
        // Mostly the one that has not been seen for longest.
        const std::array<Attack, 3> all{Attack::Wave, Attack::Bombs, Attack::Whirlpool};
        const auto oldest = std::find_if(all.begin(), all.end(), [this](Attack a) { return a != m_attack && a != m_before; });
        m_next = m_before == m_attack || m_random.uniform() < kOftenest ? *oldest : m_before;
    }
}

bool BossLogic::canAttack(const World& world, float dt)
{
    if (m_next != Attack::Whirlpool)
        return true;
    m_searchFor += dt;
    m_searchIn -= dt;
    if (m_searchIn > 0.0f)
        return false;
    m_searchIn = 0.2f;
    m_vortexPlace = Vortex::findPlace(world, m_home, Vortex::kStirTime + Vortex::kOpenTime);
    if (!m_vortexPlace && m_searchFor > kSearchTime) {
        m_next = m_attack == Attack::Wave ? Attack::Bombs : Attack::Wave;
        return true;
    }
    return m_vortexPlace.has_value();
}

void BossLogic::announce(const World& world)
{
    m_before = m_attack;
    m_attack = m_next;
    m_searchFor = m_searchIn = 0.0f;
    if (m_attack == Attack::Whirlpool) {
        m_thrown = 0;
        m_vortex.stir(*m_vortexPlace, static_cast<int>(std::lround(kHeartPerHealth * std::min(m_fullHealth, 30.0f))));
    }
    if (m_attack == Attack::Wave) {
        const float expected = telegraphTime() + kSlamTime + 0.7f * kMaxWaveTime;
        m_target = choosePoint(world, world.train.position() + expected * world.train.speed(), false);
    }
    enterState(State::Telegraph);
}

// After an attack it is worn out, and its weak spots stay open for a while.
void BossLogic::beginRest(float open)
{
    ++m_attacks;
    m_moved = false;
    m_missedFor = 0.0f;
    m_openLeft = open;
    planNext();
    enterState(State::Recover);
}

// It throws bombs at the train, which cannot get out of their way until it is free.
void BossLogic::holdTrain(const World& world)
{
    if (!m_vortex.there() || m_vortex.stage() == Vortex::Stage::Closing) {
        if (m_bombs.flying().empty())
            beginRest(kPhases[m_phase].openAfterBombs + (m_vortex.health() > 0.0f ? 0.0f : kBurstBonus));
        return;
    }
    if (m_thrown == kMostThrown || m_vortex.grip() < 0.6f || m_vortex.heldFor() < kFirstThrow + kThrowPause * static_cast<float>(m_thrown))
        return;
    constexpr std::array<int, kMostThrown> kCars{2, 1, 2}; // not the one with the gun, whose view a ring would block
    Train train = world.train;
    train.nudge(world.track, m_vortex.creep() * train.speed() * kThrowFlight);
    const glm::mat4 car = train.carPose(world.track, kCars[static_cast<size_t>(m_thrown)] % train.carCount()).body;
    const glm::vec3 up(car[1]);
    m_bombs.throwAt(mouth(), {glm::vec3(car[3]) + 1.2f * up, up, true}, kThrowFlight);
    m_recoil = 1.0f;
    ++m_thrown;
}

BossLogic::Events BossLogic::update(World& world, const GameInput& input, float swell, float dt)
{
    Events events;
    if (m_state == State::Inactive)
        return events;
    // It never drives backwards: a train at rest only seems to, by a rounding error, and has not gone round the loop.
    m_covered = std::max(std::remainder(world.train.position() - m_trainPosition, world.track.length()), 0.0f);
    m_heldFor = std::max(m_heldFor - dt, 0.0f);
    m_stateTime += held() ? 0.0f : dt;
    m_stay += dt;
    m_openLeft = std::max(m_openLeft - (held() ? 0.0f : dt), 0.0f);
    m_rage = std::max(m_rage - dt, 0.0f);
    m_recoil = std::max(m_recoil - 5.0f * dt, 0.0f);
    m_braking = false;
    if (!input.fire)
        m_holdUntilRelease = false;

    if (m_state != State::Dying && m_health <= 0.0f) {
        if (m_break.active) {
            mendTrack(world);
            events.trackHealed = true;
        }
        m_wave.running = false;
        m_bombs.burstAll();
        m_vortex.close();
        enterState(State::Dying);
        events.died = true;
    }
    // What it has lost while it was held shows only now.
    if (!held() && m_phase + 1 < kPhaseCount && m_health < phaseEnd())
        m_phaseLost = true;
    if (!held() && m_phaseLost && (m_state == State::Idle || m_state == State::Recover)) {
        m_phaseLost = false;
        ++m_phase;
        m_attacks = 0;
        planNext();
        m_openLeft = 0.0f;
        m_rage = kRageTime;
        events.newPhase = events.roar = true;
        enterState(State::Idle);
    }

    if (m_retreats && m_state != State::Diving && m_state != State::Dying) {
        m_vortex.close();
        dive();
        events.dived = true;
    }

    switch (m_state) {
    case State::Rising:
        if (m_stateTime >= m_riseTime) {
            events.roar = true;
            m_stay = 0.0f;
            enterState(State::Idle);
        }
        break;
    case State::Idle:
        if (raging() || m_stateTime < (m_moved ? kIdleAfterMove : 1.0f) * kPhases[m_phase].idle)
            break;
        if (timeToMove(world, 0.0f, dt)) {
            dive();
            events.dived = true;
        } else if (!m_break.active && !m_wave.running && canAttack(world, dt)) {
            events.roar = true;
            announce(world);
        }
        break;
    case State::Diving:
        if (m_stateTime >= kDiveTime && !m_retreats)
            surface(world, bestSpot(world, m_spots, visit(m_phase, nextAttack(), kSurfaceTime, kIdleAfterMove * kPhases[m_phase].idle)), kSurfaceTime);
        break;
    case State::Telegraph:
        if (m_stateTime >= telegraphTime()) {
            if (m_attack == Attack::Bombs)
                m_bombs.aim(world, mouth(), kPhases[m_phase].spitPause);
            enterState(State::Strike);
        }
        break;
    case State::Strike:
        if (m_attack == Attack::Wave) {
            if (m_stateTime >= kSlamTime) {
                launchWave(world);
                events.slam = true;
                beginRest(kPhases[m_phase].open);
            }
        } else if (m_attack == Attack::Whirlpool) {
            holdTrain(world);
        } else if (m_bombs.toSpit() > 0) {
            if (m_stateTime >= kPhases[m_phase].spitPause * static_cast<float>(InkBombs::kSalvo - m_bombs.toSpit())) {
                m_bombs.spit(mouth());
                m_recoil = 1.0f;
            }
        } else if (m_bombs.flying().empty()) { // one thing after the other: no weak spots while they fly
            beginRest(kPhases[m_phase].openAfterBombs);
        }
        break;
    case State::Recover:
        if (held())
            break;
        if (m_openLeft <= 0.0f || leftBehind(world, dt)) {
            m_openLeft = 0.0f;
            enterState(State::Idle);
        } else if (m_stateTime >= kLeastOpen && timeToMove(world, kPhases[m_phase].idle, dt)) {
            dive();
            events.dived = true;
        }
        break;
    case State::Dying:
        if (m_stateTime >= kDyingTime) {
            stop(world);
            events.finished = true;
            return events;
        }
        break;
    case State::Inactive: break;
    }

    if (m_wave.running) {
        m_wave.travelled += kWaveSpeed * dt;
        if (m_wave.travelled >= m_wave.reach) {
            m_wave.running = false;
            breakTrack(world);
            events.trackBroken = true;
        }
    }

    if (m_break.active) {
        slowTrain(world, dt);
        m_break.age += dt;
        m_break.healIn -= dt;
        if (m_break.age < kThrowTime + dt) {
            const float t = std::min(m_break.age / kThrowTime, 1.0f);
            movePoint(world, glm::mix(m_break.original.position, m_break.thrown, t * (2.0f - t)));
        } else if (std::exchange(m_repairNow, false) || dragPoint(world, input)) {
            mendTrack(world);
            events.trackRepaired = true;
        } else if (m_break.healIn <= 0.0f) {
            mendTrack(world);
            events.trackHealed = true;
        }
        if (m_break.active && trainInGap(world)) {
            m_fallPosition = world.train.carPose(world.track, 0).center;
            const float room = world.track.length() - kGapLength - trainLength(world.train) - nose();
            world.train.place(world.track, world.gapBegin - nose() - glm::clamp(room, 2.0f, kPutBack));
            world.train.running = true;
            m_break.healIn = std::min(m_break.healIn, kHealAfterFall);
            m_slowFor = kHealAfterFall + 1.0f;
            events.trainFell = true;
        }
    }
    events.whirlpool = m_vortex.update(world, m_covered, dt);
    m_braking = m_braking || m_vortex.grip() > 0.2f;
    m_trainPosition = world.train.position();
    events.bombs = m_bombs.update(world, dt);
    moveHead(world, swell, dt);
    return events;
}

BossLogic::Hit BossLogic::hit(const glm::vec3& position, float radius, float damage)
{
    if (m_state == State::Inactive || m_state == State::Dying || m_health <= 0.0f)
        return Hit::Miss;
    const InkBombs::Hit bomb = m_bombs.hit(position, radius);
    if (bomb != InkBombs::Hit::Miss)
        return bomb == InkBombs::Hit::Burst ? Hit::BombBurst : Hit::Bomb;
    const Vortex::Hit heart = m_vortex.hit(position, radius);
    if (heart == Vortex::Hit::Burst)
        m_bombs.burstAll();
    if (heart != Vortex::Hit::Miss)
        return heart == Vortex::Hit::Burst ? Hit::HeartBurst : Hit::Heart;
    const glm::vec3 p(glm::inverse(headTransform()) * glm::vec4(position, 1.0f));
    const glm::vec3 mirrored(std::abs(p.x), p.y, p.z);
    const bool onWeakSpot = glm::distance(mirrored, kEye) < 3.8f + radius || glm::distance(p, kMouth) < 6.5f + radius;
    const bool onBody = onWeakSpot || insideEllipsoid(p, {0.0f, 21.0f, -3.0f}, {11.0f, 15.0f, 11.0f}, radius) ||
                        insideEllipsoid(p, {0.0f, 19.0f, 13.0f}, {8.5f, 8.0f, 12.5f}, radius) ||
                        insideEllipsoid(p, {0.0f, 5.0f, -5.0f}, {8.0f, 18.0f, 10.0f}, radius);
    if (!onBody)
        return Hit::Miss;

    const bool weak = onWeakSpot && weakSpotsOpen();
    const Hit result = weak ? Hit::WeakSpot : Hit::Body;
    if (m_phaseLost) // the next phase has to show itself first
        return result;
    hurt(damage * (weak ? 1.0f : kBodyShare));
    return result;
}

void BossLogic::shootDown(const glm::vec3& position)
{
    while (m_bombs.hit(position, 0.0f) == InkBombs::Hit::Damaged) {}
}

bool BossLogic::daze(float seconds, bool still)
{
    if (!up() || m_phaseLost || m_health <= 0.0f)
        return false;
    if (m_state != State::Recover) { // it has had its attack
        m_bombs.burstAll();
        m_vortex.close();
        beginRest(0.0f);
    }
    m_rage = 0.0f;
    m_missedFor = 0.0f;
    m_openLeft = std::max(m_openLeft, still ? 0.5f : seconds);
    m_heldFor = still ? seconds : 0.0f;
    return true;
}

void BossLogic::hurt(float damage)
{
    if (m_state == State::Inactive || m_state == State::Dying || m_health <= 0.0f || m_phaseLost)
        return;
    const float before = m_health;
    m_health -= damage;
    // Who shoots very well still gets to see the attacks of each phase, only sooner.
    if (held()) { // nobody shall call for help in vain
        if (m_phase + 1 < kPhaseCount)
            m_health = std::max(m_health, 0.02f * m_fullHealth);
    } else if (m_health <= phaseEnd()) {
        if (m_attacks < kPhases[m_phase].attacks) {
            m_health = std::max(std::min(phaseEnd(), before), 0.01f * m_fullHealth);
            m_openLeft = 0.0f;
        } else if (m_phase + 1 < kPhaseCount) {
            m_health = std::min(phaseEnd(), before);
            m_phaseLost = true;
        }
    }
    m_health = std::max(m_health, 0.0f);
}
