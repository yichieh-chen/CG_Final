#include "app/Camera.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kFovY = 0.87f; // 50 degrees
constexpr float kRideFovY = 1.22f; // 70 degrees, for a sense of speed
constexpr float kNear = 0.5f;
constexpr float kFar = 1500.0f;
constexpr float kRideNear = 0.1f; // the cab is close to the eye
constexpr float kRadiansPerPixel = 0.006f;
constexpr float kZoomPerStep = 0.9f;
constexpr float kMinDistance = 8.0f;
constexpr float kMaxDistance = 450.0f;
constexpr float kMinEyeHeight = 2.0f; // above the swell
constexpr float kMaxPitch = 1.5f;
constexpr float kPanLimit = 200.0f;
constexpr float kTopEyeHeight = 200.0f;
constexpr float kMinTopHalfHeight = 10.0f;
constexpr float kMaxTopHalfHeight = 250.0f;

constexpr float kGroundClearance = 5.0f;
constexpr float kGroundSlope = 1.6f;  // the push starts this gently in front of a cliff
constexpr float kLiftRate = 5.0f;     // per second
constexpr float kHardClearance = 1.5f; // kept even before the smooth push has caught up

} // namespace

void Camera::rotate(const glm::vec2& pixels)
{
    if (pixels == glm::vec2(0.0f)) // the button is down, but the mouse rests
        return;
    m_glide.reset();
    const glm::vec2 angle = pixels * kRadiansPerPixel;
    if (mode == CameraMode::Orbit) {
        m_yaw -= angle.x;
        m_pitch += angle.y;
        constrainOrbit();
    } else if (mode == CameraMode::Ride) {
        m_lookYaw = std::clamp(m_lookYaw - angle.x, -2.6f, 2.6f);
        m_lookPitch = std::clamp(m_lookPitch - angle.y, -1.3f, 1.3f);
    }
}

void Camera::pan(const glm::vec2& pixels, float viewportHeight)
{
    if (mode == CameraMode::Orbit) {
        const glm::vec3 back = orbitOffset();
        const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), back));
        const glm::vec3 up = glm::cross(back, right);
        const float unitsPerPixel = 2.0f * m_distance * std::tan(kFovY * 0.5f) / viewportHeight;
        setTarget(m_target + unitsPerPixel * (pixels.y * up - pixels.x * right));
    } else if (mode == CameraMode::TopDown) {
        const float unitsPerPixel = 2.0f * m_topHalfHeight / viewportHeight;
        m_topCenter = glm::clamp(m_topCenter - unitsPerPixel * pixels, glm::vec2(-kPanLimit), glm::vec2(kPanLimit));
    }
}

void Camera::zoom(float steps, const glm::vec2& cursor)
{
    const float factor = std::pow(kZoomPerStep, steps);
    m_glide.reset();
    if (mode == CameraMode::Orbit) {
        m_distance = std::clamp(m_distance * factor, kMinDistance, kMaxDistance);
        constrainOrbit();
    } else if (mode == CameraMode::TopDown) {
        const float before = m_topHalfHeight;
        m_topHalfHeight = std::clamp(m_topHalfHeight * factor, kMinTopHalfHeight, kMaxTopHalfHeight);
        m_topCenter = glm::clamp(m_topCenter + (before - m_topHalfHeight) * cursor, glm::vec2(-kPanLimit), glm::vec2(kPanLimit));
    }
}

void Camera::frameTop(const glm::vec2& lo, const glm::vec2& hi, float aspect, float covered)
{
    constexpr float kMargin = 1.15f;
    const glm::vec2 half = 0.5f * kMargin * (hi - lo);
    m_topHalfHeight = std::clamp(std::max(half.y, half.x / (aspect * (1.0f - covered))), kMinTopHalfHeight, kMaxTopHalfHeight);
    const glm::vec2 middle = 0.5f * (lo + hi);
    m_topCenter = glm::clamp(middle - glm::vec2(covered * aspect * m_topHalfHeight, 0.0f), glm::vec2(-kPanLimit), glm::vec2(kPanLimit));
}

void Camera::setOrbit(const glm::vec3& target, float yaw, float pitch, float distance)
{
    m_glide.reset();
    place({target, yaw, pitch, distance});
}

void Camera::place(const CameraPose& pose)
{
    m_target = glm::clamp(pose.target, glm::vec3(-kPanLimit, 0.0f, -kPanLimit), glm::vec3(kPanLimit, 120.0f, kPanLimit));
    m_yaw = pose.yaw;
    m_pitch = pose.pitch;
    m_distance = std::clamp(pose.distance, kMinDistance, kMaxDistance);
    constrainOrbit();
}

void Camera::glideTo(const CameraPose& goal, float seconds)
{
    m_glide = Glide{{m_target, m_yaw, m_pitch, m_distance}, goal, seconds, 0.0f};
}

void Camera::resetOrbit()
{
    const Camera first;
    setOrbit(first.m_target, first.m_yaw, first.m_pitch, first.m_distance);
}

