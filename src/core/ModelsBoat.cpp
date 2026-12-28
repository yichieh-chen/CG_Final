#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>

namespace models {

using namespace kit;

namespace {

const glm::vec3 kRed = srgb(0xDE3F33), kWhite = srgb(0xFFF6E6), kWood = srgb(0x9A5B34), kIron = srgb(0x3A4250);

// A rib of the hull: half its width at the rail, and the heights of its keel, of the deck and of the rail.
struct Rib {
    float z, half, keel, deck, rail;
};
constexpr std::array<Rib, 8> kRibs{{{-5.2f, 1.50f, -0.40f, 1.30f, 1.75f}, {-4.0f, 2.00f, -0.90f, 0.75f, 1.55f},
                                    {-2.0f, 2.35f, -1.20f, 0.70f, 1.40f}, {0.0f, 2.45f, -1.30f, 0.80f, 1.45f},
                                    {2.0f, 2.20f, -1.20f, 1.05f, 1.65f}, {3.8f, 1.55f, -0.90f, 1.45f, 2.00f},
                                    {5.2f, 0.72f, -0.25f, 1.95f, 2.45f}, {6.2f, 0.07f, 0.70f, 2.75f, 2.85f}}};
constexpr float kMastZ = 1.6f;
constexpr float kMastTop = 14.6f;
constexpr float kBoom = 3.9f; // height

// The boat is drawn in handy units; this makes its sailor as tall as the people on the train.
constexpr float kBoatSize = 1.35f;
constexpr float kBuoySize = 1.2f;
static_assert(kSailFoot > 1.349f * kBoom && kSailFoot < 1.351f * kBoom, "the sails are reefed towards the boom");

MeshData scaled(const MeshData& mesh, float size)
{
    MeshData result;
    result.append(mesh, glm::scale(glm::mat4(1.0f), glm::vec3(size)));
    return result;
}

// The hull with its deck: a closed skin over the ribs.
MeshData hull()
{
    // Around the outside from rail to rail, then back over the deck. Nearer to the rails the points lie closer,
    // for the white stripe along the top.
    constexpr std::array<float, 9> kDegrees{{-90.0f, -76.0f, -58.0f, -32.0f, 0.0f, 32.0f, 58.0f, 76.0f, 90.0f}};
    constexpr size_t kOutside = kDegrees.size() - 1; // strips
    constexpr size_t kAround = kDegrees.size() + 4;
    const auto around = [&](const Rib& rib) {
        std::array<glm::vec3, kAround> p;
        for (size_t i = 0; i < kDegrees.size(); ++i) {
            const float a = glm::radians(kDegrees[i]);
            const float x = std::copysign(std::pow(std::abs(std::sin(a)), 0.75f), a) * rib.half;
            p[i] = {i == 4 ? 0.0f : x, glm::mix(rib.rail, rib.keel, std::pow(std::max(std::cos(a), 0.0f), 0.8f)), rib.z};
        }
        const float inner = 0.86f * rib.half;
        p[9] = {inner, rib.rail, rib.z};
        p[10] = {0.96f * inner, rib.deck, rib.z};
        p[11] = {-0.96f * inner, rib.deck, rib.z};
        p[12] = {-inner, rib.rail, rib.z};
        return p;
    };
    const auto color = [](size_t side) { return side >= kOutside ? kWood : side == 0 || side == kOutside - 1 ? kWhite : kRed; };

    MeshData mesh;
    for (size_t r = 0; r + 1 < kRibs.size(); ++r) {
        const auto a = around(kRibs[r]), b = around(kRibs[r + 1]);
        for (size_t i = 0; i < kAround; ++i) {
            const size_t n = (i + 1) % kAround;
            addPolygon(mesh, {a[i], a[n], b[n]}, color(i));
            addPolygon(mesh, {a[i], b[n], b[i]}, color(i));
        }
    }
    for (const bool bow : {false, true}) {
        const Rib& rib = bow ? kRibs.back() : kRibs.front();
        const auto p = around(rib);
        const glm::vec3 middle(0.0f, 0.5f * (rib.keel + rib.deck), rib.z);
        for (size_t i = 0; i < kAround; ++i) {
            const glm::vec3 &from = p[bow ? i : (i + 1) % kAround], &to = p[bow ? (i + 1) % kAround : i];
            addPolygon(mesh, {middle, from, to}, kWhite);
        }
    }
    creaseNormals(mesh, 40.0f);

    std::vector<glm::vec3> rail;
    for (const Rib& rib : kRibs)
        rail.emplace_back(0.93f * rib.half, rib.rail, rib.z);
    appendPair(mesh, tube(rail, std::vector<float>(rail.size(), 0.15f), 6, kWood), glm::mat4(1.0f));
    return mesh;
}

MeshData sailor()
{
    const glm::vec3 jacket = srgb(0x2F8F9D), skin = srgb(0xF2B27A), hat = srgb(0xF6C445);
    MeshData mesh;
    mesh.append(lathe({{0.55f, 0.0f}, {0.62f, 0.4f}, {0.45f, 1.15f}, {0.0f, 1.3f}}, 10, jacket));
    mesh.append(ellipsoid(glm::vec3(0.52f), 10, skin), place({0.0f, 1.62f, 0.0f}));
    mesh.append(lathe({{0.85f, 0.0f}, {0.5f, 0.14f}, {0.42f, 0.5f}, {0.0f, 0.62f}}, 10, hat), place({0.0f, 1.80f, -0.03f}, {-10.0f, 0.0f, 0.0f}));
    mesh.append(tube({{0.3f, 0.95f, 0.1f}, {0.4f, 0.75f, -0.6f}, {0.2f, 0.7f, -1.1f}}, {0.17f, 0.15f, 0.13f}, 6, jacket)); // the hand on the tiller
    return mesh;
}

// A sheet of cloth over a grid of points, a little thick. at(u, v) goes from the front edge back and from the
// foot to the head; rows are coloured one by one.
template <typename PointFn, typename ColorFn>
void addCloth(MeshData& mesh, int columns, int rows, const PointFn& at, const ColorFn& rowColor)
{
    constexpr float kHalfThickness = 0.05f;
    const auto corner = [&](int c, int r, float side) {
        return at(static_cast<float>(c) / static_cast<float>(columns), static_cast<float>(r) / static_cast<float>(rows)) + glm::vec3(side * kHalfThickness, 0.0f, 0.0f);
    };
    MeshData cloth;
    const auto quad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& color) {
        addPolygon(cloth, {a, b, c}, color);
        addPolygon(cloth, {a, c, d}, color);
    };
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < columns; ++c) {
            quad(corner(c, r, 1.0f), corner(c + 1, r, 1.0f), corner(c + 1, r + 1, 1.0f), corner(c, r + 1, 1.0f), rowColor(r));
            quad(corner(c, r + 1, -1.0f), corner(c + 1, r + 1, -1.0f), corner(c + 1, r, -1.0f), corner(c, r, -1.0f), rowColor(r));
        }
        quad(corner(0, r, -1.0f), corner(0, r, 1.0f), corner(0, r + 1, 1.0f), corner(0, r + 1, -1.0f), rowColor(r));
        quad(corner(columns, r, 1.0f), corner(columns, r, -1.0f), corner(columns, r + 1, -1.0f), corner(columns, r + 1, 1.0f), rowColor(r));
    }
    for (int c = 0; c < columns; ++c) {
        quad(corner(c, 0, -1.0f), corner(c + 1, 0, -1.0f), corner(c + 1, 0, 1.0f), corner(c, 0, 1.0f), rowColor(0));
        quad(corner(c, rows, 1.0f), corner(c + 1, rows, 1.0f), corner(c + 1, rows, -1.0f), corner(c, rows, -1.0f), rowColor(rows - 1));
    }
    creaseNormals(cloth, 50.0f);
    mesh.append(cloth);
}

} // namespace

