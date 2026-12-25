#include "world/Flock.h"

#include "core/Models.h"
#include "world/World.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kTwoPi = 6.28318531f;

constexpr float kSight = 36.0f;
constexpr float kPersonalSpace = 13.0f; // they are 8 wide
constexpr float kTouching = 6.0f;
constexpr float kCruise = 15.0f;
constexpr float kSlowest = 10.0f;
constexpr float kFastest = 21.0f;
constexpr float kPanicSpeed = 14.0f; // on top of that
constexpr float kMaxForce = 24.0f;   // acceleration
constexpr float kPanicForce = 30.0f; // on top of that
constexpr float kDodgeForce = 45.0f; // away from obstacles, whatever else they want
constexpr float kCalmDown = 3.5f;    // seconds after a fright
constexpr float kWarning = 1.5f;     // seconds in which they get off the rails before a train
constexpr float kRange = 150.0f;     // from the main island
constexpr float kGravity = 12.0f;    // decides how far they lean into a turn

glm::vec3 flat(const glm::vec3& v)
{
    return {v.x, 0.0f, v.z};
}

glm::vec3 limited(const glm::vec3& v, float longest)
{
    const float length = glm::length(v);
    return length > longest ? v * (longest / length) : v;
}

glm::vec3 directionOr(const glm::vec3& v, const glm::vec3& fallback)
{
    const float length = glm::length(v);
    return length > 1e-4f ? v / length : fallback;
}

} // namespace

Frame Gull::frame() const
{
    Frame f;
    f.position = position;
    f.tangent = directionOr(velocity, {0.0f, 0.0f, 1.0f});
    f.right = directionOr(glm::cross(up, f.tangent), {1.0f, 0.0f, 0.0f});
    f.up = glm::cross(f.tangent, f.right);
    return f;
}

GullPose gullPose(const Gull& gull)
{
    // The hand of the wing follows the arm with a delay, so the wing folds on the way up. In a
    // glide both rest in the shape of a flat M.
    const float arm = glm::mix(0.30f, 0.12f + 0.62f * std::sin(gull.wingPhase), gull.beat);
    const float hand = glm::mix(-0.42f, -0.24f + 0.55f * std::sin(gull.wingPhase - 1.2f), gull.beat);
    const glm::vec3 axis(0.0f, 0.0f, 1.0f);

    GullPose pose;
    // The body goes up while the wings push down.
    pose.body = glm::translate(gull.frame().matrix(), {0.0f, -0.28f * gull.beat * std::sin(gull.wingPhase), 0.0f});
    for (size_t side = 0; side < 2; ++side) {
        const glm::mat4 half = side == 0 ? pose.body : glm::scale(pose.body, {-1.0f, 1.0f, 1.0f});
        pose.innerWings[side] = glm::rotate(glm::translate(half, models::kGullShoulder), arm, axis);
        pose.outerWings[side] = glm::rotate(glm::translate(pose.innerWings[side], models::kGullWrist), hand, axis);
    }
    return pose;
}

Flock::Flock(std::uint32_t seed) : m_random(seed)
{
    const glm::vec3 start = meetingPoint();
    const glm::vec3 heading = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), flat(start)));
    m_gulls.resize(kCount);
    for (Gull& gull : m_gulls) {
        gull.position = start + glm::vec3(m_random.range(-22.0f, 22.0f), m_random.range(-9.0f, 9.0f), m_random.range(-22.0f, 22.0f));
        gull.velocity = kCruise * heading;
        gull.wingPhase = m_random.range(0.0f, kTwoPi);
        gull.untilChange = m_random.range(0.5f, 5.0f);
    }
}

// Goes round the main island in 45 seconds, slower than the birds fly.
glm::vec3 Flock::meetingPoint() const
{
    const float angle = kTwoPi * m_time / 45.0f + 0.5f;
    const float distance = 86.0f + 12.0f * std::sin(0.37f * m_time);
    return {distance * std::sin(angle), 45.0f + 8.0f * std::sin(0.23f * m_time + 1.0f), distance * std::cos(angle)};
}

