#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace models {

MeshData box(const glm::vec3& h, const glm::vec3& color)
{
    MeshData mesh;
    const auto side = [&](const glm::vec3& n, const glm::vec3& right, const glm::vec3& up) {
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (const glm::vec2& c : {glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1)})
            mesh.vertices.push_back({(n + right * (c.x * 2.0f - 1.0f) + up * (c.y * 2.0f - 1.0f)) * h, n, c, color});
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    };
    side({0, 0, 1}, {1, 0, 0}, {0, 1, 0});
    side({0, 0, -1}, {-1, 0, 0}, {0, 1, 0});
    side({1, 0, 0}, {0, 0, -1}, {0, 1, 0});
    side({-1, 0, 0}, {0, 0, 1}, {0, 1, 0});
    side({0, 1, 0}, {1, 0, 0}, {0, 0, -1});
    side({0, -1, 0}, {1, 0, 0}, {0, 0, 1});
    return mesh;
}

MeshData sphere(float radius, int segments, const glm::vec3& color)
{
    return kit::ellipsoid(glm::vec3(radius), std::max(segments, 3), color);
}

MeshData cylinder(float bottomRadius, float topRadius, float height, int segments, const glm::vec3& color)
{
    return lathe({{bottomRadius, 0.0f}, {topRadius, height}}, segments, color);
}

MeshData lathe(const std::vector<glm::vec2>& profile, int segments, const glm::vec3& color)
{
    segments = std::max(segments, 3);
    MeshData mesh;
    std::vector<glm::vec3> below, above;
    const auto ring = [&](const glm::vec2& p, float k) {
        const float a = k / static_cast<float>(segments) * glm::two_pi<float>();
        return glm::vec3(std::sin(a) * p.x, p.y, std::cos(a) * p.x);
    };
    const auto triangle = [&](std::initializer_list<Vertex> corners) {
        for (const Vertex& v : corners) {
            mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()));
            mesh.vertices.push_back(v);
        }
    };
    const glm::vec3 up(0.0f, 1.0f, 0.0f); // replaced by creaseNormals
    float length = 0.0f;
    for (size_t i = 0; i + 1 < profile.size(); ++i)
        length += glm::length(profile[i + 1] - profile[i]);
    float travelled = 0.0f;
    for (size_t i = 0; i + 1 < profile.size(); ++i) {
        const float v0 = travelled / length;
        travelled += glm::length(profile[i + 1] - profile[i]);
        const float v1 = travelled / length;
        for (int k = 0; k < segments; ++k) {
            const auto k0 = static_cast<float>(k), k1 = static_cast<float>((k + 1) % segments);
            const float u0 = k0 / static_cast<float>(segments), u1 = static_cast<float>(k + 1) / static_cast<float>(segments);
            const Vertex a{ring(profile[i], k0), up, {u0, v0}, color};
            const Vertex b{ring(profile[i], k1), up, {u1, v0}, color};
            const Vertex c{ring(profile[i + 1], k1), up, {u1, v1}, color};
            const Vertex d{ring(profile[i + 1], k0), up, {u0, v1}, color};
            if (profile[i].x > 0.0f)
                triangle({a, b, c});
            if (profile[i + 1].x > 0.0f)
                triangle({a, c, d});
        }
    }
    const bool loop = profile.front() == profile.back();
    for (int k = 0; k < segments && !loop; ++k) {
        const auto k0 = static_cast<float>(k), k1 = static_cast<float>((k + 1) % segments);
        const auto cap = [&](const glm::vec2& p, float from, float to) {
            if (p.x <= 0.0f)
                return;
            const glm::vec3 a = ring(p, from), b = ring(p, to);
            const auto uv = [&](const glm::vec3& q) { return glm::vec2(q.x, q.z) / p.x * 0.5f + 0.5f; };
            triangle({{{0.0f, p.y, 0.0f}, up, {0.5f, 0.5f}, color}, {a, up, uv(a), color}, {b, up, uv(b), color}});
        };
        cap(profile.front(), k1, k0);
        cap(profile.back(), k0, k1);
    }
    kit::creaseNormals(mesh, std::max(40.0f, 360.0f / static_cast<float>(segments) + 1.0f));
    return mesh;
}

} // namespace models
