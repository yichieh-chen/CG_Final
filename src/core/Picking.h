#pragma once

#include <glm/glm.hpp>

#include <optional>
#include <vector>

struct Ray {
    glm::vec3 origin{0.0f};
    glm::vec3 direction{0.0f, 0.0f, -1.0f}; // unit length

    glm::vec3 at(float t) const { return origin + t * direction; }
};

// Ray through a mouse position, for perspective and orthographic projections.
// mouse is in pixels from the top-left corner and must use the same units as
// viewportSize (GLFW: window coordinates with the window size, not the framebuffer size).
Ray screenRay(const glm::vec2& mouse, const glm::vec2& viewportSize, const glm::mat4& view, const glm::mat4& projection);

// Distance along the ray to the first hit in front of the origin.
std::optional<float> intersectSphere(const Ray& ray, const glm::vec3& center, float radius);
std::optional<float> intersectPlane(const Ray& ray, const glm::vec3& point, const glm::vec3& normal);

// Index of every sphere hit, the nearest first. One radius per sphere, because control points keep a
// minimum size on screen.
std::vector<int> pickAll(const Ray& ray, const std::vector<glm::vec3>& centers, const std::vector<float>& radii);

// Size in the world of one pixel at a point; the same everywhere in an orthographic view.
float unitsPerPixel(const glm::vec3& point, const glm::mat4& view, const glm::mat4& projection, float viewportHeight);
// The inverse of screenRay(): nothing for a point behind the eye.
std::optional<glm::vec2> toScreen(const glm::vec3& point, const glm::vec2& viewportSize, const glm::mat4& view,
                                  const glm::mat4& projection);

// Moves a point with the mouse, without a jump at the start or when the
// vertical modifier changes during the drag.
class PointDrag {
public:
    void begin(const glm::vec3& point) { m_point = point; m_grabbed = false; }
    // vertical = false moves in the horizontal plane, true changes only the height.
    // From straight above, up on the screen (-Z) raises the point.
    glm::vec3 update(const Ray& ray, bool vertical);

private:
    std::optional<glm::vec3> hit(const Ray& ray, bool vertical) const;

    glm::vec3 m_point{0.0f};
    glm::vec3 m_startPoint{0.0f}; // point and ray hit when the current drag mode began
    glm::vec3 m_startHit{0.0f};
    bool m_grabbed = false;
    bool m_vertical = false;
};
