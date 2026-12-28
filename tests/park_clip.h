#pragma once

// Finds out how deep two meshes stick in each other in the picture.
#include "core/Models.h"
#include "world/World.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace parktest {

struct Clip {
    float depth = 0.0f; // 0: they do not touch
    glm::vec3 where{0.0f};
};

struct Placed {
    const MeshData* mesh;
    glm::mat4 at;
};

namespace detail {

struct Triangles {
    std::vector<glm::vec3> corners; // three each, in the world
    glm::vec3 low{1e9f}, high{-1e9f};
};

inline Triangles inWorld(const Placed& p)
{
    Triangles t;
    std::vector<glm::vec3> points;
    points.reserve(p.mesh->vertices.size());
    for (const Vertex& v : p.mesh->vertices) {
        points.push_back(glm::vec3(p.at * glm::vec4(v.position, 1.0f)));
        t.low = glm::min(t.low, points.back());
        t.high = glm::max(t.high, points.back());
    }
    t.corners.reserve(p.mesh->indices.size());
    for (const std::uint32_t i : p.mesh->indices)
        t.corners.push_back(points[i]);
    return t;
}

inline float toTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
{
    const auto toLine = [&p](const glm::vec3& u, const glm::vec3& v) {
        const glm::vec3 w = v - u;
        const float t = glm::clamp(glm::dot(p - u, w) / std::max(glm::dot(w, w), 1e-9f), 0.0f, 1.0f);
        return glm::distance(p, u + t * w);
    };
    const glm::vec3 n = glm::cross(b - a, c - a);
    const float size = glm::length(n);
    if (size > 1e-8f && glm::dot(glm::cross(b - a, p - a), n) >= 0.0f && glm::dot(glm::cross(c - b, p - b), n) >= 0.0f && glm::dot(glm::cross(a - c, p - c), n) >= 0.0f)
        return std::abs(glm::dot(p - a, n)) / size;
    return std::min({toLine(a, b), toLine(b, c), toLine(c, a)});
}

// The points of a that lie inside of b. b may consist of many closed parts that overlap.
inline Clip into(const Triangles& a, const Triangles& b)
{
    const glm::vec3 low = glm::max(a.low, b.low), high = glm::min(a.high, b.high);
    Clip worst;
    if (low.x > high.x || low.y > high.y || low.z > high.z)
        return worst;
    std::vector<glm::vec3> samples;
    for (size_t i = 0; i + 2 < a.corners.size(); i += 3) {
        const glm::vec3 &p = a.corners[i], &q = a.corners[i + 1], &r = a.corners[i + 2];
        for (const glm::vec3& s : {p, 0.5f * (p + q), 0.5f * (q + r), 0.5f * (r + p), (p + q + r) / 3.0f}) {
            if (s.x >= low.x && s.y >= low.y && s.z >= low.z && s.x <= high.x && s.y <= high.y && s.z <= high.z)
                samples.push_back(s);
        }
    }
    std::vector<size_t> wall; // triangles of b that can matter for a ray along +Y
    for (size_t i = 0; i + 2 < b.corners.size(); i += 3) {
        const glm::vec3 &p = b.corners[i], &q = b.corners[i + 1], &r = b.corners[i + 2];
        if (std::max({p.x, q.x, r.x}) >= low.x && std::min({p.x, q.x, r.x}) <= high.x && std::max({p.z, q.z, r.z}) >= low.z && std::min({p.z, q.z, r.z}) <= high.z)
            wall.push_back(i);
    }
    constexpr size_t kMost = 1500; // samples
    const size_t stride = std::max<size_t>(samples.size() / kMost, 1);
    for (size_t k = 0; k < samples.size(); k += stride) {
        const glm::vec3 s = samples[k] + glm::vec3(1.3e-4f, 0.0f, 2.1e-4f); // beside the edges
        int winding = 0;
        for (const size_t i : wall) {
            const glm::vec3 &p = b.corners[i], &q = b.corners[i + 1], &r = b.corners[i + 2];
            const auto side = [&s](const glm::vec3& u, const glm::vec3& v) { return (v.x - u.x) * (s.z - u.z) - (v.z - u.z) * (s.x - u.x); };
            const float d0 = side(p, q), d1 = side(q, r), d2 = side(r, p);
            if (!((d0 > 0.0f && d1 > 0.0f && d2 > 0.0f) || (d0 < 0.0f && d1 < 0.0f && d2 < 0.0f)))
                continue;
            const float y = (d1 * p.y + d2 * q.y + d0 * r.y) / (d0 + d1 + d2);
            if (y > s.y)
                winding += d0 > 0.0f ? 1 : -1;
        }
        if (winding == 0)
            continue;
        float depth = 1e9f;
        for (size_t i = 0; i + 2 < b.corners.size(); i += 3)
            depth = std::min(depth, toTriangle(s, b.corners[i], b.corners[i + 1], b.corners[i + 2]));
        if (depth > worst.depth)
            worst = {depth, s};
    }
    return worst;
}

} // namespace detail

inline Clip clip(const Placed& a, const Placed& b)
{
    const detail::Triangles ta = detail::inWorld(a), tb = detail::inWorld(b);
    const Clip one = detail::into(ta, tb), two = detail::into(tb, ta);
    return one.depth > two.depth ? one : two;
}

// The bodies of the train as they are drawn. Wheels and riders are left out.
inline std::vector<Placed> trainMeshes(const World& world)
{
    static const MeshData locomotive = models::locomotive(), caboose = models::caboose(), car = models::passengerCar(glm::vec3(1.0f));
    std::vector<Placed> meshes;
    for (int i = 0; i < world.train.carCount(); ++i)
        meshes.push_back({i == 0 ? &locomotive : i + 1 == world.train.carCount() ? &caboose : &car, world.train.carPose(world.track, i).body});
    return meshes;
}

// The worst place where a prop sticks in the train. Works for props with a mesh of their own.
inline Clip trainClip(const World& world, const Prop& prop)
{
    Clip worst;
    if (!prop.mesh)
        return worst;
    for (const Placed& car : trainMeshes(world)) {
        const glm::vec3 far = glm::vec3(prop.transform[3]) - glm::vec3(car.at[3]);
        if (glm::length(far) > 90.0f)
            continue;
        const Clip c = clip(car, {prop.mesh.get(), prop.transform});
        if (c.depth > worst.depth)
            worst = c;
    }
    return worst;
}

} // namespace parktest
