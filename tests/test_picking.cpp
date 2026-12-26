#include "check.h"
#include "core/Frustum.h"
#include "core/Picking.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <utility>
#include <vector>

namespace {

const glm::vec2 kViewport(800.0f, 600.0f);

glm::vec2 toMouse(const glm::vec3& point, const glm::mat4& view, const glm::mat4& projection)
{
    const glm::vec4 clip = projection * view * glm::vec4(point, 1.0f);
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    return {(ndc.x + 1.0f) * 0.5f * kViewport.x, (1.0f - ndc.y) * 0.5f * kViewport.y};
}

void checkRayPassesThrough(const glm::mat4& view, const glm::mat4& projection)
{
    for (const glm::vec3 point : {glm::vec3(0.0f), glm::vec3(20.0f, 5.0f, -12.0f), glm::vec3(-30.0f, 12.0f, 25.0f)}) {
        const Ray ray = screenRay(toMouse(point, view, projection), kViewport, view, projection);
        CHECK(glm::length(glm::cross(point - ray.origin, ray.direction)) < 0.05f);
        CHECK(glm::dot(point - ray.origin, ray.direction) > 0.0f);
    }
}

void testDrag(const glm::mat4& view, const glm::mat4& projection)
{
    const auto rayTo = [&](const glm::vec3& p) { return screenRay(toMouse(p, view, projection), kViewport, view, projection); };
    const glm::vec3 start(10.0f, 20.0f, 5.0f);
    const glm::vec3 grab = start + glm::vec3(1.0f, 0.0f, 0.5f); // off centre

    PointDrag drag;
    drag.begin(start);
    CHECK(glm::distance(drag.update(rayTo(grab), false), start) < 1e-4f);
    const glm::vec3 shift(15.0f, 0.0f, -8.0f);
    const glm::vec3 moved = drag.update(rayTo(grab + shift), false);
    CHECK(glm::distance(moved, start + shift) < 0.05f);

    CHECK(drag.update(rayTo(grab + shift), true) == moved); // changing the modifier does not move it
    const glm::vec3 raised = drag.update(rayTo(grab + shift + glm::vec3(0.0f, 7.0f, 0.0f)), true);
    CHECK(raised.x == moved.x && raised.z == moved.z);
    CHECK(raised.y > moved.y + 5.0f && raised.y < moved.y + 9.0f);
}

} // namespace

