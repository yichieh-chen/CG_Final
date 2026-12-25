#pragma once

#include "game/Terrain.h"
#include "render/RenderTypes.h"

// Third-person view behind and above the gun. It is carried along by the
// train's heading and turns when the player aims towards the edge of the
// picture, so small corrections do not move it.
class ChaseCamera {
public:
    // gun is the turret's pivot, car the pose of the car it stands on.
    void reset(const glm::vec3& gun, const glm::mat4& car);
    void update(const glm::vec3& gun, const glm::mat4& car, const glm::vec3& aim, const Terrain& terrain, bool frozen, float dt);

    PassView view(float aspect) const; // width / height
    const glm::vec3& eye() const { return m_eye; }

private:
    void followHeading(const glm::mat4& car, float blend);
    glm::vec3 forward() const;
    glm::vec3 wantedEye(const glm::vec3& gun) const;

    float m_heading = 0.0f; // of the train, smoothed
    float m_turn = 0.0f;    // relative to it
    float m_pitch = -0.2f;
    float m_tilt = 0.0f;    // part of the pitch that follows the pointer
    glm::vec3 m_eye{0.0f};
};
