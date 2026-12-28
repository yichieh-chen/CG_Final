#include "render/FocusArea.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kSmallest = 32.0f; // half size
constexpr float kLargest = 128.0f;
constexpr float kLowestEye = 4.0f;
constexpr float kFlattestLook = 0.15f; // radians below the horizon

} // namespace

FocusArea focusArea(const PassView& camera)
{
    const glm::vec3 forward(-camera.view[0][2], -camera.view[1][2], -camera.view[2][2]);
    const bool ortho = camera.projection[3][3] == 1.0f;
    glm::vec2 center(camera.eye.x, camera.eye.z);
    float wanted = 1.0f / camera.projection[1][1];
    if (!ortho) {
        // Aim below the middle of the picture: the sea between there and the horizon is small on the screen.
        const float halfFov = std::atan(1.0f / camera.projection[1][1]);
        const float pitch = std::asin(std::clamp(-forward.y, -1.0f, 1.0f)) + 0.2f * halfFov;
        const float height = std::max(std::abs(camera.eye.y - kWaterLevel), kLowestEye);
        const float distance = std::max(height / std::tan(std::max(pitch, kFlattestLook)), 0.0f);
        const glm::vec2 heading(forward.x, forward.z);
        center += heading * (distance / std::max(glm::length(heading), 1e-3f));
        wanted = 0.8f * std::sqrt(distance * distance + height * height); // about half the width of the picture
    }

    FocusArea area;
    const float step = std::round(2.0f * std::log2(std::clamp(wanted, kSmallest, kLargest) / kSmallest));
    area.halfSize = kSmallest * std::exp2(0.5f * step);
    const float grid = 0.25f * area.halfSize;
    area.center = glm::round(center / grid) * grid;
    return area;
}
