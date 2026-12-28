#include "game/ChaseCamera.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kFovY = 0.96f; // 55 degrees
constexpr float kNear = 0.3f;
constexpr float kFar = 1500.0f;
constexpr float kBack = 13.0f;
constexpr float kAbove = 8.5f;
constexpr float kClearance = 3.0f; // above the swell and the hills
constexpr float kDeadZone = 0.17f; // radians around the middle of the picture
constexpr float kTurnRate = 3.0f;

float wrapAngle(float a)
{
    return std::remainder(a, glm::two_pi<float>());
}

float ease(float rate, float dt)
{
    return 1.0f - std::exp(-rate * dt);
}

float positionOfGun(const Train& train)
{
    return train.position() - static_cast<float>(train.carCount() - 1) * (Train::kCarLength + Train::kCarGap);
}

// Moves a point out of a tube around the rails.
glm::vec3 clearOf(const std::vector<glm::vec3>& rails, glm::vec3 p, float radius)
{
    for (int pass = 0; pass < 3 && !rails.empty(); ++pass) {
        const glm::vec3 nearest = *std::min_element(rails.begin(), rails.end(), [&p](const glm::vec3& a, const glm::vec3& b) { return glm::distance(a, p) < glm::distance(b, p); });
        const float distance = glm::distance(nearest, p);
        if (distance >= radius)
            break;
        p = nearest + radius * (distance > 1e-3f ? (p - nearest) / distance : glm::vec3(0.0f, 1.0f, 0.0f));
    }
    return p;
}

} // namespace

TunnelPassage ChaseCamera::passage(const World& world, const Terrain& terrain)
{
    constexpr float kFollow = 22.0f; // behind the gun: its car stands between, so further away than outside
    constexpr float kRoof = 9.1f;  // above the rails: over the roof of the car, under the vault of the tunnel
    constexpr float kAside = 2.1f; // beside the spine that hangs from the vault, to look past the car
    constexpr float kRibs = 22.0f; // in front of a portal the spine goes on
    constexpr float kRamp = 45.0f;
    const float gun = positionOfGun(world.train);
    const Frame frame = world.track.frameAt(gun - kFollow);
    return {frame.position + kAside * frame.right + glm::vec3(0.0f, kRoof, 0.0f), terrain.inTunnel(gun, kRibs - kFollow, kRibs + kFollow, kRamp)};
}

std::vector<glm::vec3> ChaseCamera::railsAround(const World& world)
{
    constexpr float kFar = 60.0f;
    const float gun = positionOfGun(world.train);
    std::vector<glm::vec3> points;
    for (float s = gun - kFar; s <= gun + kFar; s += 2.0f)
        points.push_back(world.track.frameAt(s).position);
    return points;
}

glm::vec3 ChaseCamera::forward() const
{
    return {std::sin(yaw()) * std::cos(m_pitch), std::sin(m_pitch), std::cos(yaw()) * std::cos(m_pitch)};
}

glm::vec3 ChaseCamera::wantedEye(const glm::vec3& gun) const
{
    const float yaw = m_heading + m_turn;
    return gun - kBack * glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) + glm::vec3(0.0f, kAbove, 0.0f);
}

void ChaseCamera::followHeading(const glm::mat4& car, float blend, float most)
{
    // Upside down in a loop the direction of travel flips for a moment; ignore it there.
    const glm::vec3 up(car[1]);
    const glm::vec3 along(car[2]);
    if (up.y < 0.4f)
        return;
    m_heading += glm::clamp(blend * wrapAngle(std::atan2(along.x, along.z) - m_heading), -most, most);
}

float ChaseCamera::angleTo(const glm::vec3& point) const
{
    const glm::vec3 line = point - m_eye;
    return wrapAngle(std::atan2(line.x, line.z) - m_heading - m_turn);
}

// Turns until the point is within the comfort angle of the middle of the picture.
void ChaseCamera::lead(const glm::vec3& interest, float comfort, float dt)
{
    constexpr float kLeadRate = 1.2f;
    const float off = angleTo(interest);
    const float beyond = std::max(std::abs(off) - comfort, 0.0f);
    m_turn = wrapAngle(m_turn + std::copysign(std::min(beyond, 0.8f), off) * m_lead * kLeadRate * dt);
}

void ChaseCamera::reset(const glm::vec3& gun, const glm::mat4& car)
{
    m_turn = m_tilt = m_lead = m_inside = 0.0f;
    m_through = false;
    m_pitch = -0.2f;
    followHeading(car, 1.0f, glm::pi<float>());
    m_eye = wantedEye(gun);
}

