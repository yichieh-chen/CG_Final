#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace models {

using namespace kit;

namespace {

const glm::vec3 kRed = srgb(0xD8392B);
const glm::vec3 kDarkRed = srgb(0xA3252A);
const glm::vec3 kCharcoal = srgb(0x343A46);
const glm::vec3 kIron = srgb(0x5A6474);
const glm::vec3 kSteel = srgb(0xB9C4CC);
const glm::vec3 kBrass = srgb(0xF2B233);
const glm::vec3 kCream = srgb(0xFFF0CF);
const glm::vec3 kGlass = srgb(0x9FDCEB);
const glm::vec3 kLampLight = srgb(0xFFF6B0);
const glm::vec3 kWood = srgb(0x9A5B34);

// Turns a prism so that its outline's x axis runs along +Z.
glm::mat4 outlineAlongZ(const glm::vec3& position)
{
    return place(position, {0.0f, -90.0f, 0.0f});
}

// Vaulted roof: closed outline of the given half width, thickness and rise, base at y = 0.
MeshData vaultedRoof(float halfWidth, float thickness, float rise, float length, const glm::vec3& color)
{
    constexpr int kSteps = 10;
    std::vector<glm::vec2> outline{{-halfWidth, 0.0f}, {halfWidth, 0.0f}};
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps * 2.0f - 1.0f;
        outline.emplace_back(-t * halfWidth, thickness + rise * (1.0f - t * t));
    }
    return prism(outline, length, color, 30.0f);
}

// The same with the seams of a tin roof: the gunner has it before his eyes all the time. They are almost flat, or
// their sides would become dotted lines between two lines of ink.
MeshData seamedRoof(float halfWidth, float thickness, float rise, float length, int seams)
{
    MeshData mesh = vaultedRoof(halfWidth, thickness, rise, length, kCharcoal);
    for (int i = 0; i < seams; ++i) {
        const float z = length * ((static_cast<float>(i) + 0.5f) / static_cast<float>(seams) - 0.5f);
        mesh.append(vaultedRoof(halfWidth + 0.02f, thickness + 0.03f, rise, 0.2f, kIron), place({0.0f, 0.0f, z}));
    }
    return mesh;
}

std::vector<glm::vec2> archOutline(float halfWidth, float height)
{
    constexpr int kSteps = 8;
    std::vector<glm::vec2> outline{{-halfWidth, 0.0f}, {halfWidth, 0.0f}};
    for (int i = 0; i <= kSteps; ++i) {
        const float a = static_cast<float>(i) / kSteps * glm::pi<float>();
        outline.emplace_back(std::cos(a) * halfWidth, height - halfWidth + std::sin(a) * halfWidth);
    }
    return outline;
}

// Framed window facing +Z; origin at the middle of the sill.
MeshData window(float halfWidth, float height)
{
    MeshData mesh = prism(archOutline(halfWidth + 0.16f, height + 0.32f), 0.24f, kCream);
    mesh.append(glowing(prism(archOutline(halfWidth, height), 0.34f, kGlass), Glow::Window), place({0.0f, 0.16f, 0.0f}));
    return mesh;
}

MeshData ringAlongZ(float radius, float length, int segments, const glm::vec3& color)
{
    return cylinder(radius, radius, length, segments, color);
}

} // namespace

