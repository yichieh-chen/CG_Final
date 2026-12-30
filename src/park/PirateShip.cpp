// The pirate ship: a swinging boat on two A-frames. Its three games are a rhythm for the arms of the crew, a brawl
// with everything that comes loose on deck, and a throw with the whole ship as the bowling ball.
#include "core/ModelKit.h"
#include "park/Attraction.h"
#include "park/Solid.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace park {

namespace {

using namespace models;
using namespace models::kit;

using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kPi = 3.14159265f;
const glm::vec3 kUp{0.0f, 1.0f, 0.0f};

// The ship hangs in a frame that is turned on the pad: +X is where it swings to and where it is thrown, over open
// sea and away from the railway. Its model looks along +Z, y = 0 is the main deck.
constexpr float kYaw = 0.62f;
constexpr float kSize = 0.8f; // of everything, so that the throw stays in the coloured part of the sea
constexpr float kBack = 6.0f; // for a longer flight
constexpr float kPivot = 23.8f; // height of the axle
constexpr float kArm = 17.0f;   // from there to the deck; the keel is 5 lower and just clears the sea
constexpr float kSide = 8.4f;   // of the A-frames
constexpr float kMastZ = 6.3f;
constexpr float kBoomY = 2.75f;

const glm::vec3 kWood = srgb(0xB0622E), kDarkWood = srgb(0x6E3A22), kPlank = srgb(0xD79A56), kCrimson = srgb(0xD8302F), kGold = srgb(0xFFC23A), kCream = srgb(0xFFF1D6),
                kIron = srgb(0x343A4C), kBone = srgb(0xFFF6E2), kBlack = srgb(0x1E1826), kTeal = srgb(0x16A79C), kSkin = srgb(0xF4B07A), kBulb = srgb(0xFFD65C);

float smooth(float t)
{
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Moves a value towards another one, the same way for any length of the steps.
template <typename T>
void approach(T& value, const T& goal, float speed, float dt)
{
    value += (goal - value) * (1.0f - std::exp(-speed * dt));
}

glm::mat4 moved(const glm::vec3& p) { return glm::translate(glm::mat4(1.0f), p); }
glm::mat4 turned(float angle, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), angle, axis); }
glm::mat4 sized(const glm::vec3& s) { return glm::scale(glm::mat4(1.0f), s); }
glm::mat4 sized(float s) { return sized(glm::vec3(s)); }

MeshPtr keep(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

// ---------------------------------------------------------------- models

// A rib of the hull: half its width at the rail, and the heights of its keel, of the deck and of the rail.
struct Rib {
    float z, half, keel, deck, rail;
};
constexpr std::array<Rib, 13> kRibs{{{-11.4f, 2.7f, 0.2f, 4.3f, 5.5f}, {-10.2f, 3.3f, -2.4f, 4.0f, 5.2f}, {-8.4f, 3.8f, -3.9f, 3.7f, 4.9f}, {-6.3f, 4.15f, -4.6f, 3.5f, 4.6f},
                                     {-6.1f, 4.2f, -4.6f, 0.0f, 1.55f}, {-3.0f, 4.45f, -5.0f, 0.0f, 1.35f}, {0.0f, 4.5f, -5.1f, 0.0f, 1.3f}, {3.0f, 4.35f, -5.0f, 0.0f, 1.4f},
                                     {6.1f, 3.75f, -4.5f, 0.0f, 1.7f}, {6.3f, 3.7f, -4.4f, 1.6f, 2.9f}, {8.8f, 2.4f, -3.2f, 2.1f, 3.5f}, {10.8f, 1.0f, -0.6f, 2.8f, 4.3f},
                                     {11.9f, 0.12f, 1.6f, 3.6f, 4.7f}}};

struct Paint {
    glm::vec3 bottom, planks, band, rail, deck;
};

glm::vec3 onHull(const Rib& rib, float degrees)
{
    const float a = glm::radians(degrees);
    return {std::copysign(std::pow(std::abs(std::sin(a)), 0.72f), a) * rib.half, glm::mix(rib.rail, rib.keel, std::pow(std::max(std::cos(a), 0.0f), 0.8f)), rib.z};
}

Rib ribAt(float z)
{
    size_t i = 0;
    while (i + 2 < kRibs.size() && kRibs[i + 1].z < z)
        ++i;
    const Rib &a = kRibs[i], &b = kRibs[i + 1];
    const float t = glm::clamp((z - a.z) / (b.z - a.z), 0.0f, 1.0f);
    return {z, glm::mix(a.half, b.half, t), glm::mix(a.keel, b.keel, t), glm::mix(a.deck, b.deck, t), glm::mix(a.rail, b.rail, t)};
}

// A closed skin over the ribs with the deck inside, then strakes, a keel and a rail.
MeshData hullShell(const Paint& paint)
{
    constexpr std::array<float, 11> kDegrees{{-90.0f, -80.0f, -64.0f, -46.0f, -24.0f, 0.0f, 24.0f, 46.0f, 64.0f, 80.0f, 90.0f}};
    constexpr size_t kOutside = kDegrees.size() - 1;
    constexpr size_t kAround = kDegrees.size() + 4;
    const auto around = [&](const Rib& rib) {
        std::array<glm::vec3, kAround> p;
        for (size_t i = 0; i < kDegrees.size(); ++i)
            p[i] = onHull(rib, kDegrees[i]);
        const float inner = 0.88f * rib.half;
        p[11] = {inner, rib.rail, rib.z};
        p[12] = {0.97f * inner, rib.deck, rib.z};
        p[13] = {-0.97f * inner, rib.deck, rib.z};
        p[14] = {-inner, rib.rail, rib.z};
        return p;
    };
    const auto color = [&](size_t side) {
        if (side >= kOutside)
            return side == kOutside + 2 ? paint.deck : paint.planks;
        const size_t s = std::min(side, kOutside - 1 - side);
        return s == 0 ? paint.rail : s == 1 ? paint.band : s == 2 ? paint.planks : paint.bottom;
    };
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
            addPolygon(mesh, {middle, from, to}, paint.band);
        }
    }
    creaseNormals(mesh, 40.0f);
    const auto strake = [&](float degrees, float radius, const glm::vec3& c, size_t from, size_t to) {
        std::vector<glm::vec3> line;
        for (size_t r = from; r <= to; ++r)
            line.push_back(onHull(kRibs[r], degrees));
        appendPair(mesh, tube(line, std::vector<float>(line.size(), radius), 6, c), glm::mat4(1.0f));
    };
    strake(80.0f, 0.17f, paint.rail, 0, kRibs.size() - 1);
    strake(64.0f, 0.13f, paint.rail, 0, kRibs.size() - 1);
    strake(46.0f, 0.12f, kDarkWood, 0, kRibs.size() - 1);
    strake(30.0f, 0.10f, kDarkWood, 1, kRibs.size() - 2);
    std::vector<glm::vec3> keel, top;
    for (const Rib& rib : kRibs) {
        keel.emplace_back(0.0f, rib.keel - 0.08f, rib.z);
        top.emplace_back(0.94f * rib.half, rib.rail + 0.05f, rib.z);
    }
    mesh.append(tube(keel, std::vector<float>(keel.size(), 0.32f), 6, kDarkWood));
    appendPair(mesh, tube(top, std::vector<float>(top.size(), 0.24f), 6, paint.planks), glm::mat4(1.0f));
    return mesh;
}

// Faces +Z, about two units wide. The jaw is a part of its own.
MeshData skull(const glm::vec3& hole)
{
    MeshData mesh;
    mesh.append(ellipsoid({1.0f, 0.92f, 0.95f}, 16, kBone), moved({0.0f, 0.45f, 0.0f}));
    mesh.append(bevelBox({0.62f, 0.34f, 0.5f}, 0.16f, kBone), moved({0.0f, -0.42f, 0.38f}));
    for (const float s : {-1.0f, 1.0f}) {
        mesh.append(ellipsoid({0.34f, 0.36f, 0.22f}, 12, hole), place({0.40f * s, 0.36f, 0.80f}, {0.0f, 22.0f * s, 14.0f * s}));
        mesh.append(ellipsoid({0.30f, 0.2f, 0.3f}, 10, kBone), moved({0.62f * s, -0.08f, 0.56f}));
        mesh.append(ellipsoid({0.42f, 0.13f, 0.2f}, 10, kBone), place({0.42f * s, 0.74f, 0.80f}, {0.0f, 18.0f * s, 16.0f * s}));
    }
    mesh.append(prism({{-0.16f, -0.12f}, {0.16f, -0.12f}, {0.0f, 0.2f}}, 0.2f, hole), moved({0.0f, -0.05f, 0.92f}));
    for (int i = 0; i < 4; ++i)
        mesh.append(bevelBox({0.12f, 0.16f, 0.08f}, 0.04f, kBone), moved({-0.42f + 0.28f * static_cast<float>(i), -0.80f, 0.84f}));
    return mesh;
}

MeshData skullJaw() // turns around x at its origin
{
    MeshData mesh;
    mesh.append(bevelBox({0.6f, 0.17f, 0.5f}, 0.1f, kBone), moved({0.0f, -0.22f, 0.45f}));
    appendPair(mesh, bevelBox({0.12f, 0.3f, 0.16f}, 0.06f, kBone), moved({0.56f, 0.02f, 0.05f}));
    for (int i = 0; i < 4; ++i)
        mesh.append(bevelBox({0.11f, 0.15f, 0.08f}, 0.04f, kBone), moved({-0.4f + 0.267f * static_cast<float>(i), 0.02f, 0.86f}));
    return mesh;
}

// A sheet of cloth with a little thickness along n, which is the way that u cross v points.
template <typename PointFn, typename ColorFn>
void addCloth(MeshData& mesh, int columns, int rows, const glm::vec3& n, const PointFn& at, const ColorFn& colorOf)
{
    const auto corner = [&](int c, int r, float side) {
        return at(static_cast<float>(c) / static_cast<float>(columns), static_cast<float>(r) / static_cast<float>(rows)) + 0.06f * side * n;
    };
    MeshData cloth;
    const auto quad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& color) {
        addPolygon(cloth, {a, b, c}, color);
        addPolygon(cloth, {a, c, d}, color);
    };
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < columns; ++c) {
            const glm::vec3 color = colorOf(c, r);
            quad(corner(c, r, 1.0f), corner(c + 1, r, 1.0f), corner(c + 1, r + 1, 1.0f), corner(c, r + 1, 1.0f), color);
            quad(corner(c, r + 1, -1.0f), corner(c + 1, r + 1, -1.0f), corner(c + 1, r, -1.0f), corner(c, r, -1.0f), color);
        }
        quad(corner(0, r, -1.0f), corner(0, r, 1.0f), corner(0, r + 1, 1.0f), corner(0, r + 1, -1.0f), colorOf(0, r));
        quad(corner(columns, r, 1.0f), corner(columns, r, -1.0f), corner(columns, r + 1, -1.0f), corner(columns, r + 1, 1.0f), colorOf(columns - 1, r));
    }
    for (int c = 0; c < columns; ++c) {
        quad(corner(c, 0, -1.0f), corner(c + 1, 0, -1.0f), corner(c + 1, 0, 1.0f), corner(c, 0, 1.0f), colorOf(c, 0));
        quad(corner(c, rows, 1.0f), corner(c + 1, rows, 1.0f), corner(c + 1, rows, -1.0f), corner(c, rows, -1.0f), colorOf(c, rows - 1));
    }
    creaseNormals(cloth, 50.0f);
    mesh.append(cloth);
}

MeshData barrelMesh(const glm::vec3& wood, const glm::vec3& hoop) // lies along x, radius 1
{
    MeshData up;
    up.append(lathe({{0.0f, -1.25f}, {0.76f, -1.25f}, {0.82f, -1.18f}, {1.0f, -0.4f}, {1.0f, 0.4f}, {0.82f, 1.18f}, {0.76f, 1.25f}, {0.0f, 1.25f}}, 14, wood));
    for (const float y : {-0.85f, -0.32f, 0.32f, 0.85f}) {
        const float r = 1.05f - 0.13f * std::abs(y);
        up.append(lathe({{r - 0.1f, y - 0.12f}, {r + 0.02f, y - 0.12f}, {r + 0.02f, y + 0.12f}, {r - 0.1f, y + 0.12f}}, 14, hoop));
    }
    up.append(cylinder(0.16f, 0.16f, 0.12f, 8, kDarkWood), place({0.0f, 0.0f, 0.93f}, {90.0f, 0.0f, 0.0f}));
    MeshData mesh;
    mesh.append(up, place({}, {0.0f, 0.0f, 90.0f}));
    return mesh;
}

// Somebody of the crew with both arms in the air, 2.4 units tall.
MeshData sailor(const glm::vec3& shirt, const glm::vec3& scarf)
{
    MeshData mesh;
    mesh.append(lathe({{0.42f, 0.0f}, {0.5f, 0.35f}, {0.36f, 1.0f}, {0.0f, 1.12f}}, 10, shirt));
    mesh.append(lathe({{0.51f, 0.38f}, {0.52f, 0.52f}, {0.46f, 0.54f}}, 10, kCream));
    mesh.append(ellipsoid(glm::vec3(0.44f), 10, kSkin), moved({0.0f, 1.42f, 0.0f}));
    mesh.append(lathe({{0.47f, 0.0f}, {0.42f, 0.24f}, {0.0f, 0.42f}}, 10, scarf), place({0.0f, 1.52f, -0.02f}, {-12.0f, 0.0f, 0.0f}));
    mesh.append(ellipsoid({0.14f, 0.1f, 0.14f}, 6, scarf), moved({0.3f, 1.55f, -0.38f}));
    appendPair(mesh, ellipsoid(glm::vec3(0.07f), 6, kBlack), moved({0.16f, 1.45f, 0.4f}));
    appendPair(mesh, tube({{0.36f, 0.85f, 0.0f}, {0.66f, 1.25f, 0.08f}, {0.62f, 1.85f, 0.12f}}, {0.15f, 0.14f, 0.13f}, 6, shirt), glm::mat4(1.0f));
    appendPair(mesh, ellipsoid(glm::vec3(0.17f), 6, kSkin), moved({0.62f, 1.98f, 0.12f}));
    return mesh;
}

const MeshPtr& hullMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m = hullShell({srgb(0x8E2430), kWood, kCrimson, kGold, kPlank});
        // Planks of the deck: dark joints, a little above it.
        for (int i = -3; i <= 3; ++i)
            m.append(box({0.035f, 0.02f, 5.9f}, kDarkWood), moved({1.12f * static_cast<float>(i), 0.02f, 0.0f}));
        for (const float z : {-4.1f, -1.0f, 2.2f, 5.0f})
            m.append(box({3.9f, 0.02f, 0.035f}, kDarkWood), moved({0.0f, 0.025f, z}));
        // Guns that look out of the red band.
        MeshData port;
        port.append(bevelBox({0.2f, 0.62f, 0.62f}, 0.1f, kGold));
        port.append(bevelBox({0.12f, 0.44f, 0.44f}, 0.05f, kBlack), moved({0.12f, 0.0f, 0.0f}));
        port.append(lathe({{0.32f, 0.0f}, {0.3f, 0.8f}, {0.38f, 0.85f}, {0.38f, 1.05f}, {0.2f, 1.08f}, {0.16f, 0.7f}, {0.0f, 0.7f}}, 10, kIron), place({}, {0.0f, 0.0f, -90.0f}));
        port.append(bevelBox({0.1f, 0.6f, 0.64f}, 0.05f, kWood), place({0.55f, 0.95f, 0.0f}, {0.0f, 0.0f, -65.0f}));
        for (const float z : {-4.4f, -1.5f, 1.5f, 4.4f}) {
            const glm::vec3 p = onHull(ribAt(z), 56.0f);
            appendPair(m, port, place(p + glm::vec3(-0.05f, 0.0f, 0.0f), {0.0f, -2.5f * z, -10.0f}));
        }
        // The cabin under the stern: a door, windows with light behind them, and the windows at the very end.
        m.append(bevelBox({0.95f, 1.45f, 0.14f}, 0.1f, kDarkWood), moved({0.0f, 1.45f, -6.0f}));
        m.append(bevelBox({0.75f, 1.25f, 0.14f}, 0.1f, kCrimson), moved({0.0f, 1.35f, -5.9f}));
        m.append(ellipsoid(glm::vec3(0.12f), 6, kGold), moved({0.5f, 1.3f, -5.72f}));
        MeshData window;
        window.append(bevelBox({0.62f, 0.62f, 0.12f}, 0.12f, kGold));
        window.append(glowing(bevelBox({0.46f, 0.46f, 0.1f}, 0.1f, srgb(0xFFE08A)), Glow::Window), moved({0.0f, 0.0f, 0.06f}));
        window.append(box({0.05f, 0.46f, 0.04f}, kGold), moved({0.0f, 0.0f, 0.16f}));
        window.append(box({0.46f, 0.05f, 0.04f}, kGold), moved({0.0f, 0.0f, 0.16f}));
        appendPair(m, window, moved({2.35f, 1.75f, -6.0f}));
        for (int i = -1; i <= 1; ++i)
            m.append(window, place({1.45f * static_cast<float>(i), 3.0f, -11.4f}, {0.0f, 180.0f, 0.0f}));
        m.append(bevelBox({2.5f, 0.2f, 0.25f}, 0.1f, kGold), moved({0.0f, 1.95f, -11.45f}));
        m.append(bevelBox({2.75f, 0.24f, 0.28f}, 0.1f, kGold), moved({0.0f, 4.15f, -11.45f}));
        // A crest with a crown of scrolls on the stern.
        m.append(prism({{-2.7f, 0.0f}, {2.7f, 0.0f}, {2.3f, 0.7f}, {1.1f, 0.8f}, {0.0f, 1.9f}, {-1.1f, 0.8f}, {-2.3f, 0.7f}}, 0.4f, kCrimson), moved({0.0f, 5.45f, -11.35f}));
        m.append(skull(kBlack), place({0.0f, 6.1f, -11.6f}, {0.0f, 180.0f, 0.0f}) * sized(0.6f));
        // Benches with safety bars, as on any fair, on both raised decks.
        const auto bench = [&](float z, float y, float half, float turn) {
            MeshData b;
            b.append(bevelBox({half, 0.18f, 0.55f}, 0.08f, kTeal), moved({0.0f, 0.55f, 0.0f}));
            b.append(bevelBox({half, 0.62f, 0.14f}, 0.08f, kTeal), place({0.0f, 1.15f, -0.55f}, {-8.0f, 0.0f, 0.0f}));
            appendPair(b, bevelBox({0.12f, 0.4f, 0.45f}, 0.05f, kGold), moved({0.86f * half, 0.3f, 0.0f}));
            b.append(tube({{-half, 0.6f, 0.4f}, {-half, 1.2f, 0.8f}, {half, 1.2f, 0.8f}, {half, 0.6f, 0.4f}}, {0.08f, 0.08f, 0.08f, 0.08f}, 6, kGold));
            m.append(b, place({0.0f, y, z}, {0.0f, turn, 0.0f}));
        };
        bench(-9.8f, 4.0f, 2.3f, 0.0f);
        bench(-7.7f, 3.65f, 2.8f, 0.0f);
        bench(8.6f, 2.05f, 1.6f, 180.0f);
        // Carved posts along the raised decks.
        for (const float z : {-10.4f, -9.2f, -8.0f, -6.8f}) {
            const Rib rib = ribAt(z);
            appendPair(m, lathe({{0.1f, 0.0f}, {0.2f, 0.25f}, {0.1f, 0.5f}, {0.16f, 0.72f}, {0.0f, 0.8f}}, 8, kGold), moved({0.94f * rib.half, rib.rail + 0.15f, z}));
        }
        // The mast with its nest, and the yards.
        m.append(tube({{0.0f, -0.5f, kMastZ}, {0.0f, 7.0f, kMastZ}, {0.0f, 14.4f, kMastZ - 0.2f}}, {0.58f, 0.48f, 0.28f}, 10, kWood));
        for (const float y : {1.2f, 3.4f, 9.6f})
            m.append(cylinder(0.62f, 0.62f, 0.4f, 10, kGold), moved({0.0f, y, kMastZ}));
        m.append(lathe({{0.35f, 0.0f}, {1.15f, 0.25f}, {1.35f, 1.35f}, {1.2f, 1.35f}, {1.02f, 0.4f}, {0.0f, 0.4f}}, 12, kDarkWood), moved({0.0f, 10.6f, kMastZ - 0.1f}));
        m.append(lathe({{1.32f, 1.25f}, {1.42f, 1.25f}, {1.42f, 1.5f}, {1.2f, 1.5f}}, 12, kGold), moved({0.0f, 10.6f, kMastZ - 0.1f}));
        m.append(ellipsoid(glm::vec3(0.42f), 10, kGold), moved({0.0f, 14.6f, kMastZ - 0.2f}));
        m.append(tube({{-4.6f, 9.9f, kMastZ + 0.55f}, {0.0f, 10.0f, kMastZ + 0.6f}, {4.6f, 9.9f, kMastZ + 0.55f}}, {0.13f, 0.26f, 0.13f}, 8, kDarkWood));
        // Rope ladders up to the yardarms, in front of the boom.
        const std::array<glm::vec3, 2> foot{{{3.25f, 3.0f, 6.42f}, {3.75f, 3.0f, 6.38f}}}, head{{{3.45f, 9.85f, 6.6f}, {4.2f, 9.85f, 6.6f}}};
        for (size_t i = 0; i < 2; ++i)
            appendPair(m, tube({foot[i], head[i]}, {0.055f, 0.045f}, 5, kDarkWood), glm::mat4(1.0f));
        for (int i = 1; i < 10; ++i) {
            const float t = 0.1f * static_cast<float>(i);
            appendPair(m, tube({glm::mix(foot[0], head[0], t), glm::mix(foot[1], head[1], t)}, {0.045f, 0.045f}, 4, kPlank), glm::mat4(1.0f));
        }
        // The bowsprit over the figurehead.
        m.append(tube({{0.0f, 3.9f, 9.6f}, {0.0f, 6.2f, 13.6f}, {0.0f, 7.9f, 16.6f}}, {0.42f, 0.3f, 0.16f}, 8, kWood));
        m.append(tube({{0.0f, 7.8f, 16.4f}, {0.0f, 13.6f, kMastZ}}, {0.05f, 0.05f}, 4, kDarkWood));
        m.append(tube({{0.0f, 4.2f, -10.9f}, {0.0f, 10.2f, -11.3f}}, {0.2f, 0.12f}, 8, kWood)); // the flagstaff
        m.append(skull(kBlack), place({0.0f, 2.2f, 12.1f}, {8.0f, 0.0f, 0.0f}) * sized(1.95f));
        m.append(lathe({{1.02f, 0.0f}, {1.12f, 0.12f}, {1.06f, 0.42f}, {0.98f, 0.42f}}, 14, kCrimson), place({0.0f, 3.35f, 11.9f}, {-14.0f, 0.0f, 0.0f}) * sized(1.92f)); // its scarf
        for (int i = 0; i < 5; ++i) // golden spikes behind the skull: from far away it looks like a sun
            m.append(lathe({{0.36f, 0.0f}, {0.2f, 1.0f}, {0.0f, 1.9f}}, 8, kGold), place({0.0f, 3.4f, 11.2f}, {0.0f, 0.0f, 50.0f * static_cast<float>(i - 2)}) * moved({0.0f, 1.9f, 0.0f}));
        // The rudder.
        m.append(bevelBox({0.16f, 2.2f, 0.75f}, 0.1f, kDarkWood), place({0.0f, -0.2f, -11.7f}, {-14.0f, 0.0f, 0.0f}));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& figureJawMesh()
{
    static const MeshPtr mesh = keep(skullJaw());
    return mesh;
}

float sailBelly(float x, float y, float half, float foot, float head) // how far the wind blows a square sail out
{
    const float u = glm::clamp(x / half, -1.0f, 1.0f), v = glm::clamp((y - foot) / (head - foot), 0.0f, 1.0f);
    return 2.3f * (1.0f - 0.75f * u * u) * std::sin(kPi * (0.12f + 0.78f * v));
}

