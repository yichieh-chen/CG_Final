#include "app/Camera.h"
#include "check.h"
#include "render/FocusArea.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

PassView lookFrom(const glm::vec3& eye, const glm::vec3& at)
{
    PassView view;
    view.eye = eye;
    view.view = glm::lookAt(eye, at, glm::vec3(0.0f, 1.0f, 0.0f));
    view.projection = glm::perspective(0.87f, 16.0f / 9.0f, 0.5f, 1500.0f);
    return view;
}

// 0 in the middle, 1 on the rim.
float place(const FocusArea& area, const glm::vec2& xz)
{
    const glm::vec2 d = glm::abs(xz - area.center) / area.halfSize;
    return std::max(d.x, d.y);
}

} // namespace

int main()
{
    // What the camera looks at lies well inside the area, near and far, steep and flat.
    for (const float distance : {10.0f, 40.0f, 120.0f, 200.0f}) {
        for (const float pitch : {0.25f, 0.4f, 0.9f, 1.4f}) {
            for (int i = 0; i < 12; ++i) {
                const float yaw = 0.5236f * static_cast<float>(i);
                const glm::vec3 at(30.0f, 0.0f, -20.0f);
                const glm::vec3 back(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
                const FocusArea area = focusArea(lookFrom(at + distance * back, at));
                CHECK(place(area, {at.x, at.z}) < 0.88f);
                CHECK(area.halfSize >= 32.0f && area.halfSize <= 128.1f);
            }
        }
    }

    // The start view sees the whole home island, with the shallows around it.
    Camera camera;
    const FocusArea start = focusArea(camera.view(16.0f / 9.0f));
    for (int i = 0; i < 12; ++i) {
        const float a = 0.5236f * static_cast<float>(i);
        CHECK(place(start, 52.0f * glm::vec2(std::cos(a), std::sin(a))) < 1.0f);
    }

    // The top view has no perspective: the area is what the window shows, within the limits.
    camera.mode = CameraMode::TopDown;
    const FocusArea top = focusArea(camera.view(16.0f / 9.0f));
    CHECK(glm::length(top.center) < 1e-3f);
    CHECK(std::abs(top.halfSize - 128.0f) < 0.1f);

    // A ride moves the area in few steps, so the maps for it are seldom drawn again.
    int moves = 0;
    FocusArea last;
    for (int i = 0; i < 600; ++i) { // 10 seconds at 30 units per second
        const glm::vec3 eye(-150.0f + 0.5f * static_cast<float>(i), 20.0f, 10.0f);
        const FocusArea area = focusArea(lookFrom(eye, eye + glm::vec3(1.0f, -0.1f, 0.0f)));
        moves += area != last ? 1 : 0;
        last = area;
    }
    CHECK(moves > 5 && moves < 40);

    // Looking up, under water and straight down are no special cases.
    for (const glm::vec3& forward : {glm::vec3(0.2f, 1.0f, 0.1f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.01f, -1.0f, 0.0f)}) {
        for (const float y : {-10.0f, 0.0f, 30.0f}) {
            const glm::vec3 eye(5.0f, y, 5.0f);
            const FocusArea area = focusArea(lookFrom(eye, eye + forward));
            CHECK(std::isfinite(area.center.x + area.center.y + area.halfSize));
            CHECK(glm::distance(area.center, glm::vec2(5.0f)) < 300.0f);
        }
    }
    return 0;
}
