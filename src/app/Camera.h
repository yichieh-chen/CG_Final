#pragma once

#include "core/Frame.h"
#include "render/RenderTypes.h"

enum class CameraMode { Orbit, TopDown, Ride };

// Three views of the world. Takes input as plain deltas: pixels with +y down,
// as the window system reports them, and wheel steps with positive = zoom in.
// Each mode keeps its own state, so switching back restores the previous view.
class Camera {
public:
    CameraMode mode = CameraMode::Orbit;

    void rotate(const glm::vec2& pixels);                    // orbit, or look around in the ride view
    void pan(const glm::vec2& pixels, float viewportHeight); // the grabbed point follows the mouse
    void zoom(float steps);

    void setRideFrame(const Frame& frame) { m_ride = frame; }
    void resetRideLook() { m_lookYaw = m_lookPitch = 0.0f; }
    void setTarget(const glm::vec3& target);

    PassView view(float aspect) const; // width / height

private:
    void constrainOrbit();
    glm::vec3 orbitOffset() const; // unit vector from the target to the eye

    glm::vec3 m_target{0.0f, 24.0f, 0.0f};
    float m_yaw = 3.3f; // radians; looks towards the setting sun
    float m_pitch = 0.20f;
    float m_distance = 190.0f;

    glm::vec2 m_topCenter{0.0f}; // x, z
    float m_topHalfHeight = 130.0f;

    Frame m_ride;
    float m_lookYaw = 0.0f; // positive looks to the left
    float m_lookPitch = 0.0f;
};
