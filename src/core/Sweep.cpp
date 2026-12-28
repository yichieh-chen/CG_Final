#include "core/Sweep.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

// Profile corners sharper than this get a hard edge.
constexpr float kSmoothCosine = 0.75f;

float cross2(const glm::vec2& a, const glm::vec2& b)
{
    return a.x * b.y - a.y * b.x;
}

struct ProfileEdge {
    glm::vec2 point[2];
    glm::vec2 normal[2];
    float u[2];
};

std::vector<ProfileEdge> profileEdges(const std::vector<glm::vec2>& profile)
{
    std::vector<glm::vec2> points;
    for (const glm::vec2& p : profile) {
        if (points.empty() || glm::distance(points.back(), p) > 1e-6f)
            points.push_back(p);
    }
    while (points.size() > 1 && glm::distance(points.front(), points.back()) <= 1e-6f)
        points.pop_back();

    const size_t n = points.size();
    if (n < 3)
        return {};
    std::vector<glm::vec2> normals(n);
    float perimeter = 0.0f;
    for (size_t j = 0; j < n; ++j) {
        const glm::vec2 e = points[(j + 1) % n] - points[j];
        normals[j] = glm::normalize(glm::vec2(e.y, -e.x));
        perimeter += glm::length(e);
    }

    std::vector<ProfileEdge> edges(n);
    float along = 0.0f;
    for (size_t j = 0; j < n; ++j) {
        const auto joined = [&](size_t neighbour) {
            return glm::dot(normals[j], normals[neighbour]) > kSmoothCosine
                       ? glm::normalize(normals[j] + normals[neighbour])
                       : normals[j];
        };
        ProfileEdge& e = edges[j];
        e.point[0] = points[j];
        e.point[1] = points[(j + 1) % n];
        e.normal[0] = joined((j + n - 1) % n);
        e.normal[1] = joined((j + 1) % n);
        e.u[0] = along / perimeter;
        along += glm::distance(e.point[0], e.point[1]);
        e.u[1] = along / perimeter;
    }
    return edges;
}

// Ear clipping, because profiles such as a tunnel wall are not convex.
std::vector<std::uint32_t> triangulate(const std::vector<glm::vec2>& p)
{
    std::vector<std::uint32_t> remaining(p.size());
    for (size_t i = 0; i < p.size(); ++i)
        remaining[i] = static_cast<std::uint32_t>(i);

    std::vector<std::uint32_t> triangles;
    while (remaining.size() >= 3) {
        const size_t n = remaining.size();
        size_t ear = 0;
        for (size_t i = 0; i < n; ++i) {
            const std::uint32_t a = remaining[(i + n - 1) % n];
            const std::uint32_t b = remaining[i];
            const std::uint32_t c = remaining[(i + 1) % n];
            if (cross2(p[b] - p[a], p[c] - p[b]) <= 0.0f)
                continue;
            const bool blocked = std::any_of(remaining.begin(), remaining.end(), [&](std::uint32_t q) {
                return q != a && q != b && q != c && cross2(p[b] - p[a], p[q] - p[a]) >= 0.0f &&
                       cross2(p[c] - p[b], p[q] - p[b]) >= 0.0f && cross2(p[a] - p[c], p[q] - p[c]) >= 0.0f;
            });
            if (!blocked) {
                ear = i;
                break;
            }
        }
        triangles.push_back(remaining[(ear + n - 1) % n]);
        triangles.push_back(remaining[ear]);
        triangles.push_back(remaining[(ear + 1) % n]);
        remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(ear));
    }
    return triangles;
}

glm::vec3 placed(const Frame& frame, const glm::vec2& p)
{
    return frame.position + frame.right * p.x + frame.up * p.y;
}

} // namespace

MeshData sweep(const std::vector<glm::vec2>& profile, const std::vector<Frame>& path, bool closedPath,
               const glm::vec3& color, const std::vector<float>& scale)
{
    MeshData mesh;
    const std::vector<ProfileEdge> edges = profileEdges(profile);
    if (edges.empty() || path.size() < 2)
        return mesh;

    const size_t frames = path.size();
    const auto scaleAt = [&](size_t i) { return i < scale.size() ? scale[i] : 1.0f; };

    // The joining ring is stored twice so that the texture does not run backwards.
    const size_t rings = closedPath ? frames + 1 : frames;
    float distance = 0.0f;
    for (size_t ring = 0; ring < rings; ++ring) {
        const size_t i = ring % frames;
        const Frame& frame = path[i];
        if (ring > 0)
            distance += glm::distance(path[ring - 1].position, frame.position);

        const size_t before = closedPath ? (i + frames - 1) % frames : (i > 0 ? i - 1 : 0);
        const size_t after = closedPath ? (i + 1) % frames : std::min(i + 1, frames - 1);
        const float run = glm::distance(path[before].position, frame.position) +
                          glm::distance(frame.position, path[after].position);
        const float taper = run > 1e-6f ? (scaleAt(after) - scaleAt(before)) / run : 0.0f;

        for (const ProfileEdge& e : edges) {
            for (int end = 0; end < 2; ++end) {
                const glm::vec2 n = e.normal[end];
                Vertex v;
                v.position = placed(frame, e.point[end] * scaleAt(i));
                v.normal = glm::normalize(frame.right * n.x + frame.up * n.y -
                                          frame.tangent * (taper * glm::dot(e.point[end], n)));
                v.uv = {e.u[end], distance};
                v.color = color;
                mesh.vertices.push_back(v);
            }
        }
    }

    const size_t stride = edges.size() * 2;
    for (size_t ring = 0; ring + 1 < rings; ++ring) {
        for (size_t j = 0; j < edges.size(); ++j) {
            const auto a = static_cast<std::uint32_t>(ring * stride + j * 2);
            const auto d = static_cast<std::uint32_t>(a + stride);
            mesh.indices.insert(mesh.indices.end(), {a, a + 1, d + 1, a, d + 1, d});
        }
    }

    if (!closedPath) {
        std::vector<glm::vec2> points;
        for (const ProfileEdge& e : edges)
            points.push_back(e.point[0]);
        const std::vector<std::uint32_t> triangles = triangulate(points);
        for (const bool last : {false, true}) {
            const size_t i = last ? frames - 1 : 0;
            const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (const glm::vec2& p : points) {
                Vertex v;
                v.position = placed(path[i], p * scaleAt(i));
                v.normal = last ? path[i].tangent : -path[i].tangent;
                v.uv = p;
                v.color = color;
                mesh.vertices.push_back(v);
            }
            for (size_t t = 0; t < triangles.size(); t += 3) {
                mesh.indices.push_back(base + triangles[t]);
                mesh.indices.push_back(base + triangles[last ? t + 1 : t + 2]);
                mesh.indices.push_back(base + triangles[last ? t + 2 : t + 1]);
            }
        }
    }
    return mesh;
}