MeshData locomotive()
{
    MeshData mesh;
    mesh.append(bevelBox({2.1f, 0.4f, 4.7f}, 0.1f, kCharcoal), place({0.0f, 2.2f, 0.0f}));
    mesh.append(bevelBox({2.85f, 0.16f, 4.85f}, 0.07f, kDarkRed), place({0.0f, 2.72f, 0.0f}));
    mesh.append(bevelBox({2.85f, 0.42f, 0.25f}, 0.08f, kRed), place({0.0f, 2.2f, 4.7f}));
    appendPair(mesh, cylinder(0.32f, 0.38f, 0.3f, 12, kSteel), place({2.1f, 2.2f, 4.9f}) * alongZ());

    // Boiler and smokebox.
    constexpr float kAxis = 4.75f;
    mesh.append(ringAlongZ(1.85f, 4.8f, 24, kRed), place({0.0f, kAxis, -1.6f}) * alongZ());
    for (float z : {-0.9f, 0.75f, 2.4f})
        mesh.append(ringAlongZ(1.95f, 0.24f, 24, kBrass), place({0.0f, kAxis, z}) * alongZ());
    mesh.append(lathe({{2.02f, 0.0f}, {2.02f, 1.35f}, {1.8f, 1.6f}, {1.45f, 1.6f}, {1.35f, 1.78f}, {0.7f, 1.95f}, {0.0f, 2.0f}},
                      24, kCharcoal),
                place({0.0f, kAxis, 2.7f}) * alongZ());
    mesh.append(lathe({{0.34f, 0.0f}, {0.34f, 0.18f}, {0.0f, 0.26f}}, 12, kBrass), place({0.0f, 4.35f, 4.6f}) * alongZ());
    mesh.append(bevelBox({1.35f, 0.7f, 2.6f}, 0.12f, kCharcoal), place({0.0f, 3.1f, 1.6f}));

    // Diamond funnel; its rim ends at kFunnelTop.
    mesh.append(lathe({{0.85f, 0.0f}, {0.62f, 0.35f}, {0.58f, 1.0f}, {1.2f, 2.15f}, {1.2f, 2.4f}, {0.95f, 2.7f},
                       {0.75f, 2.7f}, {0.6f, 1.9f}, {0.0f, 1.8f}},
                      20, kCharcoal),
                place(kFunnelTop - glm::vec3(0.0f, 2.7f, 0.0f)));
    mesh.append(cylinder(1.27f, 1.27f, 0.22f, 20, kBrass), place(kFunnelTop - glm::vec3(0.0f, 0.54f, 0.0f)));
    // Steam dome, sand dome and bell-shaped whistle.
    mesh.append(lathe({{0.95f, 0.0f}, {0.78f, 0.25f}, {0.78f, 0.8f}, {0.62f, 1.15f}, {0.35f, 1.35f}, {0.0f, 1.42f}}, 18, kBrass),
                place({0.0f, 6.45f, 1.35f}));
    mesh.append(lathe({{0.7f, 0.0f}, {0.58f, 0.2f}, {0.58f, 0.5f}, {0.4f, 0.75f}, {0.0f, 0.85f}}, 16, kDarkRed),
                place({0.0f, 6.45f, -0.35f}));

    // Headlight.
    const glm::vec3 lamp = kHeadlight;
    mesh.append(lathe({{0.4f, 0.0f}, {0.68f, 0.25f}, {0.68f, 0.95f}, {0.55f, 0.95f}, {0.55f, 0.85f}, {0.0f, 0.85f}}, 18, kBrass),
                place(lamp - glm::vec3(0.0f, 0.0f, 0.95f)) * alongZ());
    mesh.append(glowing(lathe({{0.54f, 0.0f}, {0.4f, 0.12f}, {0.0f, 0.17f}}, 18, kLampLight), Glow::Lamp),
                place(lamp - glm::vec3(0.0f, 0.0f, 0.17f)) * alongZ());

    // Handrails.
    appendPair(mesh, tube({{2.12f, 5.35f, -1.3f}, {2.12f, 5.35f, 3.9f}}, {0.09f, 0.09f}, 6, kSteel), glm::mat4(1.0f));
    for (float z : {0.0f, 1.6f, 3.4f})
        appendPair(mesh, box({0.18f, 0.08f, 0.08f}, kSteel), place({1.95f, 5.35f, z}));

    // Cab.
    mesh.append(bevelBox({2.6f, 2.3f, 1.75f}, 0.12f, kRed), place({0.0f, 5.1f, -3.0f}));
    mesh.append(bevelBox({2.68f, 0.2f, 1.83f}, 0.06f, kCream), place({0.0f, 4.35f, -3.0f}));
    appendPair(mesh, window(0.85f, 1.75f), place({2.6f, 4.7f, -3.0f}, {0.0f, 90.0f, 0.0f}));
    appendPair(mesh, window(0.3f, 0.9f), place({2.0f, 5.75f, -1.25f}));
    mesh.append(window(1.0f, 1.8f), place({0.0f, 4.7f, -4.75f}, {0.0f, 180.0f, 0.0f}));
    mesh.append(seamedRoof(3.0f, 0.28f, 0.75f, 4.3f, 3), place({0.0f, 7.35f, -2.85f}));

    // Cowcatcher: a dark wedge with bars fanning out to a pointed prow.
    const auto low = [](float x) { return glm::vec3(x * 2.5f, 0.45f, 4.95f + 1.15f * (1.0f - std::abs(x))); };
    const auto high = [](float x) { return glm::vec3(x * 2.1f, 1.95f, 4.75f + 0.35f * (1.0f - std::abs(x))); };
    MeshData wedge;
    const glm::vec3 inset(0.0f, 0.0f, -0.12f);
    const glm::vec3 a = high(-1.0f) + inset, b = high(0.0f) + inset, c = high(1.0f) + inset;
    const glm::vec3 d = low(-1.0f) + inset, e = low(0.0f) + inset, f = low(1.0f) + inset;
    addPolygon(wedge, {a, d, e, b}, kCharcoal);
    addPolygon(wedge, {b, e, f, c}, kCharcoal);
    addPolygon(wedge, {a, b, c}, kCharcoal);
    addPolygon(wedge, {d, f, e}, kCharcoal);
    addPolygon(wedge, {a, c, f, d}, kCharcoal);
    mesh.append(wedge);
    for (int i = -4; i <= 4; ++i) {
        const float x = static_cast<float>(i) / 4.0f;
        mesh.append(tube({high(x), low(x)}, {0.13f, 0.17f}, 6, i % 2 == 0 ? kCream : kRed));
    }
    mesh.append(tube({low(-1.05f), low(0.0f), low(1.05f)}, {0.18f, 0.2f, 0.18f}, 8, kRed));
    return mesh;
}

