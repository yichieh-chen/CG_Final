#include "core/ModelKit.h"
#include "core/Models.h"

namespace models {

using namespace kit;

namespace {

const glm::vec3 kFeathers = srgb(0xFFF6EC);
const glm::vec3 kWing = srgb(0xA79DBE);
const glm::vec3 kWingTip = srgb(0x2E2140);
const glm::vec3 kBeak = srgb(0xFF9128);

// A flat plate seen from above: x is along the wing and y points forwards.
MeshData plate(const std::vector<glm::vec2>& outline, float thickness, const glm::vec3& color)
{
    MeshData mesh;
    mesh.append(prism(outline, thickness, color), place({0.0f, 0.0f, 0.0f}, {90.0f, 0.0f, 0.0f}));
    return mesh;
}

} // namespace

MeshData gullBody()
{
    MeshData mesh = ellipsoid({0.88f, 0.82f, 1.45f}, 14, kFeathers);
    const glm::vec3 head(0.0f, 0.5f, 1.2f);
    mesh.append(ellipsoid(glm::vec3(0.62f), 14, kFeathers), place(head));
    mesh.append(lathe({{0.2f, 0.0f}, {0.17f, 0.35f}, {0.0f, 0.62f}}, 8, kBeak), place(head + glm::vec3(0.0f, -0.08f, 0.54f), {6.0f, 0.0f, 0.0f}) * alongZ());
    appendPair(mesh, ellipsoid({0.07f, 0.13f, 0.12f}, 6, kWingTip), place(head + glm::vec3(0.5f, 0.17f, 0.32f), {0.0f, -30.0f, 0.0f}));
    mesh.append(plate({{-0.3f, 0.0f}, {-0.62f, -1.0f}, {-0.3f, -1.2f}, {0.3f, -1.2f}, {0.62f, -1.0f}, {0.3f, 0.0f}}, 0.14f, kFeathers),
                place({0.0f, 0.15f, -1.05f}, {8.0f, 0.0f, 0.0f}));
    appendPair(mesh, ellipsoid({0.12f, 0.1f, 0.34f}, 6, kBeak), place({0.32f, -0.72f, -0.75f}, {-24.0f, 0.0f, 0.0f}));
    return mesh;
}

MeshData gullInnerWing()
{
    return plate({{-0.1f, -0.75f}, {1.0f, -0.78f}, {kGullWrist.x, -0.62f}, {kGullWrist.x, 0.78f}, {1.0f, 0.78f}, {-0.1f, 0.6f}}, 0.2f, kWing);
}

MeshData gullOuterWing()
{
    MeshData mesh = plate({{-0.06f, -0.62f}, {0.85f, -0.62f}, {0.85f, 0.6f}, {-0.06f, 0.78f}}, 0.16f, kWing);
    mesh.append(plate({{0.85f, -0.62f}, {1.6f, -0.62f}, {2.15f, -0.5f}, {2.3f, -0.3f}, {2.0f, 0.1f}, {1.5f, 0.42f}, {0.85f, 0.6f}}, 0.18f, kWingTip));
    return mesh;
}

} // namespace models
