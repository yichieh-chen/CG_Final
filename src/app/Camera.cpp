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
constexpr float kMinEyeHeight = 2.0f; // above the swell
constexpr float kMaxPitch = 1.5f;
constexpr float kPanLimit = 200.0f;
constexpr float kTopEyeHeight = 200.0f;

} // namespace

void Camera::rotate(const glm::vec2& pixels)
{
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

void Camera::zoom(float steps)
{
    const float factor = std::pow(kZoomPerStep, steps);
    if (mode == CameraMode::Orbit) {
        m_distance = std::clamp(m_distance * factor, 8.0f, 450.0f);
        constrainOrbit();
    } else if (mode == CameraMode::TopDown) {
        m_topHalfHeight = std::clamp(m_topHalfHeight * factor, 10.0f, 250.0f);
    }
}

void Camera::setTarget(const glm::vec3& target)
{
    m_target = glm::clamp(target, glm::vec3(-kPanLimit, 0.0f, -kPanLimit), glm::vec3(kPanLimit, 120.0f, kPanLimit));
    constrainOrbit();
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

PassView Camera::view(float aspect) const
{
    PassView result;
    switch (mode) {
    case CameraMode::Orbit:
        result.eye = m_target + m_distance * orbitOffset();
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