MeshData sailboat()
{
    const glm::vec3 roof = srgb(0xC9583A), pane = srgb(0x5C8FA6), lantern = srgb(0xFFD25A);
    MeshData mesh = hull();
    mesh.append(bevelBox({1.35f, 0.85f, 1.45f}, 0.14f, kWhite), place({0.0f, 1.55f, 0.0f}));
    mesh.append(bevelBox({1.55f, 0.13f, 1.65f}, 0.08f, roof), place({0.0f, 2.45f, 0.0f}));
    MeshData porthole;
    porthole.append(cylinder(0.36f, 0.36f, 0.2f, 10, pane), place({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -90.0f}));
    for (const float z : {-0.62f, 0.62f})
        appendPair(mesh, glowing(porthole, Glow::Window), place({1.2f, 1.78f, z}));

    mesh.append(tube({{0.0f, 0.7f, kMastZ}, {0.0f, 8.0f, kMastZ}, {0.0f, kMastTop, kMastZ - 0.15f}}, {0.24f, 0.2f, 0.13f}, 8, kWood));
    mesh.append(cylinder(0.42f, 0.42f, 0.14f, 10, kIron), place({0.0f, kMastTop - 0.05f, kMastZ - 0.15f}));
    mesh.append(glowing(ellipsoid({0.5f, 0.55f, 0.5f}, 10, lantern), Glow::Lamp), place({0.0f, kMastTop + 0.52f, kMastZ - 0.15f}));
    mesh.append(lathe({{0.5f, 0.0f}, {0.2f, 0.32f}, {0.0f, 0.4f}}, 10, kIron), place({0.0f, kMastTop + 0.92f, kMastZ - 0.15f}));

    mesh.append(sailor(), place({0.35f, 0.95f, -2.9f}));
    mesh.append(tube({{0.2f, 1.65f, -3.6f}, {0.0f, 1.9f, -5.3f}}, {0.09f, 0.11f}, 6, kWood)); // tiller
    mesh.append(bevelBox({0.09f, 1.15f, 0.4f}, 0.05f, kWood), place({0.0f, 0.4f, -5.55f}));    // rudder
    return scaled(mesh, kBoatSize);
}

