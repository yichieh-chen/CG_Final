#include "core/ModelKit.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <unordered_map>

namespace models::kit {

namespace {

constexpr float kWeldFraction = 2e-6f; // of the mesh size

struct CellHash {
    size_t operator()(const glm::ivec3& c) const
    {
        const auto x = static_cast<std::uint32_t>(c.x) * 73856093u;
        const auto y = static_cast<std::uint32_t>(c.y) * 19349663u;
        const auto z = static_cast<std::uint32_t>(c.z) * 83492791u;
        return x ^ y ^ z;
    }
};

float cross2(const glm::vec2& a, const glm::vec2& b)
{
    return a.x * b.y - a.y * b.x;
}

// Ear clipping. The outline must be simple and counter-clockwise.
std::vector<std::array<int, 3>> triangulate(const std::vector<glm::vec2>& outline)
{
    std::vector<int> ring(outline.size());
    for (size_t i = 0; i < ring.size(); ++i)
        ring[i] = static_cast<int>(i);
    std::vector<std::array<int, 3>> triangles;
    while (ring.size() > 3) {
        const size_t n = ring.size();
        size_t best = n;
        float bestQuality = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const int ia = ring[(i + n - 1) % n], ib = ring[i], ic = ring[(i + 1) % n];
            const glm::vec2 a = outline[static_cast<size_t>(ia)];
            const glm::vec2 b = outline[static_cast<size_t>(ib)];
            const glm::vec2 c = outline[static_cast<size_t>(ic)];
            const float area = cross2(b - a, c - b);
            if (area <= 0.0f)
                continue;
            const bool blocked = std::any_of(ring.begin(), ring.end(), [&](int k) {
                const glm::vec2 p = outline[static_cast<size_t>(k)];
                return k != ia && k != ib && k != ic && cross2(b - a, p - a) >= 0.0f && cross2(c - b, p - b) >= 0.0f
                    && cross2(a - c, p - c) >= 0.0f;
            });
            const float quality = area / (glm::dot(a - b, a - b) + glm::dot(b - c, b - c) + glm::dot(c - a, c - a));
            if (!blocked && quality > bestQuality) {
                bestQuality = quality;
                best = i;
            }
        }
        if (best == n)
            break;
        triangles.push_back({ring[(best + n - 1) % n], ring[best], ring[(best + 1) % n]});
        ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(best));
    }
    triangles.push_back({ring[0], ring[1], ring[2]});
    return triangles;
}

} // namespace