// Hangs from the yard at y = 0; scaled down towards it, it is furled.
constexpr float kSailHead = 9.85f;
const MeshPtr& mainSailMesh()
{
    static const MeshPtr mesh = [] {
        constexpr float kFoot = -5.6f;
        MeshData m;
        const auto half = [](float y) { return 4.2f - 0.06f * y; };
        addCloth(m, 14, 10, {0.0f, 0.0f, 1.0f}, [&](float u, float v) {
            const float y = kFoot * (1.0f - v) + 0.5f * std::sin(kPi * u) * (1.0f - v);
            const float x = (2.0f * u - 1.0f) * half(y);
            return glm::vec3(x, y, sailBelly(x, y, half(y), kFoot, 0.0f));
        }, [](int c, int) { return (c / 2) % 2 == 0 ? kCream : kCrimson; });
        // Skull and bones, painted on both sides: flat shapes that follow the cloth.
        for (const float side : {-1.0f, 1.0f}) {
            MeshData sign;
            const auto put = [&](const glm::vec3& radii, const glm::vec3& at, float turn, const glm::vec3& color, float layer) {
                sign.append(ellipsoid(radii, 14, color), moved(at + glm::vec3(0.0f, 0.0f, side * layer)) * turned(turn, {0.0f, 0.0f, 1.0f}));
            };
            for (const float s : {-1.0f, 1.0f}) {
                put({2.1f, 0.24f, 0.12f}, {0.0f, -3.5f, 0.0f}, 0.5f * s, kBlack, 0.04f);
                for (const float e : {-1.0f, 1.0f})
                    put({0.36f, 0.36f, 0.12f}, {2.0f * e * std::cos(0.5f), -3.5f + 2.0f * e * s * std::sin(0.5f), 0.0f}, 0.0f, kBlack, 0.04f);
            }
            put({1.35f, 1.2f, 0.14f}, {0.0f, -2.35f, 0.0f}, 0.0f, kBlack, 0.06f);
            put({0.8f, 0.6f, 0.14f}, {0.0f, -3.4f, 0.0f}, 0.0f, kBlack, 0.06f);
            put({0.36f, 0.4f, 0.12f}, {-0.48f, -2.45f, 0.0f}, 0.3f, kCream, 0.16f);
            put({0.36f, 0.4f, 0.12f}, {0.48f, -2.45f, 0.0f}, -0.3f, kCream, 0.16f);
            put({0.15f, 0.2f, 0.12f}, {0.0f, -2.95f, 0.0f}, 0.0f, kCream, 0.16f);
            for (int i = -1; i <= 1; ++i)
                put({0.07f, 0.26f, 0.12f}, {0.28f * static_cast<float>(i), -3.62f, 0.0f}, 0.0f, kCream, 0.16f);
            for (Vertex& v : sign.vertices)
                v.position.z += sailBelly(v.position.x, v.position.y, half(v.position.y), kFoot, 0.0f);
            m.append(sign);
        }
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& jibMesh() // from the bowsprit to the mast
{
    static const MeshPtr mesh = [] {
        MeshData m;
        addCloth(m, 6, 8, {-1.0f, 0.0f, 0.0f}, [](float u, float v) {
            const glm::vec3 tack(0.0f, 7.0f, 15.2f), head(0.0f, 13.2f, kMastZ + 0.8f), clew(0.0f, 5.2f, kMastZ + 1.8f);
            const glm::vec3 front = glm::mix(tack, head, 0.98f * v), back = glm::mix(clew, head, 0.98f * v);
            const float width = 1.0f - v;
            return glm::mix(back, front, u) + glm::vec3(-1.5f * width * std::sin(kPi * u), -0.35f * std::sin(kPi * u) * width, 0.02f * u);
        }, [](int, int r) { return r % 2 == 0 ? kCream : kCrimson; });
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& flagMesh() // black, blows along -z from the staff
{
    static const MeshPtr mesh = [] {
        MeshData m;
        const auto wave = [](float z) { return 0.32f * std::sin(1.5f * z); };
        addCloth(m, 10, 4, {1.0f, 0.0f, 0.0f}, [&](float u, float v) {
            const float z = -4.6f * u;
            return glm::vec3(wave(z) * u, (v - 0.5f) * (2.9f - 0.5f * u), z);
        }, [](int, int) { return kBlack; });
        for (const float side : {-1.0f, 1.0f}) {
            MeshData sign;
            sign.append(ellipsoid({0.1f, 0.62f, 0.62f}, 12, kBone), moved({0.05f * side, 0.18f, -2.1f}));
            sign.append(ellipsoid({0.1f, 0.3f, 0.38f}, 10, kBone), moved({0.05f * side, -0.4f, -2.1f}));
            for (const float s : {-1.0f, 1.0f})
                sign.append(ellipsoid({0.1f, 0.18f, 0.17f}, 8, kBlack), moved({0.12f * side, 0.12f, -2.1f + 0.25f * s}));
            for (Vertex& v : sign.vertices)
                v.position.x += wave(v.position.z) * v.position.z / -4.6f;
            m.append(sign);
        }
        return keep(std::move(m));
    }();
    return mesh;
}

glm::mat4 foldedOars(bool folded) { return folded ? sized({0.35f, 0.6f, 1.0f}) : glm::mat4(1.0f); } // drawn in for the flight

const MeshPtr& oarsMesh() // of the side +x; they turn around z at the ports
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (const float z : {-3.0f, 0.0f, 3.0f}) {
            m.append(tube({{-0.4f, 0.1f, z}, {2.9f, -1.6f, z}}, {0.11f, 0.11f}, 6, kPlank));
            m.append(bevelBox({0.85f, 0.09f, 0.36f}, 0.07f, kTeal), place({3.4f, -1.88f, z}, {0.0f, 0.0f, -27.0f}));
        }
        return keep(std::move(m));
    }();
    return mesh;
}

constexpr float kBoomLength = 9.0f;
const MeshPtr& boomMesh() // reaches along -z from the mast
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(cylinder(0.8f, 0.8f, 0.9f, 12, kIron), moved({0.0f, -0.45f, 0.0f}));
        m.append(tube({{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -kBoomLength}}, {0.34f, 0.28f}, 8, kWood));
        std::vector<glm::vec3> roll;
        std::vector<float> radii;
        for (int i = 0; i <= 8; ++i) {
            roll.emplace_back(0.0f, 0.42f, -1.1f - 0.88f * static_cast<float>(i));
            radii.push_back(i % 8 == 0 ? 0.3f : i % 2 ? 0.52f : 0.42f);
        }
        m.append(tube(roll, radii, 8, kCream));
        for (int i = 0; i < 4; ++i)
            m.append(cylinder(0.56f, 0.56f, 0.24f, 8, kCrimson), place({0.0f, 0.3f, -2.0f - 1.75f * static_cast<float>(i)}, {90.0f, 0.0f, 0.0f}));
        m.append(ellipsoid(glm::vec3(0.48f), 10, kGold), moved({0.0f, 0.0f, -kBoomLength - 0.1f}));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& crewMesh(bool stern)
{
    static const auto make = [](std::initializer_list<glm::vec3> places, float turn) {
        MeshData m;
        int i = turn > 0.0f ? 1 : 0;
        for (const glm::vec3& p : places) {
            const std::array<glm::vec3, 4> shirts{{srgb(0x2D7DD2), srgb(0xF25F5C), srgb(0x43B05C), srgb(0xF4A12E)}}, scarfs{{kCrimson, kCream, srgb(0xF4C52E), kTeal}};
            m.append(sailor(shirts[static_cast<size_t>(i % 4)], scarfs[static_cast<size_t>((i + 1) % 4)]), place(p, {0.0f, turn, 0.0f}));
            ++i;
        }
        return keep(std::move(m));
    };
    static const MeshPtr aft = make({{-1.5f, 4.7f, -9.8f}, {0.1f, 4.7f, -9.8f}, {1.6f, 4.7f, -9.8f}, {-1.9f, 4.35f, -7.7f}, {0.0f, 4.35f, -7.7f}, {1.9f, 4.35f, -7.7f}}, 0.0f);
    static const MeshPtr fore = make({{-0.85f, 2.75f, 8.6f}, {0.85f, 2.75f, 8.6f}}, 180.0f);
    return stern ? aft : fore;
}

const MeshPtr& armsMesh() // origin at the axle; what the ship hangs on
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (const float z : {-6.5f, 6.5f}) {
            constexpr int kParts = 8;
            const glm::vec3 from(4.75f, -1.0f, 0.12f * z), to(4.62f, -kArm + 1.35f, z);
            for (int i = 0; i < kParts; ++i) {
                const float a = static_cast<float>(i) / kParts, b = static_cast<float>(i + 1) / kParts;
                appendPair(m, tube({glm::mix(from, to, a), glm::mix(from, to, b)}, {0.38f, 0.38f}, 8, i % 2 ? kCrimson : kCream), glm::mat4(1.0f));
            }
            appendPair(m, bevelBox({0.4f, 0.75f, 0.75f}, 0.15f, kGold), moved(to));
        }
        for (const float y : {-6.2f, -11.4f}) {
            const float z = 6.5f * (0.12f + 0.88f * (-1.0f - y) / (kArm - 2.35f));
            appendPair(m, tube({{4.7f, y, -z}, {4.7f, y, z}}, {0.2f, 0.2f}, 6, kGold), glm::mat4(1.0f));
        }
        m.append(cylinder(0.85f, 0.85f, 2.0f * kSide + 1.6f, 14, kIron), place({kSide + 0.8f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}));
        // A drum on each arm with a star of gold.
        MeshData drum;
        drum.append(lathe({{0.0f, -0.55f}, {1.9f, -0.55f}, {2.1f, -0.35f}, {2.1f, 0.35f}, {1.9f, 0.55f}, {0.0f, 0.55f}}, 18, kCrimson));
        drum.append(lathe({{1.3f, 0.5f}, {1.7f, 0.5f}, {1.7f, 0.72f}, {1.3f, 0.72f}}, 18, kGold));
        appendPair(m, drum, place({4.75f, 0.0f, 0.0f}, {0.0f, 0.0f, -90.0f}));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& shipLightsMesh() // everything on the ship that shines
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (int i = 0; i <= 16; ++i) { // a chain of lamps along the rails
            const Rib rib = ribAt(-10.6f + 1.3f * static_cast<float>(i));
            appendPair(m, ellipsoid(glm::vec3(0.21f), 6, kBulb), moved({1.02f * rib.half + 0.12f, rib.rail - 0.3f, rib.z}));
        }
        appendPair(m, lathe({{0.0f, -0.55f}, {0.42f, -0.45f}, {0.55f, 0.2f}, {0.35f, 0.6f}, {0.0f, 0.7f}}, 8, srgb(0xFFC02E)), moved({2.3f, 7.4f, -11.0f})); // stern lanterns
        appendPair(m, ellipsoid({0.34f, 0.3f, 0.2f}, 8, srgb(0xFF4A1E)), moved({0.78f, 2.95f, 13.72f})); // eyes of the figurehead
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& stayMesh() // the rope that the lamps hang on
{
    static const MeshPtr mesh = keep(tube({{0.0f, 14.2f, kMastZ}, {0.0f, 9.7f, -10.8f}}, {0.05f, 0.05f}, 4, kDarkWood));
    return mesh;
}

const MeshPtr& stringLightsMesh() // from the mast to the stern
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (int i = 1; i < 11; ++i) {
            const float t = static_cast<float>(i) / 11.0f, sag = 1.6f * std::sin(kPi * t);
            m.append(ellipsoid(glm::vec3(0.22f), 6, i % 2 ? kBulb : srgb(0xFF6A3C)), moved(glm::mix(glm::vec3(0.0f, 14.2f, kMastZ), glm::vec3(0.0f, 9.7f, -10.8f), t) - glm::vec3(0.0f, sag, 0.0f)));
        }
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& lanternFramesMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        MeshData one;
        one.append(lathe({{0.62f, 0.55f}, {0.4f, 0.85f}, {0.12f, 1.05f}, {0.0f, 1.3f}}, 8, kIron));
        one.append(cylinder(0.45f, 0.6f, 0.25f, 8, kIron), moved({0.0f, -0.75f, 0.0f}));
        for (int i = 0; i < 4; ++i)
            one.append(tube({{0.45f, -0.5f, 0.0f}, {0.58f, 0.2f, 0.0f}, {0.42f, 0.62f, 0.0f}}, {0.06f, 0.06f, 0.06f}, 4, kIron), turned(0.5f * kPi * static_cast<float>(i) + 0.4f, kUp));
        one.append(tube({{0.0f, -0.7f, 0.0f}, {-0.1f, -2.1f, 0.0f}}, {0.12f, 0.14f}, 6, kGold));
        appendPair(m, one, moved({2.3f, 7.4f, -11.0f}));
        return keep(std::move(m));
    }();
    return mesh;
}

glm::vec3 legAt(float side, float t) { return {side * glm::mix(13.4f, 0.75f, t), glm::mix(1.4f, kPivot - 0.6f, t), glm::mix(kSide + 2.4f, kSide, t)}; }

// One of the two A-frames; +Z is outside.
const MeshPtr& frameMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        const glm::vec3 stone = srgb(0x7D7F99);
        for (const float s : {-1.0f, 1.0f}) {
            constexpr int kParts = 10;
            for (int i = 0; i < kParts; ++i)
                m.append(tube({legAt(s, static_cast<float>(i) / kParts), legAt(s, static_cast<float>(i + 1) / kParts)}, {0.95f - 0.03f * static_cast<float>(i), 0.92f - 0.03f * static_cast<float>(i)}, 10,
                              i % 2 ? kCream : kCrimson));
            const glm::vec3 foot = legAt(s, 0.0f);
            m.append(lathe({{2.3f, -19.0f}, {2.3f, -0.4f}, {2.7f, -0.2f}, {2.7f, 1.0f}, {2.2f, 1.4f}, {0.0f, 1.4f}}, 14, stone), moved({foot.x, 0.0f, foot.z}));
            m.append(lathe({{1.7f, 0.0f}, {1.7f, 0.5f}, {1.2f, 0.9f}, {0.8f, 0.9f}}, 12, kGold), moved({foot.x, 1.3f, foot.z}));
        }
        // Braces: far enough out for the ship to pass.
        for (const float t : {0.6f, 0.72f})
            m.append(tube({legAt(-1.0f, t), legAt(1.0f, t)}, {0.34f, 0.34f}, 8, kGold));
        for (const float s : {-1.0f, 1.0f})
            m.append(tube({legAt(s, 0.6f), glm::vec3(0.0f, legAt(1.0f, 0.72f).y, legAt(1.0f, 0.72f).z)}, {0.24f, 0.24f}, 6, kGold));
        // The bearing.
        m.append(lathe({{0.0f, -0.9f}, {2.0f, -0.9f}, {2.3f, -0.6f}, {2.3f, 0.6f}, {2.0f, 0.9f}, {0.0f, 0.9f}}, 18, kIron), place({0.0f, kPivot, kSide + 0.1f}, {90.0f, 0.0f, 0.0f}));
        std::vector<glm::vec2> star; // a compass rose on its lid
        for (int i = 0; i < 16; ++i) {
            const float a = kPi * static_cast<float>(i) / 8.0f, radius = i % 2 ? 0.62f : i % 4 ? 1.15f : 1.75f;
            star.emplace_back(radius * std::cos(a), radius * std::sin(a));
        }
        m.append(prism(star, 0.5f, kGold), moved({0.0f, kPivot, kSide + 1.0f}));
        m.append(ellipsoid({0.5f, 0.5f, 0.3f}, 10, kCrimson), moved({0.0f, kPivot, kSide + 1.25f}));
        return keep(std::move(m));
    }();
    return mesh;
}

// Only on the side of the railway, or it would hide the ship from the side where the game is watched.
const MeshPtr& pierMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        // The pier where the guests get on, on piles, with a fence and a way down.
        const float pierZ = kSide + 5.4f;
        m.append(bevelBox({12.6f, 0.32f, 2.6f}, 0.12f, kPlank), moved({0.0f, 3.2f, pierZ}));
        for (int i = -10; i <= 10; ++i)
            m.append(box({0.04f, 0.02f, 2.5f}, kDarkWood), moved({1.18f * static_cast<float>(i), 3.53f, pierZ}));
        m.append(bevelBox({12.8f, 0.42f, 0.18f}, 0.08f, kCrimson), moved({0.0f, 3.1f, pierZ + 2.65f}));
        for (int i = -3; i <= 3; ++i) {
            const float x = 3.95f * static_cast<float>(i);
            m.append(tube({{x, -19.0f, pierZ + 1.9f}, {x, 3.1f, pierZ + 1.9f}}, {0.42f, 0.36f}, 7, kDarkWood));
            m.append(lathe({{0.2f, 0.0f}, {0.2f, 1.5f}, {0.32f, 1.6f}, {0.0f, 1.95f}}, 8, kGold), moved({x, 3.5f, pierZ + 2.3f}));
            if (i < 3) {
                std::vector<glm::vec3> rope;
                for (int k = 0; k <= 6; ++k)
                    rope.emplace_back(x + 0.658f * static_cast<float>(k), 4.85f - 0.55f * std::sin(kPi * static_cast<float>(k) / 6.0f), pierZ + 2.3f);
                m.append(tube(rope, std::vector<float>(rope.size(), 0.1f), 5, kCream));
            }
        }
        // Two round towers with pointed roofs, as wide as a ticket booth.
        for (const float s : {-1.0f, 1.0f}) {
            const glm::mat4 at = moved({s * 10.6f, 3.4f, pierZ + 0.1f});
            m.append(lathe({{1.75f, 0.0f}, {1.65f, 0.4f}, {1.55f, 3.9f}, {1.95f, 4.4f}, {1.95f, 5.0f}, {0.0f, 5.0f}}, 14, s < 0.0f ? kTeal : srgb(0xF0862B)), at);
            m.append(lathe({{2.35f, 5.0f}, {1.45f, 6.4f}, {0.7f, 7.9f}, {0.12f, 9.4f}, {0.0f, 9.5f}}, 14, kCrimson), at);
            m.append(lathe({{2.2f, 4.85f}, {2.48f, 4.85f}, {2.48f, 5.2f}, {2.2f, 5.2f}}, 14, kGold), at);
            m.append(ellipsoid(glm::vec3(0.34f), 8, kGold), at * moved({0.0f, 9.6f, 0.0f}));
            for (int i = 0; i < 7; ++i) // battlements
                m.append(bevelBox({0.3f, 0.35f, 0.18f}, 0.06f, kCream), at * turned(kPi * static_cast<float>(i) / 3.5f, kUp) * moved({0.0f, 4.35f, 1.98f}));
            MeshData arch;
            arch.append(prism({{-0.75f, 0.0f}, {0.75f, 0.0f}, {0.75f, 1.6f}, {0.5f, 2.2f}, {0.0f, 2.5f}, {-0.5f, 2.2f}, {-0.75f, 1.6f}}, 0.3f, kGold));
            arch.append(glowing(prism({{-0.52f, 0.15f}, {0.52f, 0.15f}, {0.52f, 1.5f}, {0.34f, 1.95f}, {0.0f, 2.15f}, {-0.34f, 1.95f}, {-0.52f, 1.5f}}, 0.36f, srgb(0xFFDF86)), Glow::Window));
            m.append(arch, at * moved({0.0f, 0.4f, 1.55f}));
            arch = {};
            arch.append(glowing(ellipsoid({0.42f, 0.42f, 0.12f}, 10, srgb(0xFFDF86)), Glow::Window));
            for (const float a : {-1.1f, 1.1f})
                m.append(arch, at * turned(a, kUp) * moved({0.0f, 2.7f, 1.62f}));
        }
        return keep(std::move(m));
    }();
    return mesh;
}

// The sign over an A-frame: a skull between two sabres on a round shield, on both sides.
const MeshPtr& signMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        const auto disc = [&](float radius, float thick, const glm::vec3& color, float z) {
            m.append(lathe({{0.0f, -thick}, {radius - 0.12f, -thick}, {radius, -thick + 0.12f}, {radius, thick - 0.12f}, {radius - 0.12f, thick}, {0.0f, thick}}, 28, color), place({0.0f, 0.0f, z}, {90.0f, 0.0f, 0.0f}));
        };
        disc(3.5f, 0.4f, kGold, 0.0f);
        disc(3.0f, 0.5f, srgb(0x1C6E8C), 0.0f);
        disc(2.3f, 0.56f, srgb(0x2A93A8), 0.0f);
        MeshData face;
        for (const float s : {-1.0f, 1.0f}) {
            MeshData sabre;
            sabre.append(prism({{-0.32f, 0.0f}, {0.3f, 0.0f}, {0.42f, 2.4f}, {0.75f, 4.3f}, {1.35f, 5.6f}, {0.35f, 4.7f}, {-0.2f, 2.6f}}, 0.22f, srgb(0xE4EDF5)));
            sabre.append(bevelBox({0.75f, 0.17f, 0.3f}, 0.08f, kGold), moved({0.0f, -0.1f, 0.0f}));
            sabre.append(tube({{0.0f, -0.1f, 0.0f}, {0.0f, -1.3f, 0.0f}}, {0.2f, 0.2f}, 6, kDarkWood));
            sabre.append(ellipsoid(glm::vec3(0.3f), 8, kGold), moved({0.0f, -1.45f, 0.0f}));
            MeshData placed;
            placed.append(sabre, place({1.9f, -1.9f, 0.62f}, {0.0f, 0.0f, 48.0f}) * sized({-1.0f, 1.0f, 1.0f}));
            for (size_t i = 0; i + 2 < placed.indices.size(); i += 3)
                std::swap(placed.indices[i + 1], placed.indices[i + 2]);
            face.append(s > 0.0f ? placed : mirroredX(placed), moved({0.0f, 0.0f, 0.12f * s}));
        }
        face.append(skull(kBlack), moved({0.0f, 0.25f, 0.6f}) * sized(1.45f));
        face.append(skullJaw(), moved({0.0f, -0.65f, 0.6f}) * sized(1.45f));
        // A captain's hat on top of it.
        face.append(prism({{-2.3f, 0.0f}, {0.0f, -0.35f}, {2.3f, 0.0f}, {1.5f, 1.25f}, {0.0f, 1.9f}, {-1.5f, 1.25f}}, 1.0f, kBlack), moved({0.0f, 1.75f, 0.75f}));
        face.append(tube({{-2.3f, 1.8f, 1.35f}, {0.0f, 1.45f, 1.45f}, {2.3f, 1.8f, 1.35f}}, {0.14f, 0.16f, 0.14f}, 6, kGold));
        m.append(face);
        m.append(face, turned(kPi, kUp));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& bulbsMesh(int half) // on the A-frame and its sign; every second one belongs to the other half
{
    static const auto make = [](int which) {
        MeshData m;
        for (const float s : {-1.0f, 1.0f}) {
            for (int i = 0; i < 18; ++i) {
                if (i % 2 == which)
                    m.append(ellipsoid(glm::vec3(0.3f), 6, kBulb), moved(legAt(s, 0.05f + 0.052f * static_cast<float>(i)) + glm::vec3(0.25f * s, 0.1f, 0.95f)));
            }
        }
        for (int i = 0; i < 22; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / 22.0f;
            if (i % 2 == which)
                m.append(ellipsoid(glm::vec3(0.27f), 6, i % 4 < 2 ? kBulb : srgb(0xFF6A3C)), moved({3.25f * std::cos(a), kPivot + 4.9f + 3.25f * std::sin(a), kSide + 0.95f}));
        }
        return keep(std::move(m));
    };
    static const std::array<MeshPtr, 2> meshes{make(0), make(1)};
    return meshes[static_cast<size_t>(half)];
}

// The captain, whom the player moves. Back towards the camera, 3 units tall without his hat.
const MeshPtr& captainMesh()
{
    static const MeshPtr mesh = [] {
        const glm::vec3 coat = srgb(0x2456C8), beard = srgb(0xE8621E);
        MeshData m;
        appendPair(m, bevelBox({0.27f, 0.36f, 0.4f}, 0.1f, kBlack), moved({0.38f, 0.36f, 0.06f}));
        m.append(lathe({{1.02f, 0.45f}, {0.95f, 0.75f}, {0.72f, 1.35f}, {0.78f, 1.9f}, {0.5f, 2.2f}, {0.0f, 2.28f}}, 14, coat));
        m.append(lathe({{0.98f, 0.42f}, {1.08f, 0.42f}, {1.05f, 0.62f}, {0.98f, 0.62f}}, 14, kGold));
        m.append(lathe({{0.76f, 1.2f}, {0.82f, 1.22f}, {0.80f, 1.46f}, {0.72f, 1.46f}}, 14, kDarkWood));
        m.append(bevelBox({0.2f, 0.17f, 0.1f}, 0.05f, kGold), moved({0.0f, 1.34f, 0.8f}));
        m.append(box({0.04f, 0.42f, 0.06f}, kGold), moved({0.0f, 0.9f, -0.93f})); // the slit of the coat
        appendPair(m, lathe({{0.36f, 0.0f}, {0.4f, 0.12f}, {0.2f, 0.3f}, {0.0f, 0.32f}}, 10, kGold), moved({0.78f, 1.88f, 0.0f}));
        m.append(ellipsoid({0.62f, 0.62f, 0.6f}, 14, kSkin), moved({0.0f, 2.62f, 0.05f}));
        m.append(ellipsoid({0.6f, 0.62f, 0.42f}, 12, beard), moved({0.0f, 2.2f, 0.42f}));
        m.append(ellipsoid({0.64f, 0.52f, 0.5f}, 12, beard), moved({0.0f, 2.62f, -0.16f}));
        m.append(ellipsoid(glm::vec3(0.17f), 8, srgb(0xE8855A)), moved({0.0f, 2.66f, 0.66f}));
        m.append(tube({{-0.76f, 1.9f, 0.0f}, {-1.15f, 1.5f, 0.1f}, {-1.05f, 1.15f, 0.45f}}, {0.26f, 0.24f, 0.2f}, 8, coat));
        m.append(lathe({{0.12f, 0.0f}, {0.24f, 0.1f}, {0.24f, 0.25f}, {0.0f, 0.3f}}, 8, kGold), moved({-1.03f, 0.98f, 0.5f}));
        m.append(tube({{-1.03f, 1.0f, 0.5f}, {-1.03f, 0.7f, 0.55f}, {-0.98f, 0.6f, 0.8f}, {-0.95f, 0.78f, 0.98f}}, {0.09f, 0.09f, 0.08f, 0.04f}, 6, srgb(0xE4EDF5))); // his hook
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& hatMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(prism({{-1.35f, 0.0f}, {0.0f, -0.25f}, {1.35f, 0.0f}, {1.05f, 0.72f}, {0.45f, 0.95f}, {-0.45f, 0.95f}, {-1.05f, 0.72f}}, 0.42f, kBlack), place({0.0f, 0.05f, -0.42f}, {-14.0f, 0.0f, 0.0f}));
        m.append(prism({{-1.35f, 0.0f}, {0.0f, -0.25f}, {1.35f, 0.0f}, {1.05f, 0.62f}, {-1.05f, 0.62f}}, 0.36f, kBlack), place({0.0f, 0.05f, 0.46f}, {14.0f, 0.0f, 0.0f}));
        m.append(ellipsoid({0.7f, 0.5f, 0.6f}, 12, kBlack), moved({0.0f, 0.2f, 0.0f}));
        m.append(tube({{-1.35f, 0.02f, -0.6f}, {0.0f, -0.22f, -0.68f}, {1.35f, 0.02f, -0.6f}}, {0.09f, 0.11f, 0.09f}, 6, kGold));
        m.append(skull(kBlack), place({0.0f, 0.42f, -0.55f}, {0.0f, 180.0f, 0.0f}) * sized(0.3f));
        m.append(tube({{0.5f, 0.55f, 0.0f}, {1.1f, 1.5f, -0.1f}, {1.75f, 1.75f, -0.3f}, {2.1f, 1.35f, -0.4f}}, {0.12f, 0.3f, 0.26f, 0.0f}, 8, kCrimson)); // a feather
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& sabreArmMesh() // from the shoulder along +z
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(tube({{0.0f, 0.0f, 0.0f}, {0.0f, -0.05f, 0.95f}}, {0.27f, 0.22f}, 8, srgb(0x2456C8)));
        m.append(cylinder(0.27f, 0.27f, 0.2f, 8, kGold), place({0.0f, -0.05f, 0.82f}, {90.0f, 0.0f, 0.0f}));
        m.append(ellipsoid(glm::vec3(0.25f), 8, kSkin), moved({0.0f, -0.05f, 1.14f}));
        MeshData blade;
        blade.append(prism({{-0.3f, 0.0f}, {0.3f, 0.0f}, {0.42f, 1.6f}, {0.78f, 2.9f}, {0.15f, 2.6f}, {-0.3f, 1.5f}}, 0.16f, srgb(0xEAF3FA)));
        blade.append(bevelBox({0.55f, 0.12f, 0.26f}, 0.06f, kGold), moved({0.0f, -0.05f, 0.0f}));
        m.append(blade, place({0.0f, 0.12f, 1.2f}, {62.0f, 0.0f, 0.0f}));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& deckBarrelMesh()
{
    static const MeshPtr mesh = keep(barrelMesh(srgb(0xE0852F), kIron));
    return mesh;
}

const MeshPtr& kegMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m = barrelMesh(srgb(0xE8281E), kGold);
        m.append(skull(kBlack), moved({0.0f, 0.0f, 0.75f}) * sized(0.42f));
        m.append(tube({{0.6f, 0.62f, 0.72f}, {0.62f, 0.72f, 1.1f}, {0.5f, 0.95f, 1.3f}}, {0.09f, 0.08f, 0.07f}, 5, kCream));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& ballMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(ellipsoid(glm::vec3(1.0f), 16, kBlack));
        m.append(cylinder(0.34f, 0.34f, 0.35f, 8, kIron), moved({0.0f, 0.86f, 0.0f}));
        m.append(tube({{0.0f, 1.15f, 0.0f}, {0.15f, 1.5f, 0.0f}, {0.45f, 1.65f, 0.0f}}, {0.09f, 0.08f, 0.07f}, 5, kCream));
        m.append(skull(kBlack), moved({0.0f, 0.0f, 0.72f}) * sized(0.45f));
        m.append(skull(kBlack), turned(kPi, kUp) * moved({0.0f, 0.0f, 0.72f}) * sized(0.45f));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& enemyMesh() // the navy of the ink: a black gunboat that shows its side
{
    static const MeshPtr mesh = [] {
        const glm::vec3 violet = srgb(0x8E35D6), ink = srgb(0x35245A), rag = srgb(0x5B3A94);
        MeshData m = hullShell({srgb(0x241938), ink, violet, srgb(0xB9F24A), srgb(0x6A5590)});
        m.append(tube({{0.0f, 0.0f, 0.0f}, {0.0f, 14.0f, -0.6f}}, {0.5f, 0.24f}, 8, ink));
        addCloth(m, 6, 6, {-1.0f, 0.0f, 0.0f}, [](float u, float v) {
            const float ragged = v < 0.05f ? 0.8f * std::sin(13.0f * u) : 0.0f;
            return glm::vec3(1.4f * std::sin(kPi * u) * (1.0f - 0.5f * v), 4.0f + ragged + 8.6f * v, glm::mix(-5.2f + 2.4f * v, 5.2f - 2.2f * v, u));
        }, [&](int, int r) { return r % 2 ? violet : rag; });
        for (const float s : {-1.0f, 1.0f}) { // one angry eye on each side of the sail
            m.append(ellipsoid({0.25f, 1.5f, 1.5f}, 14, srgb(0xB9F24A)), moved({1.15f + 0.45f * s, 8.0f, 0.0f}));
            m.append(ellipsoid({0.25f, 1.1f, 0.38f}, 10, kBlack), moved({1.15f + 0.62f * s, 7.8f, 0.0f}));
            m.append(bevelBox({0.2f, 0.32f, 1.7f}, 0.1f, kBlack), place({1.15f + 0.68f * s, 9.1f, 0.0f}, {14.0f, 0.0f, 0.0f}));
        }
        const MeshData gun = lathe({{0.95f, 0.0f}, {0.85f, 2.6f}, {1.1f, 2.7f}, {1.1f, 3.3f}, {0.7f, 3.35f}, {0.6f, 2.4f}, {0.0f, 2.4f}}, 12, kIron);
        appendPair(m, gun, place({3.4f, 1.8f, 0.0f}, {0.0f, 0.0f, -72.0f}));
        for (const float z : {-7.5f, 8.0f})
            m.append(lathe({{0.7f, 0.0f}, {0.4f, 1.6f}, {0.0f, 3.0f}}, 6, srgb(0xB9F24A)), moved({0.0f, z < 0.0f ? 3.6f : 2.0f, z}));
        return keep(std::move(m));
    }();
    return mesh;
}

MeshData sharkFin() { return prism({{-1.9f, -0.5f}, {1.6f, -0.5f}, {0.6f, 1.0f}, {-0.6f, 2.3f}, {-1.5f, 2.7f}, {-1.1f, 1.2f}}, 0.45f, srgb(0x4F74A8)); }

const MeshPtr& finMesh() // swims along +z
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(sharkFin(), turned(-0.5f * kPi, kUp));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& sharkMesh() // jumps along +z with its mouth open, about 15 units long
{
    static const MeshPtr mesh = [] {
        const glm::vec3 back = srgb(0x4F74A8), belly = srgb(0xF2F4F0), gum = srgb(0xC4203A);
        MeshData m;
        MeshData body;
        body.append(ellipsoid({2.7f, 2.9f, 7.0f}, 18, back), moved({0.0f, 0.25f, -3.0f}));
        body.append(ellipsoid({2.5f, 2.5f, 6.3f}, 18, belly), moved({0.0f, -0.55f, -2.6f}));
        m.append(body);
        MeshData head; // the upper half, turned up
        head.append(ellipsoid({2.5f, 1.7f, 4.2f}, 16, back), moved({0.0f, 0.4f, 2.2f}));
        head.append(ellipsoid({2.2f, 0.6f, 3.6f}, 16, gum), moved({0.0f, -0.95f, 2.2f}));
        m.append(head, place({0.0f, 1.3f, 1.4f}, {-34.0f, 0.0f, 0.0f}));
        MeshData jaw;
        jaw.append(ellipsoid({2.1f, 1.0f, 3.6f}, 16, belly), moved({0.0f, -0.45f, 2.0f}));
        jaw.append(ellipsoid({1.8f, 0.6f, 3.1f}, 16, gum), moved({0.0f, 0.2f, 2.0f}));
        m.append(jaw, place({0.0f, -1.3f, 1.4f}, {28.0f, 0.0f, 0.0f}));
        const MeshData tooth = lathe({{0.36f, 0.0f}, {0.0f, 1.0f}}, 5, kBone);
        for (int i = -4; i <= 4; ++i) {
            const float a = 0.33f * static_cast<float>(i);
            m.append(tooth, place({0.0f, 1.3f, 1.4f}, {-34.0f, 0.0f, 0.0f}) * moved({2.1f * std::sin(a), -1.05f, 2.2f + 3.6f * std::cos(a)}) * turned(kPi, {1.0f, 0.0f, 0.0f}));
            m.append(tooth, place({0.0f, -1.3f, 1.4f}, {28.0f, 0.0f, 0.0f}) * moved({1.75f * std::sin(a), 0.25f, 2.0f + 3.0f * std::cos(a)}));
        }
        appendPair(m, ellipsoid({0.2f, 0.5f, 0.5f}, 10, kBone), place({2.2f, 3.0f, 2.8f}, {-34.0f, 0.0f, 0.0f}));
        appendPair(m, ellipsoid({0.2f, 0.26f, 0.26f}, 8, kBlack), moved({2.36f, 3.0f, 2.95f}));
        m.append(sharkFin(), place({0.0f, 2.8f, -3.2f}, {0.0f, -90.0f, 0.0f}));
        appendPair(m, sharkFin(), place({2.0f, -1.0f, -0.8f}, {20.0f, -70.0f, -110.0f}));
        m.append(prism({{-0.4f, -0.4f}, {0.4f, -0.4f}, {-0.8f, 1.2f}, {-2.6f, 3.4f}, {-1.4f, 0.4f}, {-2.6f, -2.8f}, {-0.8f, -1.2f}}, 0.5f, back), place({0.0f, 0.2f, -10.0f}, {0.0f, -90.0f, 0.0f}));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& raftMesh() // 7 units in each direction, top at y = 1
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (int i = -5; i <= 5; ++i)
            m.append(bevelBox({6.8f, 0.24f, 0.56f}, 0.1f, i % 2 ? kPlank : srgb(0xC98544)), moved({0.12f * static_cast<float>(i * i % 5 - 2), 0.76f, 1.22f * static_cast<float>(i)}));
        for (const float x : {-4.8f, 0.0f, 4.8f})
            m.append(tube({{x, 0.2f, -6.9f}, {x, 0.2f, 6.9f}}, {0.62f, 0.62f}, 9, kDarkWood));
        for (const float x : {-6.6f, 6.6f})
            for (const float z : {-6.0f, 6.0f}) {
                m.append(cylinder(0.3f, 0.3f, 0.3f, 8, kCrimson), moved({x, 0.95f, z})); // low: the keel slides over them
            }
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& pinMesh() // a bowling pin in the shirt of a sailor; origin in its middle, 5.6 units tall
{
    static const MeshPtr mesh = [] {
        const std::array<glm::vec2, 9> shape{{{0.62f, -2.8f}, {0.95f, -2.2f}, {1.2f, -1.0f}, {1.05f, 0.1f}, {0.62f, 1.05f}, {0.55f, 1.35f}, {0.85f, 2.0f}, {0.72f, 2.55f}, {0.0f, 2.85f}}};
        MeshData m;
        for (size_t i = 0; i + 1 < shape.size(); ++i) {
            const bool striped = i == 1 || i == 3 || i == 5;
            const glm::vec2 a = shape[i], b = shape[i + 1];
            std::vector<glm::vec2> part{a, b};
            m.append(lathe(part, 14, striped ? kCrimson : kBone));
        }
        appendPair(m, ellipsoid({0.13f, 0.2f, 0.1f}, 8, kBlack), moved({0.3f, 2.1f, 0.8f}));
        m.append(tube({{-0.35f, 1.72f, 0.72f}, {0.0f, 1.6f, 0.82f}, {0.35f, 1.72f, 0.72f}}, {0.06f, 0.07f, 0.06f}, 5, kBlack));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& crateMesh() // half a size of 1.3
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(bevelBox(glm::vec3(1.16f), 0.05f, kPlank));
        for (int axis = 0; axis < 3; ++axis)
            for (const float a : {-1.0f, 1.0f})
                for (const float b : {-1.0f, 1.0f}) {
                    glm::vec3 half(0.2f), at(1.12f * a);
                    half[axis] = 1.3f;
                    at[axis] = 0.0f;
                    at[(axis + 1) % 3] = 1.12f * b;
                    m.append(bevelBox(half, 0.06f, kDarkWood), moved(at));
                }
        for (int side = 0; side < 4; ++side)
            m.append(bevelBox({1.35f, 0.16f, 0.06f}, 0.04f, kDarkWood), turned(0.5f * kPi * static_cast<float>(side), kUp) * place({0.0f, 0.0f, 1.17f}, {0.0f, 0.0f, 45.0f}));
        return keep(std::move(m));
    }();
    return mesh;
}

const MeshPtr& coinMesh() // faces +z, radius 1.5
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(lathe({{0.0f, -0.16f}, {1.4f, -0.16f}, {1.5f, -0.08f}, {1.5f, 0.08f}, {1.4f, 0.16f}, {0.0f, 0.16f}}, 20, kGold), place({}, {90.0f, 0.0f, 0.0f}));
        for (const float s : {0.0f, kPi})
            m.append(skull(srgb(0x9C5A10)), turned(s, kUp) * moved({0.0f, 0.0f, 0.0f}) * sized({0.8f, 0.8f, 0.42f}));
        for (Vertex& v : m.vertices) {
            if (v.color.b > 0.5f)
                v.color = srgb(0xFFE38C);
        }
        return keep(std::move(m));
    }();
    return mesh;
}

// A treasure chest under three balloons; the origin is the chest, about 9 units tall.
const MeshPtr& lootMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(bevelBox({1.5f, 0.75f, 1.05f}, 0.12f, kWood), moved({0.0f, -0.4f, 0.0f}));
        m.append(cylinder(1.02f, 1.02f, 2.9f, 14, kCrimson), moved({1.45f, 0.35f, 0.0f}) * turned(0.5f * kPi, {0.0f, 0.0f, 1.0f}));
        for (const float x : {-1.1f, 1.1f}) {
            m.append(bevelBox({0.18f, 0.85f, 1.14f}, 0.06f, kGold), moved({x, -0.4f, 0.0f}));
            m.append(cylinder(1.12f, 1.12f, 0.36f, 14, kGold), moved({x + 0.18f, 0.35f, 0.0f}) * turned(0.5f * kPi, {0.0f, 0.0f, 1.0f}));
        }
        for (const float s : {-1.0f, 1.0f}) // a lock on both sides
            m.append(bevelBox({0.34f, 0.42f, 0.16f}, 0.06f, kGold), moved({0.0f, 0.2f, 1.1f * s}));
        const std::array<glm::vec3, 3> tops{{{-1.9f, 5.6f, 0.0f}, {1.8f, 5.3f, 0.4f}, {0.1f, 7.1f, -0.3f}}};
        const std::array<glm::vec3, 3> colors{{kCrimson, kTeal, kGold}};
        for (size_t i = 0; i < 3; ++i) {
            m.append(lathe({{0.0f, -1.95f}, {0.32f, -1.9f}, {0.16f, -1.65f}, {0.95f, -1.0f}, {1.5f, -0.1f}, {1.5f, 0.6f}, {1.0f, 1.35f}, {0.0f, 1.65f}}, 14, colors[i]), moved(tops[i]));
            m.append(tube({tops[i] - glm::vec3(0.0f, 1.9f, 0.0f), {0.3f * (static_cast<float>(i) - 1.0f), 1.2f, 0.0f}}, {0.07f, 0.07f}, 5, kDarkWood));
        }
        return keep(std::move(m));
    }();
    return mesh;
}

