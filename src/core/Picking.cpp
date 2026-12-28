#include "core/Picking.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// Near the horizon a pixel covers a huge distance; ignore such hits.
constexpr float kMaxDragDistance = 2000.0f;

bool looksStraightDown(const Ray& ray)
{
    return std::abs(ray.direction.y) > 0.98f;
}

} // namespace

Ray screenRay(const glm::vec2& mouse, const glm::vec2& viewportSize, const glm::mat4& view, const glm::mat4& projection)
{
    const glm::vec2 ndc(2.0f * mouse.x / viewportSize.x - 1.0f, 1.0f - 2.0f * mouse.y / viewportSize.y);
    const glm::mat4 inverse = glm::inverse(projection * view);
    glm::vec4 nearPoint = inverse * glm::vec4(ndc, -1.0f, 1.0f);
    glm::vec4 farPoint = inverse * glm::vec4(ndc, 1.0f, 1.0f);
    nearPoint /= nearPoint.w;
    farPoint /= farPoint.w;
    return {glm::vec3(nearPoint), glm::normalize(glm::vec3(farPoint - nearPoint))};
}

std::optional<float> intersectSphere(const Ray& ray, const glm::vec3& center, float radius)
{
    const glm::vec3 toCenter = center - ray.origin;
    const float along = glm::dot(toCenter, ray.direction);
    const glm::vec3 closest = toCenter - along * ray.direction;
    const float half2 = radius * radius - glm::dot(closest, closest);
    if (half2 < 0.0f)
        return std::nullopt;
    const float half = std::sqrt(half2);
    if (along - half >= 0.0f)
        return along - half;
    if (along + half >= 0.0f)
        return along + half;
    return std::nullopt;
}

std::optional<float> intersectPlane(const Ray& ray, const glm::vec3& point, const glm::vec3& normal)
{
    const float slope = glm::dot(ray.direction, normal);
    if (std::abs(slope) < 1e-6f)
        return std::nullopt;
    const float t = glm::dot(point - ray.origin, normal) / slope;
    if (t < 0.0f)
        return std::nullopt;
    return t;
}

std::vector<int> pickAll(const Ray& ray, const std::vector<glm::vec3>& centers, const std::vector<float>& radii)
{
    std::vector<std::pair<float, int>> hits;
    for (size_t i = 0; i < centers.size() && i < radii.size(); ++i) {
        if (const std::optional<float> t = intersectSphere(ray, centers[i], radii[i]))
            hits.emplace_back(*t, static_cast<int>(i));
    }
    std::sort(hits.begin(), hits.end());
    std::vector<int> order;
    for (const auto& hit : hits)
        order.push_back(hit.second);
    return order;
}

float unitsPerPixel(const glm::vec3& point, const glm::mat4& view, const glm::mat4& projection, float viewportHeight)
{
    const float w = (projection * view * glm::vec4(point, 1.0f)).w; // the depth, or 1 when orthographic
    return 2.0f * std::abs(w) / (projection[1][1] * viewportHeight);
}

std::optional<glm::vec2> toScreen(const glm::vec3& point, const glm::vec2& viewportSize, const glm::mat4& view,
                                  const glm::mat4& projection)
{
    const glm::vec4 clip = projection * view * glm::vec4(point, 1.0f);
    if (clip.w < 1e-3f)
        return std::nullopt;
    return glm::vec2(0.5f + 0.5f * clip.x / clip.w, 0.5f - 0.5f * clip.y / clip.w) * viewportSize;
}

std::optional<glm::vec3> PointDrag::hit(const Ray& ray, bool vertical) const
{
    glm::vec3 normal(0.0f, 1.0f, 0.0f);
    if (vertical && !looksStraightDown(ray))
        normal = glm::normalize(glm::vec3(ray.direction.x, 0.0f, ray.direction.z));
    const std::optional<float> t = intersectPlane(ray, m_startPoint, normal);
    if (!t || *t > kMaxDragDistance)
        return std::nullopt;
    return ray.at(*t);
}

glm::vec3 PointDrag::update(const Ray& ray, bool vertical)
{
    if (!m_grabbed || vertical != m_vertical) {
        m_startPoint = m_point;
        m_vertical = vertical;
        const std::optional<glm::vec3> start = hit(ray, vertical);
        m_grabbed = start.has_value();
        if (start)
            m_startHit = *start;
        return m_point;
    }
    const std::optional<glm::vec3> now = hit(ray, vertical);
    if (!now)
        return m_point;
    const glm::vec3 delta = *now - m_startHit;
    if (!vertical)
        m_point = m_startPoint + glm::vec3(delta.x, 0.0f, delta.z);
    else
        m_point = m_startPoint + glm::vec3(0.0f, looksStraightDown(ray) ? -delta.z : delta.y, 0.0f);
    return m_point;
}
