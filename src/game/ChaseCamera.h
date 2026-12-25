#pragma once

#include "game/Terrain.h"
#include "render/RenderTypes.h"

#include <optional>

// Third-person view behind and above the gun. It is carried along by the
// train's heading and turns when the player aims towards the edge of the
// picture, so small corrections do not move it. It also turns by itself, slowly,
// towards a point of interest until the player steers the other way. While it is
// frozen it only keeps that point inside the picture.
class ChaseCamera {
public:
    // gun is the turret's pivot, car the pose of the car it stands on.
    void reset(const glm::vec3& gun, const glm::mat4& car);
    void update(const glm::vec3& gun, const glm::mat4& car, const glm::vec3& aim, const Terrain& terrain, bool frozen, float dt,
                const std::optional<glm::vec3>& interest = std::nullopt);

    PassView view(float aspect) const; // width / height
    const glm::vec3& eye() const { return m_eye; }

private:
    void followHeading(const glm::mat4& car, float blend);
    void lead(const glm::vec3& interest, float comfort, float dt);
    float angleTo(const glm::vec3& point) const; // to the side, from the middle of the picture
    glm::vec3 forward() const;
    glm::vec3 wantedEye(const glm::vec3& gun) const;

    float m_heading = 0.0f; // of the train, smoothed
    float m_turn = 0.0f;    // relative to it
    float m_lead = 0.0f;    // 0..1, how much the player lets the view lead
    float m_pitch = -0.2f;
    float m_tilt = 0.0f;    // part of the pitch that follows the pointer
    glm::vec3 m_eye{0.0f};
};
