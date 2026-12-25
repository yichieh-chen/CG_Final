#pragma once

#include <glm/glm.hpp>

#include <optional>

// Flight of a cannonball. It is heavy, so the player sees it drop, but fast
// enough that a small lead is all a moving target needs.
namespace ballistics {

constexpr float kShellSpeed = 95.0f;
constexpr float kShellGravity = 26.0f;

struct Solution {
    glm::vec3 direction{0.0f, 0.0f, 1.0f};
    float time = 0.0f;
};
// The flatter of the two arcs; empty when the target is out of range.
std::optional<Solution> solve(const glm::vec3& from, const glm::vec3& to);

struct Motion {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float gravity = 0.0f;

    glm::vec3 at(float t) const { return position + velocity * t - glm::vec3(0.0f, 0.5f * gravity * t * t, 0.0f); }
};
// Aims ahead of a moving target. Out of range gives the direction of the longest shot.
Solution intercept(const glm::vec3& from, const Motion& target);

} // namespace ballistics

// The gun on the caboose. Angles are relative to the car: yaw 0 looks forward,
// positive yaw turns towards the car's +X, positive pitch raises the barrel.
class Turret {
public:
    static constexpr float kYawSpeed = 3.6f; // radians per second
    static constexpr float kPitchSpeed = 2.4f;
    static constexpr float kMaxPitch = 1.2f;

    // Lowest pitch at which the barrel clears the roof and the cupola of the caboose.
    static float minPitch(float yaw);

    void reset() { m_yaw = m_pitch = m_recoil = 0.0f; }
    void turnTowards(const glm::mat4& car, const glm::vec3& worldDirection, float dt);
    void kick() { m_recoil = 1.0f; }

    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }
    glm::mat4 baseMatrix(const glm::mat4& car) const;
    glm::mat4 barrelMatrix(const glm::mat4& car) const; // with recoil, for drawing
    glm::vec3 direction(const glm::mat4& car) const;
    glm::vec3 muzzle(const glm::mat4& car) const;
    static glm::vec3 pivot(const glm::mat4& car);

private:
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_recoil = 0.0f; // 1 right after a shot
};
