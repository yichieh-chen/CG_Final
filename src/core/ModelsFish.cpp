#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>

namespace models {

using namespace kit;

namespace {

const glm::vec3 kBack = srgb(0x23638E);
const glm::vec3 kSide = srgb(0x3A9FC4);
const glm::vec3 kBelly = srgb(0xF4DDCB);
const glm::vec3 kCoral = srgb(0xF55F48);
const glm::vec3 kRay = srgb(0xB93A35);
const glm::vec3 kInk = srgb(0x21122F);
const glm::vec3 kEye = srgb(0xFFF8EE);
constexpr float kFinThickness = 0.14f;

// An upright ellipse across the body.
struct Section {
    float z;
    float halfWidth;
    float halfHeight;
    float lift;
};

// Smooth skin over sections from the nose to the tail. The first and the last one are points.
MeshData body(const std::vector<Section>& sections)
{
    constexpr int kStrips = 14;
    const auto corner = [&](size_t i, int k) {
        const float a = static_cast<float>(k % kStrips) / static_cast<float>(kStrips) * glm::two_pi<float>(); // from the top towards +X
        const Section& s = sections[i];
        return glm::vec3(s.halfWidth * std::sin(a), s.lift + s.halfHeight * std::cos(a), s.z);
    };
    MeshData mesh;
    for (size_t i = 0; i + 1 < sections.size(); ++i)
        for (int k = 0; k < kStrips; ++k) {
            const int fromTop = std::min(k, kStrips - 1 - k);
            const glm::vec3 color = fromTop == 0 ? kBack : fromTop < 4 ? kSide : kBelly;
            MeshData patch;
            const float u = static_cast<float>(k) / static_cast<float>(kStrips);
            for (const glm::vec3& p : {corner(i, k), corner(i, k + 1), corner(i + 1, k + 1), corner(i + 1, k)})
                patch.vertices.push_back({p, glm::vec3(0.0f, 1.0f, 0.0f), {u, p.z}, color});
            patch.indices = {0, 1, 2, 0, 2, 3};
            // Like the fins, a stripe along the side shines at dusk: a dark fish over a dark sea is hard to find.
            mesh.append(fromTop == 2 || fromTop == 3 ? glowing(patch, Glow::Lamp) : patch);
        }
    creaseNormals(mesh, 70.0f);
    return mesh;
}

// Cuts every corner of an outline once.
std::vector<glm::vec2> rounded(const std::vector<glm::vec2>& outline)
{
    std::vector<glm::vec2> result;
    for (size_t i = 0; i < outline.size(); ++i) {
        const glm::vec2 a = outline[i], b = outline[(i + 1) % outline.size()];
        result.push_back(glm::mix(a, b, 0.25f));
        result.push_back(glm::mix(a, b, 0.75f));
    }
    return result;
}

// Moves the edges of a counter-clockwise outline inwards.
std::vector<glm::vec2> inset(const std::vector<glm::vec2>& outline, float distance)
{
    const size_t n = outline.size();
    const auto inward = [&](size_t i) {
        const glm::vec2 edge = glm::normalize(outline[(i + 1) % n] - outline[i]);
        return glm::vec2(-edge.y, edge.x);
    };
    std::vector<glm::vec2> result;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = inward((i + n - 1) % n), b = inward(i);
        result.push_back(outline[i] + distance * (a + b) / (1.0f + glm::dot(a, b)));
    }
    return result;
}

// A thin plate with a dark rim, which keeps the shape readable from far away.
MeshData fin(const std::vector<glm::vec2>& corners, float rim)
{
    const std::vector<glm::vec2> outline = rounded(corners);
    MeshData mesh = prism(outline, 0.5f * kFinThickness, kInk);
    mesh.append(glowing(prism(inset(outline, rim), kFinThickness, kCoral), Glow::Lamp));
    return mesh;
}

// One of the ribs that hold the skin of a fin: a dark line on both sides of it. Its sides slope and are lit like
// its faces, because the ink outline would turn sharp edges into dots from far away.
MeshData ray(const glm::vec2& from, const glm::vec2& to)
{
    const glm::vec2 along = glm::normalize(to - from);
    const glm::vec2 across(-along.y, along.x);
    const auto outline = [&](float margin) {
        const glm::vec2 a = from - margin * along, b = to + margin * along;
        const glm::vec2 thick = (0.05f + margin) * across, thin = (0.02f + margin) * across;
        return std::array<glm::vec2, 4>{a - thick, b - thin, b + thin, a + thick};
    };
    const std::array<glm::vec2, 4> inside = outline(0.03f), top = outline(0.0f);
    MeshData mesh;
    for (const float face : {1.0f, -1.0f}) {
        const auto quad = [&](const std::array<glm::vec3, 4>& corners) {
            const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (const glm::vec3& p : corners)
                mesh.vertices.push_back({{p.x, p.y, face * p.z}, {0.0f, 0.0f, face}, {p.x, p.y}, kRay});
            const std::uint32_t second = face > 0.0f ? 1 : 3, last = 4 - second;
            mesh.indices.insert(mesh.indices.end(), {base, base + second, base + 2, base, base + 2, base + last});
        };
        constexpr float kHeight = 0.5f * kFinThickness + 0.015f;
        quad({glm::vec3(top[0], kHeight), glm::vec3(top[1], kHeight), glm::vec3(top[2], kHeight), glm::vec3(top[3], kHeight)});
        for (size_t i = 0; i < 4; ++i) {
            const size_t next = (i + 1) % 4;
            quad({glm::vec3(inside[i], 0.0f), glm::vec3(inside[next], 0.0f), glm::vec3(top[next], kHeight), glm::vec3(top[i], kHeight)});
        }
    }
    return mesh;
}

} // namespace