const glm::vec3 kKraken = srgb(0x8A2BD0);

const MeshPtr& krakenMesh() // looks along +z, 15 units tall, waterline at y = 0
{
    static const MeshPtr mesh = [] {
        const glm::vec3 light = srgb(0xC45BF0), spot = srgb(0x5A1896);
        MeshData m;
        m.append(ellipsoid({5.4f, 6.2f, 5.0f}, 22, kKraken), place({0.0f, 8.6f, -1.2f}, {-14.0f, 0.0f, 0.0f}));
        m.append(lathe({{6.4f, -3.0f}, {5.8f, 0.5f}, {4.8f, 4.0f}, {4.5f, 7.0f}, {0.0f, 8.0f}}, 20, kKraken));
        for (const glm::vec3& p : {glm::vec3(-2.6f, 12.4f, 1.6f), glm::vec3(1.2f, 13.8f, 0.8f), glm::vec3(3.4f, 11.6f, 1.2f), glm::vec3(-0.8f, 11.6f, 3.3f), glm::vec3(-3.9f, 9.6f, 1.5f)})
            m.append(ellipsoid({0.95f, 0.75f, 0.6f}, 10, spot), moved(p));
        appendPair(m, ellipsoid({1.95f, 2.15f, 1.1f}, 16, kBone), place({2.25f, 6.6f, 3.7f}, {0.0f, 20.0f, 0.0f}));
        appendPair(m, ellipsoid({0.85f, 1.25f, 0.5f}, 12, kBlack), place({1.95f, 6.4f, 4.65f}, {0.0f, 12.0f, 0.0f}));
        appendPair(m, bevelBox({2.2f, 0.5f, 0.9f}, 0.3f, spot), place({2.3f, 8.5f, 4.2f}, {10.0f, 18.0f, 20.0f}));
        m.append(ellipsoid({2.3f, 1.5f, 1.0f}, 16, srgb(0x4A0A30)), moved({0.0f, 2.6f, 4.6f}));
        m.append(lathe({{1.1f, 0.0f}, {0.75f, 0.9f}, {0.0f, 1.9f}}, 10, kGold), place({0.0f, 3.6f, 5.0f}, {150.0f, 0.0f, 0.0f}));
        m.append(lathe({{0.9f, 0.0f}, {0.55f, 0.7f}, {0.0f, 1.4f}}, 10, kGold), place({0.0f, 1.6f, 5.0f}, {30.0f, 0.0f, 0.0f}));
        for (int i = -2; i <= 2; ++i)
            m.append(ellipsoid(glm::vec3(0.42f), 8, light), moved({1.5f * static_cast<float>(i), 0.6f, 5.7f - 0.25f * static_cast<float>(i * i)}));
        return keep(std::move(m));
    }();
    return mesh;
}

// ---------------------------------------------------------------- the rules

// Every new rule is explained while nothing can go wrong, and on Easy and Normal the first mistake with it is free.
enum class Rule { Shark, Barrel, Boom, Ball, Bomb, Throw, Slap };
constexpr int kRules = 7;
struct Lesson {
    const char* head = nullptr;
    const char* line = nullptr;
};
constexpr Lesson kTapLesson{"SWING THE SHIP!", "[SPACE] when the little ship is on the red mark"};
constexpr Lesson kPairLesson{"NOW TWO MARKS!", "[SPACE] on the first one, [SPACE] on the second one"};
constexpr Lesson kHoldLesson{"NOW HOLD IT!", "hold [SPACE] from the first mark to the second, then let go"};
constexpr Lesson kMixLesson{"ALL MIXED UP!", "One mark: [SPACE]   two marks: twice   gold: hold it"};
constexpr Lesson kHeaveLesson{"THE LAST HEAVE!", "[SPACE] one more time, on the red mark"};
constexpr Lesson kBarrelLesson{"BARRELS!", "[A] [D] hold one to stand where no red arrows are"};
constexpr Lesson kBoomLesson{"MIND YOUR HEAD!", "hold [S] when you see DUCK!"};
constexpr Lesson kBallLesson{"CANNONBALLS!", "Stay in the middle, [SPACE] when the rings meet"};
constexpr Lesson kDeckLesson{"NOW ALL OF THEM!", "[A] [D] barrels   [S] duck   [SPACE] cannonballs"};
constexpr Lesson kBombLesson{"HIT THE BIG BOMB BACK!", "[SPACE] when the rings meet, as with the cannonballs"};
constexpr Lesson kSideLesson{"NOW IT COMES TO THE SIDE!", "hold [A] or [D] to get to the rings, then [SPACE]"};
constexpr Lesson kPinLesson{"HURL THE SHIP AT THE PINS!", "hold [SPACE], let go when the bar is green"};
constexpr Lesson kSteerLesson{"STEER!", "[A] [D] follow the yellow arrow"};
constexpr Lesson kCastleLesson{"HIT THE CASTLE!", "hold [SPACE], let go on green, then steer with [A] [D]"};
constexpr Lesson kKegLesson{"TIME STANDS STILL!", "[MOUSE] click the three red kegs"};
constexpr Lesson kKrakenLesson{"MIND ITS ARMS!", "[A] [D] in the air: fly where the green arrow points"};

constexpr int kOneTap = 0, kTwoTaps = 1, kHoldOn = 2;

// Round 1. Phases are those of the swing: the ship passes its lowest point at every multiple of pi.
struct Note {
    float phase = 0.0f;
    float letGo = 0.0f; // phase in which a held key has to be released; 0 = a tap
    int pass = 0;       // which of the passes it belongs to
    int state = 0;      // 0 = to come, 1 = held, 2 = done
    float grade = 0.0f;
};
// What the beats do: two taps are two broadsides, each at a gunboat of the ink; a long pull lets the ship ram treasure.
struct Prey {
    size_t note = 0;
    glm::vec3 at{0.0f};
    float shot = -1.0f; // since the ball has left, 0..1
    glm::vec3 muzzle{0.0f};
    float hit = -1.0f;  // seconds since it was hit
    float lost = 0.0f;  // seconds since its note was missed
    bool caught = false; // treasure: it sticks to the end of the ship until the key is let go
    glm::vec3 grip{0.0f}; // where, on the ship
};
constexpr float kBallTime = 0.42f;
constexpr float kPerfect = 0.075f; // seconds
constexpr float kSharkRise = 0.42f; // seconds from the sea to the hull
constexpr int kTwoTapsFrom = 8, kHoldFrom = 13, kMixFrom = 18; // passes; the ones before them are free for reading
constexpr int kLastPass = 22;
constexpr int kBigPass = 24;
constexpr float kPairApart = 0.6f; // half of the phase between two taps
constexpr float kTopSwing = 2.35f; // radians

// Round 2.
enum class Kind { Barrels, Boom, Ball };
struct Threat {
    Kind kind = Kind::Barrels;
    float time = 0.0f; // when it is there
    int lanes = 0;     // of barrels, one bit for each: 1 = left, 2 = middle, 4 = right
    float side = 1.0f; // where a boom starts, or how a barrel gets past the mast
    int state = 0;     // 0 = coming, 1 = avoided, 2 = hit
    bool warned = false;
    const Lesson* lesson = nullptr; // is shown so that it can be read before this one comes
    bool gold = false; // a coin rolls where no barrel does
    int free = 0;      // that lane
    glm::vec3 at{0.0f}; // of a ball, in the step before
    int broken = 0;    // barrels, as in lanes
    int freeLane() const { return !(lanes & 2) ? 0 : !(lanes & 1) ? -1 : 1; }
};
constexpr float kLane = 2.5f;
constexpr float kCaptainZ = -1.4f; // on the model of the ship
constexpr float kReach = 4.0f;     // of the sabre: balls come within it when their ring closes
constexpr float kEarly = 0.27f;    // the blade waits so long for a ball
constexpr float kSlash = 0.38f, kBladeOut = 0.06f;
constexpr float kBarrelRadius = 1.0f, kBallRadius = 0.8f, kBombRadius = 1.3f; // on the ship
constexpr float kRigging = 0.85f;  // share of the way of a ball where it passes between the mast and the ladder
constexpr float kTossed = 0.42f;   // share of the time that a barrel is in the air
constexpr float kLands = 3.0f;     // z
constexpr float kCoinLate = 0.24f; // seconds behind the barrels
constexpr float kBlast = 3.3f;     // of the bomb, along the deck

// Round 3.
enum class Flight { Aim, Swing, Fly, Kegs, Crash };
struct Piece {
    int what = 0; // 0 = pin, 1 = crate, 2 = keg
    glm::vec3 p{0.0f}, v{0.0f}, w{0.0f};
    glm::quat q{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 home{0.0f};
    float radius = 1.3f;
    float half = 1.3f; // height of its middle above the ground
    int on = -1;       // the piece below it
    bool awake = false, wet = false, lit = false, gone = false, counted = false;
};
// Pins as a slim box, crates and kegs as they are.
Solid solidOf(const Piece& piece)
{
    return {moved(piece.p) * glm::mat4_cast(piece.q), piece.what == 0 ? glm::vec3(0.85f, 2.6f, 0.85f) : glm::vec3(1.2f)};
}
struct Blob {
    glm::vec3 p{0.0f}, v{0.0f};
    float radius = 1.0f;
};
constexpr float kLetGo = 0.88f;      // angle in which the ship tears loose
constexpr float kFlightGravity = 15.0f;
constexpr float kFloating = 3.4f;    // height of the deck of a ship that swims
constexpr float kMostPull = 1.3f;
constexpr float kAimTime = 8.0f;     // after the explanation
constexpr float kTargetX = 50.0f;
constexpr float kNose = 13.0f;       // from the middle of the ship to its figurehead
constexpr float kRaftTop = 1.0f, kRaftHalf = 6.8f;

// The ship as it is drawn, a little smaller, without its rigging. pose: its model in the frame of the ride.
std::vector<Solid> shipSolids(const glm::mat4& pose)
{
    static const std::array<std::pair<glm::vec3, glm::vec3>, 9> kParts{{{{0.0f, 2.8f, -8.9f}, {3.4f, 2.3f, 2.7f}},   // the stern
                                                                      {{0.0f, -1.6f, -8.0f}, {2.4f, 2.1f, 2.2f}},
                                                                      {{0.0f, -0.1f, 0.0f}, {4.2f, 1.5f, 6.2f}},   // the waist
                                                                      {{0.0f, -3.2f, 0.0f}, {2.8f, 1.6f, 6.2f}},
                                                                      {{0.0f, 1.6f, 7.9f}, {2.7f, 1.4f, 1.8f}},    // the bow
                                                                      {{0.0f, -1.3f, 7.5f}, {1.8f, 1.6f, 1.6f}},
                                                                      {{0.0f, 2.9f, 12.0f}, {1.8f, 2.0f, 1.9f}},   // the figurehead
                                                                      {{0.0f, 5.9f, 12.9f}, {0.3f, 0.7f, 1.2f}},   // the bowsprit
                                                                      {{0.0f, 7.4f, 15.6f}, {0.25f, 0.7f, 1.1f}}}};
    std::vector<Solid> solids;
    for (const auto& [middle, half] : kParts)
        solids.push_back({pose * moved(middle), half});
    return solids;
}

float distance(const std::vector<Solid>& solids, const glm::vec3& point)
{
    float least = 1e9f;
    for (const Solid& solid : solids)
        least = std::min(least, distance(solid, point));
    return least;
}

class PirateShip final : public Attraction {
public:
    RideId id() const override { return RideId::PirateShip; }
    const char* name() const override { return "PIRATE SHIP"; }
    const char* verb() const override { return "SWING IT, HURL IT"; }
    ImU32 color() const override { return hud::kOrange; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"HEAVE HO!", "[SPACE] in the beat, when the ship is low"}, {"ALL HANDS ON DECK", "[A] [D] dodge   [S] duck   [SPACE] strike"}, {"SHIP AWAY!", "hold [SPACE] and let go   [A] [D] steer in the air"}}};
    }

    void begin(Stage& stage, int round) override
    {
        if (round == 0) {
            m_got.fill(0.0f);
            m_most.fill(0.0f);
        }
        m_playing = true;
        m_round = round;
        m_tune.window = stage.pick(0.32f, 0.24f, 0.23f, 0.145f);
        m_tune.tempo = stage.pick(0.86f, 0.96f, 1.05f, 1.12f);
        m_tune.lazy = stage.pick(6, 3, 3, 2);
        m_tune.roll = stage.pick(2.0f, 1.35f, 1.15f, 1.08f);
        m_tune.boom = stage.pick(2.1f, 1.25f, 1.05f, 0.93f);
        m_tune.shot = stage.pick(2.4f, 1.6f, 1.4f, 1.05f);
        m_tune.ballSpeed = stage.pick(8.0f, 10.0f, 10.5f, 18.0f);
        m_tune.newHat = stage.pick(true, false, false);
        m_tune.hatAfter = stage.pick(1, 8, 14);
        m_tune.rallies = stage.pick(3, 5, 5, 7);
        m_tune.gap = stage.pick(1.15f, 0.6f, 0.5f, 0.45f);
        m_tune.mixed = stage.pick(3, 10, 18, 22);
        m_tune.rally = stage.pick(2.0f, 1.5f, 1.5f, 1.35f);
        m_tune.kegs = stage.pick(8.0f, 5.5f, 4.2f, 2.8f);
        m_tune.flight = stage.pick(0.3f, 0.42f, 0.5f, 0.6f);
        m_tune.saw = stage.pick(2.8f, 1.9f, 1.6f, 1.35f);
        m_tune.green = stage.pick(6.0f, 3.2f, 2.3f, 1.8f);
        m_tune.aside = stage.pick(3.5f, 5.5f, 6.5f, 7.2f);
        m_tune.slap = stage.pick(1.42f, 1.33f, 1.31f, 1.24f);
        m_tune.slapHurts = stage.pick(false, true, true);
        m_tune.read = stage.pick(4.3f, 4.3f, 4.0f);
        m_note = m_nextNote = {};
        m_forgiven = {};
        m_scale = 1.0f;
        m_over = false;
        m_clock = m_rest = 0.0f;
        m_theta = m_armTheta = 0.0f;
        m_loose = false;
        m_jaw = m_cheer = 0.0f;
        m_glow = 0.0f;
        m_pointer = {640.0f, 420.0f};
        m_bot = Rng(stage.rng.next());
        m_botError = 0.0f;
        m_later.clear();
        if (round == 0)
            beginRhythm(stage);
        else if (round == 1)
            beginDeck(stage);
        else
            beginThrow(0);
    }

    void end(Stage&) override
    {
        m_playing = m_loose = false;
        m_over = true;
        m_pieces.clear();
        m_threats.clear();
        m_blobs.clear();
        m_later.clear();
    }

    void update(Stage& stage, const Input& input, float dt) override
    {
        m_clock += dt;
        m_cut = false;
        if (m_note.what.head)
            m_note.age += std::min(dt / m_scale, 0.05f);
        if (m_nextNote.what.head && m_note.age >= kPraise)
            m_note = std::exchange(m_nextNote, {});
        else if (m_note.age > (m_note.lesson ? m_tune.read + 0.5f : kPraise))
            m_note = {};
        m_jaw = std::max(m_jaw - 2.5f * dt, 0.0f);
        m_cheer = std::max(m_cheer - 1.2f * dt, 0.0f);
        m_glow = std::max(m_glow - 2.0f * dt, 0.0f);
        for (size_t i = 0; i < m_later.size();) {
            m_later[i].in -= dt;
            if (m_later[i].in > 0.0f) {
                ++i;
                continue;
            }
            const auto what = std::move(m_later[i].what); // it may add new ones
            m_later.erase(m_later.begin() + static_cast<std::ptrdiff_t>(i));
            what(stage);
        }
        if (m_round == 0)
            updateRhythm(stage, input, dt);
        else if (m_round == 1)
            updateDeck(stage, input, dt);
        else
            updateThrow(stage, input, dt);
    }

    bool over() const override { return m_over; }

    float quality() const override
    {
        float sum = 0.0f;
        int played = 0;
        for (size_t i = 0; i < 3; ++i) {
            if (m_most[i] > 0.0f) {
                sum += glm::clamp(m_got[i] / m_most[i], 0.0f, 1.0f);
                ++played;
            }
        }
        return played ? sum / static_cast<float>(played) : 0.0f;
    }

    Shot shot(const Stage& stage) const override;
    void addBuilding(World& world, const Stage& stage, float restored) const override;
    void addActors(World& world, const Stage& stage) const override;
    void drawHud(const hud::Canvas& c, const Stage& stage) const override;
    bool hidesPointer() const override { return m_playing && !m_over; } // only the kegs need it, and there it is a torch
    Input autoplay(const Stage& stage, const PassView& view) override;

