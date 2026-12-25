#include "app/Camera.h"
#include "check.h"

#include <cmath>

namespace {

glm::vec3 project(const PassView& pass, const glm::vec3& p)
{
    const glm::vec4 clip = pass.projection * pass.view * glm::vec4(p, 1.0f);
    return glm::vec3(clip) / clip.w;
}

glm::vec3 forwardOf(const PassView& pass)
{
    return -glm::vec3(pass.view[0][2], pass.view[1][2], pass.view[2][2]);
}

} // namespace

int main()
{
    constexpr float kAspect = 16.0f / 9.0f;
    constexpr float kHeight = 720.0f;

    Camera camera;
    const glm::vec3 target(5.0f, 12.0f, -7.0f);
    camera.setTarget(target);
    CHECK(glm::length(glm::vec2(project(camera.view(kAspect), target))) < 1e-4f);

    // Dragging down brings the camera over the top; it never flips or goes under water.
    const float before = camera.view(kAspect).eye.y;
    camera.rotate({0.0f, 50.0f});
    CHECK(camera.view(kAspect).eye.y > before);
    camera.rotate({0.0f, 100000.0f});
    CHECK(camera.view(kAspect).view[1][1] > 0.0f);
    camera.rotate({0.0f, -100000.0f});
    CHECK(std::abs(camera.view(kAspect).eye.y - 2.0f) < 0.01f);
    camera.zoom(5.0f);
    CHECK(camera.view(kAspect).eye.y > 1.99f);
    camera.zoom(-100.0f);
    CHECK(camera.view(kAspect).eye.y > 1.99f);

    // Dragging right turns the view direction to the right.
    camera = Camera();
    const glm::vec3 forward = forwardOf(camera.view(kAspect));
    camera.rotate({10.0f, 0.0f});
    CHECK(glm::cross(forward, forwardOf(camera.view(kAspect))).y < 0.0f);

    // The point under the cursor follows a pan exactly.
    camera = Camera();
    camera.setTarget(target);
    camera.pan({72.0f, 36.0f}, kHeight);
    glm::vec3 ndc = project(camera.view(kAspect), target);
    CHECK(std::abs(ndc.x - 72.0f * 2.0f / (kHeight * kAspect)) < 1e-3f);
    CHECK(std::abs(ndc.y + 36.0f * 2.0f / kHeight) < 1e-3f);

    camera.mode = CameraMode::TopDown;
    const PassView top = camera.view(kAspect);
    CHECK(top.projection[3][3] == 1.0f);
    CHECK(project(top, {10.0f, 0.0f, 0.0f}).x > 0.0f);
    CHECK(project(top, {0.0f, 0.0f, -10.0f}).y > 0.0f);
    CHECK(project(top, {0.0f, 60.0f, 0.0f}).z > -1.0f && project(top, {0.0f, -18.0f, 0.0f}).z < 1.0f);
    camera.pan({72.0f, 36.0f}, kHeight);
    ndc = project(camera.view(kAspect), glm::vec3(0.0f));
    CHECK(std::abs(ndc.x - 0.1f / kAspect * 2.0f) < 1e-3f && std::abs(ndc.y + 0.1f) < 1e-3f);
    camera.zoom(3.0f);
    CHECK(camera.view(kAspect).projection[1][1] > top.projection[1][1]);

    // Ride view: along the track, banked with it, with mouse look on top.
    Frame frame;
    frame.position = {30.0f, 20.0f, 4.0f};
    frame.tangent = glm::normalize(glm::vec3(1.0f, 0.3f, 0.2f));
    frame.right = glm::normalize(glm::cross(glm::normalize(glm::vec3(0.3f, 1.0f, 0.0f)), frame.tangent));
    frame.up = glm::cross(frame.tangent, frame.right);
    camera.mode = CameraMode::Ride;
    camera.setRideFrame(frame);
    CHECK(camera.view(kAspect).eye == frame.position);
    CHECK(glm::distance(forwardOf(camera.view(kAspect)), frame.tangent) < 1e-4f);
    CHECK(project(camera.view(kAspect), frame.position + 10.0f * frame.tangent + frame.up).y > 0.0f);
    CHECK(project(camera.view(kAspect), frame.position + 10.0f * frame.tangent + frame.right).x < 0.0f);
    camera.rotate({-20.0f, 0.0f});
    CHECK(glm::dot(forwardOf(camera.view(kAspect)), frame.right) > 0.0f); // Frame::right is to the rider's left
    camera.resetRideLook();
    camera.rotate({0.0f, -20.0f});
    CHECK(glm::dot(forwardOf(camera.view(kAspect)), frame.up) > 0.0f);
    return 0;
}
