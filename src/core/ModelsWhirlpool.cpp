#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace models {

using namespace kit;

namespace {

// Negative inside a heart that stands upright in the plane z = 0.
float heartField(const glm::vec3& p)
{
    const float a = p.x * p.x + p.y * p.y + 2.25f * p.z * p.z - 1.0f;
    return a * a * a - (p.x * p.x + 0.1125f * p.z * p.z) * p.y * p.y * p.y;
}

} // namespace

// It glows by itself, so its light and shade are in the colours: hot where it bulges towards the viewer.
MeshData vortexHeart()
{
    constexpr float kSize = 3.0f;
    const glm::vec3 hot(1.0f, 0.40f, 0.07f), red(0.95f, 0.10f, 0.05f), dark(0.42f, 0.02f, 0.06f), shine(1.0f, 0.95f, 0.75f);
    MeshData mesh = icosphere(4, glm::vec3(1.0f));
    for (Vertex& v : mesh.vertices) {
        const glm::vec3 direction = glm::normalize(v.position);
        float inside = 0.2f;
        float outside = 1.6f;
        for (int i = 0; i < 18; ++i) {
            const float middle = 0.5f * (inside + outside);
            (heartField(middle * direction) < 0.0f ? inside : outside) = middle;
        }
        v.position = kSize * inside * direction;
    }
    mesh.recomputeNormals();
    const glm::vec3 light = glm::normalize(glm::vec3(-0.45f, 0.55f, 0.75f));
    for (Vertex& v : mesh.vertices) {
        const float lit = glm::dot(v.normal, light);
        v.color = glm::mix(dark, red, glm::smoothstep(-0.45f, 0.10f, lit));
        v.color = glm::mix(v.color, hot, glm::smoothstep(0.42f, 0.60f, lit));
        v.color = glm::mix(v.color, shine, glm::smoothstep(0.90f, 0.95f, lit));
    }
    // Vessels, so that nobody takes it for a bonus.
    const auto vessel = [&](const std::vector<glm::vec3>& points, float radius, const glm::vec3& color) {
        const std::vector<float> radii(points.size(), radius);
        mesh.append(tube(points, radii, 10, color));
        const glm::vec3 end = points.back();
        mesh.append(ellipsoid(glm::vec3(0.8f * radius), 10, 0.25f * color), place(end));
    };
    vessel({{0.35f, 1.4f, -0.2f}, {0.5f, 3.3f, -0.2f}, {1.1f, 4.5f, -0.2f}, {2.3f, 4.8f, -0.1f}}, 0.72f, {0.95f, 0.22f, 0.10f});
    vessel({{-0.6f, 1.6f, -0.1f}, {-0.8f, 3.2f, 0.0f}, {-1.6f, 4.3f, 0.1f}}, 0.58f, {0.55f, 0.10f, 0.50f});
    vessel({{-1.9f, 1.6f, -0.3f}, {-2.7f, 2.9f, -0.5f}, {-3.6f, 3.3f, -0.6f}}, 0.42f, {0.55f, 0.10f, 0.50f});
    return mesh;
}

// A twisted column with stripes of foam that wind around it. It opens to a cup at the top.
MeshData waterSpout()
{
    constexpr int kRings = 26;
    constexpr int kSides = 36;
    constexpr float kTwist = 3.4f; // radians from the bottom to the top
    const glm::vec3 water(0.150f, 0.040f, 0.290f), seam(0.420f, 0.120f, 0.420f), foam(0.98f, 0.86f, 0.72f);
    MeshData mesh;
    for (int ring = 0; ring <= kRings; ++ring) {
        const float t = static_cast<float>(ring) / kRings;
        const float waist = 1.15f + 2.4f * std::pow(1.0f - t, 3.0f) + 1.5f * std::pow(t, 6.0f);
        for (int side = 0; side < kSides; ++side) {
            const float a = glm::two_pi<float>() * static_cast<float>(side) / kSides;
            const float wave = std::sin(3.0f * (a - kTwist * t));
            const float r = waist * (1.0f + 0.13f * wave);
            Vertex v;
            v.position = {r * std::sin(a), t, r * std::cos(a)};
            v.color = wave > 0.55f ? foam : wave > 0.2f ? seam : water;
            mesh.vertices.push_back(v);
        }
    }
    const auto at = [](int ring, int side) { return static_cast<std::uint32_t>(ring * kSides + side % kSides); };
    for (int ring = 0; ring < kRings; ++ring) {
        for (int side = 0; side < kSides; ++side) {
            const std::uint32_t a = at(ring, side), b = at(ring, side + 1), c = at(ring + 1, side + 1), d = at(ring + 1, side);
            for (const std::uint32_t i : {a, b, c, a, c, d})
                mesh.indices.push_back(i);
        }
    }
    // Both ends are closed, the upper one with a hollow. A sharp edge needs its own vertices.
    for (const bool top : {false, true}) {
        const auto middle = static_cast<std::uint32_t>(mesh.vertices.size());
        Vertex v;
        v.position = {0.0f, top ? 0.8f : 0.0f, 0.0f};
        v.color = 0.4f * water;
        mesh.vertices.push_back(v);
        for (int side = 0; side < kSides; ++side)
            mesh.vertices.push_back(Vertex(mesh.vertices[at(top ? kRings : 0, side)]));
        for (int side = 0; side < kSides; ++side) {
            const std::uint32_t here = middle + 1 + static_cast<std::uint32_t>(side);
            const std::uint32_t next = middle + 1 + static_cast<std::uint32_t>((side + 1) % kSides);
            for (const std::uint32_t i : {top ? here : next, top ? next : here, middle})
                mesh.indices.push_back(i);
        }
    }
    mesh.recomputeNormals();
    return mesh;
}