private:
    static glm::mat4 frameOf(const Stage& stage) { return stage.pad * turned(kYaw, kUp) * moved({-kBack, 0.0f, 0.0f}) * sized(kSize); }
    static glm::vec3 in(const Stage& stage, const glm::vec3& p) { return glm::vec3(frameOf(stage) * glm::vec4(p, 1.0f)); }
    static glm::vec3 way(const Stage& stage, const glm::vec3& d) { return glm::mat3(frameOf(stage)) * d; }
    // Where the model of the ship is in the frame.
    static glm::mat4 hanging(float theta) { return moved({0.0f, kPivot, 0.0f}) * turned(theta, {0.0f, 0.0f, 1.0f}) * moved({0.0f, -kArm, 0.0f}) * turned(0.5f * kPi, kUp); }
    glm::mat4 shipPose() const
    {
        if (!m_loose)
            return hanging(m_theta);
        return moved(m_at) * turned(0.5f * kPi, kUp) * turned(m_heading, kUp) * turned(-m_pitch, {1.0f, 0.0f, 0.0f}) * turned(m_roll, {0.0f, 0.0f, 1.0f});
    }
    glm::vec3 onShip(const Stage& stage, const glm::vec3& p) const { return glm::vec3(frameOf(stage) * shipPose() * glm::vec4(p, 1.0f)); }
    void later(float seconds, std::function<void(Stage&)> what) { m_later.push_back({seconds, std::move(what)}); }
    // The big words of a new rule. Those that praise or warn are read first.
    void teach(const Lesson& lesson)
    {
        if (m_note.what.head && !m_note.lesson && m_note.age < kPraise)
            m_nextNote = {lesson, 0.0f, true};
        else
            m_note = {lesson, 0.0f, true};
    }
    bool reading() const { return m_nextNote.what.head || (m_note.what.head && m_note.lesson && m_note.age < m_tune.read); }
    bool forgiven(const Stage& stage, Rule rule, const char* line) // the first mistake with a rule
    {
        if (stage.difficulty >= Difficulty::Hard || std::exchange(m_forgiven[static_cast<size_t>(rule)], true))
            return false;
        m_note = {{"PHEW! NO HEART LOST", line}, 0.0f, false};
        return true;
    }
    void drawNote(const hud::Canvas& c) const;
    void earn(float share) { m_got[static_cast<size_t>(m_round)] += share; }
    void most(float share) { m_most[static_cast<size_t>(m_round)] += share; }

    // Round 1
    void beginRhythm(const Stage& stage);
    void updateRhythm(Stage& stage, const Input& input, float dt);
    void updateBigSwing(Stage& stage, const Input& input, float dt);
    void judge(Stage& stage, Note& note, float late, bool letGo);
    void slack(Stage& stage);
    void updatePrey(Stage& stage, float dt);
    float comes(const Prey& prey) const { return smooth((m_phase - m_notes[prey.note].phase + 1.9f * kPi) / (0.8f * kPi)); } // 0..1
    static Solid chest(const Prey& prey) { return {moved(prey.at + glm::vec3(0.0f, 0.1f, 0.0f)), {1.5f, 1.1f, 1.05f}}; }
    void burst(Stage& stage, Prey& prey);
    glm::mat4 sharkPose(float t) const; // since it has left the water
    void updateShark(Stage& stage, float dt);
    void spray(Stage& stage, float strength);
    float beat() const { return glm::mix(1.36f, 1.62f, std::min(m_swing / kTopSwing, 1.0f)) / m_tune.tempo; } // seconds from one pass to the next
    float phaseSpeed() const { return kPi / beat(); }
    int passNow() const { return static_cast<int>(std::floor(m_phase / kPi + 0.5f)); }
    void drawRhythm(const hud::Canvas& c, const Stage& stage) const;
    Input playRhythm();

    // Round 2
    void beginDeck(Stage& stage);
    void updateDeck(Stage& stage, const Input& input, float dt);
    void updateRally(Stage& stage, bool strike, float dt);
    void strikeDown(Stage& stage, Rule rule, const char* why, const glm::vec3& where, const glm::vec3& push);
    void dodged(Stage& stage, const char* praise, int points);
    glm::vec3 captain() const { return {-m_lane, 0.0f, kCaptainZ}; } // on the ship
    glm::vec3 enemyAt() const { return {47.0f, 0.4f + 0.3f * std::sin(1.3f * m_clock), m_enemySide}; }
    static glm::vec3 laneSpot(int lane) { return {-kLane * static_cast<float>(lane), 0.0f, kCaptainZ}; }
    float crouch() const { return 1.0f - 0.54f * std::max(m_duck, m_squash); } // of his height
    Solid body() const; // the captain without his hat, sabre and the hem of his coat, on the ship
    Solid boomSolid(const Threat& boom) const;
    void aimRally(Stage& stage); // chooses the lane of the next one
    // The way of a ball from the gun over the bow to a lane, in the world. share 1 = within reach of the sabre.
    glm::vec3 pathOf(const Stage& stage, float share, float side, int lane) const;
    // Its share after a part of its time; it is slower at the end.
    float shareOf(float t, float length) const
    {
        const float end = std::min(m_tune.ballSpeed * length / 46.0f, 1.0f);
        return t < 1.0f ? t * (2.0f - end - (1.0f - end) * t) : 1.0f + end * (t - 1.0f);
    }
    glm::vec3 shotAt(const Stage& stage, const Threat& ball) const { return pathOf(stage, shareOf(1.0f + (m_clock - ball.time) / m_tune.shot, m_tune.shot), ball.side, 0); }
    glm::vec3 bombAt(const Stage& stage) const { return pathOf(stage, m_rallyHome ? shareOf(m_rallyTime, m_rallyLength) : m_rallyFrom * (1.0f - m_rallyTime), m_rallySide, m_rallyLane); }
    // 0 = clear of the captain. was and p: where it is and was a step ago, in the world.
    bool meets(const Stage& stage, const glm::vec3& was, const glm::vec3& p, float radius) const;
    float boomAngle(const Threat& boom) const;
    glm::vec3 barrelAt(const Threat& threat, int lane, float late) const;
    float barrelClear() const { return 1.85f * (1.0f - kTossed) * m_tune.roll / (1.4f * (kLands - kCaptainZ)); } // seconds until it is behind him
    void drawDeck(const hud::Canvas& c, const Stage& stage) const;
    Input playDeck();

    // Round 3
    void beginThrow(int number);
    void updateThrow(Stage& stage, const Input& input, float dt);
    void fly(Stage& stage, const Input& input, float dt);
    void collide(Stage& stage);
    void crash(Stage& stage, bool hit);
    void finishThrow(Stage& stage);
    void updatePieces(Stage& stage, float dt);
    void blowKeg(Stage& stage, size_t which);
    void burstKraken(Stage& stage);
    static glm::vec3 start() { return {kArm * std::sin(kLetGo), kPivot - kArm * std::cos(kLetGo), 0.0f}; }
    float reachOf(float pull) const { return 8.0f + 32.0f * pull / kMostPull; } // from start() to the water
    float speedFor(float reach) const;
    float landing() const // a pull in the green is a hit, and one beside it nearly
    {
        const float reach = reachOf(m_pull), off = wanted() - reach;
        return reach + off * (1.0f - smooth((std::abs(off) - m_tune.green) / m_tune.green));
    }
    float wanted() const { return target().x - 12.0f - start().x; }
    glm::vec3 target() const { return {kTargetX + m_targetNear, 0.0f, m_targetSide}; }
    struct Arm { // of the kraken: the line in its middle
        std::array<glm::vec3, 17> at{};
        std::array<float, 17> angle{}, radius{};
        glm::vec3 across{0.0f}; // where it bends to
    };
    Arm armOf(int i) const;
    bool grabs(int i) const; // it touches the hull
    std::array<glm::vec4, 3> krakenBalls() const; // its body as it is drawn: middle and radius
    bool atKraken(const std::vector<Solid>& ship) const;
    float untilRam() const; // seconds until the ship touches it, on the way that it has now
    float keelOver(float half) const; // how deep the ship is in the raft; below 0 = above it
    float untilHit() const { return (target().x - 4.0f - kNose - m_at.x) / std::max(m_velocity.x, 1.0f); }
    float slapTime(int i) const { return i == 0 ? 0.62f : m_tune.slap; } // after the ship has torn loose
    bool bowling() const { return m_throw == 0 && untilHit() < 0.3f && untilHit() > -2.0f && std::abs(m_at.z - m_targetSide) < 6.0f && m_at.y < 15.0f; } // seen from the side too
    bool ramming() const { return m_slaps[1] != 0 && untilHit() < 0.5f; } // the last instants, seen from the side
    float slapSide(int i) const { return i == 0 ? m_firstSlap : -m_firstSlap; } // which half of the way it covers
    void drawThrow(const hud::Canvas& c, const Stage& stage) const;
    Input playThrow(const Stage& stage, const PassView& view);
    MeshData tentacle(const Stage& stage, int i) const;

    struct Tuning { // what the difficulty changes
        float window = 0.175f, tempo = 1.0f;
        int lazy = 3; // misses until the shark comes
        float roll = 1.55f, boom = 1.35f, shot = 1.5f; // warning time
        float ballSpeed = 15.0f; // when it arrives
        bool newHat = false; // together with the lost heart
        int hatAfter = 4, rallies = 5, mixed = 8;
        float gap = 1.0f, kegs = 3.4f, flight = 0.42f; // of the time, while the ship is in the air
        float rally = 1.7f; // seconds that the first of the fast bombs needs
        float saw = 2.0f, green = 2.2f, aside = 6.0f; // one stroke of the bar; how far off is still right; place of the target
        float read = 4.0f; // seconds in which a new rule is explained
        float slap = 1.3f; // when the second arm comes down
        bool slapHurts = true;
    };
    static constexpr float kPraise = 3.2f; // seconds that a note without a lesson stays at least
    struct BigNote {
        Lesson what;
        float age = 0.0f; // in the time of the player
        bool lesson = false;
    };
    struct Course {
        glm::vec3 at, speed;
        float pitch;
    };
    struct Later {
        float in;
        std::function<void(Stage&)> what;
    };

    Tuning m_tune;
    BigNote m_note, m_nextNote;
    std::array<bool, kRules> m_forgiven{};
    bool m_playing = false, m_over = true, m_loose = false;
    bool m_cut = false;
    int m_round = 0;
    std::array<float, 3> m_got{}, m_most{};
    float m_clock = 0.0f, m_rest = 0.0f;
    float m_theta = 0.0f, m_armTheta = 0.0f;
    float m_jaw = 0.0f, m_cheer = 0.0f, m_glow = 0.0f;
    glm::vec2 m_pointer{0.0f};
    std::vector<Later> m_later;
    Rng m_bot{1};
    float m_botError = 0.0f;

    std::vector<Note> m_notes;
    std::vector<Prey> m_prey;
    float m_phase = 0.0f, m_swing = 0.0f, m_energy = 0.0f;
    int m_pass = 0;
    int m_lazy = 0; // notes missed in a row
    bool m_holding = false;
    float m_fin = 0.0f;                 // how near the shark is, 0..1
    float m_bite = -1.0f;               // seconds since it has jumped; -2 = it waits for the ship
    bool m_bitten = false;              // the oars of that side are gone
    const char* m_word = "";            // the last judgement
    ImU32 m_wordColor = hud::kPaper;
    float m_wordAge = 9.0f;
    int m_big = 0;                      // 0 = not yet, 1 = the last heave, 2 = climbs, 3 = stands on its head, 4 = whirls, 5 = swings out
    float m_bigTime = 0.0f, m_bigReal = 0.0f;
    bool m_bigHit = false;

    std::vector<Threat> m_threats;
    float m_lane = 0.0f, m_duck = 0.0f, m_slash = -1.0f, m_stun = 0.0f;
    int m_laneWish = 0;
    bool m_struck = false; // this blow has met something
    bool m_hat = true;
    glm::vec3 m_hatAt{0.0f}, m_hatSpeed{0.0f};
    int m_good = 0; // since the hat has gone
    float m_tilt = 0.0f, m_enemySide = 9.0f, m_enemyHurt = 0.0f, m_enemySink = 0.0f;
    struct Returned {
        float share, side; // of its way
    };
    glm::vec3 returnedAt(const Stage& stage, const Returned& ball) const // higher than the next one that comes in
    {
        const float share = std::max(ball.share, 0.0f);
        return pathOf(stage, share, ball.side, 0) + glm::vec3(0.0f, 9.0f * share * std::max(1.0f - share, 0.0f), 0.0f);
    }
    std::vector<Returned> m_returned;   // balls on their way back
    float m_squash = 0.0f, m_ready = 0.0f, m_enemyWish = 1.0f, m_boomShake = 0.0f, m_hatDrop = 0.0f;
    glm::vec3 m_push{0.0f};             // of the last blow
    int m_rally = -1;                   // returns so far; -1 = not yet
    int m_rallyMisses = 0;
    float m_rallyTime = 0.0f, m_rallyLength = 1.0f;
    bool m_rallyHome = true;            // the bomb flies to the captain
    int m_rallyLane = 0;                // where it comes down
    float m_rallySide = 1.0f, m_rallyFrom = 1.0f; // of the mast; share of the way where it was hit
    glm::vec3 m_rallyAt{0.0f};
    bool m_sunk = false;

    int m_throw = 0;
    Flight m_flight = Flight::Aim;
    float m_flightTime = 0.0f, m_pull = 0.0f, m_pullPhase = 0.0f, m_aimLeft = 0.0f;
    bool m_drag = false, m_pulled = false;
    glm::vec2 m_dragFrom{0.0f};
    glm::vec3 m_at{0.0f}, m_velocity{0.0f};
    float m_heading = 0.0f, m_pitch = 0.0f, m_roll = 0.0f, m_armSpeed = 0.0f;
    float m_targetNear = 0.0f, m_targetSide = 0.0f;
    std::vector<Piece> m_pieces;
    std::vector<Blob> m_blobs;
    std::array<glm::vec4, 3> m_coins{}; // w = still there
    float m_real = 0.0f;                // time of the player in the slow motion
    float m_scale = 1.0f;
    bool m_hitSomething = false, m_done = false, m_skipped = false;
    int m_knocked = 0;
    bool m_burst = false;
    bool m_bowl = false;                // the camera has gone to the side of the pins
    float m_kraken = 0.0f;              // 0 = gone, 1 = up
    std::array<int, 2> m_slaps{};       // 0 = to come, 1 = avoided, 2 = hit
    float m_firstSlap = 1.0f;
    int m_ram = 0;                      // 0 = not yet, 1 = in time, 2 = too early or late
    float m_pressed = -1.0f;            // since it touches the kraken, seconds of the player
    float m_dip = 0.0f, m_dipSpeed = 0.0f; // of the raft
    std::array<float, 2> m_slapX{}, m_strike{};
};

// ---------------------------------------------------------------- round 1

void PirateShip::beginRhythm(const Stage& stage)
{
    m_notes.clear();
    const auto add = [&](int pass, int what) {
        const float at = kPi * static_cast<float>(pass);
        if (what == kOneTap) {
            m_notes.push_back({at, 0.0f, pass});
        } else if (what == kTwoTaps) {
            m_notes.push_back({at - kPairApart, 0.0f, pass});
            m_notes.push_back({at + kPairApart, 0.0f, pass});
        } else {
            m_notes.push_back({at - 0.25f, at + 0.36f * kPi, pass});
        }
    };
    for (const int pass : {3, 4, 5})
        add(pass, kOneTap);
    for (const int pass : {kTwoTapsFrom, kTwoTapsFrom + 1, kTwoTapsFrom + 2})
        add(pass, kTwoTaps);
    for (const int pass : {kHoldFrom, kHoldFrom + 1, kHoldFrom + 2})
        add(pass, kHoldOn);
    using Mix = std::array<int, kLastPass - kMixFrom + 1>;
    const Mix mix = stage.pick(Mix{kOneTap, kTwoTaps, kOneTap, kHoldOn, kOneTap}, Mix{kOneTap, kTwoTaps, kHoldOn, kOneTap, kTwoTaps}, Mix{kTwoTaps, kHoldOn, kTwoTaps, kTwoTaps, kHoldOn});
    for (size_t i = 0; i < mix.size(); ++i)
        add(kMixFrom + static_cast<int>(i), mix[i]);
    most(static_cast<float>(m_notes.size()) + 4.0f); // the last two count twice
    m_prey.clear();
    for (size_t i = 0; i < m_notes.size(); ++i) {
        const Note& note = m_notes[i];
        const bool pair = i > 0 && m_notes[i - 1].pass == note.pass, first = i + 1 < m_notes.size() && m_notes[i + 1].pass == note.pass;
        if (!pair && !first && note.letGo == 0.0f)
            continue;
        Prey prey;
        prey.note = i;
        if (note.letGo == 0.0f) { // on both sides of the ride, in berths next to each other
            const float berth = static_cast<float>(note.pass % 3);
            prey.at = {(first ? 1.0f : -1.0f) * (21.5f + 5.0f * berth), 0.0f, -3.0f - 3.4f * berth};
        }
        m_prey.push_back(prey);
    }
    m_phase = 0.5f * kPi;
    m_swing = 0.34f;
    m_energy = 0.0f;
    m_pass = 0;
    m_lazy = 0;
    m_holding = false;
    m_fin = 0.0f;
    m_bite = -1.0f;
    m_bitten = false;
    m_wordAge = 9.0f;
    m_big = 0;
    teach(kTapLesson);
    m_theta = m_armTheta = m_swing;
}

void PirateShip::spray(Stage& stage, float strength)
{
    for (int i = -2; i <= 2; ++i) {
        const float x = 4.6f * static_cast<float>(i);
        stage.fx.splash(in(stage, {x, 0.0f, stage.rng.range(-1.5f, 1.5f)}), strength * (1.0f - 0.16f * std::abs(static_cast<float>(i))));
    }
    stage.fx.soundAt(Sound::Splash, in(stage, {0.0f, 0.0f, 0.0f}), 0.35f + 0.4f * strength);
}

void PirateShip::slack(Stage& stage)
{
    stage.fx.miss();
    m_word = "MISSED";
    m_wordColor = hud::kRed;
    m_wordAge = 0.0f;
    if (m_bite < 0.0f && m_bite > -1.5f && ++m_lazy >= m_tune.lazy) {
        m_bite = -2.0f; // it jumps when the ship comes by, see updateShark()
        m_fin = 1.0f;
        stage.fx.word("SHARK!", in(stage, {-19.0f, 30.0f, 0.0f}), hud::kRed, 0.9f);
        stage.fx.soundAt(Sound::BossRoar, in(stage, {0.0f, 0.0f, 0.0f}), 0.35f);
    }
}

void PirateShip::judge(Stage& stage, Note& note, float late, bool letGo)
{
    const bool perfect = std::abs(late) < kPerfect * (letGo ? 1.4f : 1.0f);
    const float share = (perfect ? 1.0f : 0.72f) * (note.letGo > 0.0f ? 0.5f : 1.0f);
    note.grade += share;
    earn(share);
    m_energy += share;
    m_lazy = 0;
    m_cheer = 1.0f;
    m_glow = 1.0f;
    m_word = perfect ? "PERFECT!" : late < 0.0f ? "A BIT EARLY" : "A BIT LATE";
    m_wordColor = perfect ? hud::kGold : hud::kTeal;
    m_wordAge = 0.0f;
    const glm::vec3 where = onShip(stage, {0.0f, 3.0f, 0.0f});
    stage.fx.score(perfect ? 100 : 60, where);
    stage.fx.sound(perfect ? Sound::WeakHit : Sound::Pickup, 0.6f);
    stage.fx.shake(perfect ? 0.22f : 0.12f);
    if (perfect) {
        stage.fx.hitStop(0.045f);
        stage.fx.sparks(in(stage, {0.0f, kPivot, -kSide - 1.0f}), way(stage, {0.0f, 0.4f, -1.0f}), 26);
        stage.fx.sparks(onShip(stage, {0.0f, 2.4f, 14.0f}), way(stage, {0.0f, 1.0f, 0.0f}), 18);
    }
}

void PirateShip::updateRhythm(Stage& stage, const Input& input, float dt)
{
    m_wordAge += dt;
    updateShark(stage, dt);
    if (m_big >= 1) {
        updateBigSwing(stage, input, dt);
        return;
    }
    updatePrey(stage, dt);
    approach(m_swing, 0.34f + (kTopSwing - 0.34f) * std::min(1.05f * m_energy / static_cast<float>(m_notes.size()), 1.0f), 1.6f, dt);
    const float speed = phaseSpeed();
    m_phase += speed * dt;
    m_theta = m_armTheta = m_swing * std::sin(m_phase);
    if (const int pass = static_cast<int>(std::floor(m_phase / kPi)); pass != m_pass) {
        m_pass = pass;
        for (const auto& [last, lesson] : {std::pair(5, &kPairLesson), std::pair(kTwoTapsFrom + 2, &kHoldLesson), std::pair(kHoldFrom + 2, &kMixLesson)}) {
            if (pass == last) // these beats are over in a moment, and two free ones follow
                later(0.45f, [this, what = lesson](Stage&) { teach(*what); });
        }
        spray(stage, 0.35f + 0.95f * m_swing / kTopSwing);
    }
    if (m_swing > 1.2f && std::abs(std::cos(m_phase)) > 0.75f)
        stage.fx.speedLines(0.25f * m_swing);

    if (input.action) {
        Note* nearest = nullptr;
        for (Note& note : m_notes) {
            if (note.state == 0 && (!nearest || std::abs(note.phase - m_phase) < std::abs(nearest->phase - m_phase)))
                nearest = &note;
        }
        const float late = nearest ? (m_phase - nearest->phase) / speed : 9.0f;
        if (std::abs(late) < m_tune.window) {
            judge(stage, *nearest, late, false);
            nearest->state = nearest->letGo > 0.0f ? 1 : 2;
            m_holding = nearest->state == 1;
            const size_t which = static_cast<size_t>(nearest - m_notes.data());
            for (Prey& prey : m_prey) {
                if (prey.note != which || nearest->letGo > 0.0f)
                    continue;
                const float bow = prey.at.x > 0.0f ? 1.0f : -1.0f;
                prey.shot = 0.0f;
                prey.muzzle = glm::vec3(shipPose() * glm::vec4(6.6f, -2.9f, 4.0f * bow, 1.0f));
                for (const float z : {1.5f, 4.4f}) {
                    const glm::vec3 gun = onShip(stage, {5.4f, -2.8f, z * bow});
                    stage.fx.explosion(gun, 0.9f);
                    stage.fx.puff(gun, way(stage, {4.0f * bow, 2.0f, -9.0f}), 1.6f);
                }
                stage.fx.soundAt(Sound::Gunshot, onShip(stage, {0.0f, 0.0f, 0.0f}), 0.8f);
            }
            if (nearest->letGo == 0.0f)
                stage.fx.word(nearest->pass % 2 ? "HO!" : "HEAVE!", in(stage, {nearest->pass % 2 ? -21.0f : 21.0f, 33.0f, 0.0f}), hud::kOrange, 0.8f);
        } else if (nearest && nearest->phase - m_phase < 0.75f * kPi) { // hammering on the key does not help
            m_word = "WAIT FOR IT";
            m_wordColor = hud::kPink;
            m_wordAge = 0.0f;
            earn(-0.12f);
            stage.fx.miss();
        }
    }
    for (Note& note : m_notes) {
        if (note.state == 0 && m_phase - note.phase > m_tune.window * speed) {
            note.state = 2;
            slack(stage);
        } else if (note.state == 1) {
            const float late = (m_phase - note.letGo) / speed;
            if (!input.actionHeld || late > m_tune.window + 0.06f) {
                note.state = 2;
                m_holding = false;
                if (std::abs(late) < m_tune.window + 0.06f) {
                    judge(stage, note, late, true);
                    for (Prey& prey : m_prey) {
                        if (&m_notes[prey.note] == &note)
                            prey.shot = 1.0f; // the ship itself is the ball, see updatePrey()
                    }
                } else {
                    slack(stage);
                }
            } else {
                m_glow = 1.0f;
                stage.fx.trail(onShip(stage, {0.0f, 2.4f, 14.0f}), 0.8f);
            }
        }
    }
    if (m_phase > kPi * (static_cast<float>(kLastPass) + 0.5f)) {
        m_big = 1;
        teach(kHeaveLesson);
        m_bigTime = m_bigReal = 0.0f;
        m_bigHit = false;
    }
}

void PirateShip::burst(Stage& stage, Prey& prey)
{
    Fx& fx = stage.fx;
    const bool loot = m_notes[prey.note].letGo > 0.0f;
    prey.hit = 0.0f;
    const glm::vec3 where = in(stage, prey.at + glm::vec3(0.0f, loot ? 0.5f : 3.0f, 0.0f));
    if (loot) {
        fx.firework(where, kGold);
        for (const glm::vec3& color : {kGold, kCrimson, kTeal})
            fx.shatter(where, 2.0f, 24, color, 1.1f);
        fx.word("HO!", where, hud::kOrange, 0.8f);
        fx.score(120, where);
        fx.sound(Sound::PowerUp, 0.6f);
        fx.shake(0.3f);
    } else {
        fx.explosion(where, 2.4f);
        fx.shatter(where, 1.5f, 26, srgb(0x8E35D6), 1.0f);
        fx.splash(in(stage, prey.at), 1.8f);
        fx.soundAt(Sound::Explosion, where, 0.5f);
    }
}

void PirateShip::updatePrey(Stage& stage, float dt)
{
    Fx& fx = stage.fx;
    for (Prey& prey : m_prey) {
        const Note& note = m_notes[prey.note];
        if (prey.hit >= 0.0f) {
            prey.hit += dt;
            continue;
        }
        if (note.letGo == 0.0f) {
            if (prey.shot >= 0.0f) {
                prey.shot += dt / kBallTime;
                fx.trail(in(stage, glm::mix(prey.muzzle, prey.at + glm::vec3(0.0f, 3.0f, 0.0f), std::min(prey.shot, 1.0f)) + glm::vec3(0.0f, 20.0f * prey.shot * std::max(1.0f - prey.shot, 0.0f), 0.0f)), 0.8f);
                if (prey.shot >= 1.0f)
                    burst(stage, prey);
            } else if (note.state == 2) {
                prey.lost += dt;
            }
            continue;
        }
        // Treasure hangs where the end of the ship will be when the key has to be let go. The ship takes it along, and
        // letting go bursts it; whoever lets go early sees it burst when the two meet.
        const bool stern = note.pass % 2 != 0;
        if (note.state == 0)
            prey.at = glm::vec3(hanging(m_swing * std::sin(note.letGo)) * glm::vec4(0.0f, stern ? 1.8f : 2.9f, stern ? -13.3f : 15.2f, 1.0f));
        const bool passed = m_phase > note.letGo + 0.2f * kPi;
        const bool missed = note.state == 2 && (prey.shot < 0.0f || (passed && !prey.caught));
        if (prey.caught && !missed) {
            prey.at = glm::vec3(shipPose() * glm::vec4(prey.grip, 1.0f));
            if (prey.shot >= 0.0f)
                burst(stage, prey);
        } else if (missed) { // away, out of the circle of the ship
            prey.lost += dt;
            prey.at += (glm::normalize(prey.at - glm::vec3(0.0f, kPivot, 0.0f)) + glm::vec3(0.0f, 0.5f, 0.0f)) * (14.0f + 60.0f * prey.lost) * dt;
        } else if (m_phase > note.phase - 0.5f) {
            const Solid box = chest(prey);
            for (const Solid& part : shipSolids(shipPose())) {
                if (!touch(part, box))
                    continue;
                if (prey.shot >= 0.0f) {
                    burst(stage, prey);
                } else {
                    prey.caught = true;
                    prey.grip = glm::vec3(glm::inverse(shipPose()) * glm::vec4(prey.at, 1.0f));
                    fx.shatter(in(stage, prey.at), 0.8f, 10, kGold, 0.6f);
                    fx.soundAt(Sound::Pickup, in(stage, prey.at), 0.5f);
                }
                break;
            }
        }
    }
}

// The last heave. Whoever hits it sees the ship stand on its head, and a second one tips it over.
void PirateShip::updateBigSwing(Stage& stage, const Input& input, float dt)
{
    Fx& fx = stage.fx;
    m_bigTime += dt;
    const float real = std::min(dt / m_scale, 0.05f);
    const auto next = [&](int part) {
        m_big = part;
        m_bigTime = m_bigReal = 0.0f;
        m_scale = 1.0f;
    };
    const auto swingOut = [&] {
        m_theta = m_armTheta = m_swing * std::sin(m_phase);
        m_phase += phaseSpeed() * dt;
        approach(m_swing, 0.12f, 0.9f, dt);
    };
    switch (m_big) {
    case 1: {
        const float big = kPi * static_cast<float>(kBigPass);
        const float speed = phaseSpeed();
        const float left = (big - m_phase) / speed;
        m_scale = left < 0.42f ? 0.4f : 1.0f;
        if (m_scale < 1.0f)
            fx.slowMotion(m_scale, 0.06f);
        m_phase += speed * dt;
        m_theta = m_armTheta = m_swing * std::sin(m_phase);
        fx.speedLines(left < 0.42f ? 0.9f : 0.3f);
        if (input.action && std::abs(left) < m_tune.window) {
            const bool perfect = std::abs(left) < 0.05f;
            earn(perfect ? 2.0f : 1.5f);
            m_bigHit = true;
            m_phase = big;
            m_cheer = m_glow = 1.0f;
            fx.score(perfect ? 400 : 250, onShip(stage, {0.0f, 4.0f, 0.0f}));
            fx.impact(0.1f);
            fx.hitStop(0.12f);
            fx.shake(0.7f);
            fx.sound(Sound::WeakHit);
            fx.word("HEAVE!!", in(stage, {0.0f, kPivot + 11.0f, 0.0f}), hud::kGold, 1.4f);
            spray(stage, 2.0f);
            next(m_energy > 0.45f * static_cast<float>(m_notes.size()) ? 2 : 5);
        } else if (left < -m_tune.window) {
            slack(stage);
            next(5);
        }
        break;
    }
    case 2: { // runs out of speed on the way up
        constexpr float kClimb = 1.35f;
        const float t = std::min(m_bigTime / kClimb, 1.0f);
        m_theta = m_armTheta = kPi * (1.0f - std::pow(1.0f - t, 2.3f));
        fx.speedLines(1.0f - t);
        for (int i = 0; i < 2 && t < 0.8f; ++i)
            fx.trail(onShip(stage, {stage.rng.range(-3.0f, 3.0f), -4.0f, -10.0f}), 1.1f);
        if (t >= 1.0f)
            next(3);
        break;
    }
    case 3: { // the ring closes; slow, but the time of the player goes on
        constexpr float kWait = 1.25f;
        m_scale = 0.22f;
        fx.slowMotion(m_scale, 0.08f);
        m_bigReal += real;
        m_theta = m_armTheta = kPi + 0.035f * std::sin(9.0f * m_bigReal);
        if (stage.rng.uniform() < 0.25f)
            fx.shatter(onShip(stage, {stage.rng.range(-3.0f, 3.0f), 1.0f, stage.rng.range(-8.0f, 6.0f)}), 0.3f, 1, kGold, 0.7f); // out of their pockets
        const float late = m_bigReal - kWait;
        if (input.action && late > -0.45f) {
            const bool perfect = std::abs(late) < 0.1f;
            earn(perfect ? 2.0f : 1.5f);
            fx.score(perfect ? 600 : 400, onShip(stage, {0.0f, 0.0f, 0.0f}));
            fx.impact(0.12f);
            fx.hitStop(0.12f);
            fx.shake(0.8f);
            fx.flash({1.0f, 0.9f, 0.5f}, 0.25f);
            fx.sound(Sound::PowerUp);
            fx.word("OVER THE TOP!", in(stage, {0.0f, kPivot + 8.0f, 0.0f}), hud::kGold, 1.35f);
            m_cheer = 1.0f;
            next(4);
        } else if (late > 0.45f) { // it falls back
            fx.word("OH NO...", in(stage, {0.0f, kPivot + 10.0f, 0.0f}), hud::kPink, 0.9f);
            m_phase = kPi * (static_cast<float>(kBigPass) + 0.5f);
            m_swing = kPi;
            next(5);
        }
        break;
    }
    case 4: { // three times round
        constexpr float kWhirl = 2.5f;
        const float t = std::min(m_bigTime / kWhirl, 1.0f);
        const float before = m_theta;
        m_theta = m_armTheta = kPi + 5.0f * kPi * (0.35f * t + 0.65f * smooth(t));
        fx.speedLines(1.0f);
        m_glow = 1.0f;
        for (const float z : {-11.0f, 14.0f})
            fx.trail(onShip(stage, {0.0f, z > 0.0f ? 2.0f : 5.0f, z}), 1.5f);
        const int turns = static_cast<int>(std::floor(m_theta / (2.0f * kPi)));
        if (turns != static_cast<int>(std::floor(before / (2.0f * kPi)))) {
            spray(stage, 1.7f);
            fx.shake(0.35f);
            const glm::vec3 sky = in(stage, {-14.0f + 14.0f * static_cast<float>(turns % 3), kPivot + 15.0f, 6.0f});
            fx.firework(sky, turns % 2 ? kCrimson : kGold);
        }
        if (t >= 1.0f) {
            spray(stage, 2.4f);
            fx.impact(0.08f);
            fx.shake(0.7f);
            fx.word("HOORAY!", onShip(stage, {0.0f, 9.0f, 0.0f}), hud::kOrange, 1.2f);
            fx.sound(Sound::Win, 0.5f);
            for (int i = 0; i < 4; ++i)
                later(0.1f + 0.22f * static_cast<float>(i), [i](Stage& s) {
                    const std::array<glm::vec3, 4> colors{{kGold, kTeal, kCrimson, srgb(0xB04CF0)}};
                    s.fx.firework(in(s, {-18.0f + 12.0f * static_cast<float>(i), kPivot + 14.0f + 4.0f * static_cast<float>(i % 2), 4.0f}), colors[static_cast<size_t>(i)]);
                });
            m_phase = 0.0f;
            m_swing = 1.0f;
            next(5);
        }
        break;
    }
    default:
        swingOut();
        if (m_bigTime > 2.0f && m_bite < 0.0f) // a shark that still waits has to go without
            m_over = true;
    }
}