void Flock::scare(const glm::vec3& where, float radius)
{
    for (Gull& gull : m_gulls) {
        const float distance = glm::distance(gull.position, where);
        const float alarm = 1.0f - 0.4f * distance / radius;
        if (distance < radius && alarm > gull.alarm) {
            gull.alarm = alarm;
            gull.danger = where;
        }
    }
}

void Flock::collectObstacles(const World& world)
{
    m_obstacles.clear();
    for (const IslandSite& site : world.sites) {
        // Palms grow on the lower half and may be taller than the peak.
        const float top = site.position.y + std::max(site.params.height, 0.6f * site.params.height + 20.0f);
        m_obstacles.push_back({{site.position.x, top, site.position.z}, site.params.radius, true});
        if (site.lighthouseHeight > 0.0f) {
            const float tower = site.position.y + site.params.height + site.lighthouseHeight + 4.0f;
            m_obstacles.push_back({{site.position.x, tower, site.position.z}, 0.2f * site.lighthouseHeight, true});
        }
    }
    // The train, and the rails that it will be on shortly: it is quicker than the birds.
    constexpr float kPitch = Train::kCarLength + Train::kCarGap;
    const float ahead = kWarning * world.train.speed();
    for (float s = -kPitch * (static_cast<float>(world.train.carCount()) - 0.5f); s < std::max(ahead, 1.0f); s += kPitch) {
        const Frame frame = world.track.frameAt(world.train.position() + s);
        m_obstacles.push_back({frame.position + 4.0f * frame.up, 8.0f, false});
    }
    for (const Prop& prop : world.props) {
        if (prop.model == ModelId::BossHead)
            m_obstacles.push_back({glm::vec3(prop.transform[3]) + glm::vec3(0.0f, 18.0f, 0.0f), 24.0f, false});
        else if (prop.model == ModelId::SeaMonster)
            m_obstacles.push_back({glm::vec3(prop.transform[3]) + glm::vec3(0.0f, 6.0f, 0.0f), 10.0f, false});
    }
}

glm::vec3 Flock::avoidance(const Gull& gull) const
{
    constexpr float kMargin = 18.0f; // room to turn in
    glm::vec3 away(0.0f);
    for (const Obstacle& obstacle : m_obstacles) {
        glm::vec3 offset = gull.position - obstacle.center;
        float above = 0.0f;
        if (obstacle.column) {
            above = std::max(offset.y, 0.0f);
            offset.y = 0.0f;
        }
        const float distance = glm::length(offset);
        const float closeness = 1.0f - std::max(distance - obstacle.radius, above) / kMargin;
        if (closeness <= 0.0f)
            continue;
        const glm::vec3 outward = directionOr(offset, {0.0f, 1.0f, 0.0f});
        // Over a hill it is enough to climb.
        away += closeness * (obstacle.column && above > 0.0f ? glm::normalize(outward + glm::vec3(0.0f, 1.5f, 0.0f)) : outward);
        // Whoever flies straight at it turns to one side early.
        const float towards = -glm::dot(gull.velocity, outward) / kCruise;
        if (towards > 0.0f) {
            const glm::vec3 around = directionOr(flat(gull.velocity + glm::dot(gull.velocity, outward) * -outward), {outward.z, 0.0f, -outward.x});
            away += closeness * towards * around;
        }
    }
    return away;
}

