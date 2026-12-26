#pragma once

#include "core/Frame.h"
#include "render/RenderTypes.h"

#include <functional>
#include <optional>
#include <utility>

enum class CameraMode { Orbit, TopDown, Ride };

// The numbers behind a view, for those who move the camera by themselves. Angles in radians.
struct CameraPose {
    glm::vec3 target{0.0f}; // orbit: what it looks at; top view: the middle
    float yaw = 0.0f;       // orbit: 0 looks along -Z; ride view: positive looks to the left
    float pitch = 0.0f;
    float distance = 0.0f;  // orbit: from the target; top view: half the height of the picture

    CameraPose operator+(const CameraPose& p) const { return {target + p.target, yaw + p.yaw, pitch + p.pitch, distance + p.distance}; }
    CameraPose operator-(const CameraPose& p) const { return {target - p.target, yaw - p.yaw, pitch - p.pitch, distance - p.distance}; }
    CameraPose operator*(float f) const { return {f * target, f * yaw, f * pitch, f * distance}; }
};

// Three views of the world. Takes input as plain deltas: pixels with +y down,
// as the window system reports them, and wheel steps with positive = zoom in.
// Each mode keeps its own state, so switching back restores the previous view.
class Camera {
public:
    CameraMode mode = CameraMode::Orbit;

    void rotate(const glm::vec2& pixels);                    // orbit, or look around in the ride view
    void pan(const glm::vec2& pixels, float viewportHeight); // the grabbed point follows the mouse
    // cursor is measured from the middle of the window in half window heights; in the top view the
    // point under it stays in place.
    void zoom(float steps, const glm::vec2& cursor = glm::vec2(0.0f));

    void setRideFrame(const Frame& frame) { m_ride = frame; }
    void resetRideLook() { m_lookYaw = m_lookPitch = 0.0f; }
    void setTarget(const glm::vec3& target);
    // Places the orbit view: angles in radians, yaw 0 looks along -Z.
    void setOrbit(const glm::vec3& target, float yaw, float pitch, float distance);
    void resetOrbit(); // back to the first view
    // Top view that shows the rectangle lo..hi (x, z) in the part of the window right of a panel,
    // which covers this share of the width.
    void frameTop(const glm::vec2& lo, const glm::vec2& hi, float aspect, float covered);
    // Of the current mode.
    CameraPose pose() const;
    void setPose(const CameraPose& pose);
    // The orbit view moves there by itself. Every other order to the camera ends that.
    void glideTo(const CameraPose& goal, float seconds);

    // Height of the ground at a point (x, z), hills and buildings included. The orbit view stays above it.
    using GroundFn = std::function<float(float, float)>;
    void setGround(GroundFn ground) { m_ground = std::move(ground); }
    bool inTunnel = false; // then the orbit view does not
    void update(float dt); // moves the orbit view smoothly over obstacles, and glides

    PassView view(float aspect) const; // width / height

private:
    struct Glide {
        CameraPose from;
        CameraPose to;
        float seconds = 0.0f;
        float time = 0.0f;
    };

    void place(const CameraPose& pose); // the orbit view
    void constrainOrbit();
    glm::vec3 orbitOffset() const; // unit vector from the target to the eye
    glm::vec3 orbitEye() const;    // before the push
    float neededLift() const;

    // The first view has the sun behind it and shows the tunnel, the lighthouse and the climb,
    // all of them right of the panel.
    glm::vec3 m_target{-46.0f, 16.0f, 12.0f};
    float m_yaw = -0.33f; // radians
    float m_pitch = 0.25f;
    float m_distance = 192.0f;
    std::optional<Glide> m_glide;
    GroundFn m_ground;
    float m_lift = 0.0f; // how far the ground pushes the eye up

    glm::vec2 m_topCenter{0.0f}; // x, z
    float m_topHalfHeight = 130.0f;

    Frame m_ride;
    float m_lookYaw = 0.0f; // positive looks to the left
    float m_lookPitch = 0.0f;
};