// Out of the sea at the side of the camera, against the hull, and back tail first.
glm::mat4 PirateShip::sharkPose(float t) const
{
    const glm::vec3 low(-10.0f, -9.0f, -20.0f), at(-3.2f, 3.4f, -9.5f), back(-8.0f, -11.0f, -20.0f);
    const float rise = std::min(t / kSharkRise, 1.0f), fall = std::max(t - kSharkRise, 0.0f) / 0.7f;
    glm::vec3 p = glm::mix(low, at, 1.0f - (1.0f - rise) * (1.0f - rise));
    p.y += 3.0f * rise * (1.0f - rise);
    p += (back - at) * fall + glm::vec3(0.0f, 9.0f * fall * (1.0f - fall), 0.0f);
    const float nose = glm::mix(1.0f, 0.35f, rise) + 0.9f * smooth(fall);
    return moved(p) * turned(std::atan2(at.x - low.x, at.z - low.z), kUp) * turned(-nose, {1.0f, 0.0f, 0.0f}) * turned(0.25f * std::sin(26.0f * fall) * (1.0f - std::min(fall, 1.0f)), {0.0f, 0.0f, 1.0f});
}

// Whoever lets the ship hang gets a visitor. It leaves the water so that it meets the ship at its lowest point.
void PirateShip::updateShark(Stage& stage, float dt)
{
    constexpr float kJump = 1.15f;
    if (m_bite < -1.5f) {
        approach(m_fin, 1.0f, 2.0f, dt);
        const float left = (std::ceil(m_phase / kPi) * kPi - m_phase) / phaseSpeed();
        if ((m_big > 1 && m_big < 5) || left > kSharkRise || left < 0.8f * kSharkRise)
            return;
        m_bite = kSharkRise - left;
        stage.fx.splash(in(stage, {-9.0f, 0.0f, -18.0f}), 3.0f);
        return;
    }
    if (m_bite < 0.0f) {
        approach(m_fin, m_lazy ? static_cast<float>(m_lazy) / static_cast<float>(m_tune.lazy) : 0.0f, 2.0f, dt);
        return;
    }
    const float before = m_bite;
    m_bite += dt;
    if (before < kSharkRise && m_bite >= kSharkRise) {
        const glm::vec3 mouth(sharkPose(kSharkRise) * glm::vec4(0.0f, 0.0f, 5.0f, 1.0f));
        if (distance(shipSolids(shipPose()), mouth) < 1.8f) {
            const glm::vec3 where = in(stage, mouth);
            m_bitten = true;
            if (!forgiven(stage, Rule::Shark, "It took your oars.  [SPACE] on the red marks keeps it away"))
                stage.fx.hurt(where);
            stage.fx.word("CHOMP!", where + way(stage, {0.0f, 9.0f, 0.0f}), hud::kRed, 1.3f);
            stage.fx.impact(0.08f);
            stage.fx.hitStop(0.1f);
            stage.fx.shake(0.5f);
            stage.fx.shatter(where, 3.0f, 50, kWood, 1.2f);
            stage.fx.shatter(where, 2.0f, 20, kTeal, 1.0f); // its oars
            m_swing *= 0.8f;
        }
    }
    if (m_bite > kJump) {
        stage.fx.splash(in(stage, {-8.0f, 0.0f, -20.0f}), 2.5f);
        m_bite = -1.0f;
        m_lazy = 0;
        m_fin = 0.0f;
    }
}

// ---------------------------------------------------------------- round 2

void PirateShip::beginDeck(Stage& stage)
{
    m_threats.clear();
    m_returned.clear();
    m_lane = m_duck = m_stun = 0.0f;
    m_laneWish = 0;
    m_slash = -1.0f;
    m_struck = false;
    m_hat = true;
    m_good = 0;
    m_tilt = 0.0f;
    m_enemySide = 10.0f;
    m_enemyWish = 1.0f;
    m_squash = m_ready = m_boomShake = m_hatDrop = 0.0f;
    m_push = {};
    m_enemyHurt = m_enemySink = 0.0f;
    m_rally = -1;
    m_rallyMisses = 0;
    m_sunk = false;
    const auto side = [&] { return stage.rng.uniform() < 0.5f ? -1.0f : 1.0f; };
    const auto barrels = [&](float time, int count) {
        constexpr std::array<int, 3> kPairs{3, 5, 6};
        const int lanes = count == 1 ? 2 : kPairs[static_cast<size_t>(stage.rng.next() % 3)];
        m_threats.push_back({Kind::Barrels, time, lanes, side()});
        m_threats.back().gold = count == 2;
        m_threats.back().free = m_threats.back().freeLane();
    };
    const auto explain = [&](const Lesson& lesson) { // before the last one: it is read before that one comes
        m_threats.back().lesson = &lesson;
    };
    const float pause = m_tune.read; // free time in which nothing is under way
    float t = m_tune.roll + pause;
    // First one thing after another...
    const float gap = m_tune.gap;
    barrels(t, 1);
    explain(kBarrelLesson);
    barrels(t += std::max(1.8f * gap, 1.08f), 2);
    barrels(t += std::max(1.6f * gap, 0.96f), 2);
    float from = side(); // the boom always comes back from where it has gone
    float free = 0.0f; // it has to come to rest before
    const auto boom = [&] {
        t = std::max(t, free);
        free = t + m_tune.boom + 0.84f;
        m_threats.push_back({Kind::Boom, t, 0, from});
        from = -from;
    };
    t += 0.6f + pause + m_tune.boom - 0.6f; // its run-up is short
    boom();
    explain(kBoomLesson);
    t += 1.8f * gap;
    boom();
    t += 0.6f + pause + m_tune.shot - 2.5f * gap;
    for (int i = 0; i < 3; ++i) {
        m_threats.push_back({Kind::Ball, t += (i ? 1.7f : 2.5f) * gap, 0, side()});
        if (i == 0)
            explain(kBallLesson);
    }
    // ...then all of them.
    t += 0.7f * pause;
    Kind last = Kind::Ball;
    for (int i = 0; i < m_tune.mixed; ++i) {
        Kind kind = static_cast<Kind>(stage.rng.next() % 3);
        if (kind == last)
            kind = static_cast<Kind>((static_cast<int>(kind) + 1) % 3);
        float wait = gap * (i % 2 ? 1.35f : 1.6f);
        if (kind == Kind::Barrels) // nothing may cross them in the air
            wait = std::max(wait, m_tune.roll + 0.2f);
        t += wait;
        last = kind;
        if (kind == Kind::Barrels)
            barrels(t, 2);
        else if (kind == Kind::Boom)
            boom();
        else
            m_threats.push_back({kind, t, 0, side()});
        if (i == 0)
            explain(kDeckLesson);
    }
    most(static_cast<float>(m_threats.size()) + static_cast<float>(m_tune.rallies));
}

float PirateShip::boomAngle(const Threat& boom) const
{
    const float t = m_clock - boom.time;
    const float back = 1.2f + 0.14f * (smooth((t + m_tune.boom) / 0.6f) - smooth((t - 0.42f) / 0.4f)); // it takes a run-up
    return boom.side * back * (1.0f - 2.0f * smooth((t + 0.42f) / 0.84f));
}

Solid PirateShip::boomSolid(const Threat& boom) const
{
    return {moved({0.0f, kBoomY, kMastZ}) * turned(boomAngle(boom), kUp) * moved({0.0f, 0.1f, -0.5f * kBoomLength}), {0.34f, 0.42f, 0.5f * kBoomLength}};
}

Solid PirateShip::body() const
{
    const float half = 0.5f * 3.75f * crouch();
    return {moved(captain() + glm::vec3(0.0f, half, 0.0f)), {0.85f, half, 0.8f}};
}

// Tossed over the mast's foot by the two in the bow, then it rolls. late: seconds since it was next to the captain.
glm::vec3 PirateShip::barrelAt(const Threat& threat, int lane, float late) const
{
    const float t = 1.0f + late / m_tune.roll;
    const float goal = -kLane * static_cast<float>(lane);
    const int other = threat.lanes & ~2; // the one in the middle takes the free side of the mast
    const float past = lane ? -static_cast<float>(lane) : other == 1 ? -1.0f : other == 4 ? 1.0f : threat.side;
    glm::vec3 p;
    if (t < kTossed) {
        const float s = std::max(t, 0.0f) / kTossed, way = (8.4f - kLands) * s;
        p = {0.0f, 6.4f + 0.857f * way - 0.343f * way * way, 8.4f - way};
    } else {
        const float u = (t - kTossed) / (1.0f - kTossed), way = (u < 1.0f ? 0.6f * u + 0.4f * u * u : 1.0f + 1.4f * (u - 1.0f)) * (kLands - kCaptainZ), hop = 2.2f - way;
        p = {0.0f, kBarrelRadius + 0.05f + (hop > 0.0f ? 0.42f * way * hop / 1.21f : 0.0f), kLands - way};
    }
    p.x = glm::mix(glm::mix(1.15f, 1.8f, smooth((8.4f - p.z) / 1.2f)) * past, goal, lane ? smooth((5.4f - p.z) / 3.0f) : smooth((5.2f - p.z) / 3.4f));
    return p;
}

glm::vec3 PirateShip::pathOf(const Stage& stage, float share, float side, int lane) const
{
    const glm::vec3 gun = in(stage, enemyAt() + glm::vec3(-7.2f, 3.0f, 0.0f)), rigging = onShip(stage, {-1.95f * side, 6.7f, 6.7f});
    const glm::vec3 to = onShip(stage, laneSpot(lane) + glm::vec3(0.0f, 3.1f, kReach));
    const glm::vec3 ahead = glm::mat3(shipPose()) * glm::vec3(0.0f, -3.0f, -4.2f), past = way(stage, ahead), // straight on beside the mast
                    home = way(stage, glm::mat3(shipPose()) * glm::vec3(0.0f, -2.0f, -4.6f)); // and straight at his chest
    const auto curve = [](const glm::vec3& a, const glm::vec3& da, const glm::vec3& b, const glm::vec3& db, float t) {
        const float t2 = t * t, t3 = t2 * t;
        return (2.0f * t3 - 3.0f * t2 + 1.0f) * a + (t3 - 2.0f * t2 + t) * da + (3.0f * t2 - 2.0f * t3) * b + (t3 - t2) * db;
    };
    if (share < kRigging)
        return curve(gun, rigging - gun + glm::vec3(0.0f, 4.0f, 0.0f), rigging, past * (kRigging / (1.0f - kRigging)), share / kRigging);
    const float t = (share - kRigging) / (1.0f - kRigging);
    return t < 1.0f ? curve(rigging, past, to, home, t) : to + (t - 1.0f) * home;
}

bool PirateShip::meets(const Stage& stage, const glm::vec3& was, const glm::vec3& p, float radius) const
{
    const glm::mat4 ship = glm::inverse(frameOf(stage) * shipPose());
    const glm::vec3 a(ship * glm::vec4(was, 1.0f)), b(ship * glm::vec4(p, 1.0f));
    const Solid man = body();
    for (int i = 0; i <= 4; ++i) {
        if (touch(man, glm::mix(a, b, 0.25f * static_cast<float>(i)), radius))
            return true;
    }
    return false;
}

void PirateShip::dodged(Stage& stage, const char* praise, int points)
{
    earn(1.0f);
    ++m_good;
    m_cheer = 1.0f;
    const glm::vec3 where = onShip(stage, captain() + glm::vec3(0.0f, 4.0f, 0.0f));
    stage.fx.score(points, where);
    if (praise)
        stage.fx.word(praise, where + way(stage, {4.0f, 2.0f, 0.0f}), hud::kTeal, 0.7f);
    if (!m_hat && m_good >= m_tune.hatAfter) {
        m_hat = true;
        m_hatDrop = 1.0f;
        stage.fx.word("HAT'S BACK!", where, hud::kGold, 0.8f);
        stage.fx.sound(Sound::PowerUp, 0.6f);
    }
}

// The first blow only costs the hat, each one after it a heart. A few good moves bring the hat back.
void PirateShip::strikeDown(Stage& stage, Rule rule, const char* why, const glm::vec3& where, const glm::vec3& push)
{
    m_stun = 0.35f;
    m_push = push;
    m_good = 0;
    stage.fx.miss();
    stage.fx.word(why, where, hud::kRed, 1.0f);
    stage.fx.hitStop(0.08f);
    const char* advice = rule == Rule::Barrel ? "[A] [D] go where no red arrows are" : rule == Rule::Boom ? "hold [S] as soon as you see DUCK!" : "[SPACE] when the red ring reaches the white one";
    if (forgiven(stage, rule, advice)) {
        stage.fx.shake(0.4f);
        stage.fx.soundAt(Sound::MonsterHurt, where, 0.6f);
    } else if (m_hat) {
        m_hat = false;
        m_hatAt = captain() + glm::vec3(0.0f, 3.2f, 0.0f);
        m_hatSpeed = {push.x < 0.0f || (push.x == 0.0f && m_lane < 0.0f) ? -8.0f : 8.0f, 11.0f, -0.5f}; // over the rail
        stage.fx.shake(0.4f);
        stage.fx.soundAt(Sound::MonsterHurt, where, 0.6f);
    } else {
        stage.fx.hurt(where);
        stage.fx.impact(0.07f);
        m_hat = m_tune.newHat; // otherwise he has to earn it
        m_hatDrop = 1.0f;
    }
}

void PirateShip::updateDeck(Stage& stage, const Input& input, float dt)
{
    Fx& fx = stage.fx;
    if (input.down) {
        // he stays where he is
    } else {
        m_laneWish = (input.right ? 1 : 0) - (input.left ? 1 : 0);
    }
    m_stun = std::max(m_stun - dt, 0.0f);
    approach(m_duck, input.down ? 1.0f : 0.0f, 22.0f, dt);
    approach(m_lane, kLane * static_cast<float>(m_laneWish), 15.0f, dt);
    m_squash = std::max(m_squash - 2.2f * dt, 0.0f);
    m_boomShake = std::max(m_boomShake - 2.5f * dt, 0.0f);
    m_hatDrop = std::max(m_hatDrop - 4.0f * dt, 0.0f);
    approach(m_push, glm::vec3(0.0f), 7.0f, dt);
    if (input.action && m_slash < 0.0f) {
        m_slash = m_ready = 0.0f;
        m_struck = false;
        fx.sound(Sound::FishLeap, 0.4f);
    }
    // The blade is out and waits a little for a ball that is on its way: a hair too early is still a hit.
    bool strike = false;
    if (m_slash >= 0.0f) {
        const auto close = [](float late) { return late > -kEarly - 0.02f && late < 0.3f; };
        const bool coming = (m_rally >= 0 && m_rallyHome && m_rallyTime >= 0.0f && close((m_rallyTime - 1.0f) * m_rallyLength)) ||
                            std::any_of(m_threats.begin(), m_threats.end(), [&](const Threat& t) { return t.kind == Kind::Ball && t.state == 0 && close(m_clock - t.time); });
        m_ready += dt;
        strike = coming && !m_struck && m_ready < kEarly + 0.03f;
        m_slash = strike ? std::min(m_slash + dt, kBladeOut) : m_slash + dt;
        if (m_slash > kSlash)
            m_slash = -1.0f;
    }
    if (!m_hat) {
        m_hatSpeed.y -= 20.0f * dt;
        m_hatAt += m_hatSpeed * dt;
    }

    // The ship leans into what comes: the bow goes up when barrels roll, and down for the guns.
    float wish = 0.0f;
    float nearest = 9.0f;
    for (const Threat& t : m_threats) {
        const float left = t.time - m_clock;
        if (left > -0.1f && left < nearest) {
            nearest = left;
            wish = t.kind == Kind::Barrels ? 0.2f : t.kind == Kind::Ball ? -0.13f : 0.03f;
        }
    }
    if (m_rally >= 0)
        wish = -0.12f;
    approach(m_tilt, wish, 2.2f, dt);
    m_theta = m_armTheta = m_tilt + 0.055f * std::sin(1.9f * m_clock);
    // It crosses the bow only while nothing flies: a ball keeps to its side of the mast.
    if (m_rally < 0 && m_returned.empty() && std::none_of(m_threats.begin(), m_threats.end(), [&](const Threat& t) { return t.kind == Kind::Ball && t.state == 0 && t.time - m_clock < m_tune.shot + 1.2f; }))
        m_enemyWish = std::sin(0.23f * m_clock + 0.6f) > 0.0f ? 1.0f : -1.0f;
    approach(m_enemySide, 10.5f * m_enemyWish, 1.1f, dt);
    m_enemyHurt = std::max(m_enemyHurt - 2.0f * dt, 0.0f);

    const auto onDeck = [&](const glm::vec3& p) { return glm::vec3(glm::inverse(frameOf(stage) * shipPose()) * glm::vec4(p, 1.0f)); };
    for (Threat& threat : m_threats) {
        const float late = m_clock - threat.time;
        if (threat.lesson && late > -(threat.kind == Kind::Barrels ? m_tune.roll : threat.kind == Kind::Boom ? m_tune.boom : m_tune.shot) - m_tune.read + 0.6f)
            teach(*std::exchange(threat.lesson, nullptr));
        const float lead = threat.kind == Kind::Barrels ? m_tune.roll : threat.kind == Kind::Boom ? m_tune.boom : m_tune.shot;
        if (threat.state == 0 && !threat.warned && late > -lead) {
            threat.warned = true;
            if (threat.kind == Kind::Ball) {
                threat.side = m_enemySide > 0.0f ? 1.0f : -1.0f;
                threat.at = shotAt(stage, threat);
                fx.explosion(threat.at, 1.4f);
                fx.soundAt(Sound::Gunshot, threat.at, 0.9f);
            } else {
                fx.soundAt(threat.kind == Kind::Boom ? Sound::TrackBreak : Sound::Splash, onShip(stage, {0.0f, 2.0f, 6.0f}), 0.35f);
            }
        }
        if (threat.kind == Kind::Barrels) {
            for (int lane = -1; lane <= 1; ++lane) {
                if (!threat.warned || !(threat.lanes & (1 << (lane + 1))))
                    continue;
                const glm::vec3 p = barrelAt(threat, lane, late);
                if (threat.state == 0 && touch(body(), Solid{moved(p), {1.05f, 0.9f, 0.9f}})) {
                    threat.state = 2;
                    threat.broken |= 1 << (lane + 1);
                    fx.shatter(onShip(stage, p), 1.5f, 30, srgb(0xE0852F), 0.7f);
                    const float beside = m_lane + p.x; // from the barrel to him, in lanes to the right
                    strikeDown(stage, Rule::Barrel, "BONK!", onShip(stage, 0.5f * (p + captain()) + glm::vec3(0.0f, 1.2f, 0.0f)), {std::abs(beside) > 0.9f ? (beside > 0.0f ? -0.7f : 0.7f) : 0.0f, 0.0f, -1.3f});
                } else if (p.z < -4.75f) { // against the wall of the cabin
                    threat.broken |= 1 << (lane + 1);
                    fx.shatter(onShip(stage, p), 1.3f, 12, srgb(0xE0852F), 0.35f); // right in front of the camera
                    fx.soundAt(Sound::TrackBreak, onShip(stage, p), 0.4f);
                    fx.shake(0.12f);
                }
            }
            threat.lanes &= ~threat.broken;
            if (threat.gold && late > 0.0f) {
                const glm::vec3 p = barrelAt(threat, threat.free, late - kCoinLate);
                if (touch(body(), Solid{moved(p), {1.4f, 1.3f, 0.5f}})) {
                    threat.gold = false;
                    const glm::vec3 at = onShip(stage, p);
                    fx.score(50, at);
                    fx.shatter(at, 0.8f, 14, kGold, 0.6f);
                    fx.sound(Sound::Pickup, 0.7f);
                } else if (p.z < -5.0f) {
                    threat.gold = false;
                    fx.sparks(onShip(stage, p), way(stage, kUp), 8);
                }
            }
            if (threat.state == 0 && late > barrelClear()) {
                threat.state = 1;
                dodged(stage, nullptr, 60);
            }
        } else if (threat.kind == Kind::Boom) {
            if (threat.state != 0 || !threat.warned || late < -0.42f)
                continue;
            fx.speedLines(0.25f);
            const Solid wood = boomSolid(threat);
            const float over = (kMastZ - kCaptainZ) * std::tan(glm::clamp(boomAngle(threat), -1.3f, 1.3f)); // where it is at his height of the deck
            if (touch(body(), wood)) {
                threat.state = 2;
                m_squash = m_boomShake = 1.0f; // it presses him down and goes on over him
                strikeDown(stage, Rule::Boom, "CLONK!", onShip(stage, captain() + glm::vec3(0.6f * threat.side, kBoomY + 0.3f, 0.0f)), {-0.9f * threat.side, 0.0f, 0.0f});
            } else if ((m_lane - over) * threat.side > 1.4f) {
                threat.state = 1;
                dodged(stage, "WHOOSH", 70);
                fx.streak(onShip(stage, captain() + glm::vec3(2.0f * threat.side, kBoomY, 0.0f)), onShip(stage, captain() + glm::vec3(-3.0f * threat.side, kBoomY, 0.0f)), 0.2f);
            }
        } else if (threat.state == 0 && threat.warned) {
            const glm::vec3 was = threat.at, p = shotAt(stage, threat);
            threat.at = p;
            fx.trail(p, 0.45f);
            if (strike && late > -0.02f && (m_slash >= kBladeOut - 0.001f || late > 0.02f) && std::abs(m_lane) < 1.6f) {
                const bool perfect = std::abs(late - m_ready) < 0.09f; // when the key came
                threat.state = 1;
                strike = false;
                m_struck = true;
                m_slash = kBladeOut;
                m_returned.push_back({shareOf(1.0f + late / m_tune.shot, m_tune.shot), threat.side});
                fx.hitStop(0.06f);
                fx.shake(0.3f);
                fx.sparks(p, way(stage, {1.0f, 0.3f, 0.0f}), 40);
                fx.sound(Sound::WeakHit, 0.9f);
                dodged(stage, perfect ? "CLANG!" : "CLANK", perfect ? 120 : 80);
            } else if (meets(stage, was, p, kBallRadius)) {
                threat.state = 2;
                fx.explosion(p, 1.6f);
                strikeDown(stage, Rule::Ball, "KABOOM!", p, {0.0f, 0.0f, -1.2f});
            } else if (late > 0.0f && onDeck(p).y < kBallRadius) { // he has stepped aside: the planks get it
                threat.state = 1;
                fx.explosion(p, 1.1f);
                fx.shatter(p, 0.8f, 16, kPlank, 0.6f);
                fx.soundAt(Sound::Explosion, p, 0.5f);
                dodged(stage, nullptr, 40);
                earn(-0.4f);
            }
        }
    }
    for (auto it = m_returned.begin(); it != m_returned.end();) {
        it->share -= 1.9f * dt;
        const glm::vec3 p = returnedAt(stage, *it);
        fx.trail(p, 0.8f);
        if (it->share <= 0.0f) {
            fx.explosion(p, 2.6f);
            fx.shatter(p, 2.0f, 40, srgb(0x8E35D6), 1.3f);
            fx.soundAt(Sound::Explosion, p, 0.7f);
            m_enemyHurt = 1.0f;
            it = m_returned.erase(it);
        } else {
            ++it;
        }
    }

    const bool allDone = std::all_of(m_threats.begin(), m_threats.end(), [](const Threat& t) { return t.state != 0; });
    if (allDone && m_rally < 0 && m_clock > m_threats.back().time + 1.0f) {
        m_rally = 0;
        m_rallyHome = true;
        m_rallyLength = m_tune.rally + 0.4f;
        m_rallyTime = (1.0f - m_tune.read) / m_rallyLength;
        teach(kBombLesson);
        m_rallyLane = 0;
        m_rallySide = m_enemyWish;
        fx.word("THE BIG ONE!", onShip(stage, {0.0f, 6.5f, 4.0f}), hud::kRed, 1.0f);
        fx.soundAt(Sound::BossRoar, in(stage, enemyAt()), 0.6f);
    }
    if (m_rally >= 0)
        updateRally(stage, strike, dt);
}

// The first and the last one come to the middle, those between them to the sides: run, then strike.
void PirateShip::aimRally(Stage& stage)
{
    if (m_rally == 0 || m_rally >= m_tune.rallies - 1)
        m_rallyLane = 0;
    else
        m_rallyLane = m_rallyLane ? -m_rallyLane : stage.rng.uniform() < 0.5f ? -1 : 1;
}

// One huge bomb goes back and forth, faster each time, until it is too much for the enemy.
void PirateShip::updateRally(Stage& stage, bool strike, float dt)
{
    Fx& fx = stage.fx;
    if (m_sunk || m_rallyMisses >= 3) {
        if (!m_sunk && m_rest == 0.0f)
            fx.word("IT GETS AWAY!", in(stage, enemyAt() + glm::vec3(0.0f, 12.0f, 0.0f)), hud::kViolet, 0.9f);
        m_rest += dt;
        if (m_sunk) {
            m_enemySink += dt;
            if (m_enemySink < 1.6f && stage.rng.uniform() < 0.25f)
                fx.explosion(in(stage, enemyAt() + glm::vec3(stage.rng.range(-3.0f, 3.0f), stage.rng.range(0.0f, 10.0f), stage.rng.range(-9.0f, 9.0f))), stage.rng.range(1.0f, 2.4f));
        }
        m_over = m_rest > 2.6f;
        return;
    }
    const float before = m_rallyTime;
    m_rallyTime += dt / m_rallyLength;
    if (before < 0.0f && m_rallyTime >= 0.0f) {
        const glm::vec3 gun = m_rallyAt = bombAt(stage);
        fx.explosion(gun, 2.4f);
        fx.soundAt(Sound::Explosion, gun, 0.8f);
        fx.shake(0.3f);
    }
    if (m_rallyTime < 0.0f)
        return;
    const glm::vec3 was = m_rallyAt, p = bombAt(stage);
    m_rallyAt = p;
    fx.trail(p, 1.1f);
    const float late = (m_rallyTime - 1.0f) * m_rallyLength;
    if (m_rallyHome) {
        const bool last = m_rally == m_tune.rallies - 1;
        if (last && late > -0.4f) {
            fx.slowMotion(0.4f, 0.06f);
            fx.speedLines(0.8f);
        }
        const bool there = meets(stage, was, p, kBombRadius);
        const float floor = glm::vec3(glm::inverse(frameOf(stage) * shipPose()) * glm::vec4(p, 1.0f)).y;
        if (strike && late > -0.02f && (m_slash >= kBladeOut - 0.001f || late > 0.02f) && std::abs(m_lane - kLane * static_cast<float>(m_rallyLane)) < 1.5f) {
            const bool perfect = std::abs(late - m_ready) < 0.09f;
            m_struck = true;
            m_slash = kBladeOut;
            ++m_rally;
            earn(perfect ? 1.0f : 0.85f);
            m_cheer = 1.0f;
            fx.score((perfect ? 100 : 70) + 50 * m_rally, p);
            fx.sparks(p, way(stage, {1.0f, 0.3f, 0.0f}), 60);
            fx.shake(0.45f);
            fx.sound(Sound::WeakHit);
            fx.hitStop(last ? 0.12f : 0.07f);
            if (last) {
                fx.impact(0.12f);
                fx.word("SMASH!", p, hud::kGold, 1.5f);
            } else {
                fx.word("CLANG!", p, hud::kOrange, 0.7f + 0.12f * static_cast<float>(m_rally));
            }
            m_rallyFrom = shareOf(m_rallyTime, m_rallyLength);
            m_rallyHome = false;
            m_rallyTime = 0.0f;
            m_rallyLength = m_rally == 1 ? 1.8f : std::max(1.1f - 0.1f * static_cast<float>(m_rally), 0.6f);
            if (m_rally == 1)
                teach(kSideLesson);
        } else if (there || (late > 0.0f && floor < kBombRadius)) {
            fx.explosion(p, 2.6f);
            fx.soundAt(Sound::Explosion, p, 0.8f);
            fx.shake(0.4f);
            const float away = m_lane - kLane * static_cast<float>(m_rallyLane);
            if (there || std::abs(away) < kBlast) {
                strikeDown(stage, Rule::Bomb, "KABOOM!", p, {std::abs(away) < 0.8f ? 0.0f : away > 0.0f ? -1.0f : 1.0f, 0.0f, -1.2f});
            } else {
                fx.miss();
                fx.word("KABOOM!", p, hud::kOrange, 0.9f);
            }
            ++m_rallyMisses;
            m_rallyLength = m_tune.rally;
            m_rallyTime = -1.5f / m_rallyLength;
        }
    } else if (m_rallyTime >= 1.0f) {
        const glm::vec3 enemy = p;
        if (m_rally >= m_tune.rallies) {
            m_sunk = m_cut = true;
            m_rest = 0.0f;
            fx.impact(0.14f);
            fx.hitStop(0.12f);
            fx.shake(1.0f);
            fx.flash({1.0f, 0.85f, 0.4f}, 0.3f);
            fx.slowMotion(0.45f, 0.7f);
            fx.word("SUNK!", enemy + glm::vec3(0.0f, 5.0f, 0.0f), hud::kGold, 1.6f);
            fx.soundAt(Sound::MonsterDown, enemy, 1.0f);
            fx.score(800, enemy);
            for (int i = 0; i < 5; ++i) {
                const glm::vec3 off(stage.rng.range(-3.0f, 3.0f), 3.0f * static_cast<float>(i), stage.rng.range(-9.0f, 9.0f));
                later(0.09f * static_cast<float>(i), [this, off](Stage& s) {
                    const glm::vec3 at = in(s, glm::vec3(47.0f, 3.0f, m_enemySide) + off);
                    s.fx.explosion(at, 4.0f);
                    s.fx.soundAt(Sound::Explosion, at, 0.6f);
                    s.fx.shatter(at, 4.0f, 60, srgb(0x8E35D6), 2.0f);
                });
            }
            fx.splash(in(stage, enemyAt()), 6.0f);
            for (int i = 0; i < 3; ++i)
                later(0.7f + 0.35f * static_cast<float>(i), [i](Stage& s) { s.fx.firework(in(s, {30.0f, 22.0f, -14.0f + 14.0f * static_cast<float>(i)}), i == 1 ? kGold : kCrimson); });
        } else { // the enemy hits it back
            fx.sparks(enemy, way(stage, {-1.0f, 0.4f, 0.0f}), 40);
            fx.soundAt(Sound::MonsterHurt, enemy, 0.6f);
            m_enemyHurt = 1.0f;
            m_rallyHome = true;
            m_rallyTime = 0.0f;
            aimRally(stage);
            m_rallyLength = m_tune.rally + (m_rally == 1 ? 0.7f : -0.07f * static_cast<float>(m_rally));
        }
    }
}