MeshData flyingFish()
{
    MeshData mesh = body({{2.0f, 0.0f, 0.0f, 0.0f}, {1.93f, 0.15f, 0.14f, 0.0f}, {1.72f, 0.28f, 0.28f, 0.0f}, {1.3f, 0.41f, 0.43f, 0.01f},
                          {0.75f, 0.48f, 0.53f, 0.02f}, {0.15f, 0.48f, 0.55f, 0.02f}, {-0.45f, 0.42f, 0.48f, 0.03f}, {-1.0f, 0.3f, 0.35f, 0.05f},
                          {-1.45f, 0.17f, 0.22f, 0.07f}, {-1.8f, 0.09f, 0.16f, 0.08f}, {-1.9f, 0.0f, 0.0f, 0.08f}});
    appendPair(mesh, ellipsoid({0.14f, 0.25f, 0.25f}, 12, kEye), place({0.34f, 0.13f, 1.14f}, {0.0f, -14.0f, 0.0f}));
    appendPair(mesh, ellipsoid({0.08f, 0.14f, 0.14f}, 10, kInk), place({0.45f, 0.13f, 1.22f}, {0.0f, -14.0f, 0.0f}));
    const glm::mat4 upright = place({0.0f, 0.08f, -1.5f}, {0.0f, 90.0f, 0.0f}); // x backwards, y up
    mesh.append(fin({{-0.1f, -0.14f}, {0.25f, -0.32f}, {0.62f, -0.82f}, {0.95f, -1.25f}, {1.15f, -1.32f}, {1.26f, -1.15f}, {1.12f, -0.62f},
                     {0.86f, -0.16f}, {0.86f, 0.1f}, {1.06f, 0.52f}, {1.12f, 0.95f}, {0.98f, 1.08f}, {0.8f, 1.0f}, {0.52f, 0.62f}, {0.22f, 0.28f},
                     {-0.1f, 0.14f}},
                    0.1f),
                upright);
    return mesh;
}

MeshData flyingFishWing()
{
    MeshData flat = fin({{-0.05f, -0.45f}, {0.75f, -1.1f}, {1.65f, -1.72f}, {2.25f, -1.95f}, {2.6f, -1.62f}, {2.35f, -0.85f}, {1.65f, -0.1f}, {0.8f, 0.42f},
                         {-0.05f, 0.42f}},
                        0.12f);
    for (const glm::vec2& tip : {glm::vec2(2.2f, -1.0f), glm::vec2(2.15f, -1.5f), glm::vec2(1.55f, -1.42f)})
        flat.append(ray({0.25f, 0.02f + 0.1f * (tip.y + 1.2f)}, tip));
    MeshData mesh;
    mesh.append(flat, place(glm::vec3(0.0f), {90.0f, 0.0f, 0.0f})); // y forwards
    return mesh;
}

glm::mat4 fishWingPose(float side, float raise, float fold)
{
    constexpr float kFolded = 0.95f; // the shape itself is swept back already
    const glm::mat4 mirror = glm::scale(glm::mat4(1.0f), glm::vec3(side, 1.0f, 1.0f));
    const glm::mat4 turned = glm::rotate(glm::translate(mirror, kFishWing), kFolded * fold, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::rotate(turned, raise, glm::vec3(0.0f, 0.0f, 1.0f));
}

} // namespace models