void Flock::update(const World& world, float dt)
{
    m_time += dt;
    collectObstacles(world);
    const glm::vec3 goal = meetingPoint();

    m_steering.resize(m_gulls.size());
    for (size_t i = 0; i < m_gulls.size(); ++i) {
        const Gull& gull = m_gulls[i];
        glm::vec3 apart(0.0f);
        glm::vec3 dodge = avoidance(gull);
        glm::vec3 heading(0.0f);
        glm::vec3 middle(0.0f);
        float seen = 0.0f;
        for (size_t j = 0; j < m_gulls.size(); ++j) { // 36 birds need no grid
            const glm::vec3 offset = gull.position - m_gulls[j].position;
            const float distance = glm::length(offset);
            if (j == i || distance > kSight)
                continue;
            if (distance < kPersonalSpace) {
                // Two birds in one place part along an axis of their own.
                const glm::vec3 away = directionOr(offset, i < j ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(-1.0f, 0.0f, 0.0f));
                apart += (1.0f - distance / kPersonalSpace) * away;
                dodge += std::max(1.0f - distance / kTouching, 0.0f) * away;
            }
            heading += m_gulls[j].velocity;
            middle += m_gulls[j].position;
            seen += 1.0f;
        }
        const float calm = 1.0f - gull.alarm;
        glm::vec3 steering = (22.0f + 14.0f * gull.alarm) * apart;
        if (seen > 0.0f) {
            steering += calm * 1.3f * (heading / seen - gull.velocity);
            steering += calm * 0.35f * (middle / seen - gull.position);
        }
        steering += calm * limited(0.35f * (goal - gull.position), 11.0f);
        steering += 0.6f * (kCruise - glm::length(gull.velocity)) * directionOr(gull.velocity, {0.0f, 0.0f, 1.0f});
        if (gull.alarm > 0.0f) {
            // To the sides, because there is little room above them.
            const glm::vec3 outward = directionOr(flat(gull.position - gull.danger), {1.0f, 0.0f, 0.0f});
            steering += 46.0f * gull.alarm * glm::normalize(outward + glm::vec3(0.0f, 0.35f, 0.0f));
        }
        // Even in a panic they do not leave the islands.
        const float outside = std::max(glm::length(flat(gull.position)) - kRange, 0.0f);
        steering -= outside * directionOr(flat(gull.position), {1.0f, 0.0f, 0.0f});
        steering.y -= 1.2f * gull.velocity.y;
        m_steering[i] = limited(steering, kMaxForce + kPanicForce * gull.alarm) + limited(kDodgeForce * dodge, kDodgeForce);
    }
    for (size_t i = 0; i < m_gulls.size(); ++i)
        fly(m_gulls[i], m_steering[i], dt);
}

void Flock::fly(Gull& gull, const glm::vec3& steering, float dt)
{
    const glm::vec3 before = gull.velocity;
    glm::vec3 velocity = before + dt * steering;
    // Birds do not climb or dive steeply.
    const float level = glm::length(flat(velocity));
    velocity.y = glm::clamp(velocity.y, -0.7f * level, 0.7f * level);
    const float speed = glm::clamp(glm::length(velocity), kSlowest, kFastest + kPanicSpeed * gull.alarm);
    gull.velocity = speed * directionOr(velocity, before / glm::length(before));
    // Close to the lowest and the highest level they fly level, whatever chases them.
    gull.velocity.y = glm::clamp(gull.velocity.y, 1.5f * (kLowest - gull.position.y), 1.5f * (kHighest - gull.position.y));
    gull.position += dt * gull.velocity;
    gull.alarm = std::max(gull.alarm - dt / kCalmDown, 0.0f);

    // Level wings feel gravity and the pull of the turn straight from above.
    const glm::vec3 forward = glm::normalize(gull.velocity);
    glm::vec3 pull = (gull.velocity - before) / std::max(dt, 1e-4f);
    pull -= glm::dot(pull, forward) * forward;
    const glm::vec3 lean = glm::normalize(glm::vec3(0.0f, kGravity, 0.0f) + limited(flat(pull), 1.6f * kGravity));
    gull.up = directionOr(gull.up + std::min(4.0f * dt, 1.0f) * (lean - gull.up), {0.0f, 1.0f, 0.0f});

    gull.untilChange -= dt;
    if (gull.untilChange <= 0.0f) {
        gull.glides = !gull.glides;
        gull.untilChange = m_random.range(2.0f, 5.0f);
    }
    const float climb = gull.velocity.y / speed;
    const bool rests = gull.glides && gull.alarm < 0.05f && climb < 0.12f;
    gull.beat += ((rests ? 0.0f : 1.0f) - gull.beat) * std::min(4.0f * dt, 1.0f);
    const float beatsPerSecond = 1.5f + 1.2f * std::max(climb, 0.0f) + 1.8f * gull.alarm;
    gull.wingPhase = std::fmod(gull.wingPhase + kTwoPi * beatsPerSecond * dt, kTwoPi);
}