MeshData passengerCar(const glm::vec3& color)
{
    MeshData mesh;
    mesh.append(bevelBox({2.2f, 0.3f, 4.6f}, 0.1f, kCharcoal), place({0.0f, 2.0f, 0.0f}));
    mesh.append(bevelBox({2.7f, 0.16f, 4.75f}, 0.06f, kWood), place({0.0f, 2.4f, 0.0f}));

    // Sides: the top edge dips beside each row of seats.
    const auto rim = [](float z) {
        const float ends = glm::smoothstep(3.6f, 4.75f, std::abs(z));
        return 3.75f + 0.22f * std::cos((z + 0.1f - 1.4f) * glm::two_pi<float>() / 2.8f) + ends * 0.35f;
    };
    constexpr int kSteps = 34;
    std::vector<glm::vec2> outline{{-4.75f, 2.1f}, {4.75f, 2.1f}};
    std::vector<glm::vec3> rail;
    for (int i = 0; i <= kSteps; ++i) {
        const float z = 4.75f - 9.5f * static_cast<float>(i) / kSteps;
        outline.emplace_back(z, rim(z));
        rail.emplace_back(2.65f, rim(z), z);
    }
    appendPair(mesh, prism(outline, 0.26f, color), outlineAlongZ({2.65f, 0.0f, 0.0f}));
    appendPair(mesh, tube(rail, std::vector<float>(rail.size(), 0.19f), 6, kCream), glm::mat4(1.0f));
    appendPair(mesh, bevelBox({0.08f, 0.16f, 4.6f}, 0.04f, kCream), place({2.8f, 2.65f, 0.0f}));

    // Curved nose and a taller tail.
    mesh.append(prism({{4.45f, 2.1f}, {4.85f, 2.1f}, {4.98f, 2.8f}, {4.95f, 3.7f}, {4.7f, 4.3f}, {4.35f, 4.5f}, {4.1f, 4.45f}, {4.45f, 3.9f}},
                      5.55f, color, 50.0f),
                outlineAlongZ(glm::vec3(0.0f)));
    mesh.append(bevelBox({2.4f, 0.16f, 0.1f}, 0.05f, kCream), place({0.0f, 2.75f, 4.95f}));
    appendPair(mesh, lathe({{0.5f, 0.0f}, {0.5f, 0.3f}, {0.4f, 0.3f}, {0.0f, 0.3f}}, 16, kBrass), place({1.75f, 3.5f, 4.8f}) * alongZ());
    appendPair(mesh, glowing(lathe({{0.38f, 0.0f}, {0.28f, 0.1f}, {0.0f, 0.14f}}, 16, kLampLight), Glow::Lamp),
               place({1.75f, 3.5f, 5.08f}) * alongZ());
    mesh.append(bevelBox({2.78f, 1.45f, 0.2f}, 0.08f, color), place({0.0f, 3.55f, -4.7f}));
    mesh.append(bevelBox({2.86f, 0.18f, 0.27f}, 0.08f, kCream), place({0.0f, 5.05f, -4.7f}));

    for (const glm::vec3& seat : kPassengerSeats) {
        mesh.append(bevelBox({1.0f, 0.26f, 0.75f}, 0.12f, kCream), place(seat - glm::vec3(0.0f, 0.26f, 0.0f)));
        mesh.append(bevelBox({1.0f, 1.0f, 0.18f}, 0.12f, kCream), place(seat + glm::vec3(0.0f, 0.75f, -0.8f), {-8.0f, 0.0f, 0.0f}));
        mesh.append(box({0.8f, 0.2f, 0.6f}, kCharcoal), place(seat - glm::vec3(0.0f, 0.65f, 0.0f)));
    }
    for (size_t row = 0; row < kPassengerSeats.size(); row += 2) {
        const float z = kPassengerSeats[row].z + 0.95f;
        mesh.append(tube({{-2.5f, 3.5f, z}, {-2.2f, 3.85f, z}, {2.2f, 3.85f, z}, {2.5f, 3.5f, z}}, {0.1f, 0.1f, 0.1f, 0.1f}, 6, kBrass));
    }
    return mesh;
}