// ---------------------------------------------------------------- round 3

float PirateShip::speedFor(float reach) const
{
    const float c = std::cos(kLetGo), drop = start().y - kFloating;
    return std::sqrt(kFlightGravity * reach * reach / (2.0f * c * c * (reach * std::tan(kLetGo) + drop)));
}

void PirateShip::beginThrow(int number)
{
    if (number == 0)
        most(3.0f);
    m_throw = number;
    m_flight = Flight::Aim;
    m_flightTime = m_pull = m_pullPhase = 0.0f;
    m_aimLeft = kAimTime;
    teach(number == 0 ? kPinLesson : number == 1 ? kCastleLesson : kKrakenLesson);
    m_drag = m_pulled = false;
    m_loose = false;
    m_theta = m_armTheta = m_armSpeed = 0.0f;
    m_heading = m_pitch = m_roll = 0.0f;
    m_real = 0.0f;
    m_scale = 1.0f;
    m_hitSomething = m_done = m_skipped = false;
    m_knocked = 0;
    m_slaps.fill(0);
    m_ram = 0;
    m_pressed = -1.0f;
    m_dip = m_dipSpeed = 0.0f;
    m_strike.fill(0.0f);
    m_cut = true;
    m_pieces.clear();
    m_blobs.clear();
    m_botError = m_bot.range(-1.0f, 1.0f);
    const float side = m_bot.uniform() < 0.5f ? -1.0f : 1.0f;
    m_targetNear = number == 0 ? 0.0f : number == 1 ? -5.0f : 2.0f;
    m_targetSide = number == 0 ? m_tune.aside * side : number == 1 ? -m_tune.aside * side : 0.0f;
    m_kraken = number == 2 ? 0.02f : 0.0f;
    m_firstSlap = side;
    m_burst = m_bowl = false;

    const auto add = [&](int what, const glm::vec3& p, float radius, float half, int on = -1) {
        Piece piece;
        piece.what = what;
        piece.p = piece.home = target() + p;
        piece.radius = radius;
        piece.half = half;
        piece.on = on;
        if (what == 0)
            piece.q = glm::angleAxis(-0.5f * kPi, kUp); // they watch it come
        m_pieces.push_back(piece);
    };
    if (number == 0) { // ten pins, the point of the triangle in front
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i <= row; ++i)
                add(0, {-4.4f + 2.9f * static_cast<float>(row), 3.85f, 3.0f * (static_cast<float>(i) - 0.5f * static_cast<float>(row))}, 1.15f, 2.8f);
    } else if (number == 1) { // a castle of crates with three kegs of powder in it
        std::array<std::array<int, 4>, 4> top;
        for (auto& line : top)
            line.fill(-1);
        for (int level = 0; level < 4; ++level)
            for (int k = 0; k < 4; ++k)
                for (int depth = 0; depth < 2; ++depth) {
                    if ((level == 3 && k % 2) || (level == 2 && depth == 1 && k % 3 == 0))
                        continue;
                    const size_t a = static_cast<size_t>(k), b = static_cast<size_t>(depth);
                    const bool keg = depth == 0 && ((level == 0 && k == 1) || (level == 1 && k == 3) || (level == 2 && k == 0));
                    add(keg ? 2 : 1, {-2.0f + 2.75f * static_cast<float>(depth), 2.35f + 2.66f * static_cast<float>(level), 2.75f * (static_cast<float>(k) - 1.5f)}, 1.3f, 1.3f, top[a][b]);
                    top[a][b] = static_cast<int>(m_pieces.size()) - 1;
                }
    }
    // Coins lie on the way to the target.
    for (size_t i = 0; i < 2; ++i)
        m_slapX[i] = start().x + speedFor(wanted()) * std::cos(kLetGo) * slapTime(static_cast<int>(i)) + 3.0f;
    const float reach = wanted(), v = speedFor(reach);
    for (size_t i = 0; i < m_coins.size(); ++i) {
        const float t = reach / (v * std::cos(kLetGo)) * (0.2f + 0.17f * static_cast<float>(i));
        const float rise = v * std::sin(kLetGo) - kFlightGravity * t, pitch = 0.8f * std::atan2(rise, v * std::cos(kLetGo));
        const float z = number == 2 ? 0.0f : m_targetSide * std::min(0.35f + 0.33f * static_cast<float>(i), 1.0f);
        m_coins[i] = glm::vec4(start().x + v * std::cos(kLetGo) * t + 16.0f * std::cos(pitch), start().y + v * std::sin(kLetGo) * t - 0.5f * kFlightGravity * t * t + 16.0f * std::sin(pitch) + 2.5f, z, number == 2 ? 0.0f : 1.0f);
    }
}

void PirateShip::updateThrow(Stage& stage, const Input& input, float dt)
{
    Fx& fx = stage.fx;
    m_pointer = input.pointer;
    m_flightTime += dt;
    if (m_throw == 2 && !m_done)
        m_kraken = std::min(m_kraken + 0.9f * dt, 1.0f);
    if (m_loose) { // what is left of the ride swings on
        m_armSpeed += (-3.0f * std::sin(m_armTheta) - 0.5f * m_armSpeed) * dt;
        m_armTheta += m_armSpeed * dt;
    }
    m_dipSpeed += (-60.0f * m_dip - 5.0f * m_dipSpeed) * dt; // the raft rocks when it is hit
    m_dip += m_dipSpeed * dt;
    updatePieces(stage, dt);
    switch (m_flight) {
    case Flight::Aim: {
        if (!reading())
            m_aimLeft -= dt;
        if (input.pressed) {
            m_drag = true;
            m_dragFrom = input.pointer;
        }
        m_pulled = m_pulled || input.action; // a key still held from the card before does not count
        const float before = m_pull;
        bool go = false;
        if (m_drag) {
            const float wish = kMostPull * glm::clamp(glm::distance(input.pointer, m_dragFrom) / 230.0f, 0.0f, 1.0f);
            approach(m_pull, wish, 14.0f, dt);
            if (input.released || !input.held) {
                m_drag = false;
                go = m_pull > 0.12f;
            }
        } else if (m_pulled && input.actionHeld) { // up and down again until it is let go
            m_pullPhase += dt / m_tune.saw;
            const float saw = m_pullPhase - 2.0f * std::floor(0.5f * m_pullPhase);
            m_pull = kMostPull * (saw < 1.0f ? saw : 2.0f - saw);
        } else if (m_pulled) {
            m_pulled = false;
            go = m_pull > 0.12f;
            m_pullPhase = 0.0f;
        }
        if (static_cast<int>(12.0f * before) != static_cast<int>(12.0f * m_pull))
            fx.sound(Sound::Pickup, 0.1f + 0.12f * m_pull);
        m_theta = m_armTheta = -m_pull;
        if (go || m_aimLeft <= 0.0f) {
            m_flight = Flight::Swing;
            m_flightTime = 0.0f;
            fx.sound(Sound::Whistle, 0.5f);
        }
        break;
    }
    case Flight::Swing: {
        constexpr float kTime = 0.72f;
        const float t = std::min(m_flightTime / kTime, 1.0f);
        const float was = m_theta;
        m_theta = m_armTheta = glm::mix(-m_pull, kLetGo, t * t * (0.6f + 0.4f * t));
        fx.speedLines(0.7f * t);
        if (was < 0.0f && m_theta >= 0.0f)
            spray(stage, 1.5f);
        if (t >= 1.0f) {
            m_loose = true;
            m_at = start();
            m_velocity = speedFor(landing()) * glm::vec3(std::cos(kLetGo), std::sin(kLetGo), 0.0f);
            m_pitch = kLetGo;
            m_armSpeed = 0.3f;
            m_flight = Flight::Fly;
            m_flightTime = 0.0f;
            m_jaw = 1.0f;
            if (m_throw == 0)
                teach(kSteerLesson);
            fx.word("SNAP!", in(stage, start() + glm::vec3(4.0f, 19.0f, 0.0f)), hud::kGold, 1.0f);
            fx.hitStop(0.08f);
            fx.shake(0.5f);
            fx.soundAt(Sound::TrackBreak, in(stage, start()), 0.9f);
            for (const float s : {-4.6f, 4.6f}) {
                fx.sparks(onShip(stage, {s, 1.5f, 6.0f}), way(stage, {0.2f, 1.0f, 0.0f}), 30);
                fx.sparks(onShip(stage, {s, 1.5f, -6.0f}), way(stage, {-0.2f, 1.0f, 0.0f}), 30);
            }
        }
        break;
    }
    case Flight::Fly:
        fly(stage, input, dt);
        break;
    case Flight::Kegs: { // time almost stands still: light the fuses
        m_scale = 0.05f;
        fx.slowMotion(m_scale, 0.08f);
        m_real += std::min(dt / m_scale, 0.05f);
        m_at += m_velocity * dt;
        m_velocity.y -= kFlightGravity * dt;
        int left = 0;
        for (Piece& piece : m_pieces) {
            if (piece.what != 2 || piece.lit)
                continue;
            const glm::vec3 to = in(stage, piece.p) - input.aim.origin;
            const float away = glm::length(glm::cross(glm::normalize(to), input.aim.direction));
            if (input.pressed && glm::dot(to, input.aim.direction) > 0.0f && away < 0.062f) { // about 46 units of the canvas
                piece.lit = true;
                earn(0.2f);
                fx.score(150, in(stage, piece.p));
                fx.sparks(in(stage, piece.p + glm::vec3(0.0f, 1.4f, 0.0f)), kUp, 40);
                fx.sound(Sound::WeakHit, 0.9f);
                fx.shake(0.2f);
                break; // one click, one fuse
            }
            ++left;
        }
        if (std::none_of(m_pieces.begin(), m_pieces.end(), [](const Piece& p) { return p.what == 2 && !p.lit; }) && m_real < m_tune.kegs - 0.3f)
            m_real = m_tune.kegs - 0.3f;
        if (m_real > m_tune.kegs) {
            m_scale = 1.0f;
            m_flight = Flight::Fly;
        }
        break;
    }
    case Flight::Crash: {
        m_velocity *= std::exp(-1.5f * dt);
        m_at += m_velocity * dt;
        const bool lies = m_throw < 2 && keelOver(kRaftHalf) > -0.25f; // on the raft
        const float sunk = m_hitSomething || lies ? 0.0f : -4.0f * smooth(m_flightTime / 2.0f); // a miss goes down
        if (!lies)
            approach(m_at.y, kFloating + sunk + 0.35f * std::sin(2.1f * m_clock), 3.5f, dt);
        approach(m_pitch, m_hitSomething || lies ? (lies ? 0.0f : 0.05f * std::sin(1.7f * m_clock)) : -0.35f * smooth(m_flightTime / 1.5f), 3.0f, dt);
        approach(m_roll, m_hitSomething ? 0.0f : 0.4f, 2.0f, dt);
        approach(m_heading, 0.0f, 1.0f, dt);
        if (m_throw < 2)
            m_at.y += std::max(keelOver(kRaftHalf), 0.0f);
        collide(stage);
        if (!m_done && m_flightTime > (m_throw == 1 ? 1.4f : 1.1f))
            finishThrow(stage);
        if (m_done) {
            m_rest += dt;
            if (m_rest > (m_throw == 2 ? 3.0f : 1.5f)) {
                if (m_throw == 2) {
                    m_over = true;
                } else {
                    fx.flash({1.0f, 0.96f, 0.85f}, 0.25f);
                    beginThrow(m_throw + 1);
                }
            }
        }
        break;
    }
    }
}

