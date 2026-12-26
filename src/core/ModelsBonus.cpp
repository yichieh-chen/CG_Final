#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>

#include <cmath>

namespace models {

using namespace kit;

namespace {

const glm::vec3 kCream = srgb(0xFFF4DC);
const glm::vec3 kSteel = srgb(0xC9D3DE);
const glm::vec3 kIron = srgb(0x2E2440);

glm::vec2 onCircle(float radius, float degrees)
{
    const float a = glm::radians(degrees);
    return {radius * std::cos(a), radius * std::sin(a)};
}

// All of them lie in a swimming ring with bands, which nothing else in the sea has.
MeshData swimmingRing(const glm::vec3& color)
{
    constexpr float kRadius = 2.0f;
    constexpr float kThick = 0.5f;
    constexpr float kBand = 26.0f; // degrees
    MeshData mesh;
    const auto arc = [&](float from, float to, int spans, float thick, const glm::vec3& c) {
        std::vector<glm::vec3> points;
        for (int i = 0; i <= spans; ++i) {
            const glm::vec2 p = onCircle(kRadius, glm::mix(from, to, static_cast<float>(i) / static_cast<float>(spans)));
            points.emplace_back(p.x, 0.4f, p.y);
        }
        mesh.append(tube(points, std::vector<float>(points.size(), thick), 7, c));
    };
    for (int i = 0; i < 4; ++i) {
        const float from = 90.0f * static_cast<float>(i) + 0.5f * kBand;
        arc(from, from + 90.0f - kBand, 3, kThick, color);
        arc(from - kBand, from, 1, 1.08f * kThick, kCream);
    }
    return mesh;
}

// A spanner that points up, from its grip at the origin.
MeshData spanner(float length)
{
    constexpr float kGrip = 0.24f;
    constexpr float kHead = 0.78f;
    constexpr float kMouth = 0.34f;
    std::vector<glm::vec2> outline{{-kGrip, 0.0f}, {kGrip, 0.0f}};
    const auto side = [&](float from, float to) {
        for (int i = 0; i <= 4; ++i)
            outline.push_back(glm::vec2(0.0f, length) + onCircle(kHead, glm::mix(from, to, static_cast<float>(i) / 4.0f)));
    };
    side(-68.0f, 62.0f);
    outline.push_back({kMouth, length - 0.1f});
    outline.push_back({-kMouth, length - 0.1f});
    side(118.0f, 248.0f);
    return prism(outline, 0.42f, kSteel);
}

// A bullet that points up, from the middle of its case.
MeshData round(const glm::vec3& color, const glm::vec3& tip)
{
    MeshData mesh = lathe({{0.62f, 0.0f}, {0.62f, 1.75f}}, 9, color);
    mesh.append(glowing(lathe({{0.68f, 1.75f}, {0.68f, 2.15f}}, 9, kCream), Glow::Lamp));
    mesh.append(glowing(lathe({{0.6f, 2.15f}, {0.56f, 2.65f}, {0.38f, 3.15f}, {0.0f, 3.5f}}, 9, tip), Glow::Lamp));
    return mesh;
}

} // namespace

MeshData repairKit()
{
    const glm::vec3 green = srgb(0x2FBF4F), dark = srgb(0x1C7C3C);
    MeshData mesh = swimmingRing(green);
    mesh.append(bevelBox({1.9f, 1.15f, 1.1f}, 0.2f, green), place({0.0f, 1.65f, 0.0f}));
    mesh.append(bevelBox({2.0f, 0.13f, 1.2f}, 0.05f, dark), place({0.0f, 2.5f, 0.0f}));
    mesh.append(tube({{-0.8f, 2.7f, 0.0f}, {-0.7f, 3.4f, 0.0f}, {0.7f, 3.4f, 0.0f}, {0.8f, 2.7f, 0.0f}}, {0.17f, 0.17f, 0.17f, 0.17f}, 6, kIron));
    mesh.append(spanner(2.2f), place({1.05f, 1.9f, -0.55f}, {0.0f, 0.0f, -16.0f}));
    constexpr float kArm = 0.78f, kHalf = 0.27f;
    const MeshData cross = glowing(prism({{kHalf, -kArm}, {kHalf, -kHalf}, {kArm, -kHalf}, {kArm, kHalf}, {kHalf, kHalf}, {kHalf, kArm},
                                          {-kHalf, kArm}, {-kHalf, kHalf}, {-kArm, kHalf}, {-kArm, -kHalf}, {-kHalf, -kHalf}, {-kHalf, -kArm}},
                                         0.24f, kCream),
                                   Glow::Lamp);
    for (const float z : {-1.12f, 1.12f})
        mesh.append(cross, place({0.0f, 1.45f, z}));
    return mesh;
}

MeshData spreadShot()
{
    const glm::vec3 blue = srgb(0x2F7BF5), dark = srgb(0x1C3F9E), light = srgb(0x5CA6FF);
    MeshData mesh = swimmingRing(blue);
    mesh.append(lathe({{1.5f, 0.1f}, {1.5f, 0.9f}, {1.15f, 1.25f}, {0.0f, 1.25f}}, 12, dark));
    const MeshData bullet = round(blue, light);
    for (const float side : {-1.0f, 0.0f, 1.0f})
        mesh.append(bullet, place({0.75f * side, 0.95f, 0.0f}, {0.0f, 0.0f, -30.0f * side}));
    return mesh;
}

MeshData doubleScore()
{
    const glm::vec3 pink = srgb(0xFF3F94), dark = srgb(0xA31C63);
    MeshData mesh = swimmingRing(pink);
    mesh.append(bevelBox({2.3f, 0.3f, 0.95f}, 0.12f, dark), place({0.0f, 0.95f, 0.0f}));
    const MeshData two = prism({{0.0f, 0.0f}, {2.3f, 0.0f}, {2.3f, 0.85f}, {1.2f, 0.85f}, {2.3f, 2.0f}, {2.3f, 3.0f}, {1.72f, 3.6f}, {0.55f, 3.6f},
                                {0.0f, 3.05f}, {0.0f, 2.45f}, {0.8f, 2.45f}, {0.92f, 2.8f}, {1.4f, 2.8f}, {1.48f, 2.62f}, {1.48f, 2.25f}, {0.0f, 0.8f}},
                               0.95f, pink);
    mesh.append(glowing(two, Glow::Lamp), place({-0.15f, 1.2f, 0.0f}));
    for (const float side : {-1.0f, 1.0f})
        mesh.append(glowing(bevelBox({0.3f, 1.12f, 0.42f}, 0.06f, kCream), Glow::Lamp), place({-1.25f, 2.15f, 0.0f}, {0.0f, 0.0f, 42.0f * side}));
    return mesh;
}

MeshData bonusRing()
{
    std::vector<glm::vec2> profile;
    for (int i = 0; i <= 6; ++i)
        profile.push_back(glm::vec2(1.0f, 0.0f) + onCircle(0.055f, 60.0f * static_cast<float>(i)));
    profile.back() = profile.front();
    MeshData mesh;
    mesh.append(lathe(profile, 28, glm::vec3(1.0f)), alongZ());
    return mesh;
}

} // namespace models