void ChaseCamera::update(const glm::vec3& gun, const glm::mat4& car, const glm::vec3& aim, const Terrain& terrain, bool frozen, float dt,
                         const std::optional<glm::vec3>& interest, const TunnelPassage& passage, const std::vector<glm::vec3>& rails)
{
    // In a tunnel the view points ahead. That is of no use to somebody who fights the boss or looks back.
    constexpr float kAhead = 2.0f; // radians
    constexpr float kLetGo = 1.3f; // per second
    if (passage.share <= 0.0f)
        m_through = !frozen && !interest && std::abs(m_turn) < kAhead;
    else if (interest && !terrain.solid(m_eye) && !terrain.solid(gun)) // the boss came meanwhile
        m_through = false;
    m_inside = std::max(m_through ? passage.share : 0.0f, m_inside - kLetGo * dt);
    if (!frozen) {
        const float before = m_heading;
        constexpr float kQuickest = 1.4f; // radians per second: a hairpin must not whip the picture round
        followHeading(car, ease(3.0f, dt), kQuickest * dt);
        if (interest) // the train may turn below, the view stays on it
            m_turn = wrapAngle(m_turn - m_lead * wrapAngle(m_heading - before));
        const float aside = wrapAngle(std::atan2(aim.x, aim.z) - yaw());
        const float beyond = (1.0f - m_inside) * std::max(std::abs(aside) - kDeadZone, 0.0f);
        m_turn = wrapAngle(m_turn + std::copysign(std::min(beyond, 0.7f), aside) * kTurnRate * dt);
        if (interest) {
            const bool steersAway = beyond > 0.0f && aside * angleTo(*interest) < 0.0f;
            m_lead += ease(steersAway ? 12.0f : 1.5f, dt) * ((steersAway ? 0.0f : 1.0f) - m_lead);
            lead(*interest, 0.3f, dt);
        } else {
            m_lead = 0.0f;
        }

        // A higher track looks further down; the pointer adds a little on top.
        const float above = std::atan(std::max(gun.y - 8.0f, 0.0f) / 130.0f);
        const float pointer = std::asin(glm::clamp(aim.y, -1.0f, 1.0f)) - m_pitch;
        m_tilt += ease(3.0f, dt) * (glm::clamp(0.35f * pointer, -0.2f, 0.2f) - m_tilt);
        const float level = glm::mix(-0.2f - above, -0.08f, m_inside);
        m_pitch += ease(4.0f, dt) * (level + m_tilt - m_pitch);
    } else if (interest) {
        m_lead = 1.0f;
        lead(*interest, 0.5f, dt);
    }

    constexpr float kBesideRails = 6.5f; // closer only for a moment
    constexpr float kClosest = 4.5f;
    glm::vec3 wanted = clearOf(rails, wantedEye(gun), kBesideRails);
    // Rise before the hill arrives: look at the ground from the eye up to just past the gun, and at what stands
    // close by at the sides of the picture, such as the rock beside a portal.
    float ground = kWaterLevel;
    const glm::vec3 direction = forward();
    const auto look = [&](const glm::vec3& p) { ground = std::max(ground, terrain.height(p.x, p.z)); };
    for (int i = -1; i <= 5; ++i)
        look(wanted + 4.0f * static_cast<float>(i) * direction);
    const glm::vec3 side = glm::normalize(glm::cross(direction, glm::vec3(0.0f, 1.0f, 0.0f)));
    for (const float across : {-0.9f, 0.9f}) {
        for (const float away : {6.0f, 12.0f})
            look(wanted + away * glm::normalize(direction + across * side));
    }
    wanted.y = std::max(wanted.y, ground + kClearance);
    m_eye += ease(9.0f, dt) * (glm::mix(wanted, passage.eye, m_inside) - m_eye);
    m_eye = clearOf(rails, m_eye, kClosest);
    if (m_inside < 1.0f)
        m_eye.y = std::max(m_eye.y, std::max(terrain.height(m_eye.x, m_eye.z), kWaterLevel) + kClearance);
}

PassView ChaseCamera::view(float aspect) const
{
    PassView result;
    result.eye = m_eye;
    result.view = glm::lookAt(m_eye, m_eye + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
    result.projection = glm::perspective(kFovY, aspect, kNear, kFar);
    return result;
}