MeshData caboose()
{
    MeshData mesh;
    mesh.append(bevelBox({2.2f, 0.4f, 4.7f}, 0.1f, kCharcoal), place({0.0f, 2.1f, 0.0f}));
    mesh.append(bevelBox({2.75f, 0.16f, 4.85f}, 0.06f, kWood), place({0.0f, 2.6f, 0.0f}));
    mesh.append(bevelBox({2.5f, 1.95f, 3.7f}, 0.1f, kDarkRed), place({0.0f, 4.65f, 0.0f}));
    mesh.append(bevelBox({2.58f, 0.18f, 3.78f}, 0.06f, kCream), place({0.0f, 3.75f, 0.0f}));
    for (float z : {-2.3f, 0.0f, 2.3f})
        appendPair(mesh, window(0.55f, 1.35f), place({2.5f, 4.3f, z}, {0.0f, 90.0f, 0.0f}));
    for (float side : {1.0f, -1.0f}) {
        const glm::vec3 turn(0.0f, side > 0.0f ? 0.0f : 180.0f, 0.0f);
        MeshData door = prism(archOutline(0.8f, 2.9f), 0.3f, kCream);
        door.append(prism(archOutline(0.62f, 2.6f), 0.4f, kWood), place({0.0f, 0.1f, 0.0f}));
        door.append(ellipsoid(glm::vec3(0.1f), 8, kBrass), place({0.38f, 1.2f, 0.24f}));
        mesh.append(door, place({0.0f, 2.76f, side * 3.7f}, turn));
        // Platform railing.
        MeshData railing;
        appendPair(railing, tube({{1.0f, 0.0f, 0.0f}, {1.0f, 1.5f, 0.0f}, {2.55f, 1.5f, 0.0f}, {2.55f, 0.0f, 0.0f}},
                                 {0.11f, 0.11f, 0.11f, 0.11f}, 6, kBrass), glm::mat4(1.0f));
        appendPair(railing, tube({{1.78f, 0.0f, 0.0f}, {1.78f, 1.5f, 0.0f}}, {0.08f, 0.08f}, 6, kBrass), glm::mat4(1.0f));
        mesh.append(railing, place({0.0f, 2.7f, side * 4.65f}, turn));
        appendPair(mesh, tube({{2.4f, 2.7f, side * 4.65f}, {2.4f, 6.7f, side * 4.65f}}, {0.12f, 0.12f}, 6, kCream), glm::mat4(1.0f));
    }
    mesh.append(seamedRoof(2.95f, 0.28f, 0.6f, 9.9f, 7), place({0.0f, 6.55f, 0.0f}));

    // Cupola near the tail.
    mesh.append(bevelBox({1.75f, 0.95f, 1.45f}, 0.1f, kDarkRed), place({0.0f, 7.75f, -2.2f}));
    appendPair(mesh, window(0.5f, 0.75f), place({1.75f, 7.45f, -2.2f}, {0.0f, 90.0f, 0.0f}));
    for (float side : {1.0f, -1.0f})
        appendPair(mesh, window(0.45f, 0.75f), place({0.8f, 7.45f, -2.2f + side * 1.45f}, {0.0f, side > 0.0f ? 0.0f : 180.0f, 0.0f}));
    mesh.append(seamedRoof(2.1f, 0.22f, 0.4f, 3.5f, 3), place({0.0f, 8.65f, -2.2f}));

    constexpr float kPad = 0.5f;
    mesh.append(cylinder(1.75f, 1.6f, kPad, 24, kBrass), place(kCabooseTurret - glm::vec3(0.0f, kPad, 0.0f)));
    // Tail lamps.
    appendPair(mesh, glowing(lathe({{0.3f, 0.0f}, {0.3f, 0.25f}, {0.2f, 0.36f}, {0.0f, 0.4f}}, 12, srgb(0xFF5A3C)), Glow::Lamp),
               place({2.1f, 5.9f, -3.75f}, {0.0f, 180.0f, 0.0f}) * alongZ());
    return mesh;
}