glm::vec3 srgb(unsigned hex)
{
    const auto channel = [hex](int shift) {
        const float c = static_cast<float>((hex >> shift) & 0xFFu) / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    return {channel(16), channel(8), channel(0)};
}

std::vector<std::uint32_t> weldByPosition(const std::vector<Vertex>& vertices, std::vector<std::uint32_t>& first)
{
    float size = 0.0f;
    for (const Vertex& v : vertices)
        size = std::max({size, std::abs(v.position.x), std::abs(v.position.y), std::abs(v.position.z)});
    const float tolerance = std::max(size * kWeldFraction, 1e-7f);
    const float cell = tolerance * 4.0f;

    first.clear();
    std::vector<std::uint32_t> ids(vertices.size());
    std::unordered_multimap<glm::ivec3, std::uint32_t, CellHash> grid;
    grid.reserve(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        const glm::vec3 p = vertices[i].position;
        const glm::ivec3 low(glm::floor((p - tolerance) / cell));
        const glm::ivec3 high(glm::floor((p + tolerance) / cell));
        bool found = false;
        for (int x = low.x; x <= high.x && !found; ++x)
            for (int y = low.y; y <= high.y && !found; ++y)
                for (int z = low.z; z <= high.z && !found; ++z) {
                    const auto range = grid.equal_range({x, y, z});
                    for (auto it = range.first; it != range.second && !found; ++it) {
                        const glm::vec3 d = glm::abs(vertices[first[it->second]].position - p);
                        if (std::max({d.x, d.y, d.z}) <= tolerance) {
                            ids[i] = it->second;
                            found = true;
                        }
                    }
                }
        if (!found) {
            ids[i] = static_cast<std::uint32_t>(first.size());
            grid.emplace(glm::ivec3(glm::floor(p / cell)), ids[i]);
            first.push_back(static_cast<std::uint32_t>(i));
        }
    }
    return ids;
}

void creaseNormals(MeshData& mesh, float creaseDegrees)
{
    std::vector<std::uint32_t> first;
    const std::vector<std::uint32_t> ids = weldByPosition(mesh.vertices, first);

    std::vector<std::uint32_t> corners;
    std::vector<glm::vec3> faceNormals;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const std::uint32_t a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
        if (ids[a] == ids[b] || ids[b] == ids[c] || ids[c] == ids[a])
            continue;
        const glm::vec3 pa = mesh.vertices[a].position;
        const glm::vec3 n = glm::cross(mesh.vertices[b].position - pa, mesh.vertices[c].position - pa);
        const float length = glm::length(n);
        corners.insert(corners.end(), {a, b, c});
        faceNormals.push_back(length > 0.0f ? n / length : glm::vec3(0.0f));
    }

    std::vector<std::vector<std::pair<std::uint32_t, float>>> around(first.size()); // face, corner angle
    for (size_t i = 0; i < corners.size(); ++i) {
        const size_t base = i / 3 * 3;
        const glm::vec3 p = mesh.vertices[corners[i]].position;
        const glm::vec3 u = glm::normalize(mesh.vertices[corners[base + (i + 1) % 3]].position - p);
        const glm::vec3 v = glm::normalize(mesh.vertices[corners[base + (i + 2) % 3]].position - p);
        const float angle = std::acos(glm::clamp(glm::dot(u, v), -1.0f, 1.0f));
        around[ids[corners[i]]].emplace_back(static_cast<std::uint32_t>(i / 3), angle);
    }

    using Key = std::tuple<std::uint32_t, int, int, int, float, float, float, float, float>;
    std::map<Key, std::uint32_t> merged;
    MeshData result;
    const float limit = std::cos(glm::radians(creaseDegrees)) - 1e-4f;
    for (size_t i = 0; i < corners.size(); ++i) {
        const glm::vec3 own = faceNormals[i / 3];
        glm::vec3 sum(0.0f);
        for (const auto& [face, angle] : around[ids[corners[i]]])
            if (glm::dot(faceNormals[face], own) >= limit)
                sum += faceNormals[face] * angle;
        Vertex v = mesh.vertices[corners[i]];
        v.position = mesh.vertices[first[ids[corners[i]]]].position;
        const float length = glm::length(sum);
        v.normal = length > 1e-6f ? sum / length : own;
        const glm::ivec3 q(glm::round(v.normal * 4096.0f));
        const Key key(ids[corners[i]], q.x, q.y, q.z, v.color.r, v.color.g, v.color.b, v.uv.x, v.uv.y);
        const auto [it, inserted] = merged.emplace(key, static_cast<std::uint32_t>(result.vertices.size()));
        if (inserted)
            result.vertices.push_back(v);
        result.indices.push_back(it->second);
    }
    mesh = std::move(result);
}

void addPolygon(MeshData& mesh, const std::vector<glm::vec3>& corners, const glm::vec3& color)
{
    const glm::vec3 normal = glm::normalize(glm::cross(corners[1] - corners[0], corners[2] - corners[0]));
    const glm::vec3 axis = std::abs(normal.y) > 0.7f ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(axis, normal));
    const glm::vec3 up = glm::cross(normal, right);
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const glm::vec3& p : corners)
        mesh.vertices.push_back({p, normal, {glm::dot(p, right), glm::dot(p, up)}, color});
    for (std::uint32_t i = 2; i < corners.size(); ++i)
        mesh.indices.insert(mesh.indices.end(), {base, base + i - 1, base + i});
}

MeshData bevelBox(const glm::vec3& h, float bevel, const glm::vec3& color)
{
    const glm::vec3 in = h - bevel;
    // Corner (sx, sy, sz) pushed out to the face of the given axis.
    const auto at = [&](int axis, float sx, float sy, float sz) {
        const glm::vec3 s(sx, sy, sz);
        glm::vec3 p = s * in;
        p[axis] = s[axis] * h[axis];
        return p;
    };
    const auto face = [](MeshData& mesh, std::vector<glm::vec3> corners, const glm::vec3& c) {
        const glm::vec3 center = (corners[0] + corners[1] + corners[2]) / 3.0f;
        if (glm::dot(glm::cross(corners[1] - corners[0], corners[2] - corners[0]), center) < 0.0f)
            std::reverse(corners.begin(), corners.end());
        addPolygon(mesh, corners, c);
    };
    MeshData mesh;
    for (float s : {-1.0f, 1.0f}) {
        face(mesh, {at(0, s, -1, -1), at(0, s, 1, -1), at(0, s, 1, 1), at(0, s, -1, 1)}, color);
        face(mesh, {at(1, -1, s, -1), at(1, 1, s, -1), at(1, 1, s, 1), at(1, -1, s, 1)}, color);
        face(mesh, {at(2, -1, -1, s), at(2, 1, -1, s), at(2, 1, 1, s), at(2, -1, 1, s)}, color);
        for (float t : {-1.0f, 1.0f}) {
            face(mesh, {at(1, -1, s, t), at(1, 1, s, t), at(2, 1, s, t), at(2, -1, s, t)}, color);
            face(mesh, {at(0, s, -1, t), at(0, s, 1, t), at(2, s, 1, t), at(2, s, -1, t)}, color);
            face(mesh, {at(0, s, t, -1), at(0, s, t, 1), at(1, s, t, 1), at(1, s, t, -1)}, color);
            for (float u : {-1.0f, 1.0f})
                face(mesh, {at(0, s, t, u), at(1, s, t, u), at(2, s, t, u)}, color);
        }
    }
    return mesh;
}