int main()
{
    const glm::mat4 perspectiveView = glm::lookAt(glm::vec3(60.0f, 50.0f, 90.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 perspective = glm::perspective(0.9f, kViewport.x / kViewport.y, 0.5f, 1500.0f);
    const glm::mat4 topView = glm::lookAt(glm::vec3(0.0f, 200.0f, 0.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
    const glm::mat4 ortho = glm::ortho(-80.0f, 80.0f, -60.0f, 60.0f, 1.0f, 260.0f);
    checkRayPassesThrough(perspectiveView, perspective);
    checkRayPassesThrough(topView, ortho);
    testDrag(perspectiveView, perspective);

    {
        PointDrag drag;
        drag.begin(glm::vec3(3.0f, 10.0f, 4.0f));
        const auto at = [&](float x, float y) { return screenRay(glm::vec2(x, y), kViewport, topView, ortho); };
        drag.update(at(400.0f, 300.0f), false);
        CHECK(glm::distance(drag.update(at(450.0f, 320.0f), false), glm::vec3(13.0f, 10.0f, 8.0f)) < 0.01f);
        drag.update(at(450.0f, 320.0f), true);
        CHECK(glm::distance(drag.update(at(450.0f, 270.0f), true), glm::vec3(13.0f, 20.0f, 8.0f)) < 0.01f);
    }
    {
        PointDrag drag; // a ray above the horizon leaves the point where it was
        drag.begin(glm::vec3(0.0f));
        drag.update({glm::vec3(0.0f, 10.0f, 10.0f), glm::normalize(glm::vec3(0.0f, -1.0f, -1.0f))}, false);
        CHECK(drag.update({glm::vec3(0.0f, 10.0f, 10.0f), glm::normalize(glm::vec3(0.0f, 0.1f, -1.0f))}, false) == glm::vec3(0.0f));
    }

    const Ray forward{glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f)};
    CHECK(std::abs(*intersectSphere(forward, glm::vec3(0.0f, 0.0f, -10.0f), 2.0f) - 8.0f) < 1e-4f);
    CHECK(std::abs(*intersectSphere(forward, glm::vec3(0.0f), 2.0f) - 2.0f) < 1e-4f); // from inside
    CHECK(!intersectSphere(forward, glm::vec3(0.0f, 0.0f, 10.0f), 2.0f));
    CHECK(!intersectSphere(forward, glm::vec3(3.0f, 0.0f, -10.0f), 2.0f));
    CHECK(!intersectPlane(forward, glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    CHECK(!intersectPlane(forward, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, 1.0f)));
    CHECK((pickAll(forward, {glm::vec3(0.0f, 0.0f, -20.0f), glm::vec3(0.5f, 0.0f, -9.0f), glm::vec3(0.0f, 0.0f, 5.0f)}, {1.0f, 1.0f, 1.0f}) == std::vector<int>{1, 0}));
    CHECK(pickAll(forward, {glm::vec3(9.0f, 0.0f, -20.0f)}, {1.0f}).empty());
    CHECK((pickAll(forward, {glm::vec3(2.0f, 0.0f, -20.0f), glm::vec3(2.0f, 0.0f, -9.0f)}, {3.0f, 1.0f}) == std::vector<int>{0})); // each has its own size

    // A pixel is as large as the distance between the rays through two neighbouring pixels.
    for (const auto& pass : {std::make_pair(perspectiveView, perspective), std::make_pair(topView, ortho)}) {
        const glm::vec3 point(0.0f);
        const glm::vec2 mouse = toMouse(point, pass.first, pass.second);
        const Ray next = screenRay(mouse + glm::vec2(1.0f, 0.0f), kViewport, pass.first, pass.second);
        const float size = unitsPerPixel(point, pass.first, pass.second, kViewport.y);
        CHECK(std::abs(glm::length(glm::cross(point - next.origin, next.direction)) - size) < 0.02f * size);
        CHECK(glm::distance(*toScreen(point, kViewport, pass.first, pass.second), mouse) < 0.01f);
    }
    CHECK(!toScreen(glm::vec3(120.0f, 100.0f, 180.0f), kViewport, perspectiveView, perspective)); // behind the eye

    const Frustum frustum(perspective * perspectiveView);
    CHECK(frustum.intersectsSphere(glm::vec3(0.0f), 1.0f));
    CHECK(!frustum.intersectsSphere(glm::vec3(120.0f, 100.0f, 180.0f), 1.0f)); // behind the eye
    CHECK(!frustum.intersectsSphere(glm::vec3(500.0f, 0.0f, -300.0f), 5.0f));
    CHECK(frustum.intersectsSphere(glm::vec3(120.0f, 100.0f, 180.0f), 200.0f));
    CHECK(Frustum(ortho * topView).intersectsSphere(glm::vec3(82.0f, 0.0f, 0.0f), 3.0f));
    CHECK(!Frustum(ortho * topView).intersectsSphere(glm::vec3(82.0f, 0.0f, 0.0f), 1.0f));
    CHECK(frustum.intersectsBox(glm::vec3(-1.0f), glm::vec3(1.0f)));
    CHECK(frustum.intersectsBox(glm::vec3(-2000.0f, -1.0f, -2000.0f), glm::vec3(2000.0f, 1.0f, 2000.0f))); // sticks out on all sides
    CHECK(!frustum.intersectsBox(glm::vec3(119.0f, 99.0f, 179.0f), glm::vec3(121.0f, 101.0f, 181.0f)));    // behind the eye
    CHECK(!frustum.intersectsBox(glm::vec3(495.0f, -5.0f, -305.0f), glm::vec3(505.0f, 5.0f, -295.0f)));
    const Frustum above(perspective * perspectiveView, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
    CHECK(!above.intersectsSphere(glm::vec3(0.0f, -5.0f, 0.0f), 4.0f));
    CHECK(above.intersectsSphere(glm::vec3(0.0f, -5.0f, 0.0f), 6.0f));

    const glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 4.0f, 2.0f));
    const BoundingSphere sphere = transformSphere(model, glm::vec3(0.0f, 1.0f, 0.0f), 0.5f);
    CHECK(glm::distance(sphere.center, glm::vec3(1.0f, 6.0f, 3.0f)) < 1e-5f && std::abs(sphere.radius - 2.0f) < 1e-5f);
    return 0;
}