namespace {

constexpr float kWheelFace = 2.96f; // outer side of a wheel; the rail head is below its tread
constexpr float kFaceDepth = 0.12f; // of the dish that the spokes stand in

// One wheel around +Y with its outer face at y = 0: tread on the rail head, flange on the inner
// side hanging below it. Spokes make its turning visible.
MeshData spokedWheel(float radius, int segments, int spokes, const glm::vec3& spokeColor)
{
    const float rim = radius - 0.2f;
    const float flange = radius + 0.18f;
    MeshData mesh = lathe({{rim - 0.06f, kFaceDepth}, {rim, 0.06f}, {radius, 0.06f}, {radius, 0.72f}, {flange, 0.76f}, {flange, 0.9f}, {0.0f, 0.9f}},
                          segments, kIron);
    mesh.append(cylinder(0.3f, 0.24f, 0.2f, 10, kBrass), place({0.0f, 0.12f, 0.0f}, {180.0f, 0.0f, 0.0f}));
    const float length = 0.5f * (rim - 0.1f);
    for (int i = 0; i < spokes; ++i) {
        const float turn = 360.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(spokes);
        mesh.append(box({length, 0.05f, 0.075f}, spokeColor), place({0.0f, 0.0f, 0.0f}, {0.0f, turn, 0.0f}) * place({length + 0.12f, 0.08f, 0.0f}));
    }
    return mesh;
}

glm::mat4 onAxle()
{
    return place({kWheelFace, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}); // the wheel's +X looks up
}

// Side view of a bar with an eye at each end: (0, 0) and (length, 0).
std::vector<glm::vec2> rodOutline(float length, float eye, float halfHeight)
{
    constexpr int kSteps = 9;
    std::vector<glm::vec2> outline;
    const float open = std::asin(halfHeight / eye); // where the bar leaves the eye
    for (const bool far : {false, true}) {
        for (int i = 0; i <= kSteps; ++i) {
            const float a = glm::mix(open, glm::two_pi<float>() - open, static_cast<float>(i) / kSteps) + (far ? glm::pi<float>() : 0.0f);
            outline.emplace_back((far ? length : 0.0f) + eye * std::cos(a), eye * std::sin(a));
        }
    }
    return outline;
}

MeshData rod(float length, float eye, float halfHeight)
{
    MeshData mesh;
    mesh.append(prism(rodOutline(length, eye, halfHeight), 0.16f, kSteel), outlineAlongZ({0.0f, 0.0f, 0.0f}));
    for (const float z : {0.0f, length})
        mesh.append(cylinder(0.5f * eye, 0.5f * eye, 0.24f, 8, kBrass), place({0.12f, 0.0f, z}, {0.0f, 0.0f, 90.0f}));
    return mesh;
}

} // namespace