MeshData sails()
{
    // The wind fills them to the right. Both are triangles that swing out with their free corner.
    const glm::vec3 shade = srgb(0xEAD9BE); // every second strip of cloth
    const auto rowColor = [&](int row) { return row == 2 || row == 4 ? kRed : row % 2 == 0 ? kWhite : shade; };
    MeshData mesh;
    addCloth(mesh, 6, 7, [&](float u, float v) {
        const float chord = 6.4f * std::pow(1.0f - v, 0.8f) + 0.18f; // the free edge is round
        const float back = u * chord;
        const float swing = glm::mix(0.36f, 0.62f, v); // of the boom; the head opens more
        const float belly = 0.17f * chord * std::sin(glm::pi<float>() * std::pow(u, 0.8f)) * (0.45f + 0.55f * std::sin(glm::pi<float>() * std::min(v + 0.15f, 1.0f)));
        const float y = kBoom + (kMastTop - 0.9f - kBoom) * v - 0.35f * std::sin(glm::pi<float>() * u) * (1.0f - v);
        return glm::vec3(0.2f + back * std::sin(swing) + belly, y, kMastZ - 0.25f - back * std::cos(swing));
    }, rowColor);
    const glm::vec3 boom(6.7f * std::sin(0.36f), 0.0f, -6.7f * std::cos(0.36f));
    const glm::vec3 joint(0.1f, kBoom - 0.18f, kMastZ - 0.15f);
    mesh.append(tube({joint, joint + boom}, {0.14f, 0.11f}, 6, kWood));

    addCloth(mesh, 4, 6, [&](float u, float v) {
        const glm::vec3 tack(0.0f, 2.95f, 6.0f), head(0.05f, 11.4f, kMastZ + 0.3f), clew(2.0f, 2.6f, 1.9f);
        const float width = std::pow(1.0f - v, 0.9f);
        const glm::vec3 front = glm::mix(tack, head, 0.97f * v);
        const glm::vec3 back = (clew - tack) * width + glm::vec3(0.02f, 0.0f, -0.1f);
        return front + u * back + glm::vec3(0.75f * width * std::sin(glm::pi<float>() * u), 0.0f, 0.0f);
    }, [&](int row) { return row % 2 == 0 ? kWhite : shade; });
    return scaled(mesh, kBoatSize);
}

MeshData buoy()
{
    const glm::vec3 brass = srgb(0xE0A038);
    MeshData mesh;
    mesh.append(lathe({{0.0f, -1.5f}, {1.2f, -1.35f}, {2.0f, -0.6f}, {2.25f, 0.15f}}, 18, kRed));
    mesh.append(lathe({{2.25f, 0.15f}, {2.25f, 0.8f}}, 18, kWhite));
    mesh.append(lathe({{2.25f, 0.8f}, {1.95f, 1.25f}, {0.0f, 1.45f}}, 18, kRed));
    // The frame, painted in stripes like the lighthouses.
    constexpr float kFoot = 1.2f, kHead = 5.4f;
    const auto leg = [&](float t) { return glm::vec3(glm::mix(1.25f, 0.5f, t), glm::mix(kFoot, kHead, t), glm::mix(1.25f, 0.5f, t)); };
    constexpr int kStripes = 3;
    for (int side = 0; side < 4; ++side) {
        const glm::mat4 turn = place(glm::vec3(0.0f), {0.0f, 90.0f * static_cast<float>(side), 0.0f});
        for (int i = 0; i < kStripes; ++i)
            mesh.append(tube({leg(static_cast<float>(i) / kStripes), leg(static_cast<float>(i + 1) / kStripes)}, {0.17f, 0.17f}, 5, i % 2 == 0 ? kWhite : kRed), turn);
        const glm::vec3 a = leg(0.55f), b(-a.x, a.y, a.z);
        mesh.append(tube({a, b}, {0.12f, 0.12f}, 5, kIron), turn);
    }
    mesh.append(cylinder(1.0f, 1.0f, 0.24f, 12, kIron), place({0.0f, kHead - 0.05f, 0.0f}));
    // A bell under the platform, and its clapper.
    mesh.append(lathe({{0.78f, 2.75f}, {0.66f, 3.0f}, {0.46f, 3.75f}, {0.28f, 4.15f}, {0.0f, 4.25f}}, 12, brass));
    mesh.append(ellipsoid(glm::vec3(0.22f), 6, kIron), place({0.0f, 2.6f, 0.0f}));
    mesh.append(cylinder(0.07f, 0.07f, kHead - 4.2f, 5, kIron), place({0.0f, 4.2f, 0.0f}));
    return scaled(mesh, kBuoySize);
}

MeshData buoyLamp()
{
    MeshData mesh = glowing(lathe({{0.62f, 5.55f}, {0.70f, 5.95f}, {0.58f, 6.45f}, {0.0f, 6.5f}}, 12, srgb(0xFFD25A)), Glow::Lamp);
    mesh.append(lathe({{0.85f, 6.42f}, {0.45f, 6.85f}, {0.0f, 7.05f}}, 12, kIron));
    return scaled(mesh, kBuoySize);
}

} // namespace models