void Camera::setTarget(const glm::vec3& target)
{
    m_glide.reset();
    place({target, m_yaw, m_pitch, m_distance});
}

CameraPose Camera::pose() const
{
    switch (mode) {
    case CameraMode::Orbit:
        return {m_target, m_yaw, m_pitch, m_distance};
    case CameraMode::TopDown:
        return {{m_topCenter.x, 0.0f, m_topCenter.y}, 0.0f, 0.0f, m_topHalfHeight};
    case CameraMode::Ride:
        return {glm::vec3(0.0f), m_lookYaw, m_lookPitch, 0.0f};
    }
    return {};
}

void Camera::setPose(const CameraPose& pose)
{
    switch (mode) {
    case CameraMode::Orbit:
        setOrbit(pose.target, pose.yaw, pose.pitch, pose.distance);
        break;
    case CameraMode::TopDown:
        m_topCenter = glm::clamp(glm::vec2(pose.target.x, pose.target.z), glm::vec2(-kPanLimit), glm::vec2(kPanLimit));
        m_topHalfHeight = std::clamp(pose.distance, kMinTopHalfHeight, kMaxTopHalfHeight);
        break;
    case CameraMode::Ride:
        m_lookYaw = pose.yaw;
        m_lookPitch = pose.pitch;
        break;
    }
}

void Camera::constrainOrbit()
{
    const float lowest = std::asin(std::clamp((kMinEyeHeight - m_target.y) / m_distance, -1.0f, 1.0f));
    m_pitch = std::clamp(m_pitch, std::max(lowest, -kMaxPitch), kMaxPitch);
}

glm::vec3 Camera::orbitOffset() const
{
    return {std::cos(m_pitch) * std::sin(m_yaw), std::sin(m_pitch), std::cos(m_pitch) * std::cos(m_yaw)};
}

glm::vec3 Camera::orbitEye() const
{
    return m_target + m_distance * orbitOffset();
}

// The ground around the eye counts as well, less with the distance. This rounds off cliffs, so
// that the push begins before the eye reaches them.
float Camera::neededLift() const
{
    if (!m_ground || inTunnel)
        return 0.0f;
    const glm::vec3 eye = orbitEye();
    float lowest = m_ground(eye.x, eye.z);
    for (const float radius : {4.0f, 9.0f}) {
        for (int i = 0; i < 8; ++i) {
            const float angle = 0.785398f * static_cast<float>(i);
            lowest = std::max(lowest, m_ground(eye.x + radius * std::cos(angle), eye.z + radius * std::sin(angle)) - kGroundSlope * radius);
        }
    }
    return std::max(lowest + kGroundClearance - eye.y, 0.0f);
}

void Camera::update(float dt)
{
    if (mode != CameraMode::Orbit)
        m_glide.reset();
    if (m_glide) {
        m_glide->time += dt;
        const float x = glm::smoothstep(0.0f, m_glide->seconds, m_glide->time);
        place(m_glide->from + (m_glide->to - m_glide->from) * x);
        if (x >= 1.0f)
            m_glide.reset();
    }
    if (mode == CameraMode::Orbit)
        m_lift = inTunnel ? 0.0f : m_lift + (neededLift() - m_lift) * (1.0f - std::exp(-kLiftRate * dt));
}

PassView Camera::view(float aspect) const
{
    PassView result;
    switch (mode) {
    case CameraMode::Orbit:
        result.eye = orbitEye();
        result.eye.y += m_lift;
        if (m_ground && !inTunnel)
            result.eye.y = std::max(result.eye.y, m_ground(result.eye.x, result.eye.z) + kHardClearance);
        result.view = glm::lookAt(result.eye, m_target, glm::vec3(0.0f, 1.0f, 0.0f));
        result.projection = glm::perspective(kFovY, aspect, kNear, kFar);
        break;
    case CameraMode::TopDown: {
        const glm::vec3 center(m_topCenter.x, 0.0f, m_topCenter.y);
        const float halfWidth = m_topHalfHeight * aspect;
        result.eye = center + glm::vec3(0.0f, kTopEyeHeight, 0.0f);
        result.view = glm::lookAt(result.eye, center, glm::vec3(0.0f, 0.0f, -1.0f));
        result.projection = glm::ortho(-halfWidth, halfWidth, -m_topHalfHeight, m_topHalfHeight, 1.0f, kTopEyeHeight + 60.0f);
        break;
    }
    case CameraMode::Ride: {
        const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), m_lookYaw, m_ride.up);
        // Frame::right points to the rider's left, so a positive turn about it looks down.
        const glm::mat4 look = turn * glm::rotate(glm::mat4(1.0f), -m_lookPitch, m_ride.right);
        const glm::vec3 forward(look * glm::vec4(m_ride.tangent, 0.0f));
        const glm::vec3 up(look * glm::vec4(m_ride.up, 0.0f));
        result.eye = m_ride.position;
        result.view = glm::lookAt(result.eye, result.eye + forward, up);
        result.projection = glm::perspective(kRideFovY, aspect, kRideNear, kFar);
        break;
    }
    }
    return result;
}