MeshData bogie()
{
    MeshData mesh;
    appendPair(mesh, bevelBox({0.2f, 0.3f, 1.75f}, 0.08f, kCharcoal), place({1.6f, 1.05f, 0.0f}));
    mesh.append(bevelBox({1.75f, 0.24f, 0.45f}, 0.08f, kCharcoal), place({0.0f, 1.3f, 0.0f}));
    mesh.append(cylinder(0.65f, 0.65f, 0.45f, 14, kSteel), place({0.0f, 1.4f, 0.0f}));
    return mesh;
}

MeshData wheelset()
{
    MeshData mesh;
    appendPair(mesh, spokedWheel(kWheelRadius, 18, 6, kCream), onAxle());
    mesh.append(cylinder(0.17f, 0.17f, 4.4f, 8, kSteel), place({2.2f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}));
    return mesh;
}

MeshData driveWheelset()
{
    MeshData wheel = spokedWheel(kDriveRadius, 24, 9, kRed);
    // A counterweight opposite the crank, and the crank with its pin.
    const float rim = kDriveRadius - 0.2f;
    std::vector<glm::vec2> weight;
    for (int i = 0; i <= 8; ++i) {
        const float a = glm::pi<float>() + glm::mix(-0.85f, 0.85f, static_cast<float>(i) / 8.0f);
        weight.emplace_back(std::cos(a) * rim, std::sin(a) * rim);
    }
    wheel.append(prism(weight, 0.14f, kCream), place({0.0f, 0.06f, 0.0f}, {90.0f, 0.0f, 0.0f}));
    wheel.append(box({0.5f * kCrankRadius + 0.12f, 0.09f, 0.18f}, kCharcoal), place({0.5f * kCrankRadius, 0.0f, 0.0f}));
    const float reach = kMainRodX + 0.14f - kWheelFace;
    wheel.append(cylinder(0.12f, 0.12f, reach, 10, kSteel), place({kCrankRadius, -reach, 0.0f}));

    MeshData mesh;
    mesh.append(wheel, onAxle());
    // The left crank runs a quarter turn ahead, so that the engine never stops with both pistons at a dead point.
    mesh.append(mirroredX(wheel), place({0.0f, 0.0f, 0.0f}, {90.0f, 0.0f, 0.0f}) * place({-kWheelFace, 0.0f, 0.0f}, {0.0f, 0.0f, -90.0f}));
    mesh.append(cylinder(0.22f, 0.22f, 4.4f, 8, kSteel), place({2.2f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}));
    return mesh;
}

MeshData driveFrame()
{
    MeshData mesh;
    const float axis = kDriveRadius + kCylinderRise;
    appendPair(mesh, bevelBox({0.2f, 0.34f, 2.4f}, 0.08f, kCharcoal), place({1.7f, 1.35f, 0.5f * (kDriveAxles[0] + kDriveAxles[1])}));
    // Cylinder below its steam chest, and the bars that guide the crosshead.
    MeshData side;
    side.append(cylinder(0.44f, 0.44f, 1.5f, 18, kRed), place({kMainRodX, axis, kCylinderBack + 0.1f}) * alongZ());
    for (const float z : {kCylinderBack, kCylinderBack + 1.5f})
        side.append(cylinder(0.5f, 0.5f, 0.2f, 18, kBrass), place({kMainRodX, axis, z}) * alongZ());
    side.append(bevelBox({0.62f, 0.32f, 0.72f}, 0.07f, kCharcoal), place({kMainRodX - 0.32f, axis + 0.68f, kCylinderBack + 0.85f}));
    constexpr float kGuideBack = 0.1f;
    const float guide = 0.5f * (kCylinderBack - kGuideBack);
    for (const float y : {-0.24f, 0.24f})
        side.append(box({0.1f, 0.05f, guide}, kSteel), place({kMainRodX, axis + y, kGuideBack + guide}));
    side.append(bevelBox({0.45f, 0.62f, 0.07f}, 0.03f, kCharcoal), place({kMainRodX - 0.3f, axis + 0.33f, kGuideBack}));
    appendPair(mesh, side, glm::mat4(1.0f));
    return mesh;
}