void PirateShip::fly(Stage& stage, const Input& input, float dt)
{
    Fx& fx = stage.fx;
    const float left = untilHit();
    const bool onCourse = left > 0.0f && std::abs(m_at.z - m_targetSide) < 7.5f;
    m_scale = m_hitSomething ? 0.7f : m_throw == 2 && left < 0.55f && m_ram == 0 ? 0.25f : m_tune.flight;
    fx.slowMotion(m_scale, 0.08f);
    fx.speedLines(0.45f);
    const bool rammed = m_throw == 2 && ramming();
    const glm::vec3 was = m_at;
    m_velocity.y -= kFlightGravity * dt;
    const float steer = (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
    if (!m_hitSomething)
        approach(m_velocity.z, 17.0f * steer * smooth(m_flightTime / 0.25f), 8.0f, dt); // first it has to leave the frame
    m_at += m_velocity * dt;
    m_at.z = glm::clamp(m_at.z, -13.0f, 13.0f);
    approach(m_roll, 0.045f * m_velocity.z, 7.0f, dt);
    approach(m_heading, -0.03f * m_velocity.z, 7.0f, dt);
    approach(m_pitch, std::atan2(m_velocity.y, m_velocity.x) * 0.8f, 6.0f, dt);
    m_cut = m_throw == 2 && ramming() && !rammed;
    if (!m_bowl && bowling())
        m_bowl = m_cut = true;
    fx.trail(onShip(stage, {0.0f, 2.0f, -11.5f}), 1.1f);

    std::vector<Solid> solids = shipSolids(shipPose());
    for (glm::vec4& coin : m_coins) {
        if (coin.w > 0.0f && (distance(solids, glm::vec3(coin)) < 2.0f || distance(Solid{shipPose() * moved({0.0f, 6.0f, 0.0f}), {4.5f, 7.0f, 12.0f}}, glm::vec3(coin)) < 0.5f)) {
            coin.w = 0.0f;
            fx.score(80, in(stage, glm::vec3(coin)));
            fx.shatter(in(stage, glm::vec3(coin)), 1.0f, 16, kGold, 0.9f);
            fx.sound(Sound::Pickup, 0.7f);
        }
    }

    if (m_throw == 1 && !m_hitSomething && onCourse && m_real == 0.0f && left < 0.55f && m_at.y < 17.0f) {
        m_flight = Flight::Kegs;
        m_real = 0.0001f;
        m_cut = true;
        teach(kKegLesson);
        fx.word("LIGHT THE KEGS!", in(stage, target() + glm::vec3(0.0f, 16.0f, 0.0f)), hud::kRed, 1.0f);
        fx.sound(Sound::Whirlpool, 0.6f);
        return;
    }
    if (m_throw == 2) {
        for (int i = 0; i < 2; ++i) { // arms that come down over one half of the way
            int& slap = m_slaps[static_cast<size_t>(i)];
            const float side = slapSide(i);
            if (slap == 0 && m_flightTime < slapTime(i)) // it swims along with the ship until it strikes
                approach(m_slapX[static_cast<size_t>(i)], m_at.x + m_velocity.x * (slapTime(i) - m_flightTime) + 3.0f, 5.0f, dt);
            if (slap == 0 && grabs(i)) {
                slap = 2;
                const glm::vec3 where = in(stage, m_at + glm::vec3(3.0f, 2.0f, 5.0f * side));
                fx.word("SLAP!", where, hud::kRed, 1.1f);
                fx.shake(0.6f);
                fx.hitStop(0.08f);
                fx.shatter(where, 2.0f, 40, kWood, 1.2f);
                fx.soundAt(Sound::MonsterHurt, where, 0.8f);
                fx.miss();
                if (m_tune.slapHurts && !forgiven(stage, Rule::Slap, "[A] [D] fly the way of the green arrow, away from the !!"))
                    fx.hurt(where);
                m_velocity.z = -9.0f * side;
                m_roll = -0.7f * side;
            } else if (slap == 0 && m_flightTime > slapTime(i) + 0.1f) {
                slap = 1;
                const glm::vec3 where = in(stage, m_at + glm::vec3(4.0f, 2.0f, 0.0f));
                earn(0.2f);
                fx.score(150, where);
                fx.word("MISSED ME!", where, hud::kTeal, 0.7f);
            }
            // Down, and up again; from the hull it bounces back at once.
            float& strike = m_strike[static_cast<size_t>(i)];
            if (slap == 0)
                strike = smooth(1.0f - (slapTime(i) - m_flightTime) / 0.24f);
            else
                strike = std::max(strike - (slap == 2 ? 7.0f : 3.5f) * dt, 0.0f);
        }
        const float hitIn = m_pressed >= 0.0f ? 0.0f : untilRam();
        if (input.action && m_ram == 0 && hitIn < 0.5f) {
            m_ram = hitIn < 0.1f ? 1 : 2;
            m_jaw = 1.0f;
            if (m_ram == 1) {
                earn(0.4f);
                fx.score(500, in(stage, m_at));
            }
        }
        if (m_pressed < 0.0f && atKraken(solids)) {
            m_pressed = 0.0f;
            fx.sparks(in(stage, m_at + glm::vec3(kNose, 4.0f, 0.0f)), way(stage, {-1.0f, 0.5f, 0.0f}), 20);
        }
        if (m_pressed >= 0.0f) { // nose against nose: a last chance for the key, then it gives way
            m_at = was;
            m_pressed += dt / m_scale;
            if (m_ram != 0 || m_pressed > 0.22f) {
                burstKraken(stage);
                crash(stage, true);
            }
            return;
        }
    }

    collide(stage);

    // It strikes the sea once like a flat stone, then it stays there.
    if (const float deep = m_throw < 2 ? keelOver(kRaftHalf) : -1.0f; deep > 0.0f) { // it slides over the raft, or runs aground on it
        m_at.y += deep;
        if (m_velocity.y < -3.0f) {
            m_dipSpeed = -5.0f;
            fx.shake(0.5f);
            fx.splash(in(stage, target() + glm::vec3(-7.5f, 0.0f, 0.0f)), 2.5f);
            fx.soundAt(Sound::TrackBreak, in(stage, m_at), 0.8f);
        }
        m_velocity.y = std::max(m_velocity.y, 0.0f);
        approach(m_pitch, 0.0f, 9.0f, dt);
        if (m_hitSomething)
            m_velocity.x *= std::exp(-1.1f * dt);
        if (m_hitSomething && (m_velocity.x < 7.0f || m_at.x > target().x - 3.0f))
            crash(stage, true);
        return;
    }
    if (m_at.y < kFloating - 0.8f && m_velocity.y < 0.0f) {
        fx.splash(in(stage, {m_at.x + 4.0f, 0.0f, m_at.z}), 4.0f);
        fx.splash(in(stage, {m_at.x - 5.0f, 0.0f, m_at.z}), 2.6f);
        fx.shake(0.55f);
        fx.soundAt(Sound::Splash, in(stage, m_at), 1.0f);
        const bool near = m_at.x > target().x - 17.5f;
        if (!m_skipped && !m_hitSomething && near && m_velocity.y < -4.0f) {
            m_skipped = true;
            m_velocity.y = 6.5f;
            m_velocity.x *= 0.9f;
        } else {
            crash(stage, m_hitSomething);
        }
    }
}

// The hull against everything that stands there.
void PirateShip::collide(Stage& stage)
{
    Fx& fx = stage.fx;
    bool touched = false;
    const glm::mat4 pose = shipPose();
    const std::vector<Solid> solids = shipSolids(pose);
    const glm::vec3 nose(pose[2]);
    for (Piece& piece : m_pieces) {
        if (piece.gone || (piece.p.y < -1.0f && piece.wet))
            continue;
        if (glm::distance(piece.p, m_at) > 24.0f)
            continue;
        const auto meets = [&] {
            const Solid box = solidOf(piece);
            return std::any_of(solids.begin(), solids.end(), [&](const Solid& part) { return touch(part, box); });
        };
        if (!meets())
            continue;
        // Out of the way of the hull: away from its middle line, and ahead of the bow.
        const glm::vec3 middle = m_at + 1.0f * glm::vec3(pose[1]);
        const glm::vec3 on = middle + nose * glm::clamp(glm::dot(piece.p - middle, nose), -9.0f, 9.0f);
        glm::vec3 n = piece.p - on;
        n.y = std::max(n.y, 0.1f);
        n /= std::max(glm::length(n), 0.1f);
        if (!piece.awake || glm::dot(piece.v - m_velocity, n) < 2.0f) {
            const float force = std::min(glm::length(m_velocity) / 12.0f, 1.0f);
            piece.v = m_velocity * stage.rng.range(0.9f, 1.35f) + force * (n * stage.rng.range(5.0f, 11.0f) + glm::vec3(0.0f, stage.rng.range(5.0f, 11.0f), 0.0f));
            piece.w = force * glm::vec3(stage.rng.range(-7.0f, 7.0f), stage.rng.range(-4.0f, 4.0f), stage.rng.range(-9.0f, -2.0f));
            if (!piece.awake) {
                touched = true;
                m_velocity *= 0.985f;
                fx.sparks(in(stage, piece.p - 1.2f * n), way(stage, n), 8);
            }
            piece.awake = true;
        }
        for (int i = 0; i < 12 && meets(); ++i) // it never sticks in the planks
            piece.p += 0.25f * n;
    }
    if (touched && !m_hitSomething) {
        m_hitSomething = true;
        m_jaw = 1.0f;
        fx.impact(0.11f);
        fx.hitStop(0.1f);
        fx.shake(0.9f);
        fx.word(m_throw == 0 ? "KRASH!" : "CRUNCH!", in(stage, m_at + 14.0f * nose + glm::vec3(0.0f, 6.0f, 0.0f)), hud::kOrange, 1.5f);
        fx.soundAt(Sound::Explosion, in(stage, target()), 0.9f);
        fx.explosion(in(stage, m_at + 15.0f * nose), 2.0f);
        float wait = 0.12f;
        for (size_t i = 0; i < m_pieces.size(); ++i) {
            if (m_pieces[i].lit) {
                later(wait, [this, i](Stage& s) { blowKeg(s, i); });
                wait += 0.2f;
            }
        }
    }
}

void PirateShip::crash(Stage& stage, bool hit)
{
    m_flight = Flight::Crash;
    m_flightTime = m_rest = 0.0f;
    m_velocity.y = 0.0f;
    m_velocity.x *= hit ? 0.8f : 0.5f;
    m_scale = 1.0f;
    if (hit)
        stage.fx.slowMotion(0.5f, 0.6f);
}

void PirateShip::finishThrow(Stage& stage)
{
    Fx& fx = stage.fx;
    m_done = true;
    m_rest = 0.0f;
    const glm::vec3 above = in(stage, target() + glm::vec3(-4.0f, 12.0f, 0.0f));
    const glm::vec3 below = in(stage, target() + glm::vec3(-4.0f, 5.0f, 0.0f)); // the points, clear of the word
    const auto sunk = [&] {
        fx.word("GLUB GLUB", onShip(stage, {0.0f, 7.0f, 0.0f}), hud::kBlue, 1.1f);
        if (!forgiven(stage, Rule::Throw, "Let go of [SPACE] on green, then [A] [D] to the yellow arrow"))
            fx.hurt(onShip(stage, {0.0f, 2.0f, 0.0f}));
    };
    const auto fireworks = [&](int count) {
        for (int i = 0; i < count; ++i)
            later(0.05f + 0.27f * static_cast<float>(i), [i](Stage& s) {
                const std::array<glm::vec3, 5> colors{{kGold, kTeal, kCrimson, srgb(0xB04CF0), srgb(0xFF7AB0)}};
                s.fx.firework(in(s, {52.0f, 24.0f + 5.0f * static_cast<float>(i % 3), 18.0f * std::sin(2.4f * static_cast<float>(i))}), colors[static_cast<size_t>(i % 5)]);
            });
    };
    if (m_throw == 0) {
        for (const Piece& piece : m_pieces)
            m_knocked += glm::distance(piece.p, piece.home) > 1.0f ? 1 : 0;
        earn(0.1f * static_cast<float>(m_knocked));
        if (m_knocked == 0) {
            sunk();
        } else if (m_knocked >= 10) {
            fx.word("STRIKE!", above, hud::kGold, 1.7f);
            fx.score(1000, below);
            fx.sound(Sound::Win, 0.6f);
            fx.impact(0.08f);
            fireworks(3);
        } else {
            static const std::array<const char*, 9> kCounts{"1 PIN", "2 PINS", "3 PINS", "4 PINS", "5 PINS", "6 PINS", "7 PINS!", "8 PINS!", "9 PINS!"};
            fx.word(kCounts[static_cast<size_t>(m_knocked - 1)], above, hud::kOrange, 1.2f);
            fx.score(80 * m_knocked, below);
        }
    } else if (m_throw == 1) {
        if (!m_hitSomething) {
            sunk();
        } else {
            earn(0.4f);
            const bool all = std::all_of(m_pieces.begin(), m_pieces.end(), [](const Piece& p) { return p.what != 2 || p.lit; });
            fx.word(all ? "TOTAL WRECK!" : "NOT BAD!", above, all ? hud::kGold : hud::kOrange, all ? 1.5f : 1.0f);
            fx.score(all ? 800 : 300, below);
            if (all)
                fireworks(2);
        }
    } else if (m_burst) {
        fx.word(m_ram == 1 ? "INKREDIBLE!" : "SHIP AHOY!", above, hud::kGold, 1.6f);
        fx.score(m_ram == 1 ? 1200 : 500, below);
        fx.sound(Sound::Win, 0.6f);
        fireworks(m_ram == 1 ? 8 : 4);
    } else {
        sunk();
    }
}

void PirateShip::updatePieces(Stage& stage, float dt)
{
    constexpr float kDeck = kRaftTop;
    const glm::vec3 raft = target();
    for (size_t i = 0; i < m_pieces.size(); ++i) {
        Piece& a = m_pieces[i];
        if (a.gone)
            continue;
        if (!a.awake) { // whatever stood on something falls with it
            if (a.on >= 0) {
                const Piece& below = m_pieces[static_cast<size_t>(a.on)];
                a.awake = below.gone || glm::distance(below.p, below.home) > 0.5f;
                a.w = {stage.rng.range(-1.5f, 1.5f), 0.0f, stage.rng.range(-1.5f, 1.5f)};
            }
            if (!a.awake)
                continue;
        }
        a.v.y -= 17.0f * dt;
        a.p += a.v * dt;
        a.q = glm::normalize(a.q + 0.5f * dt * (glm::quat(0.0f, a.w.x, a.w.y, a.w.z) * a.q));
        // How far it reaches down as it lies, and how it falls over to lie flat.
        const glm::mat3 turn = glm::mat3_cast(a.q);
        int axis = 1;
        if (a.what != 0) {
            for (const int k : {0, 2})
                axis = std::abs(turn[k].y) > std::abs(turn[axis].y) ? k : axis;
        }
        const float tall = turn[axis].y;
        const float low = a.what == 0 ? std::abs(tall) * 1.65f + 1.15f : 1.24f * (std::abs(turn[0].y) + std::abs(turn[1].y) + std::abs(turn[2].y));
        const glm::vec3 toUp = glm::cross(turn[axis], tall < 0.0f ? -kUp : kUp);
        const float aside = std::max(std::abs(a.p.x - raft.x), std::abs(a.p.z - raft.z));
        const bool onRaft = aside < 7.0f && a.p.y > -0.5f;
        if (!onRaft && a.p.y < kDeck + low && aside < 7.0f + a.radius) // beside the raft, not in it
            (std::abs(a.p.x - raft.x) > std::abs(a.p.z - raft.z) ? a.p.x : a.p.z) += (std::abs(a.p.x - raft.x) > std::abs(a.p.z - raft.z) ? (a.p.x > raft.x ? 1.0f : -1.0f) : (a.p.z > raft.z ? 1.0f : -1.0f)) * std::min(6.0f * dt, 7.0f + a.radius - aside);
        if (onRaft && a.p.y < kDeck + low) {
            a.p.y = kDeck + low;
            a.v.y = std::abs(a.v.y) * 0.3f;
            a.v *= glm::vec3(std::exp(-3.0f * dt), 1.0f, std::exp(-3.0f * dt));
            a.w *= std::exp(-4.0f * dt);
            if (a.what != 0)
                a.w += 40.0f * dt * toUp;
            else if (std::abs(tall) < 0.96f)
                a.w -= 30.0f * dt * toUp;
        } else if (!onRaft && a.p.y < 0.2f) { // floats
            if (!a.wet) {
                a.wet = true;
                stage.fx.splash(in(stage, {a.p.x, 0.0f, a.p.z}), 1.3f);
                a.v *= 0.35f;
            }
            a.v.y += (17.0f + 24.0f * std::min(0.2f - a.p.y, 1.5f)) * dt;
            a.v *= std::exp(-2.6f * dt);
            a.w *= std::exp(-1.8f * dt);
        }
        for (size_t k = 0; k < m_pieces.size(); ++k) {
            Piece& b = m_pieces[k];
            if (k == i || b.gone || (b.awake && k < i))
                continue;
            glm::vec3 off = b.p - a.p;
            const float least = 0.94f * (a.radius + b.radius);
            if (a.what == 0)
                off.y *= 0.4f; // pins are tall
            const float d = glm::length(off);
            if (d >= least || d < 0.01f)
                continue;
            const glm::vec3 n = off / d;
            if (b.awake) { // never in each other
                const glm::vec3 apart = 0.5f * std::min(least - d, 20.0f * dt) * n;
                a.p -= apart;
                b.p += apart;
            }
            const float speed = glm::dot(a.v - b.v, n);
            if (!b.awake) {
                if (speed < 1.5f)
                    continue;
                b.awake = true;
                b.v = 0.85f * speed * n + glm::vec3(0.0f, 2.5f, 0.0f);
                b.w = {3.0f * n.z, stage.rng.range(-1.0f, 1.0f), -3.0f * n.x};
                a.v -= 0.5f * speed * n;
            } else if (speed > 0.0f) {
                a.v -= 0.6f * speed * n;
                b.v += 0.6f * speed * n;
            }
        }
    }
    for (Blob& blob : m_blobs) {
        blob.v.y -= 17.0f * dt;
        blob.p += blob.v * dt;
        blob.radius -= 0.35f * dt;
        if (blob.p.y < 0.0f && blob.radius > 0.0f) {
            stage.fx.splash(in(stage, {blob.p.x, 0.0f, blob.p.z}), 0.9f);
            blob.radius = 0.0f;
        }
    }
    m_blobs.erase(std::remove_if(m_blobs.begin(), m_blobs.end(), [](const Blob& b) { return b.radius < 0.15f; }), m_blobs.end());
}

void PirateShip::blowKeg(Stage& stage, size_t which)
{
    if (which >= m_pieces.size() || m_pieces[which].gone)
        return;
    m_pieces[which].gone = true;
    const glm::vec3 at = m_pieces[which].p, where = in(stage, at);
    stage.fx.explosion(where, 4.2f);
    stage.fx.shatter(where, 4.0f, 60, kCrimson, 1.8f);
    stage.fx.shatter(where, 4.0f, 40, kGold, 1.2f);
    stage.fx.word("BOOM!", where, hud::kRed, 1.0f);
    stage.fx.soundAt(Sound::Explosion, where, 0.9f);
    stage.fx.shake(0.5f);
    stage.fx.impact(0.05f);
    stage.fx.slowMotion(0.5f, 0.35f);
    for (Piece& piece : m_pieces) {
        const glm::vec3 off = piece.p - at;
        const float d = glm::length(off);
        if (piece.gone || d > 11.0f)
            continue;
        piece.awake = true;
        piece.v += off / std::max(d, 0.5f) * (22.0f / (1.0f + 0.18f * d)) + glm::vec3(0.0f, 11.0f, 0.0f);
        piece.w = {stage.rng.range(-9.0f, 9.0f), stage.rng.range(-5.0f, 5.0f), stage.rng.range(-9.0f, 9.0f)};
    }
}

void PirateShip::burstKraken(Stage& stage)
{
    Fx& fx = stage.fx;
    const bool perfect = m_ram == 1;
    m_burst = m_hitSomething = true;
    m_jaw = 1.0f;
    earn(0.2f);
    const glm::vec3 middle = in(stage, target() + glm::vec3(0.0f, 7.0f, 0.0f));
    fx.impact(perfect ? 0.18f : 0.1f);
    fx.hitStop(perfect ? 0.13f : 0.08f);
    fx.shake(1.0f);
    fx.word(perfect ? "KRAAAKEN!" : "THUD!", middle, hud::kViolet, perfect ? 1.7f : 1.1f);
    fx.soundAt(Sound::MonsterDown, middle, 1.0f);
    fx.explosion(middle, 5.0f);
    fx.splash(in(stage, target()), 6.0f);
    const std::array<glm::vec3, 4> inks{{srgb(0xC45BF0), kCrimson, kGold, kTeal}};
    for (const glm::vec3& color : inks) // the colour that it has drunk
        fx.shatter(middle, 6.0f, perfect ? 70 : 30, color, 2.2f);
    for (int i = 0; i < (perfect ? 26 : 14); ++i) {
        const float a = 2.4f * static_cast<float>(i);
        Blob blob;
        blob.p = target() + glm::vec3(3.0f * std::cos(a), stage.rng.range(3.0f, 13.0f), 3.0f * std::sin(a));
        blob.v = {stage.rng.range(4.0f, 13.0f) * std::cos(a) + 4.0f, stage.rng.range(6.0f, 17.0f), stage.rng.range(4.0f, 13.0f) * std::sin(a)};
        blob.radius = stage.rng.range(0.7f, 1.9f);
        m_blobs.push_back(blob);
    }
}

std::array<glm::vec4, 3> PirateShip::krakenBalls() const
{
    const glm::vec3 k = target();
    return {{glm::vec4(k + glm::vec3(1.2f, 9.2f, 0.0f), 5.3f), glm::vec4(k + glm::vec3(0.0f, 4.5f, 0.0f), 5.0f), glm::vec4(k + glm::vec3(0.0f, 0.0f, 0.0f), 5.8f)}};
}

bool PirateShip::atKraken(const std::vector<Solid>& ship) const
{
    for (const glm::vec4& ball : krakenBalls()) {
        if (distance(ship, glm::vec3(ball)) < ball.w)
            return true;
    }
    return false;
}

float PirateShip::untilRam() const
{
    PirateShip::Course ahead{m_at, m_velocity, m_pitch};
    constexpr float kStep = 0.02f;
    for (int i = 0; i < 45; ++i) {
        const glm::mat4 pose = moved(ahead.at) * turned(0.5f * kPi, kUp) * turned(m_heading, kUp) * turned(-ahead.pitch, {1.0f, 0.0f, 0.0f});
        if (atKraken(shipSolids(pose)))
            return kStep * static_cast<float>(i);
        ahead.speed.y -= kFlightGravity * kStep;
        ahead.at += ahead.speed * kStep;
        approach(ahead.pitch, std::atan2(ahead.speed.y, ahead.speed.x) * 0.8f, 6.0f, kStep);
    }
    return 9.0f;
}

float PirateShip::keelOver(float half) const
{
    const glm::mat4 pose = shipPose();
    const glm::vec3 raft = target();
    float deep = -9.0f;
    for (const Rib& rib : kRibs) {
        for (const float x : {-0.45f, 0.0f, 0.45f}) {
            const glm::vec3 p(pose * glm::vec4(x * rib.half, rib.keel - (x == 0.0f ? 0.3f : -0.7f), rib.z, 1.0f));
            if (std::abs(p.x - raft.x) < half && std::abs(p.z - raft.z) < half)
                deep = std::max(deep, kRaftTop - p.y);
        }
    }
    const glm::vec3 chin(pose * glm::vec4(0.0f, 0.0f, 13.0f, 1.0f)); // of the figurehead
    if (std::abs(chin.x - raft.x) < half && std::abs(chin.z - raft.z) < half)
        deep = std::max(deep, kRaftTop - chin.y);
    return deep;
}

bool PirateShip::grabs(int i) const
{
    const Arm arm = armOf(i);
    const std::vector<Solid> solids = shipSolids(shipPose());
    for (size_t k = 4; k < arm.at.size(); ++k) {
        if (distance(solids, arm.at[k]) < 0.85f * arm.radius[k])
            return true;
    }
    return false;
}

// An arm in world coordinates: a tapered tube whose bend grows towards its tip.
PirateShip::Arm PirateShip::armOf(int i) const
{
    const float up = smooth(m_kraken) * (m_burst ? 0.0f : 1.0f);
    const float t = m_clock;
    Arm arm;
    glm::vec3 base;
    float length = 15.0f, thick = 1.25f, first = 0.0f, bend = 0.0f;
    if (i < 2) { // the ones that strike rise from the sea beside the way of the ship
        const float side = slapSide(i), strike = m_strike[static_cast<size_t>(i)];
        base = {m_slapX[static_cast<size_t>(i)], -2.5f, 22.7f * side};
        arm.across = {0.0f, 0.0f, -side};
        const float leaves = m_slaps[static_cast<size_t>(i)] != 0 ? smooth((m_flightTime - slapTime(i) - 0.3f) / 0.4f) : 0.0f;
        length = 30.0f * (1.0f - leaves); // as high as the ship flies, and over the middle of its way; then back under water
        thick = 1.9f;
        bend = glm::mix(-0.75f + 0.18f * std::sin(3.0f * t + side), 1.35f, strike);
        first = glm::mix(-0.12f, 0.25f, strike);
    } else {
        const float a = 1.05f * static_cast<float>(i - 2) + 0.55f;
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        base = target() + 8.6f * out + glm::vec3(0.5f, -2.5f, 0.0f);
        arm.across = glm::normalize(out + 0.5f * glm::vec3(-out.z, 0.0f, out.x) * std::sin(1.3f * t + a));
        bend = 0.8f * std::sin(1.9f * t + 2.1f * a) + 0.95f;
        first = 0.1f;
    }
    // It dives with its owner, and gives way to the ship that comes to ram.
    const float gone = m_flight == Flight::Crash ? smooth(2.5f * m_flightTime) : 0.0f, aside = i >= 2 && m_flight == Flight::Fly ? smooth(1.6f * m_flightTime) * std::max(-std::cos(1.05f * static_cast<float>(i - 2) + 0.55f), 0.0f) : 0.0f;
    length *= up * (1.0f - gone) * (1.0f - 0.85f * aside);
    glm::vec3 p = base;
    for (size_t r = 0; r < arm.at.size(); ++r) {
        const float s = static_cast<float>(r) / static_cast<float>(arm.at.size() - 1);
        arm.angle[r] = first + bend * std::pow(s, 1.3f);
        p += (r ? length / static_cast<float>(arm.at.size() - 1) : 0.0f) * (std::cos(arm.angle[r]) * kUp + std::sin(arm.angle[r]) * arm.across);
        arm.at[r] = p;
        arm.radius[r] = r + 1 == arm.at.size() ? 0.02f : thick * (1.0f - 0.78f * s);
    }
    return arm;
}

MeshData PirateShip::tentacle(const Stage& stage, int i) const
{
    constexpr int kRings = 16, kAround = 9;
    const Arm arm = armOf(i);
    const glm::vec3 side = glm::normalize(glm::cross(arm.across, kUp));
    const glm::mat4 frame = frameOf(stage);
    const glm::vec3 light = srgb(0xE59BF7);
    MeshData mesh;
    for (int r = 0; r <= kRings; ++r) {
        const size_t at = static_cast<size_t>(r);
        const glm::vec3 in = std::cos(arm.angle[at]) * arm.across - std::sin(arm.angle[at]) * kUp;
        for (int k = 0; k < kAround; ++k) {
            const float a = 2.0f * kPi * static_cast<float>(k) / kAround;
            const glm::vec3 n = std::cos(a) * side + std::sin(a) * in;
            const bool belly = std::sin(a) > 0.55f;
            mesh.vertices.push_back({glm::vec3(frame * glm::vec4(arm.at[at] + arm.radius[at] * n, 1.0f)), glm::normalize(glm::mat3(frame) * n), {0.0f, 0.0f}, belly ? (r % 2 ? light : srgb(0xC45BF0)) : kKraken});
        }
    }
    for (std::uint32_t r = 0; r < kRings; ++r)
        for (std::uint32_t k = 0; k < kAround; ++k) {
            const std::uint32_t a = r * kAround + k, b = r * kAround + (k + 1) % kAround;
            mesh.indices.insert(mesh.indices.end(), {a, b, b + kAround, a, b + kAround, a + kAround});
        }
    return mesh;
}

// ---------------------------------------------------------------- what is seen

Shot PirateShip::shot(const Stage& stage) const
{
    Shot shot;
    shot.cut = m_cut;
    const auto look = [&](const glm::vec3& eye, const glm::vec3& target, float fov, float follow) {
        shot.eye = in(stage, eye);
        shot.target = in(stage, target);
        shot.fov = fov;
        shot.follow = follow;
    };
    if (m_round == 0) {
        if (m_big == 2 || m_big == 3)
            look({17.0f, 3.5f, -44.0f}, {-1.0f, 27.0f, 0.0f}, 0.92f, 4.0f);
        else if (m_big >= 4)
            look({30.0f, 14.0f, -66.0f}, {0.0f, 22.0f, 0.0f}, 0.86f, 5.0f);
        else if (const float at = m_phase / kPi; at < 5.6f)
            look({26.0f, 12.0f, -60.0f}, {0.0f, 17.0f, 0.0f}, 0.78f, 4.0f);
        else if (at < 9.6f) // the guns, and what they shoot at on both sides
            look({-20.0f, 15.0f, -58.0f}, {0.0f, 13.5f, 0.0f}, 0.84f, 2.2f);
        else if (at < 13.6f) // from below: this goes up
            look({12.0f, 8.0f, -53.0f}, {0.0f, 22.0f, 0.0f}, 0.96f, 2.2f);
        else
            look({24.0f, 19.0f, -64.0f}, {0.0f, 19.5f, 0.0f}, 0.88f, 2.2f);
        return shot;
    }
    if (m_round == 1) { // from the stern; half of the swing goes to the camera, so that the deck moves and the sea does too
        if (m_sunk) {
            look({14.0f, 21.0f, -27.0f * (m_enemySide > 0.0f ? 1.0f : -1.0f)}, {44.0f, 6.0f, 0.4f * m_enemySide}, 0.85f, 3.0f);
            return shot;
        }
        const glm::mat4 pose = hanging(0.62f * m_theta);
        const auto on = [&](const glm::vec3& p) { return glm::vec3(pose * glm::vec4(p, 1.0f)); };
        look(on({-0.3f * m_lane, 9.3f, -9.2f}), on({-0.2f * m_lane, 2.4f, 4.0f}), 0.98f, 14.0f);
        shot.roll = 0.03f * std::sin(1.3f * m_clock) - 0.012f * m_lane;
        return shot;
    }
    const float side = m_targetSide >= 0.0f ? 1.0f : -1.0f;
    switch (m_flight) {
    case Flight::Aim:
        look({-27.0f, 43.0f, 0.0f}, {30.0f, 5.0f, 0.3f * m_targetSide}, 0.86f, 5.0f);
        break;
    case Flight::Swing:
        look({-20.0f, 42.0f, 0.0f}, {28.0f, 5.0f, 0.3f * m_targetSide}, 0.9f, 5.0f);
        break;
    case Flight::Fly:
        if (m_throw == 1 && m_real > 0.0f) { // see Kegs
            look(target() + glm::vec3(-24.0f, 13.0f, -19.0f * side), target() + glm::vec3(-3.0f, 5.5f, 0.0f), 0.8f, 3.0f);
            break;
        }
        if (m_throw == 2 && ramming()) {
            look(target() + glm::vec3(-21.0f, 9.0f, -27.0f), target() + glm::vec3(-7.0f, 8.0f, 0.0f), 0.86f, 3.0f);
            break;
        }
        if (m_bowl) {
            look(target() + glm::vec3(-9.0f, 15.0f, -33.0f * side), target() + glm::vec3(0.0f, 5.0f, 0.0f), 0.86f, 3.0f);
            break;
        }
        // Past the ship and not over it, so that the target stays in sight; first close to it, or a sign would be in the way.
        look({m_at.x - glm::mix(11.0f, 25.0f, smooth((m_at.x - 14.0f) / 16.0f)), 17.0f + 0.75f * m_at.y + 16.0f * (1.0f - smooth(m_flightTime / 0.75f)), 0.7f * m_at.z + 17.0f * side}, m_at + glm::vec3(24.0f, -4.0f, 0.12f * (m_targetSide - m_at.z)), 0.92f, 8.0f);
        shot.roll = 0.012f * m_velocity.z;
        break;
    case Flight::Kegs:
        look(target() + glm::vec3(-19.0f, 10.0f, -17.0f * side), target() + glm::vec3(-3.0f, 5.5f, 0.0f), 0.72f, 3.0f);
        break;
    case Flight::Crash:
        if (m_bowl)
            look(target() + glm::vec3(-9.0f, 16.0f, -36.0f * side), target() + glm::vec3(1.0f, 5.0f, 0.0f), 0.86f, 2.6f);
        else
            look(target() + glm::vec3(-32.0f, 17.0f, m_throw == 2 ? -26.0f : -20.0f * side), target() + glm::vec3(-3.0f, 6.0f, 0.0f), 0.85f, 2.6f);
        break;
    }
    return shot;
}

void PirateShip::addBuilding(World& world, const Stage& stage, float restored) const
{
    const float life = m_playing ? 1.0f : restored;
    const glm::mat4 frame = frameOf(stage);
    const float t = stage.time;
    const float idle = 0.95f * std::sin(1.25f * t) * restored + 0.2f * (1.0f - restored);
    const float theta = m_playing ? m_theta : idle;
    const glm::mat4 ship = frame * (m_playing ? shipPose() : hanging(theta));
    const auto add = [&](const MeshPtr& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) { world.props.push_back(meshProp(mesh, m, tint, emissive)); };

    // The A-frames; in the ruin a sign has come off one of its hooks.
    for (const int side : {0, 1}) {
        const glm::mat4 at = frame * turned(kPi * static_cast<float>(side), kUp);
        add(frameMesh(), at);
        const float askew = (1.0f - life) * (side ? 0.55f : -0.35f);
        add(signMesh(), at * moved({0.0f, kPivot + 4.9f - 1.2f * std::abs(askew), kSide + 0.35f}) * turned(askew + 0.03f * life * std::sin(1.7f * t), {0.0f, 0.0f, 1.0f}));
        for (int half = 0; half < 2; ++half) { // the lamps run around
            const bool on = std::fmod(t * 2.4f + 0.5f * static_cast<float>(half), 1.0f) < 0.5f;
            const float bright = life * (on ? 1.5f : 0.45f) + (m_playing && m_round == 0 ? 0.7f * m_glow : 0.0f);
            add(bulbsMesh(half), at, life > 0.05f ? glm::vec4(glm::vec3(0.25f + bright), 1.0f) : glm::vec4(0.35f, 0.33f, 0.4f, 1.0f), life > 0.05f);
        }
    }
    add(pierMesh(), frame);
    add(armsMesh(), frame * moved({0.0f, kPivot, 0.0f}) * turned(m_playing ? m_armTheta : theta, {0.0f, 0.0f, 1.0f}) * turned(0.5f * kPi, kUp));

    add(hullMesh(), ship);
    const float pulse = 1.2f + 0.3f * std::sin(5.0f * t) + (m_playing ? 0.5f * m_glow : 0.0f);
    const glm::vec4 shine = life > 0.05f ? glm::vec4(glm::vec3(0.3f + life * pulse), 1.0f) : glm::vec4(0.35f, 0.33f, 0.4f, 1.0f);
    const bool deck = m_playing && m_round == 1;
    add(shipLightsMesh(), ship, shine, life > 0.05f);
    if (!deck) // or they would hang in front of the camera
        add(stringLightsMesh(), ship, shine, life > 0.05f), add(stayMesh(), ship);
    add(lanternFramesMesh(), ship);
    const float jaw = m_playing ? 0.16f + 0.55f * m_jaw + 0.2f * m_cheer : 0.55f * (1.0f - restored) + 0.25f * restored * std::abs(std::sin(2.0f * t));
    add(figureJawMesh(), ship * place({0.0f, 2.2f, 12.1f}, {8.0f, 0.0f, 0.0f}) * moved({0.0f, -0.75f, 0.1f}) * sized(1.95f) * turned(jaw, {1.0f, 0.0f, 0.0f}));
    if (life > 0.02f) {
        const float set = deck ? 0.13f : life * (1.0f + 0.03f * std::sin(2.3f * t));
        const float wind = deck ? 0.35f : 0.75f + 0.25f * std::sin(0.9f * t);
        add(mainSailMesh(), ship * moved({0.0f, kSailHead, kMastZ + 0.6f}) * sized({1.0f, set, wind}));
        if (!deck)
            add(jibMesh(), ship * sized({0.6f + 0.4f * std::sin(0.8f * t), 1.0f, 1.0f}));
    }
    add(flagMesh(), ship * moved({0.0f, 8.6f, -11.35f}) * turned(0.25f * std::sin(2.6f * t), kUp));
    const float row = life * (m_playing && m_round == 0 ? 0.55f * m_cheer * std::sin(9.0f * m_clock) : 0.28f * std::sin(2.5f * t));
    for (const float s : {1.0f, -1.0f}) {
        if (s < 0.0f && life < 0.02f)
            continue; // lost in the storm
        if (s > 0.0f && m_playing && m_round == 0 && m_bitten)
            continue;
        add(oarsMesh(), ship * turned(s > 0.0f ? 0.0f : kPi, kUp) * moved({4.35f, -0.7f, 0.0f}) * turned(row - 0.1f, {0.0f, 0.0f, 1.0f}) * turned(0.6f * row, kUp) * foldedOars(m_playing && m_loose));
    }
    float boom = 0.0f;
    if (deck) {
        const Threat* last = nullptr;
        for (const Threat& threat : m_threats) {
            if (threat.kind == Kind::Boom && (!last || threat.warned))
                last = &threat;
        }
        if (last)
            boom = boomAngle(*last);
        if (last && last->state == 0 && last->warned && m_clock < last->time - 0.42f)
            boom += 0.05f * std::sin(45.0f * m_clock); // it tears at its rope
        boom += 0.12f * m_boomShake * std::sin(38.0f * m_clock);
    } else {
        boom = life > 0.02f ? 0.06f * std::sin(1.1f * t) : 0.8f;
    }
    add(boomMesh(), ship * moved({0.0f, kBoomY, kMastZ}) * turned(boom, kUp));
    if (life > 0.3f) {
        for (const bool stern : {true, false}) {
            if (stern && deck)
                continue; // the camera sits there
            const float hop = 0.12f * std::abs(std::sin(4.0f * t)) + (m_playing ? 0.5f * m_cheer * std::abs(std::sin(11.0f * t + (stern ? 0.0f : 1.0f))) : 0.0f);
            add(crewMesh(stern), ship * moved({0.0f, hop - 0.1f, 0.0f}));
        }
    }
}

void PirateShip::addActors(World& world, const Stage& stage) const
{
    const glm::mat4 frame = frameOf(stage), ship = frame * shipPose();
    const auto add = [&](const MeshPtr& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) { world.props.push_back(meshProp(mesh, m, tint, emissive)); };
    if (m_round == 0) {
        for (const Prey& prey : m_prey) {
            const float up = comes(prey);
            if (up <= 0.0f || m_big > 0)
                continue;
            if (m_notes[prey.note].letGo > 0.0f) {
                if (prey.hit < 0.0f && prey.lost < 4.0f) // comes down from the sky
                    add(lootMesh(), frame * moved(prey.at + glm::vec3(0.0f, 34.0f * (1.0f - up), 0.0f)) * turned(0.35f * std::sin(1.4f * m_clock), kUp) * turned(0.1f * std::sin((prey.lost > 0.0f ? 9.0f : 2.1f) * m_clock), {0.0f, 0.0f, 1.0f}));
                continue;
            }
            const float down = std::max(prey.hit > 0.0f ? smooth(prey.hit / 1.1f) : 0.0f, smooth((prey.lost - 0.5f) / 1.0f));
            if (down < 1.0f)
                add(enemyMesh(), frame * moved(prey.at + glm::vec3(0.0f, -9.0f * (1.0f - up) - 9.0f * down + 0.25f * std::sin(1.7f * m_clock + prey.at.z), 0.0f)) * turned(prey.at.x > 0.0f ? 0.5f : kPi - 0.5f, kUp) * turned((prey.hit > 0.0f ? 0.7f : 0.0f) * down + 0.07f * std::sin(1.3f * m_clock), {1.0f, 0.0f, 0.0f}) * sized(0.5f),
                    glm::vec4(glm::vec3(prey.hit >= 0.0f && prey.hit < 0.12f ? 2.4f : 1.0f), 1.0f));
            if (prey.shot >= 0.0f && prey.hit < 0.0f)
                add(ballMesh(), frame * moved(glm::mix(prey.muzzle, prey.at + glm::vec3(0.0f, 3.0f, 0.0f), prey.shot) + glm::vec3(0.0f, 20.0f * prey.shot * (1.0f - prey.shot), 0.0f)) * sized(0.9f));
        }
        if (m_bite >= 0.0f) {
            add(sharkMesh(), frame * sharkPose(m_bite) * sized(0.9f));
        } else if (m_fin > 0.05f) { // around the ship, inside of the feet of the frames
            const float a = 1.7f * m_clock;
            add(finMesh(), frame * moved({17.5f * std::cos(a), -1.9f + 1.9f * std::min(1.8f * m_fin, 1.0f), 6.6f * std::sin(a)}) * turned(std::atan2(-17.5f * std::sin(a), 6.6f * std::cos(a)), kUp) * sized(0.8f + 0.3f * m_fin));
        }
        return;
    }
    if (m_round == 1) {
        const float bounce = 0.08f * std::abs(std::sin(5.0f * m_clock));
        const float hurry = kLane * static_cast<float>(m_laneWish) - m_lane;
        const float shaken = m_stun > 0.0f ? 0.5f * std::sin(40.0f * m_stun) : 0.0f;
        const glm::mat4 body = ship * moved(captain() + m_push + glm::vec3(0.0f, bounce * (1.0f - std::max(m_duck, m_squash)), 0.0f)) * turned(0.16f * hurry + shaken - 0.2f * m_push.x, {0.0f, 0.0f, 1.0f}) * turned(0.3f * m_push.z, {1.0f, 0.0f, 0.0f}) *
            sized({1.25f - 0.25f * crouch(), crouch(), 1.25f - 0.25f * crouch()}) * sized(1.15f);
        add(captainMesh(), body);
        float swing = 0.0f, lift = 0.05f; // at rest it points ahead, clear of the lanes beside him
        if (m_slash >= 0.0f) { // drawn back in the first steps, then through the ball
            const float back = kBladeOut / kSlash, t = m_slash / kSlash;
            swing = t <= back ? glm::mix(0.0f, -1.25f, smooth(t / back)) : t < 0.5f ? glm::mix(-1.25f, 1.3f, smooth((t - back) / (0.5f - back))) : glm::mix(1.3f, 0.0f, smooth((t - 0.5f) / 0.5f));
            lift = 0.05f + 0.3f * std::sin(kPi * std::min(t, 1.0f));
        }
        add(sabreArmMesh(), body * moved({-0.75f, 1.75f, 0.1f}) * turned(swing, kUp) * turned(-lift, {1.0f, 0.0f, 0.0f}) * sized(1.15f));
        if (m_hat)
            add(hatMesh(), body * moved({0.0f, 3.0f + 2.5f * m_hatDrop * m_hatDrop, 0.0f}) * sized({1.0f, 1.0f - 0.25f * std::max(m_duck, m_squash), 1.0f}));
        else if (m_hatAt.y > -20.0f)
            add(hatMesh(), ship * moved(m_hatAt) * turned(9.0f * m_clock, glm::normalize(glm::vec3(1.0f, 0.4f, 0.2f))));

        const float sink = smooth(m_enemySink / 2.4f);
        if (m_enemySink < 2.6f) {
            const glm::mat4 enemy = frame * moved(enemyAt() - glm::vec3(0.0f, 17.0f * sink, 0.0f)) * turned(0.08f * std::sin(1.1f * m_clock) + 0.5f * sink, {0.0f, 0.0f, 1.0f}) * turned(0.06f * std::sin(0.9f * m_clock) + 0.6f * sink, {1.0f, 0.0f, 0.0f});
            add(enemyMesh(), enemy, glm::vec4(glm::vec3(1.0f + 1.8f * m_enemyHurt), 1.0f));
        }
        for (const Threat& threat : m_threats) {
            if (threat.kind == Kind::Barrels && threat.warned) {
                const float late = m_clock - threat.time;
                if (threat.gold) {
                    if (const float behind = late - kCoinLate; behind > -m_tune.roll)
                        add(coinMesh(), ship * moved(barrelAt(threat, threat.free, behind) + glm::vec3(0.0f, 0.4f, 0.0f)) * turned(0.5f * std::sin(5.0f * m_clock), kUp) * sized(0.8f * smooth(5.0f * (1.0f + behind / m_tune.roll))));
                }
                for (int lane = -1; lane <= 1; ++lane) {
                    const glm::vec3 p = barrelAt(threat, lane, late);
                    if (threat.lanes & (1 << (lane + 1)))
                        add(deckBarrelMesh(), ship * moved(p) * turned(-p.z, {1.0f, 0.0f, 0.0f}) * sized(glm::vec3(0.82f, 0.95f, 0.95f) * smooth(8.0f * (1.0f + late / m_tune.roll)))); // grows out of their hands
                }
            } else if (threat.kind == Kind::Ball && threat.state == 0 && threat.warned) {
                add(ballMesh(), moved(shotAt(stage, threat)) * turned(6.0f * m_clock, {1.0f, 0.3f, 0.0f}) * sized(kSize * kBallRadius));
            }
        }
        for (const Returned& ball : m_returned)
            add(ballMesh(), moved(returnedAt(stage, ball)) * turned(-11.0f * m_clock, {1.0f, 0.3f, 0.0f}) * sized(kSize * kBallRadius));
        if (m_rally >= 0 && !m_sunk && m_rallyMisses < 3 && m_rallyTime >= 0.0f) {
            const float beat = 1.0f + 0.06f * std::sin(24.0f * m_clock);
            add(ballMesh(), moved(bombAt(stage)) * turned(5.0f * m_clock, {1.0f, 0.3f, 0.2f}) * sized(kSize * kBombRadius * beat), glm::vec4(glm::vec3(1.0f + 0.4f * static_cast<float>(m_rally)), 1.0f));
        }
        return;
    }
    if (m_throw < 2)
        add(raftMesh(), frame * moved(target() + glm::vec3(0.0f, m_dip - 0.05f, 0.0f)) * turned(-0.12f * m_dip, {0.0f, 0.0f, 1.0f}));
    for (const Piece& piece : m_pieces) {
        if (piece.gone)
            continue;
        const float beat = piece.what == 2 ? 0.5f + 0.5f * std::sin((piece.lit ? 30.0f : 7.0f) * (m_clock + 12.0f * m_real)) : 0.0f;
        add(piece.what == 0 ? pinMesh() : piece.what == 1 ? crateMesh() : kegMesh(), frame * moved(piece.p) * glm::mat4_cast(piece.q) * (piece.what == 2 ? turned(-0.5f * kPi, kUp) * sized({1.05f, 1.15f, 1.15f}) : sized(1.0f)),
            glm::vec4(glm::vec3(1.0f + (piece.lit ? 1.6f : 0.35f) * beat), 1.0f));
    }
    for (size_t i = 0; i < m_coins.size(); ++i) {
        if (m_coins[i].w > 0.0f)
            add(coinMesh(), frame * moved(glm::vec3(m_coins[i])) * turned(-0.5f * kPi + 0.7f * std::sin(2.5f * m_clock + static_cast<float>(i)), kUp));
    }
    if (m_throw == 2 && !m_burst) {
        const float up = smooth(m_kraken);
        const float dive = m_flight == Flight::Crash ? smooth(1.3f * m_flightTime) : 0.0f; // it has seen enough
        const float dent = m_pressed >= 0.0f ? smooth(m_pressed / 0.22f) : 0.0f;
        const glm::mat4 body = frame * moved(target() + glm::vec3(0.0f, -17.0f * (1.0f - up) - 17.0f * dive + 0.4f * std::sin(1.6f * m_clock), 0.0f)) * turned(-0.5f * kPi, kUp) * turned(0.06f * std::sin(1.9f * m_clock), {0.0f, 0.0f, 1.0f}) * sized({1.0f + 0.1f * dent, 1.0f + 0.03f * std::sin(2.7f * m_clock) + 0.06f * dent, 1.0f - 0.12f * dent});
        Prop prop = meshProp(krakenMesh(), body);
        prop.creature = true;
        world.props.push_back(prop);
        if (dive < 1.0f) {
            for (int i = 0; i < 8; ++i)
                world.dynamicMeshes.push_back(tentacle(stage, i));
        }
    }
    for (const Blob& blob : m_blobs)
        world.ink.push_back({in(stage, blob.p), kSize * blob.radius});
}

// ---------------------------------------------------------------- what is drawn over it

void ring(const hud::Canvas& c, const ImVec2& p, float radius, ImU32 color, float width)
{
    c.list->AddCircle(p, radius * c.u, hud::kInk, 48, (width + 5.0f) * c.u);
    c.list->AddCircle(p, radius * c.u, color, 48, width * c.u);
}

// A ring that closes around another one: press when they meet.
void closingRing(const hud::Canvas& c, const ImVec2& p, float left, float radius, bool hot)
{
    ring(c, p, radius, hot ? hud::kGold : hud::kPaper, 6.0f);
    if (left > 0.0f)
        ring(c, p, radius * (1.0f + 2.6f * left), hot ? hud::kGold : hud::kRed, 5.0f);
}

void PirateShip::drawHud(const hud::Canvas& c, const Stage& stage) const
{
    if (m_round == 0)
        drawRhythm(c, stage);
    else if (m_round == 1)
        drawDeck(c, stage);
    else
        drawThrow(c, stage);
    drawNote(c);
}

// In the sky, between the hearts and the points.
void PirateShip::drawNote(const hud::Canvas& c) const
{
    if (!m_note.what.head)
        return;
    const float u = c.u, in = hud::easeOutBack(std::min(m_note.age / 0.22f, 1.0f));
    const float head = 46.0f * u, size = 30.0f * u, line = c.keyLineWidth(m_note.what.line, size);
    const float w = std::max(c.measure(m_note.what.head, head).x, line) + 80.0f * u, x = 0.5f * c.width, y = m_round == 2 && m_flight == Flight::Kegs ? c.height - (132.0f * in - 6.0f) * u : (96.0f * in - 6.0f) * u; // never over the kegs
    c.slab(x - 0.5f * w - 5.0f * u, y - 5.0f * u, w + 10.0f * u, 124.0f * u, hud::kInk);
    c.slab(x - 0.5f * w, y, w, 114.0f * u, m_note.lesson ? hud::kRed : hud::kGreen);
    c.slab(x - 0.5f * w, y + 56.0f * u, w, 58.0f * u, hud::kDark);
    c.text(x, y + 5.0f * u, head, hud::kPaper, m_note.what.head, hud::Canvas::Align::Center);
    c.keyLine(x - 0.5f * line, y + 85.0f * u, size, hud::kPaper, m_note.what.line, m_note.age);
}

// The gauge is the way of the ship itself, seen from the side: a rocking bowl with the beats painted on it.
void PirateShip::drawRhythm(const hud::Canvas& c, const Stage& stage) const
{
    const float u = c.u;
    const float cx = 0.5f * c.width;
    if (m_big == 3) {
        const hud::ScreenPoint at = c.project(onShip(stage, {0.0f, 0.0f, 0.0f}));
        const float left = (1.25f - m_bigReal) / 1.25f;
        closingRing(c, at.position, left, 62.0f, std::abs(m_bigReal - 1.25f) < 0.12f);
        c.keyLine(cx - 0.5f * c.keyLineWidth("[SPACE] TIP IT OVER!", 34.0f * u), c.height - 62.0f * u, 34.0f * u, hud::kPaper, "[SPACE] TIP IT OVER!", m_bigReal);
        return;
    }
    if (m_big >= 2)
        return;
    constexpr float kHalf = 285.0f, kDepth = 74.0f;
    const float top = c.height - 142.0f * u;
    // x runs from -1 to 1 as the ship is seen: its bow points to the left of the picture.
    const auto spot = [&](float x, float lift = 0.0f) { return ImVec2(cx - x * kHalf * u, top + (kDepth * (1.0f - x * x) - lift) * u); };
    const auto along = [&](float phase) { return std::sin(phase); };
    const auto arc = [&](float from, float to, float width, ImU32 color) {
        ImVec2 line[25];
        for (int i = 0; i <= 24; ++i)
            line[i] = spot(glm::mix(from, to, static_cast<float>(i) / 24.0f));
        c.list->AddPolyline(line, 25, color, width * u);
    };
    arc(-1.0f, 1.0f, 40.0f, hud::kInk);
    arc(-0.995f, 0.995f, 32.0f, IM_COL32(250, 238, 214, 255));

    const int pass = m_big == 1 ? kBigPass : passNow();
    const float middle = kPi * static_cast<float>(pass);
    const float speed = phaseSpeed();
    const char* what = nullptr; // with keys
    const auto zone = [&](float phase, float half, ImU32 color) {
        const float from = std::max(phase - half * speed, middle - 0.5f * kPi), to = std::min(phase + half * speed, middle + 0.5f * kPi);
        arc(along(from), along(to), 32.0f, color);
    };
    for (const Note& note : m_notes) {
        if (note.pass != pass)
            continue;
        const bool gone = note.state == 2;
        if (note.letGo > 0.0f) {
            what = "hold [SPACE], let go at the treasure";
            arc(along(note.phase), along(note.letGo), 32.0f, m_holding ? hud::kGold : IM_COL32(255, 176, 92, 255));
            zone(note.phase, kPerfect, gone ? hud::kDark : hud::kRed);
            zone(note.letGo, kPerfect * 1.4f, gone ? hud::kDark : hud::kRed);
        } else {
            what = what ? "[SPACE] [SPACE] once on each mark" : "[SPACE] on the red mark";
            zone(note.phase, 0.8f * m_tune.window, gone ? IM_COL32(190, 178, 170, 255) : hud::kOrange);
            zone(note.phase, 0.055f, gone ? IM_COL32(150, 140, 140, 255) : hud::kRed);
        }
    }
    if (m_big == 1 && std::abs(m_phase - middle) < 0.5f * kPi) {
        what = "[SPACE] WITH ALL YOU'VE GOT!";
        zone(middle, m_tune.window, hud::kOrange);
        zone(middle, 0.05f, hud::kRed);
    }
    if (!what)
        what = m_big == 1 ? "TAKE A DEEP BREATH..." : m_phase < 1.5f * kPi ? "GET READY" : "BREATHE, THEN GET READY";
    // The little ship on it.
    const float x = along(m_phase);
    const ImVec2 p = spot(x, 4.0f);
    const float lean = -0.55f * x;
    const float size = (24.0f + 8.0f * m_glow) * u;
    const auto put = [&](float a, float b) { return ImVec2(p.x + size * (a * std::cos(lean) + b * std::sin(lean)), p.y + size * (a * -std::sin(lean) + b * std::cos(lean))); };
    for (const float grow : {1.0f, 0.0f}) {
        const ImU32 hull = grow > 0.0f ? hud::kInk : hud::kRed, sail = grow > 0.0f ? hud::kInk : hud::kPaper;
        const float g = 0.17f * grow;
        const ImVec2 boat[4] = {put(-1.15f - g, -0.1f - g), put(1.15f + g, -0.1f - g), put(0.7f + g, 0.62f + g), put(-0.7f - g, 0.62f + g)};
        c.list->AddConvexPolyFilled(boat, 4, hull);
        const ImVec2 cloth[3] = {put(-0.75f - 1.4f * g, -0.24f + g), put(0.1f, -1.65f - 2.0f * g), put(0.6f + 1.4f * g, -0.24f + g)};
        c.list->AddConvexPolyFilled(cloth, 3, sail);
    }
    c.keyLine(cx - 0.5f * c.keyLineWidth(what, 25.0f * u), c.height - 24.0f * u, 25.0f * u, hud::kPaper, what);
    if (m_wordAge < 0.75f)
        c.text(cx, top - 58.0f * u - 26.0f * m_wordAge * u, 38.0f * hud::easeOutBack(std::min(m_wordAge / 0.12f, 1.0f)) * u, m_wordColor, m_word, hud::Canvas::Align::Center, std::min(3.0f * (0.75f - m_wordAge), 1.0f));
    if (m_lazy > 0 && m_bite < 0.0f)
        c.text(cx, 24.0f * u, 26.0f * u, hud::kRed, m_bite < -1.5f ? "HERE IT COMES!" : m_lazy + 1 < m_tune.lazy ? "MISSED MARKS CALL THE SHARK!" : "ONE MORE MISS AND THE SHARK BITES!", hud::Canvas::Align::Center);
    // How high it goes already.
    c.bar(c.width - 254.0f * u, c.height - 52.0f * u, 210.0f * u, 18.0f * u, std::min(m_swing / kTopSwing, 1.0f), hud::kOrange, 0);
    c.text(c.width - 250.0f * u, c.height - 82.0f * u, 22.0f * u, hud::kPaper, "HEIGHT");
}

void PirateShip::drawDeck(const hud::Canvas& c, const Stage& stage) const
{
    const float u = c.u;
    const auto prompt = [&](const char* line) {
        const float size = 34.0f * u;
        c.keyLine(0.5f * (c.width - c.keyLineWidth(line, size)), c.height - 48.0f * u, size, hud::kPaper, line, m_clock);
    };
    bool prompted = false;
    // What the captain covers in the picture: no marks across his back.
    const ImVec2 head = c.project(onShip(stage, captain() + glm::vec3(0.0f, 4.6f * crouch(), 0.0f))).position, feet = c.project(onShip(stage, captain() + glm::vec3(0.0f, 0.0f, -1.2f))).position;
    const float wide = std::abs(c.project(onShip(stage, captain() + glm::vec3(1.7f, 3.4f, 0.0f))).position.x - head.x);
    for (const Threat& threat : m_threats) {
        const float left = threat.time - m_clock;
        if (threat.state != 0 || !threat.warned)
            continue;
        if (threat.kind == Kind::Barrels) {
            for (int lane = -1; lane <= 1; ++lane) { // arrows run along the planks that will be hit
                if (!(threat.lanes & (1 << (lane + 1))))
                    continue;
                for (int i = 0; i < 4; ++i) {
                    const float z = 3.6f - 1.75f * (static_cast<float>(i) + std::fmod(3.0f * m_clock, 1.0f));
                    if (z > barrelAt(threat, lane, -left).z - 1.6f)
                        continue; // it is past there
                    const auto corner = [&](float x, float dz) { return c.project(onShip(stage, {-kLane * static_cast<float>(lane) + x, 0.12f, z + dz})).position; };
                    const ImVec2 mark[6] = {corner(-1.0f, 0.35f), corner(0.0f, -0.55f), corner(1.0f, 0.35f), corner(1.0f, 1.0f), corner(0.0f, 0.1f), corner(-1.0f, 1.0f)};
                    const ImVec2 middle = corner(0.0f, 0.0f);
                    if (std::abs(middle.x - head.x) > wide + 20.0f * u || middle.y < head.y - 8.0f * u || middle.y > feet.y)
                        c.list->AddConcavePolyFilled(mark, 6, hud::withAlpha(hud::kRed, 0.75f));
                }
            }
            if (!prompted) {
                const bool stay = threat.lanes == 5;
                prompt(stay ? "STAY IN THE MIDDLE" : threat.lanes == 3 ? "hold [D]" : threat.lanes == 6 ? "hold [A]" : "hold [A] or [D]");
                prompted = true;
            }
        } else if (threat.kind == Kind::Boom) {
            const ImVec2 p = c.project(onShip(stage, captain() + glm::vec3(0.0f, 4.6f, 0.0f))).position;
            c.text(p.x, p.y - 44.0f * u, 50.0f * u, std::fmod(m_clock, 0.24f) < 0.14f ? hud::kGold : hud::kPaper, "DUCK!", hud::Canvas::Align::Center);
            c.arrow(ImVec2(p.x + (threat.side > 0.0f ? 150.0f : -150.0f) * u, p.y - 22.0f * u), {-threat.side, 0.0f}, 26.0f * u, hud::kRed);
            if (!prompted) {
                prompt("hold [S]");
                prompted = true;
            }
        } else {
            const ImVec2 p = c.project(onShip(stage, laneSpot(0) + glm::vec3(0.0f, 3.1f, kReach))).position;
            closingRing(c, p, left / m_tune.shot, 40.0f, std::abs(left) < 0.14f);
            if (!m_note.what.head && !prompted) {
                prompt("[SPACE] when the rings meet");
                prompted = true;
            }
        }
    }
    if (m_rally >= 0 && !m_sunk && m_rallyMisses < 3) {
        if (m_rallyHome && m_rallyTime >= 0.0f) {
            const ImVec2 p = c.project(onShip(stage, laneSpot(m_rallyLane) + glm::vec3(0.0f, 3.1f, kReach))).position;
            const float left = (1.0f - m_rallyTime) * m_rallyLength;
            closingRing(c, p, left / 1.4f, 58.0f, std::abs(left) < 0.14f);
            if (const float way = kLane * static_cast<float>(m_rallyLane) - m_lane; std::abs(way) > 1.5f)
                c.arrow(ImVec2(p.x - (way > 0.0f ? 120.0f : -120.0f) * u, p.y), {way > 0.0f ? 1.0f : -1.0f, 0.0f}, 34.0f * u, hud::kGold);
        }
        if (m_rally == 0 && !m_note.what.head)
            prompt("[SPACE] send it back!");
        else if (m_rally > 0 && m_rallyHome && m_rallyLane != 0)
            prompt(m_rallyLane < 0 ? "hold [A] and [SPACE]" : "hold [D] and [SPACE]");
        for (int i = 0; i < m_tune.rallies; ++i) { // what it still takes
            const ImVec2 p(0.5f * c.width + 40.0f * (static_cast<float>(i) - 0.5f * static_cast<float>(m_tune.rallies - 1)) * u, 40.0f * u);
            c.list->AddCircleFilled(p, 15.0f * u, hud::kInk, 24);
            c.list->AddCircleFilled(p, 11.0f * u, i < m_rally ? hud::kGold : IM_COL32(96, 80, 110, 255), 24);
        }
    }
    if (!m_hat && !m_sunk && !m_note.what.head)
        c.text(0.5f * c.width, 66.0f * u, 27.0f * u, hud::kRed, "NO HAT: THE NEXT HIT COSTS A HEART!", hud::Canvas::Align::Center);
}

void PirateShip::drawThrow(const hud::Canvas& c, const Stage& stage) const
{
    const float u = c.u;
    const float cx = 0.5f * c.width;
    const auto line = [&](const char* text, float size) { c.keyLine(cx - 0.5f * c.keyLineWidth(text, size * u), c.height - 44.0f * u, size * u, hud::kPaper, text, m_clock); };
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "THROW %d / 3", m_throw + 1);
    c.text(cx, 20.0f * u, 30.0f * u, hud::kPaper, buffer, hud::Canvas::Align::Center);
    if (m_flight == Flight::Aim) {
        const bool pulls = m_pull > 0.02f;
        const float reach = landing(), off = std::abs(reachOf(m_pull) - wanted());
        const ImU32 color = off < m_tune.green ? hud::kGreen : off < 1.6f * m_tune.green ? hud::kGold : hud::kRed;
        if (pulls) { // where the figurehead will fly
            const float v = speedFor(reach), whole = reach / (v * std::cos(kLetGo));
            for (int i = 1; i <= 22; ++i) {
                const float t = whole * static_cast<float>(i) / 22.0f;
                const glm::vec3 p = start() + glm::vec3(v * std::cos(kLetGo) * t + kNose * static_cast<float>(i) / 22.0f, v * std::sin(kLetGo) * t - 0.5f * kFlightGravity * t * t, 0.0f);
                const hud::ScreenPoint at = c.project(in(stage, p));
                if (!at.visible)
                    continue;
                c.list->AddCircleFilled(at.position, 8.0f * u, hud::kInk, 16);
                c.list->AddCircleFilled(at.position, 5.0f * u, color, 16);
            }
            ImVec2 mark[33];
            for (int i = 0; i <= 32; ++i) {
                const float a = 2.0f * kPi * static_cast<float>(i) / 32.0f;
                mark[i] = c.project(in(stage, {start().x + reach + kNose + 3.4f * std::cos(a), 0.4f, 3.4f * std::sin(a)})).position;
            }
            c.list->AddPolyline(mark, 33, hud::kInk, 11.0f * u);
            c.list->AddPolyline(mark, 33, color, 6.0f * u);
        }
        const float w = 360.0f * u, x = cx - 0.5f * w, y = c.height - 104.0f * u;
        const float ideal = (wanted() - reachOf(0.0f)) / (reachOf(kMostPull) - reachOf(0.0f)), slack = m_tune.green / (reachOf(kMostPull) - reachOf(0.0f));
        c.bar(x, y, w, 24.0f * u, m_pull / kMostPull, color, 0);
        c.slab(x + (ideal - slack) * w, y - 7.0f * u, 2.0f * slack * w, 5.0f * u, hud::kGreen);
        c.slab(x + (ideal - slack) * w, y + 26.0f * u, 2.0f * slack * w, 5.0f * u, hud::kGreen);
        line(pulls ? off < m_tune.green ? "NOW!  let go of [SPACE]" : "hold [SPACE] until the bar is green" : m_throw == 0 ? "hold [SPACE] to pull it back" : m_throw == 1 ? "hold [SPACE] to pull it back   later [MOUSE] lights the kegs" : "hold [SPACE] to pull it back   later [A] [D] away from the arms", 27.0f);
        if (m_aimLeft < 3.0f) {
            std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(std::ceil(std::max(m_aimLeft, 0.0f))));
            c.text(cx, 0.3f * c.height, 90.0f * u, hud::kRed, buffer, hud::Canvas::Align::Center);
        }
    } else if (m_flight == Flight::Fly && !m_hitSomething && !(m_throw == 1 && m_real > 0.0f)) {
        if (!(m_throw == 2 && ramming()) && !(m_throw == 0 && m_note.what.head))
            line(m_throw < 2 ? "[A] [D] STEER TO THE YELLOW ARROW" : "[A] [D] AWAY FROM THE !!", 30.0f);
        if (m_throw < 2) { // how far it is off
            const hud::ScreenPoint at = c.project(in(stage, target() + glm::vec3(0.0f, 9.0f, 0.0f)));
            const float side = m_targetSide - m_at.z;
            c.arrow(ImVec2(at.position.x, at.position.y - 20.0f * u + 6.0f * u * std::sin(9.0f * m_clock)), {0.0f, 1.0f}, 22.0f * u, std::abs(side) < 3.5f ? hud::kGreen : hud::kGold);
            if (std::abs(side) > 3.5f)
                c.arrow(ImVec2(cx + (side > 0.0f ? 230.0f : -230.0f) * u, 0.55f * c.height), {side > 0.0f ? 1.0f : -1.0f, 0.0f}, 34.0f * u, hud::kGold);
        } else {
            for (int i = 0; i < 2; ++i) {
                const float left = slapTime(i) - m_flightTime;
                if (left < 0.0f || left > 0.66f || (i == 1 && m_slaps[0] == 0))
                    continue;
                const float side = slapSide(i);
                const float blink = std::fmod(m_flightTime, 0.09f) < 0.055f ? 1.0f : 0.45f;
                const ImVec2 from = c.project(in(stage, m_at + glm::vec3(8.0f, 5.0f, 12.0f * side))).position, to = c.project(in(stage, m_at + glm::vec3(8.0f, 2.0f, -12.0f * side))).position;
                c.text(from.x, from.y - 30.0f * u, 60.0f * u, hud::kRed, "!!", hud::Canvas::Align::Center, blink);
                c.arrow(to, {-side, 0.0f}, 42.0f * u, hud::kGreen);
            }
            const float left = m_pressed >= 0.0f ? 0.0f : untilRam();
            if (m_ram == 0 && ramming() && left < 0.6f) {
                const hud::ScreenPoint at = c.project(in(stage, target() + glm::vec3(-4.5f, 6.5f, 0.0f)));
                closingRing(c, at.position, left / 0.55f, 64.0f, std::abs(left) < 0.09f);
                line("[SPACE] RAM IT", 34.0f);
            }
        }
    } else if (m_flight == Flight::Kegs) {
        for (const Piece& piece : m_pieces) {
            if (piece.what != 2)
                continue;
            const hud::ScreenPoint at = c.project(in(stage, piece.p));
            if (piece.lit) {
                ring(c, at.position, 30.0f, hud::kGold, 6.0f);
                continue;
            }
            const float grow = 40.0f + 4.0f * std::sin(11.0f * m_real);
            ring(c, at.position, grow, hud::kRed, 7.0f);
            for (int k = 0; k < 4; ++k) {
                const float a = 2.0f * m_real + 0.5f * kPi * static_cast<float>(k);
                const glm::vec2 d(std::cos(a), std::sin(a));
                c.arrow(ImVec2(at.position.x + (grow + 17.0f) * u * d.x, at.position.y + (grow + 17.0f) * u * d.y), -d, 11.0f * u, hud::kRed);
            }
        }
        c.bar(cx - 170.0f * u, 66.0f * u, 340.0f * u, 18.0f * u, 1.0f - m_real / m_tune.kegs, hud::kRed, 0);
        if (!m_note.what.head)
            line("[MOUSE] CLICK ALL THREE KEGS!", 32.0f);
        // The torch.
        const ImVec2 p(m_pointer.x * u, m_pointer.y * u);
        const float f = 1.0f + 0.12f * std::sin(23.0f * m_real);
        c.list->AddLine(p, ImVec2(p.x + 34.0f * u, p.y + 50.0f * u), hud::kInk, 15.0f * u);
        c.list->AddLine(p, ImVec2(p.x + 33.0f * u, p.y + 48.0f * u), IM_COL32(150, 88, 44, 255), 8.0f * u);
        c.list->AddCircleFilled(p, 19.0f * f * u, hud::kInk, 24);
        c.list->AddCircleFilled(p, 15.0f * f * u, hud::kOrange, 24);
        c.list->AddCircleFilled(p, 8.0f * f * u, hud::kGold, 20);
    }
}