// What the whirlpool has torn from ships. It floats in the plane y = 0.
MeshData barrel()
{
    const glm::vec3 wood = srgb(0xB0672F), woodDark = srgb(0x7C4422), iron = srgb(0x4A4660);
    const auto stave = [](float t) { return 1.05f + 0.32f * (1.0f - t * t); }; // t from -1 to 1 along the barrel
    std::vector<glm::vec2> profile;
    for (int i = 0; i <= 8; ++i) {
        const float t = 0.25f * static_cast<float>(i) - 1.0f;
        profile.push_back({stave(t), 1.7f * t});
    }
    MeshData upright = lathe(profile, 14, wood);
    for (const float t : {-0.86f, -0.42f, 0.42f, 0.86f})
        upright.append(cylinder(stave(t) + 0.09f, stave(t) + 0.09f, 0.3f, 14, iron), place({0.0f, 1.7f * t - 0.15f, 0.0f}));
    for (const float end : {-1.0f, 1.0f})
        upright.append(cylinder(0.86f, 0.86f, 0.06f, 14, woodDark), place({0.0f, 1.72f * end - 0.03f, 0.0f}));
    MeshData mesh;
    mesh.append(upright, alongZ());
    return mesh;
}

MeshData planks()
{
    const glm::vec3 wood = srgb(0xA5602F), woodLight = srgb(0xC98A48), nail = srgb(0x4A4660);
    MeshData mesh;
    // The broken ends are slanted.
    const std::vector<glm::vec2> board{{-3.6f, -0.5f}, {3.1f, -0.5f}, {3.8f, 0.1f}, {3.3f, 0.5f}, {-3.0f, 0.5f}, {-3.9f, 0.2f}};
    mesh.append(prism(board, 0.32f, wood), place({0.0f, 0.1f, 0.9f}, {-90.0f, 0.0f, 0.0f}));
    mesh.append(prism(board, 0.32f, woodLight), place({0.5f, 0.1f, -0.35f}, {-90.0f, 180.0f, 0.0f}));
    mesh.append(bevelBox({0.45f, 0.14f, 1.7f}, 0.05f, wood), place({-1.2f, 0.42f, 0.3f}, {0.0f, 14.0f, 0.0f}));
    for (const float z : {-0.4f, 0.9f})
        mesh.append(sphere(0.16f, 6, nail), place({-1.2f, 0.58f, z}));
    return mesh;
}

MeshData lifebuoy()
{
    constexpr int kSegments = 32; // four quarters, each with a white band
    constexpr int kSides = 10;
    const glm::vec3 orange = srgb(0xF0502A), white = srgb(0xF6EBD8);
    MeshData mesh;
    for (int i = 0; i < kSegments; ++i) {
        const auto ringAt = [&](int k) {
            const float a = glm::two_pi<float>() * static_cast<float>(k) / kSegments;
            return glm::vec3(1.55f * std::sin(a), 0.1f, 1.55f * std::cos(a));
        };
        const float radius = i % 8 < 2 ? 0.58f : 0.52f;
        mesh.append(tube({ringAt(i), ringAt(i + 1)}, {radius, radius}, kSides, i % 8 < 2 ? white : orange));
    }
    creaseNormals(mesh, 50.0f);
    return mesh;
}

} // namespace models
