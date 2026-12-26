#include "core/Frustum.h"

#include <algorithm>

Frustum::Frustum(const glm::mat4& viewProjection, const glm::vec4& extraPlane)
{
    const glm::mat4 rows = glm::transpose(viewProjection);
    for (int axis = 0; axis < 3; ++axis) {
        m_planes[axis * 2] = rows[3] + rows[axis];
        m_planes[axis * 2 + 1] = rows[3] - rows[axis];
    }
    if (extraPlane != glm::vec4(0.0f))
        m_planes[m_count++] = extraPlane;
    for (int i = 0; i < m_count; ++i)
        m_planes[i] /= glm::length(glm::vec3(m_planes[i]));
}

bool Frustum::intersectsSphere(const glm::vec3& center, float radius) const
{
    for (int i = 0; i < m_count; ++i) {
        if (glm::dot(m_planes[i], glm::vec4(center, 1.0f)) < -radius)
            return false;
    }
    return true;
}

bool Frustum::intersectsBox(const glm::vec3& lo, const glm::vec3& hi) const
{
    for (int i = 0; i < m_count; ++i) {
        const glm::vec3 normal(m_planes[i]);
        const glm::vec3 innermost = glm::mix(lo, hi, glm::greaterThan(normal, glm::vec3(0.0f)));
        if (glm::dot(m_planes[i], glm::vec4(innermost, 1.0f)) < 0.0f)
            return false;
    }
    return true;
}

BoundingSphere transformSphere(const glm::mat4& model, const glm::vec3& center, float radius)
{
    const float scale2 = std::max({glm::dot(model[0], model[0]), glm::dot(model[1], model[1]), glm::dot(model[2], model[2])});
    return {glm::vec3(model * glm::vec4(center, 1.0f)), radius * glm::sqrt(scale2)};
}