MeshData prism(const std::vector<glm::vec2>& outline, float length, const glm::vec3& color, float creaseDegrees)
{
    const float h = length * 0.5f;
    MeshData mesh;
    for (const auto& t : triangulate(outline)) {
        const glm::vec2 a = outline[static_cast<size_t>(t[0])];
        const glm::vec2 b = outline[static_cast<size_t>(t[1])];
        const glm::vec2 c = outline[static_cast<size_t>(t[2])];
        addPolygon(mesh, {{a, h}, {b, h}, {c, h}}, color);
        addPolygon(mesh, {{c, -h}, {b, -h}, {a, -h}}, color);
    }
    for (size_t i = 0; i < outline.size(); ++i) {
        const glm::vec2 a = outline[i];
        const glm::vec2 b = outline[(i + 1) % outline.size()];
        addPolygon(mesh, {{a, h}, {a, -h}, {b, -h}, {b, h}}, color);
    }
    creaseNormals(mesh, creaseDegrees);
    return mesh;
}

MeshData tube(const std::vector<glm::vec3>& points, const std::vector<float>& radii, int segments, const glm::vec3& color)
{
    MeshData mesh;
    const auto direction = [&](size_t i) {
        const glm::vec3 in = i > 0 ? glm::normalize(points[i] - points[i - 1]) : glm::vec3(0.0f);
        const glm::vec3 out = i + 1 < points.size() ? glm::normalize(points[i + 1] - points[i]) : glm::vec3(0.0f);
        return glm::normalize(in + out);
    };
    glm::vec3 tangent = direction(0);
    glm::vec3 side = glm::normalize(glm::cross(tangent, std::abs(tangent.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
    const auto count = static_cast<std::uint32_t>(segments);
    float distance = 0.0f;
    for (size_t i = 0; i < points.size(); ++i) {
        tangent = direction(i);
        side = glm::normalize(side - tangent * glm::dot(side, tangent));
        const glm::vec3 other = glm::cross(tangent, side);
        if (i > 0)
            distance += glm::length(points[i] - points[i - 1]);
        for (int k = 0; k < segments; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(segments);
            const glm::vec3 radial = side * std::cos(t * glm::two_pi<float>()) + other * std::sin(t * glm::two_pi<float>());
            mesh.vertices.push_back({points[i] + radial * radii[i], radial, {t, distance}, color});
        }
    }
    for (std::uint32_t i = 0; i + 1 < points.size(); ++i)
        for (std::uint32_t k = 0; k < count; ++k) {
            const std::uint32_t a = i * count + k, b = i * count + (k + 1) % count;
            mesh.indices.insert(mesh.indices.end(), {a, b, b + count, a, b + count, a + count});
        }
    for (std::uint32_t end : {0u, static_cast<std::uint32_t>(points.size() - 1)}) {
        if (radii[end] <= 0.0f)
            continue;
        for (std::uint32_t k = 1; k + 1 < count; ++k) {
            const std::uint32_t a = end * count, b = a + k, c = a + k + 1;
            if (end == 0)
                mesh.indices.insert(mesh.indices.end(), {a, c, b});
            else
                mesh.indices.insert(mesh.indices.end(), {a, b, c});
        }
    }
    creaseNormals(mesh, std::max(50.0f, 360.0f / static_cast<float>(segments) + 1.0f));
    return mesh;
}

MeshData ellipsoid(const glm::vec3& radii, int segments, const glm::vec3& color)
{
    MeshData mesh;
    const int rings = std::max(segments / 2, 2);
    const auto columns = static_cast<std::uint32_t>(segments + 1);
    for (int r = 0; r <= rings; ++r)
        for (int k = 0; k <= segments; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(segments);
            const float v = static_cast<float>(r) / static_cast<float>(rings);
            // The seam and the poles must land on identical positions.
            const float a = k == segments ? 0.0f : u * glm::two_pi<float>();
            const float s = r == 0 || r == rings ? 0.0f : std::sin(v * glm::pi<float>());
            const glm::vec3 d(std::sin(a) * s, -std::cos(v * glm::pi<float>()), std::cos(a) * s);
            mesh.vertices.push_back({d * radii, glm::normalize(d / radii), {u, v}, color});
        }
    for (std::uint32_t r = 0; r < static_cast<std::uint32_t>(rings); ++r)
        for (std::uint32_t k = 0; k + 1 < columns; ++k) {
            const std::uint32_t a = r * columns + k, b = a + 1, c = b + columns, d = a + columns;
            if (r > 0)
                mesh.indices.insert(mesh.indices.end(), {a, b, c});
            if (r + 1 < static_cast<std::uint32_t>(rings))
                mesh.indices.insert(mesh.indices.end(), {a, c, d});
        }
    return mesh;
}

MeshData icosphere(int level, const glm::vec3& color)
{
    const float g = (1.0f + std::sqrt(5.0f)) * 0.5f;
    MeshData mesh;
    for (const glm::vec3& p : {glm::vec3(-1, g, 0), glm::vec3(1, g, 0), glm::vec3(-1, -g, 0), glm::vec3(1, -g, 0),
                               glm::vec3(0, -1, g), glm::vec3(0, 1, g), glm::vec3(0, -1, -g), glm::vec3(0, 1, -g),
                               glm::vec3(g, 0, -1), glm::vec3(g, 0, 1), glm::vec3(-g, 0, -1), glm::vec3(-g, 0, 1)}) {
        const glm::vec3 n = glm::normalize(p);
        mesh.vertices.push_back({n, n, {0.0f, 0.0f}, color});
    }
    mesh.indices = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                    3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (int i = 0; i < level; ++i) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> midpoints;
        const auto midpoint = [&](std::uint32_t a, std::uint32_t b) {
            const auto [it, inserted] =
                midpoints.emplace(std::minmax(a, b), static_cast<std::uint32_t>(mesh.vertices.size()));
            if (inserted) {
                const glm::vec3 n = glm::normalize(mesh.vertices[a].position + mesh.vertices[b].position);
                mesh.vertices.push_back({n, n, {0.0f, 0.0f}, color});
            }
            return it->second;
        };
        std::vector<std::uint32_t> next;
        for (size_t t = 0; t < mesh.indices.size(); t += 3) {
            const std::uint32_t a = mesh.indices[t], b = mesh.indices[t + 1], c = mesh.indices[t + 2];
            const std::uint32_t ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
            next.insert(next.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        mesh.indices = std::move(next);
    }
    return mesh;
}

MeshData glowing(MeshData mesh, Glow glow)
{
    for (Vertex& v : mesh.vertices)
        v.uv = {static_cast<float>(glow), 0.0f};
    return mesh;
}

glm::mat4 place(const glm::vec3& position, const glm::vec3& eulerDegrees)
{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, glm::radians(eulerDegrees.z), glm::vec3(0, 0, 1));
    m = glm::rotate(m, glm::radians(eulerDegrees.y), glm::vec3(0, 1, 0));
    return glm::rotate(m, glm::radians(eulerDegrees.x), glm::vec3(1, 0, 0));
}

glm::mat4 alongZ()
{
    return glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), glm::vec3(1, 0, 0));
}

MeshData mirroredX(MeshData mesh)
{
    for (Vertex& v : mesh.vertices) {
        v.position.x = -v.position.x;
        v.normal.x = -v.normal.x;
    }
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
        std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    return mesh;
}

void appendPair(MeshData& mesh, const MeshData& part, const glm::mat4& transform)
{
    MeshData placed;
    placed.append(part, transform);
    mesh.append(placed);
    mesh.append(mirroredX(std::move(placed)));
}

float raycast(const MeshData& mesh, const glm::vec3& origin, const glm::vec3& direction)
{
    float nearest = -1.0f;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const glm::vec3 a = mesh.vertices[mesh.indices[i]].position;
        const glm::vec3 e1 = mesh.vertices[mesh.indices[i + 1]].position - a;
        const glm::vec3 e2 = mesh.vertices[mesh.indices[i + 2]].position - a;
        const glm::vec3 p = glm::cross(direction, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-9f)
            continue;
        const glm::vec3 s = origin - a;
        const float u = glm::dot(s, p) / det;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(direction, q) / det;
        const float t = glm::dot(e2, q) / det;
        if (u >= -1e-5f && v >= -1e-5f && u + v <= 1.00001f && t > 0.0f && (nearest < 0.0f || t < nearest))
            nearest = t;
    }
    return nearest;
}

} // namespace models::kit