// ---------------------------------------------------------------- the good player

Input PirateShip::autoplay(const Stage& stage, const PassView& view)
{
    if (m_round == 0)
        return playRhythm();
    if (m_round == 1)
        return playDeck();
    return playThrow(stage, view);
}

Input PirateShip::playRhythm()
{
    Input input;
    const auto press = [&] {
        input.action = input.actionHeld = true;
        m_botError = m_bot.range(-0.14f, 0.02f); // like everybody in a rhythm, rather ahead of it than behind
    };
    if (m_big == 1) {
        const float late = (m_phase - kPi * static_cast<float>(kBigPass)) / phaseSpeed();
        if (late > 0.5f * m_botError)
            press();
    } else if (m_big == 3) {
        if (m_bigReal > 1.25f + m_botError)
            press();
    } else if (m_big == 0) {
        for (const Note& note : m_notes) {
            if (note.state == 1) {
                input.actionHeld = m_phase < note.letGo + m_botError * phaseSpeed();
                break;
            }
            if (note.state == 0) {
                if (m_phase > note.phase + m_botError * phaseSpeed())
                    press();
                break;
            }
        }
    }
    return input;
}

Input PirateShip::playDeck()
{
    Input input;
    const auto press = [&] {
        input.action = input.actionHeld = true;
        m_botError = m_bot.range(-0.13f, 0.01f);
    };
    if (m_rally >= 0) {
        input.action = false;
        input.left = m_rallyHome && m_rallyLane < 0 && m_rallyTime > 0.3f;
        input.right = m_rallyHome && m_rallyLane > 0 && m_rallyTime > 0.3f;
        if (m_rallyHome && !m_sunk && (m_rallyTime - 1.0f) * m_rallyLength > m_botError && m_slash < 0.0f)
            press();
        return input;
    }
    int lane = 0;
    bool chosen = false;
    for (const Threat& threat : m_threats) {
        const float left = threat.time - m_clock;
        if (threat.kind == Kind::Barrels && left > -barrelClear() - 0.03f && left < 0.95f && !chosen) {
            chosen = true;
            for (const int wish : {m_laneWish, 0, -1, 1}) {
                if (!(threat.lanes & (1 << (wish + 1)))) {
                    lane = wish;
                    break;
                }
            }
        } else if (threat.kind == Kind::Boom && left > -0.3f && left < 0.5f) {
            input.down = true;
        } else if (threat.kind == Kind::Ball && threat.state == 0 && threat.warned && -left > m_botError) {
            press();
        }
    }
    input.left = lane < 0;
    input.right = lane > 0;
    return input;
}

Input PirateShip::playThrow(const Stage& stage, const PassView& view)
{
    Input input;
    const auto steerTo = [&](float z) {
        const float off = z - m_at.z - 0.12f * m_velocity.z;
        input.left = off < -0.7f;
        input.right = off > 0.7f;
    };
    switch (m_flight) {
    case Flight::Aim:
        input.actionHeld = m_flightTime > 0.9f && !(m_pull > 0.1f && reachOf(m_pull) > wanted() + 1.3f * m_botError);
        input.action = input.actionHeld && !m_pulled;
        break;
    case Flight::Fly:
        if (m_throw < 2) {
            steerTo(m_targetSide);
        } else {
            steerTo(m_slaps[0] == 0 ? -4.2f * slapSide(0) : m_slaps[1] == 0 ? -4.2f * slapSide(1) : 0.0f);
            if (m_ram == 0 && m_slaps[1] != 0 && untilRam() < 0.06f + 0.03f * m_botError)
                input.action = input.actionHeld = true;
        }
        break;
    case Flight::Kegs: { // from one keg to the next, with a short look at each
        std::vector<glm::vec3> stops{in(stage, target() + glm::vec3(-6.0f, 1.0f, 0.0f))};
        size_t lit = 0;
        for (const Piece& piece : m_pieces) {
            if (piece.what == 2) {
                stops.push_back(in(stage, piece.p));
                lit += piece.lit ? 1 : 0;
            }
        }
        const size_t next = std::min(lit, stops.size() - 2);
        const float t = (m_real - 0.45f - 0.6f * static_cast<float>(next)) / 0.42f;
        input = aimAt(view, glm::mix(stops[next], stops[next + 1], lit >= stops.size() - 1 ? 1.0f : smooth(t)));
        input.pressed = input.held = t > 1.15f && lit < stops.size() - 1;
        break;
    }
    case Flight::Swing:
    case Flight::Crash:
        break;
    }
    return input;
}

} // namespace

std::unique_ptr<Attraction> makePirateShip() { return std::make_unique<PirateShip>(); }

} // namespace park
