#pragma once

#include <glm/glm.hpp>

// The view volume of a projection * view matrix, as inward-facing planes.
class Frustum {
public:
    // extraPlane keeps points with dot(plane, vec4(p, 1)) >= 0; zero = unused.
    explicit Frustum(const glm::mat4& viewProjection, const glm::vec4& extraPlane = glm::vec4(0.0f));

    bool intersectsSphere(const glm::vec3& center, float radius) const;
    bool intersectsBox(const glm::vec3& lo, const glm::vec3& hi) const;

private:
    glm::vec4 m_planes[7];
    int m_count = 6;
};

struct BoundingSphere {
    glm::vec3 center{0.0f};
    float radius = 0.0f;
};

BoundingSphere transformSphere(const glm::mat4& model, const glm::vec3& center, float radius);