MeshData sideRod()
{
    return rod(kDriveAxles[0] - kDriveAxles[1], 0.24f, 0.1f);
}

MeshData mainRod()
{
    return rod(kMainRodLength, 0.26f, 0.12f);
}

MeshData pistonRod()
{
    MeshData mesh = bevelBox({0.17f, 0.19f, 0.26f}, 0.05f, kBrass);
    mesh.append(cylinder(0.09f, 0.09f, kCylinderBack - kDriveAxles[0] - kMainRodLength + kCrankRadius + 0.35f, 8, kSteel), alongZ());
    return mesh;
}

namespace {

const glm::vec3 kSkin = srgb(0xFFC79A);
const glm::vec3 kShirt = srgb(0x2FA7A0);

} // namespace

MeshData riderBody()
{
    const glm::vec3 trousers = srgb(0x34507A);
    const glm::vec3 cap = srgb(0xF6C445);
    const glm::vec3 ink = srgb(0x2B2230);

    MeshData mesh;
    mesh.append(lathe({{0.0f, 0.0f}, {0.5f, 0.05f}, {0.62f, 0.35f}, {0.58f, 1.0f}, {0.42f, 1.35f}, {0.0f, 1.5f}}, 14, kShirt));
    mesh.append(ellipsoid({0.66f, 0.62f, 0.62f}, 16, kSkin), place({0.0f, 1.98f, 0.02f}));
    mesh.append(lathe({{0.7f, 0.0f}, {0.7f, 0.1f}, {0.6f, 0.4f}, {0.35f, 0.6f}, {0.0f, 0.66f}}, 16, cap), place({0.0f, 2.2f, -0.02f}, {-14.0f, 0.0f, 0.0f}));
    mesh.append(ellipsoid({0.46f, 0.08f, 0.45f}, 12, cap), place({0.0f, 2.42f, 0.64f}, {-8.0f, 0.0f, 0.0f}));
    appendPair(mesh, ellipsoid({0.1f, 0.15f, 0.06f}, 8, ink), place({0.24f, 2.06f, 0.58f}));
    std::vector<glm::vec2> grin; // flat on top
    for (int i = 0; i <= 6; ++i) {
        const float a = glm::pi<float>() * (1.0f + static_cast<float>(i) / 6.0f);
        grin.emplace_back(std::cos(a) * 0.2f, std::sin(a) * 0.18f);
    }
    mesh.append(prism(grin, 0.16f, srgb(0x9C2F3C)), place({0.0f, 1.82f, 0.57f}, {8.0f, 0.0f, 0.0f}));

    appendPair(mesh, tube({{0.28f, 0.2f, 0.1f}, {0.3f, 0.28f, 1.0f}, {0.3f, -0.45f, 1.15f}}, {0.27f, 0.25f, 0.2f}, 8, trousers), glm::mat4(1.0f));
    appendPair(mesh, bevelBox({0.2f, 0.14f, 0.32f}, 0.06f, ink), place({0.3f, -0.5f, 1.25f}));
    return mesh;
}

MeshData riderUpperArms()
{
    MeshData mesh;
    const glm::vec3 shoulder(0.5f, 0.0f, 0.0f);
    const glm::vec3 elbow(0.74f, 0.0f, kRiderElbow.z);
    appendPair(mesh, tube({shoulder, elbow}, {0.22f, 0.19f}, 8, kShirt), glm::mat4(1.0f));
    appendPair(mesh, ellipsoid(glm::vec3(0.19f), 8, kShirt), place(elbow));
    return mesh;
}

MeshData riderForearms()
{
    MeshData mesh;
    const glm::vec3 elbow(0.74f, 0.0f, 0.0f);
    const glm::vec3 hand(0.98f, 0.0f, 0.88f);
    appendPair(mesh, tube({elbow, hand}, {0.17f, 0.14f}, 8, kSkin), glm::mat4(1.0f));
    appendPair(mesh, ellipsoid(glm::vec3(0.22f), 8, kSkin), place(hand));
    return mesh;
}

