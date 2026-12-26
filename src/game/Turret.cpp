#include "game/Turret.h"

#include "core/Models.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace ballistics {

std::optional<Solution> solve(const glm::vec3& from, const glm::vec3& to)
{
    const glm::vec2 flat(to.x - from.x, to.z - from.z);
    const float x = std::max(glm::length(flat), 0.01f);
    const float y = to.y - from.y;
    const float v2 = kShellSpeed * kShellSpeed;
    const float root = v2 * v2 - kShellGravity * (kShellGravity * x * x + 2.0f * y * v2);
    if (root < 0.0f)
        return std::nullopt;
    const float slope = (v2 - std::sqrt(root)) / (kShellGravity * x);
    const float cosine = 1.0f / std::sqrt(1.0f + slope * slope);
    Solution s;
    s.direction = glm::vec3(flat.x / x * cosine, slope * cosine, flat.y / x * cosine);
    s.time = x / (kShellSpeed * cosine);
    return s;
}

Solution intercept(const glm::vec3& from, const Motion& target)
{
    Solution best;
    best.time = glm::distance(from, target.position) / kShellSpeed;
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 goal = target.at(best.time);
        const std::optional<Solution> s = solve(from, goal);
        if (!s) {
            const glm::vec3 flat(goal.x - from.x, 0.0f, goal.z - from.z);
            best.direction = glm::normalize(glm::normalize(flat) + glm::vec3(0.0f, 1.0f, 0.0f));
            return best;
        }
        best = *s;
    }
    return best;
}

Motion toss(const glm::vec3& from, const glm::vec3& to, float time, float gravity)
{
    return {from, (to - from) / time + glm::vec3(0.0f, 0.5f * gravity * time, 0.0f), gravity};
}

} // namespace ballistics

namespace {

constexpr float kBarrelRadius = 0.95f;

float wrapAngle(float a)
{
    return std::remainder(a, glm::two_pi<float>());
}

// Height of the caboose below a point next to the barrel, relative to the pivot.
// The numbers follow models::caboose(): a vaulted roof and a cupola near the tail.
float roofBelow(float x, float z)
{
    constexpr float kNothing = -100.0f;
    const glm::vec3 pivot = models::kCabooseTurret + models::kTurretPivot;
    const auto vault = [&](float halfWidth, float eaves, float rise, float zMin, float zMax) {
        const float carZ = z + pivot.z;
        if (std::abs(x) > halfWidth || carZ < zMin || carZ > zMax)
            return kNothing;
        const float t = x / halfWidth;
        return eaves + rise * (1.0f - t * t) - pivot.y;
    };
    return std::max(vault(2.95f, 6.83f, 0.6f, -4.95f, 4.95f), vault(2.1f, 8.87f, 0.4f, -3.95f, -0.45f));
}

} // namespace

float Turret::minPitch(float yaw)
{
    constexpr float kLowest = -0.75f;
    constexpr int kSteps = 12;
    const float sine = std::sin(yaw);
    const float cosine = std::cos(yaw);
    float lowest = kLowest;
    for (int i = 1; i <= kSteps; ++i) {
        const float along = models::kMuzzle.z * static_cast<float>(i) / kSteps;
        for (const float side : {-1.0f, -0.7f, 0.0f, 0.7f, 1.0f}) {
            const float across = side * kBarrelRadius;
            const float under = std::sqrt(1.0f - side * side) * kBarrelRadius; // of the round barrel
            const float roof = roofBelow(sine * along + cosine * across, cosine * along - sine * across);
            lowest = std::max(lowest, std::atan((roof + under + 0.05f) / along));
        }
    }
    return lowest;
}

bool Turret::clearsRoof(const glm::mat4& car, const glm::vec3& worldDirection, float tolerance)
{
    const glm::vec3 local = glm::transpose(glm::mat3(car)) * worldDirection;
    return std::asin(glm::clamp(local.y, -1.0f, 1.0f)) >= minPitch(std::atan2(local.x, local.z)) - tolerance;
}

void Turret::turnTowards(const glm::mat4& car, const glm::vec3& worldDirection, float dt)
{
    const glm::vec3 local = glm::transpose(glm::mat3(car)) * worldDirection;
    m_recoil = std::max(m_recoil - 14.0f * dt, 0.0f);
    constexpr float kFullSpin = 21.0f; // radians per second
    m_spin = wrapAngle(m_spin + kFullSpin * m_spinSpeed * dt);
    m_spinSpeed *= std::exp(-2.5f * dt);

    // Near the zenith yaw means nothing, so keep the current one.
    const float wantedYaw = std::hypot(local.x, local.z) > 0.05f ? std::atan2(local.x, local.z) : m_yaw;
    const float turn = glm::clamp(wrapAngle(wantedYaw - m_yaw), -kYawSpeed * dt, kYawSpeed * dt);
    const float nextYaw = wrapAngle(m_yaw + turn);

    // Start lifting the barrel shortly before it reaches the cupola, and wait there if it is still too low.
    const float reach = glm::clamp(wrapAngle(wantedYaw - m_yaw), -0.4f, 0.4f);
    float lowest = minPitch(m_yaw);
    for (int i = 1; i <= 8; ++i)
        lowest = std::max(lowest, minPitch(m_yaw + reach * static_cast<float>(i) / 8.0f));
    lowest = std::max(lowest, minPitch(nextYaw));
    const float wantedPitch = std::clamp(std::asin(glm::clamp(local.y, -1.0f, 1.0f)), lowest, kMaxPitch);
    m_pitch += glm::clamp(wantedPitch - m_pitch, -kPitchSpeed * dt, kPitchSpeed * dt);
    if (m_pitch >= minPitch(nextYaw))
        m_yaw = nextYaw;
}

glm::mat4 Turret::baseMatrix(const glm::mat4& car) const
{
    return glm::rotate(glm::translate(car, models::kCabooseTurret), m_yaw, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Turret::barrelMatrix(const glm::mat4& car) const
{
    const glm::mat4 raised = glm::rotate(glm::translate(baseMatrix(car), models::kTurretPivot), -m_pitch, glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::translate(raised, glm::vec3(0.0f, 0.0f, -0.22f * m_recoil));
}

glm::mat4 Turret::barrelsMatrix(const glm::mat4& car) const
{
    return glm::rotate(barrelMatrix(car), m_spin, glm::vec3(0.0f, 0.0f, 1.0f));
}

glm::vec3 Turret::direction(const glm::mat4& car) const
{
    const float flat = std::cos(m_pitch);
    return glm::mat3(car) * glm::vec3(std::sin(m_yaw) * flat, std::sin(m_pitch), std::cos(m_yaw) * flat);
}

glm::vec3 Turret::pivot(const glm::mat4& car)
{
    return glm::vec3(car * glm::vec4(models::kCabooseTurret + models::kTurretPivot, 1.0f));
}

glm::vec3 Turret::muzzle(const glm::mat4& car) const
{
    return pivot(car) + models::kMuzzle.z * direction(car);
}