MeshData turretBase()
{
    MeshData mesh;
    mesh.append(lathe({{1.6f, 0.0f}, {1.6f, 0.3f}, {1.35f, 0.5f}, {1.35f, 0.75f}, {0.0f, 0.75f}}, 24, kIron));
    mesh.append(cylinder(1.45f, 1.45f, 0.16f, 24, kBrass), place({0.0f, 0.5f, 0.0f}));
    for (int i = 0; i < 8; ++i) {
        const float a = (static_cast<float>(i) + 0.5f) * glm::quarter_pi<float>();
        mesh.append(ellipsoid({0.13f, 0.1f, 0.13f}, 6, kSteel), place({std::sin(a) * 1.45f, 0.38f, std::cos(a) * 1.45f}));
    }
    // Cheeks that hold the trunnions.
    const float y = kTurretPivot.y;
    std::vector<glm::vec2> cheek{{-0.95f, 0.6f}, {0.95f, 0.6f}};
    for (int i = 0; i <= 8; ++i) {
        const float a = static_cast<float>(i) / 8.0f * glm::pi<float>();
        cheek.emplace_back(std::cos(a) * 0.55f, y + std::sin(a) * 0.55f);
    }
    appendPair(mesh, prism(cheek, 0.32f, kDarkRed), outlineAlongZ({1.1f, 0.0f, 0.0f}));
    appendPair(mesh, cylinder(0.32f, 0.26f, 0.22f, 12, kBrass), place({1.24f, y, 0.0f}, {0.0f, 0.0f, -90.0f}));
    return mesh;
}

MeshData turretBarrel()
{
    const float muzzle = kMuzzle.z;
    MeshData mesh;
    // Receiver with the motor behind it.
    mesh.append(lathe({{0.0f, -1.35f}, {0.4f, -1.3f}, {0.55f, -1.1f}, {0.55f, -0.8f}, {0.82f, -0.65f}, {0.86f, -0.4f}, {0.86f, 0.65f}, {0.74f, 0.85f}, {0.0f, 0.85f}},
                      24, kCharcoal),
                alongZ());
    for (float z : {-0.45f, 0.6f})
        mesh.append(cylinder(0.92f, 0.92f, 0.16f, 24, kBrass), place({0.0f, 0.0f, z}) * alongZ());
    // Rings that hold the barrels together, open in the middle.
    for (float z : {0.5f * muzzle + 0.35f, muzzle - 0.45f}) {
        mesh.append(lathe({{0.7f, z - 0.12f}, {0.86f, z - 0.12f}, {0.92f, z}, {0.86f, z + 0.12f}, {0.7f, z + 0.12f}, {0.7f, z - 0.12f}}, 24, kBrass), alongZ());
    }
    // Rods along the bundle, ammunition drum and belt feed.
    appendPair(mesh, cylinder(0.08f, 0.08f, muzzle - 0.9f, 8, kSteel), place({0.83f, 0.0f, 0.5f}) * alongZ());
    mesh.append(cylinder(0.24f, 0.24f, 2.1f, 10, kSteel), place({1.05f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}));
    mesh.append(cylinder(0.62f, 0.62f, 0.95f, 18, kDarkRed), place({0.0f, 1.2f, -0.45f}) * alongZ());
    mesh.append(cylinder(0.3f, 0.3f, 1.1f, 12, kBrass), place({0.0f, 1.2f, -0.52f}) * alongZ());
    return mesh;
}

MeshData gunBarrels()
{
    constexpr int kBarrels = 6;
    const float muzzle = kMuzzle.z;
    MeshData mesh;
    mesh.append(cylinder(0.2f, 0.2f, muzzle - 1.0f, 10, kIron), place({0.0f, 0.0f, 0.7f}) * alongZ());
    for (int i = 0; i < kBarrels; ++i) {
        const float a = glm::two_pi<float>() * static_cast<float>(i) / kBarrels;
        mesh.append(lathe({{0.0f, 0.7f}, {0.17f, 0.7f}, {0.17f, muzzle - 0.25f}, {0.2f, muzzle - 0.2f}, {0.2f, muzzle}, {0.11f, muzzle}, {0.11f, muzzle - 0.3f}, {0.0f, muzzle - 0.3f}},
                          10, kSteel),
                    place({0.45f * std::cos(a), 0.45f * std::sin(a), 0.0f}) * alongZ());
    }
    return mesh;
}

} // namespace models
