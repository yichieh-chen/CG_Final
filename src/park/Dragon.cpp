// The finale: the sea dragon that drank the colours of the park. Every ride that the player has brought back helps.
#include "park/Attraction.h"

#include "core/ModelKit.h"
#include "game/InkDrops.h"
#include "game/Tentacle.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace park {

namespace {

using namespace models::kit;
using glm::vec2;
using glm::vec3;
using glm::vec4;
using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.28318531f;
constexpr float kBoatZ = 33.0f;
constexpr float kLane = 12.0f;
constexpr float kRingRadius = 34.0f;  // canvas units
constexpr float kRingReach = 50.0f;   // a click this near counts
constexpr float kLightRadius = 118.0f;
constexpr float kBatWindow = 0.25f;   // seconds before and after a ball arrives
constexpr float kBeatWindow = 0.19f;
constexpr float kBlow = 0.26f;        // seconds from the end of a warning to the slam
constexpr float kHiding = -16.0f;     // height of the head: only its eyes and horns are out of the water
constexpr float kJump = 0.7f;         // seconds in the air
constexpr float kJumpLead = 0.33f;    // the ring closes this long before the arm arrives: the top of the jump
constexpr float kSweepWarn = 0.95f, kSweepTime = 0.95f, kSweepReach = 34.0f;
constexpr int kStamps = 6;
const vec3 kHome(0.0f, 0.0f, -8.0f);
const vec3 kBottle(0.0f, 0.0f, -14.5f);

// Places on the head, in its own coordinates.
const vec3 kNose(0.0f, 25.0f, 22.0f);
const vec3 kThroat(0.0f, 17.5f, 15.0f);
const vec3 kFace(0.0f, 21.0f, 9.0f);
const vec3 kLeftEye(-5.8f, 27.4f, 9.2f);
const vec3 kRightEye(5.8f, 27.4f, 9.2f);
const vec3 kLeftFin(-16.0f, 24.0f, -4.0f);
const vec3 kRightFin(16.0f, 24.0f, -4.0f);
const vec3 kCrown(0.0f, 37.0f, -3.0f);

const std::array<vec3, 5> kInks{{{1.0f, 0.10f, 0.10f}, {1.0f, 0.55f, 0.03f}, {0.05f, 0.80f, 0.55f}, {0.10f, 0.35f, 1.0f}, {0.85f, 0.10f, 0.90f}}};
const vec3 kDarkInk(0.30f, 0.04f, 0.60f);

vec3 inkOf(int i) { return kInks[static_cast<size_t>(i) % kInks.size()]; }

float ease(float t) { return glm::smoothstep(0.0f, 1.0f, t); }

// A number between 0 and 1 that belongs to n.
float scatter(float n)
{
    const float x = std::sin(n * 12.9898f) * 43758.547f;
    return x - std::floor(x);
}

glm::mat4 moved(const vec3& p) { return glm::translate(glm::mat4(1.0f), p); }
glm::mat4 turnedX(float a) { return glm::rotate(glm::mat4(1.0f), a, vec3(1.0f, 0.0f, 0.0f)); }
glm::mat4 turnedY(float a) { return glm::rotate(glm::mat4(1.0f), a, vec3(0.0f, 1.0f, 0.0f)); }
glm::mat4 turnedZ(float a) { return glm::rotate(glm::mat4(1.0f), a, vec3(0.0f, 0.0f, 1.0f)); }
glm::mat4 sized(float s) { return glm::scale(glm::mat4(1.0f), vec3(s)); }
glm::mat4 sized(const vec3& s) { return glm::scale(glm::mat4(1.0f), s); }

// Looks along +Z in the given direction.
glm::mat4 heading(const vec3& p, const vec3& way)
{
    const vec3 z = glm::normalize(way);
    const vec3 x = glm::normalize(glm::cross(std::abs(z.y) > 0.98f ? vec3(0.0f, 0.0f, 1.0f) : vec3(0.0f, 1.0f, 0.0f), z));
    return glm::mat4(vec4(x, 0.0f), vec4(glm::cross(z, x), 0.0f), vec4(z, 0.0f), vec4(p, 1.0f));
}

vec3 mapped(const glm::mat4& m, const vec3& p) { return vec3(m * vec4(p, 1.0f)); }

// ---------------------------------------------------------------- models

template <typename Build>
MeshPtr built(const Build& build) { return std::make_shared<const MeshData>(build()); }

std::vector<vec3> circle(float radius, float z, int steps, float from = 0.0f, float to = kTwoPi)
{
    std::vector<vec3> points;
    for (int i = 0; i <= steps; ++i) {
        const float a = glm::mix(from, to, static_cast<float>(i) / static_cast<float>(steps));
        points.emplace_back(radius * std::cos(a), radius * std::sin(a), z);
    }
    return points;
}

MeshData evenTube(const std::vector<vec3>& points, float radius, int sides, const vec3& color)
{
    return tube(points, std::vector<float>(points.size(), radius), sides, color);
}

MeshData star(float radius, float thick, const vec3& color)
{
    std::vector<vec2> outline;
    for (int i = 0; i < 10; ++i) {
        const float a = 0.5f * kPi + 0.2f * kPi * static_cast<float>(i);
        outline.push_back((i % 2 ? 0.48f : 1.0f) * radius * vec2(std::cos(a), std::sin(a)));
    }
    return prism(outline, thick, color);
}

const MeshPtr& ballMesh()
{
    static const MeshPtr mesh = built([] { return icosphere(2, vec3(1.0f)); });
    return mesh;
}

// A striped tower of the gate with a dome like an onion.
const MeshPtr& towerMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 red = srgb(0xE8433A), cream = srgb(0xFFF1D6), gold = srgb(0xF7B733), violet = srgb(0x6A35B8), stone = srgb(0x7C6E92);
        MeshData m = models::lathe({{5.4f, -4.0f}, {5.4f, 1.6f}, {4.8f, 2.4f}, {4.2f, 2.6f}}, 12, stone);
        m.append(models::lathe({{4.5f, 2.4f}, {4.5f, 3.4f}, {3.6f, 3.8f}}, 12, gold));
        for (int i = 0; i < 6; ++i) {
            const float y = 3.6f + 3.0f * static_cast<float>(i);
            const float r = 3.5f - 0.13f * static_cast<float>(i);
            m.append(models::lathe({{r, y}, {r - 0.13f, y + 3.02f}}, 12, i % 2 ? cream : red));
        }
        m.append(models::lathe({{2.9f, 21.2f}, {4.4f, 22.4f}, {4.4f, 23.6f}, {3.4f, 24.2f}}, 12, gold));
        m.append(models::lathe({{3.0f, 24.0f}, {4.1f, 25.6f}, {3.9f, 27.2f}, {2.4f, 29.0f}, {0.9f, 30.4f}, {0.45f, 31.8f}, {0.0f, 32.0f}}, 12, violet));
        for (int i = 0; i < 6; ++i) { // ribs of the dome
            const glm::mat4 turn = turnedY(kTwoPi * static_cast<float>(i) / 6.0f);
            m.append(tube({{0.0f, 24.0f, 3.1f}, {0.0f, 25.6f, 4.15f}, {0.0f, 27.2f, 3.95f}, {0.0f, 29.0f, 2.45f}, {0.0f, 30.6f, 0.8f}}, {0.2f, 0.26f, 0.26f, 0.22f, 0.12f}, 5, gold), turn);
        }
        for (int i = 0; i < 4; ++i) { // windows
            const glm::mat4 turn = turnedY(0.5f * kPi * static_cast<float>(i));
            m.append(bevelBox({0.95f, 1.6f, 0.3f}, 0.15f, gold), turn * moved({0.0f, 17.0f, 2.85f}));
            m.append(glowing(bevelBox({0.62f, 1.25f, 0.3f}, 0.1f, srgb(0x4A3A6E)), Glow::Window), turn * moved({0.0f, 17.0f, 3.0f}));
        }
        m.append(ellipsoid(vec3(0.75f), 10, gold), moved({0.0f, 32.2f, 0.0f}));
        return m;
    });
    return mesh;
}

// Lamps around a tower; a mesh of their own, so that they can shine.
const MeshPtr& towerLampMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (int i = 0; i < 10; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 10.0f;
            m.append(ellipsoid(vec3(0.5f), 6, vec3(1.0f)), moved({4.55f * std::sin(a), 23.0f, 4.55f * std::cos(a)}));
            m.append(ellipsoid(vec3(0.42f), 6, vec3(1.0f)), moved({4.6f * std::sin(a), 3.2f, 4.6f * std::cos(a)}));
        }
        return m;
    });
    return mesh;
}

constexpr float kArchRadius = 17.0f;

// The left half of the arch over the gate; its foot is at the origin, the middle at (kArchRadius, 0.62 kArchRadius).
const MeshPtr& archMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 violet = srgb(0x5B2CA8), gold = srgb(0xF7B733), cream = srgb(0xFFF1D6);
        const auto at = [](float r, float a) { return vec2(kArchRadius + r * std::cos(a), 0.62f * r * std::sin(a)); };
        constexpr int kSteps = 9;
        const auto band = [&](float inner, float outer, float thick, const vec3& color) {
            std::vector<vec2> outline;
            for (int i = 0; i <= kSteps; ++i)
                outline.push_back(at(outer, glm::mix(0.5f * kPi + 0.02f, kPi, static_cast<float>(i) / kSteps)));
            for (int i = kSteps; i >= 0; --i)
                outline.push_back(at(inner, glm::mix(0.5f * kPi + 0.02f, kPi, static_cast<float>(i) / kSteps)));
            return prism(outline, thick, color);
        };
        MeshData m = band(15.2f, 20.6f, 1.5f, violet);
        m.append(band(14.6f, 15.5f, 2.1f, gold));
        m.append(band(20.3f, 21.2f, 2.1f, gold));
        for (int i = 0; i < 3; ++i) { // stars on it
            const float a = glm::mix(0.62f * kPi, 0.92f * kPi, static_cast<float>(i) / 2.0f);
            m.append(star(1.7f, 2.0f, i == 1 ? gold : cream), moved(vec3(at(17.9f, a), 0.0f)));
        }
        return m;
    });
    return mesh;
}

const MeshPtr& archLampMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (int i = 0; i < 8; ++i) {
            const float a = glm::mix(0.53f * kPi, 0.98f * kPi, static_cast<float>(i) / 7.0f);
            for (const float z : {-1.2f, 1.2f})
                m.append(ellipsoid(vec3(0.55f), 6, vec3(1.0f)), moved({kArchRadius + 20.8f * std::cos(a), 0.62f * 20.8f * std::sin(a), z}));
        }
        return m;
    });
    return mesh;
}

// The star on top of the gate, and the rays that turn behind it.
const MeshPtr& signMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m = star(4.6f, 1.6f, srgb(0xF7B733));
        m.append(star(3.0f, 2.2f, srgb(0xFFF1D6)));
        return m;
    });
    return mesh;
}

const MeshPtr& raysMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (int i = 0; i < 12; ++i) {
            const float far = i % 2 ? 6.4f : 7.8f;
            m.append(prism({{-0.55f, 4.0f}, {0.55f, 4.0f}, {0.0f, far}}, 0.5f, i % 2 ? srgb(0xFF4F9A) : srgb(0xFFD25A)), turnedZ(kTwoPi * static_cast<float>(i) / 12.0f));
        }
        return m;
    });
    return mesh;
}

// Pennants on two ropes between the towers, the bottle in the middle between them.
const MeshPtr& flagsMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (const float z : {-4.2f, 4.2f}) {
            std::vector<vec3> rope;
            for (int i = 0; i <= 16; ++i) {
                const float u = static_cast<float>(i) / 8.0f - 1.0f;
                rope.emplace_back(16.0f * u, 17.5f + 5.0f * u * u, z * (1.0f - 0.6f * u * u) * 2.2f);
            }
            m.append(evenTube(rope, 0.16f, 5, srgb(0x2E2440)));
            for (size_t i = 1; i < 16; ++i)
                m.append(prism({{-0.85f, 0.0f}, {0.0f, -2.3f}, {0.85f, 0.0f}}, 0.2f, inkOf(static_cast<int>(i))), moved(rope[i]));
        }
        return m;
    });
    return mesh;
}

// The bottle that holds the colours of the park.
const MeshPtr& bottleMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 glass = srgb(0xB9D4DC), edge = srgb(0x7FA5B8), cork = srgb(0xB57A46), stone = srgb(0x7C6E92), cream = srgb(0xFFF1D6), ink = srgb(0x2A1440);
        MeshData m = models::lathe({{10.0f, -4.0f}, {10.0f, 0.9f}, {9.0f, 1.9f}, {0.0f, 1.9f}}, 14, stone);
        m.append(models::lathe({{8.0f, 1.8f}, {8.0f, 3.0f}, {7.4f, 3.4f}}, 18, edge));
        m.append(models::lathe({{7.2f, 3.2f}, {7.2f, 16.6f}, {6.4f, 18.6f}, {3.6f, 20.4f}, {2.7f, 21.6f}, {2.7f, 25.0f}}, 18, glass));
        m.append(models::lathe({{3.0f, 24.4f}, {3.6f, 24.8f}, {3.6f, 26.0f}, {3.0f, 26.4f}, {2.2f, 26.4f}}, 18, edge));
        m.append(models::lathe({{2.1f, 26.0f}, {2.4f, 29.0f}, {0.0f, 29.2f}}, 12, cork));
        // The label lies around it, with a drop on it.
        std::vector<vec2> label;
        for (int i = 0; i <= 8; ++i)
            label.push_back(7.9f * vec2(std::sin(-0.75f + 1.5f * static_cast<float>(i) / 8.0f), std::cos(-0.75f + 1.5f * static_cast<float>(i) / 8.0f)));
        for (int i = 8; i >= 0; --i)
            label.push_back(7.0f * vec2(std::sin(-0.75f + 1.5f * static_cast<float>(i) / 8.0f), std::cos(-0.75f + 1.5f * static_cast<float>(i) / 8.0f)));
        std::reverse(label.begin(), label.end());
        m.append(prism(label, 8.4f, cream), moved({0.0f, 10.4f, 0.0f}) * turnedX(-0.5f * kPi) * sized({1.0f, -1.0f, -1.0f}));
        m.append(models::lathe({{0.0f, -2.1f}, {1.3f, -1.7f}, {1.8f, -0.6f}, {1.3f, 0.7f}, {0.0f, 3.0f}}, 12, ink), moved({0.0f, 10.4f, 7.7f}) * sized({1.0f, 1.0f, 0.35f}));
        return m;
    });
    return mesh;
}

// Five bands of ink, from y = 0 to 1; grows in the bottle.
const MeshPtr& bandsMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (int i = 0; i < 5; ++i) {
            const float y = 0.2f * static_cast<float>(i);
            m.append(models::lathe({{7.55f, y}, {7.55f, y + 0.2f}}, 18, inkOf(i)));
        }
        return m;
    });
    return mesh;
}

// A skin over ribs from the stern to the bow. Every rib: z, half the width, keel, deck, rail.
struct Rib { float z, half, keel, deck, rail; };

MeshData hullOf(const std::vector<Rib>& ribs, const vec3& side, const vec3& stripe, const vec3& deck)
{
    constexpr std::array<float, 9> kDegrees{{-90.0f, -74.0f, -56.0f, -30.0f, 0.0f, 30.0f, 56.0f, 74.0f, 90.0f}};
    constexpr size_t kAround = kDegrees.size() + 4;
    const auto around = [&](const Rib& rib) {
        std::array<vec3, kAround> p;
        for (size_t i = 0; i < kDegrees.size(); ++i) {
            const float a = glm::radians(kDegrees[i]);
            const float x = std::copysign(std::pow(std::abs(std::sin(a)), 0.7f), a) * rib.half;
            p[i] = {i == 4 ? 0.0f : x, glm::mix(rib.rail, rib.keel, std::pow(std::max(std::cos(a), 0.0f), 0.8f)), rib.z};
        }
        const float inner = 0.84f * rib.half;
        p[9] = {inner, rib.rail, rib.z};
        p[10] = {0.96f * inner, rib.deck, rib.z};
        p[11] = {-0.96f * inner, rib.deck, rib.z};
        p[12] = {-inner, rib.rail, rib.z};
        return p;
    };
    const auto color = [&](size_t i) { return i >= 8 ? deck : i == 1 || i == 6 ? stripe : side; };
    MeshData mesh;
    for (size_t r = 0; r + 1 < ribs.size(); ++r) {
        const auto a = around(ribs[r]), b = around(ribs[r + 1]);
        for (size_t i = 0; i < kAround; ++i) {
            const size_t n = (i + 1) % kAround;
            addPolygon(mesh, {a[i], a[n], b[n]}, color(i));
            addPolygon(mesh, {a[i], b[n], b[i]}, color(i));
        }
    }
    for (const bool bow : {false, true}) {
        const auto p = around(bow ? ribs.back() : ribs.front());
        const vec3 middle(0.0f, 0.5f * (p[4].y + p[10].y), p[4].z);
        for (size_t i = 0; i < kAround; ++i)
            addPolygon(mesh, {middle, p[bow ? i : (i + 1) % kAround], p[bow ? (i + 1) % kAround : i]}, stripe);
    }
    creaseNormals(mesh, 38.0f);
    return mesh;
}

// A square sail that the wind fills towards +Z; its foot is at y = 0.
MeshData squareSail(float width, float height, float belly, const vec3& a, const vec3& b)
{
    MeshData sail;
    constexpr int kRows = 5, kColumns = 8;
    const auto at = [&](int c, int r, float back) {
        const float u = 2.0f * static_cast<float>(c) / kColumns - 1.0f, v = static_cast<float>(r) / kRows;
        const float z = belly * (1.0f - u * u) * (0.35f + 0.65f * std::sin(kPi * std::min(v + 0.12f, 1.0f)));
        return vec3(0.5f * width * u * (1.0f - 0.14f * v), height * v, z - back);
    };
    for (int r = 0; r < kRows; ++r) {
        const vec3& color = r % 2 ? b : a;
        for (int c = 0; c < kColumns; ++c) {
            addPolygon(sail, {at(c, r, 0.0f), at(c + 1, r, 0.0f), at(c + 1, r + 1, 0.0f)}, color);
            addPolygon(sail, {at(c, r, 0.0f), at(c + 1, r + 1, 0.0f), at(c, r + 1, 0.0f)}, color);
            addPolygon(sail, {at(c + 1, r + 1, 0.22f), at(c + 1, r, 0.22f), at(c, r, 0.22f)}, color);
            addPolygon(sail, {at(c, r + 1, 0.22f), at(c + 1, r + 1, 0.22f), at(c, r, 0.22f)}, color);
        }
    }
    creaseNormals(sail, 40.0f);
    return sail;
}

// A pirate ship about 24 units long, waterline at y = 0. The rigging is a part of its own.
const MeshPtr& shipMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 wood = srgb(0xA8562B), dark = srgb(0x5A2A1C), deck = srgb(0xD79A55), gold = srgb(0xF7B733), iron = srgb(0x2E2440);
        MeshData m = hullOf({{-11.5f, 2.9f, 1.8f, 6.6f, 8.0f}, {-9.0f, 3.9f, -0.6f, 6.6f, 7.8f}, {-6.2f, 4.4f, -2.0f, 6.4f, 7.4f}, {-5.8f, 4.4f, -2.0f, 3.2f, 4.8f}, {-1.0f, 4.7f, -2.4f, 3.0f, 4.4f},
                             {4.0f, 4.2f, -2.1f, 3.3f, 4.8f}, {8.0f, 2.8f, -1.2f, 4.4f, 6.0f}, {11.5f, 0.5f, 1.6f, 6.4f, 7.2f}},
                            wood, gold, deck);
        m.append(tube({{0.0f, 6.2f, 10.0f}, {0.0f, 8.4f, 14.5f}, {0.0f, 9.8f, 18.0f}}, {0.45f, 0.35f, 0.15f}, 6, dark)); // bowsprit
        m.append(ellipsoid({0.8f, 1.0f, 1.3f}, 10, gold), moved({0.0f, 5.4f, 12.0f}));
        for (int i = 0; i < 4; ++i) { // gun ports
            const float z = -4.0f + 3.0f * static_cast<float>(i);
            appendPair(m, bevelBox({0.3f, 0.75f, 0.75f}, 0.1f, gold), moved({4.35f - 0.09f * std::abs(z + 1.0f), 1.7f, z}));
            appendPair(m, evenTube({{0.0f, 0.0f, 0.0f}, {1.5f, 0.05f, 0.0f}}, 0.42f, 8, iron), moved({4.0f - 0.09f * std::abs(z + 1.0f), 1.7f, z}));
        }
        for (const float x : {-1.7f, 0.0f, 1.7f}) // windows of the cabin
            m.append(glowing(bevelBox({0.6f, 0.85f, 0.2f}, 0.1f, srgb(0xFFD25A)), Glow::Window), moved({x, 5.3f, -11.55f}));
        for (const float x : {-2.6f, 2.6f})
            m.append(glowing(ellipsoid({0.6f, 0.8f, 0.6f}, 8, srgb(0xFFC23A)), Glow::Lamp), moved({x, 9.0f, -11.2f}));
        return m;
    });
    return mesh;
}

const MeshPtr& riggingMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 dark = srgb(0x5A2A1C), red = srgb(0xD8352F), cream = srgb(0xFFF1D6), black = srgb(0x1C1426);
        MeshData m;
        for (const vec2 mast : {vec2(3.6f, 21.0f), vec2(-4.2f, 17.0f)}) {
            const bool main = mast.x > 0.0f;
            m.append(tube({{0.0f, 2.5f, mast.x}, {0.0f, mast.y, mast.x}}, {0.5f, 0.25f}, 7, dark));
            const float low = main ? 6.4f : 9.0f, wide = main ? 11.0f : 8.0f, high = main ? 6.8f : 5.2f;
            m.append(squareSail(wide, high, 2.2f, cream, red), moved({0.0f, low, mast.x + 0.3f}));
            m.append(squareSail(0.68f * wide, 0.55f * high, 1.4f, red, cream), moved({0.0f, low + high + 0.7f, mast.x + 0.3f}));
            for (const vec2 yard : {vec2(low + high, 0.5f), vec2(low, 0.55f), vec2(low + 1.55f * high + 0.7f, 0.33f)})
                m.append(evenTube({{-yard.y * wide, yard.x, mast.x + 0.2f}, {yard.y * wide, yard.x, mast.x + 0.2f}}, 0.24f, 6, dark));
        }
        m.append(ellipsoid({1.5f, 1.4f, 0.3f}, 12, black), moved({0.0f, 10.4f, 6.15f})); // the skull on the great sail
        m.append(ellipsoid({1.1f, 1.0f, 0.3f}, 12, cream), moved({0.0f, 10.5f, 6.35f}));
        m.append(bevelBox({0.6f, 0.45f, 0.25f}, 0.1f, cream), moved({0.0f, 9.4f, 6.3f}));
        for (const float x : {-0.42f, 0.42f})
            m.append(ellipsoid({0.28f, 0.33f, 0.2f}, 8, black), moved({x, 10.4f, 6.62f}));
        m.append(prism({{0.0f, 0.0f}, {-4.2f, -1.2f}, {-3.0f, 1.0f}, {-4.4f, 2.6f}, {0.0f, 2.6f}}, 0.25f, black), moved({0.0f, 18.4f, 3.6f}) * turnedY(0.5f * kPi));
        return m;
    });
    return mesh;
}

constexpr float kWheelRadius = 12.5f;
constexpr int kCabins = 8;

// Turns around Z.
const MeshPtr& wheelMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 pink = srgb(0xFF4F9A), gold = srgb(0xF7B733), cream = srgb(0xFFF1D6), teal = srgb(0x1FB8B0);
        MeshData m;
        for (const float z : {-1.7f, 1.7f}) {
            m.append(evenTube(circle(kWheelRadius, z, 28), 0.55f, 6, pink));
            m.append(evenTube(circle(0.55f * kWheelRadius, z, 18), 0.32f, 5, gold));
        }
        for (int i = 0; i < kCabins; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / kCabins;
            const vec3 out(std::cos(a), std::sin(a), 0.0f);
            for (const float z : {-1.7f, 1.7f})
                m.append(evenTube({vec3(0.0f, 0.0f, 0.6f * z), kWheelRadius * out + vec3(0.0f, 0.0f, z)}, 0.36f, 5, i % 2 ? teal : cream));
            m.append(evenTube({kWheelRadius * out - vec3(0.0f, 0.0f, 2.2f), kWheelRadius * out + vec3(0.0f, 0.0f, 2.2f)}, 0.3f, 5, gold));
        }
        m.append(ellipsoid({2.0f, 2.0f, 2.4f}, 12, gold));
        m.append(star(2.9f, 5.2f, pink));
        return m;
    });
    return mesh;
}

const MeshPtr& wheelLampMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (int i = 0; i < 16; ++i) {
            const float a = kTwoPi * (static_cast<float>(i) + 0.5f) / 16.0f;
            for (const float z : {-2.3f, 2.3f})
                m.append(ellipsoid(vec3(0.42f), 6, vec3(1.0f)), moved({kWheelRadius * std::cos(a), kWheelRadius * std::sin(a), z}));
        }
        return m;
    });
    return mesh;
}

// Hangs from the origin; white where the tint gives the colour.
const MeshPtr& cabinMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 cream = srgb(0xFFF1D6);
        MeshData m = models::lathe({{0.7f, -3.6f}, {1.7f, -3.2f}, {1.9f, -1.9f}, {1.6f, -1.8f}, {1.4f, -2.8f}, {0.0f, -2.9f}}, 10, vec3(1.0f));
        m.append(models::lathe({{2.1f, -0.7f}, {1.2f, 0.1f}, {0.0f, 0.4f}}, 10, vec3(1.0f)));
        for (int i = 0; i < 4; ++i) {
            const float a = 0.25f * kPi + 0.5f * kPi * static_cast<float>(i);
            m.append(evenTube({{1.6f * std::cos(a), -2.0f, 1.6f * std::sin(a)}, {1.6f * std::cos(a), -0.6f, 1.6f * std::sin(a)}}, 0.14f, 5, cream));
        }
        return m;
    });
    return mesh;
}

// Points along +Z. The tint gives the colour of its body.
const MeshPtr& rocketMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 white(1.0f), cream = srgb(0xFFF1D6), gold = srgb(0xF7B733), iron = srgb(0x2E2440);
        MeshData up = models::lathe({{0.9f, -3.0f}, {1.45f, -1.6f}, {1.55f, 0.6f}, {1.3f, 2.2f}}, 12, white);
        up.append(models::lathe({{1.42f, 1.4f}, {1.42f, 2.1f}}, 12, gold));
        up.append(models::lathe({{1.32f, 2.1f}, {0.85f, 3.6f}, {0.0f, 5.0f}}, 12, cream));
        up.append(models::lathe({{0.95f, -3.8f}, {0.8f, -2.9f}}, 10, iron));
        for (int i = 0; i < 4; ++i)
            up.append(prism({{1.1f, -1.0f}, {1.2f, -2.8f}, {3.0f, -4.4f}, {3.0f, -2.6f}}, 0.35f, gold), turnedY(0.25f * kPi + 0.5f * kPi * static_cast<float>(i)));
        MeshData m;
        m.append(up, alongZ());
        m.append(glowing(ellipsoid({0.6f, 0.35f, 0.6f}, 10, srgb(0x9BE8FF)), Glow::Lamp), moved({0.0f, 1.35f, 0.9f}));
        return m;
    });
    return mesh;
}

// The rockets of the dragon have a face: a shark that is full of ink. Points along +Z.
const MeshPtr& sharkMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 violet = srgb(0x7A35D0), belly = srgb(0xF1D9A0), red = srgb(0xE8433A), tooth = srgb(0xFFF7E0), black = srgb(0x120A18);
        MeshData up = models::lathe({{0.6f, -3.8f}, {1.6f, -2.0f}, {2.0f, 0.6f}, {1.6f, 2.8f}, {0.7f, 4.2f}, {0.0f, 4.6f}}, 12, violet);
        MeshData m;
        m.append(up, alongZ());
        m.append(ellipsoid({1.55f, 1.15f, 3.1f}, 12, belly), moved({0.0f, -0.95f, 0.8f}));
        m.append(evenTube({{-1.55f, -0.35f, 2.4f}, {-0.8f, -0.75f, 3.6f}, {0.8f, -0.75f, 3.6f}, {1.55f, -0.35f, 2.4f}}, 0.32f, 5, black));
        for (int i = 0; i < 5; ++i) {
            const float x = -1.2f + 0.6f * static_cast<float>(i);
            m.append(tube({{x, -0.5f, 3.75f - 0.45f * x * x}, {x, -1.15f, 3.95f - 0.45f * x * x}}, {0.26f, 0.0f}, 5, tooth));
        }
        appendPair(m, ellipsoid(vec3(0.62f), 10, tooth), moved({1.05f, 0.95f, 2.5f}));
        appendPair(m, ellipsoid(vec3(0.34f), 8, black), moved({1.2f, 1.05f, 3.0f}));
        appendPair(m, evenTube({{0.45f, 1.45f, 3.0f}, {1.7f, 1.95f, 2.5f}}, 0.2f, 5, black), glm::mat4(1.0f));
        m.append(prism({{-1.2f, 1.6f}, {1.4f, 1.6f}, {-1.6f, 4.2f}}, 0.4f, red), turnedY(-0.5f * kPi));
        for (int i = 0; i < 4; ++i)
            m.append(prism({{0.5f, -2.6f}, {1.2f, -2.0f}, {3.0f, -4.6f}, {2.0f, -4.8f}}, 0.4f, red), alongZ() * turnedY(0.25f * kPi + 0.5f * kPi * static_cast<float>(i)));
        return m;
    });
    return mesh;
}

// Faces +Z, about 7 units tall.
const MeshPtr& ghostMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 white = srgb(0xEAF6FF), dark = srgb(0x231638), pink = srgb(0xFF8FC0);
        MeshData m = models::lathe({{2.5f, -3.2f}, {2.2f, -1.4f}, {1.95f, 0.4f}, {1.7f, 1.8f}, {1.1f, 2.8f}, {0.0f, 3.2f}}, 14, white);
        for (int i = 0; i < 7; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 7.0f;
            m.append(tube({{2.0f * std::sin(a), -2.6f, 2.0f * std::cos(a)}, {2.4f * std::sin(a), -4.3f, 2.4f * std::cos(a)}}, {0.95f, 0.0f}, 6, white));
        }
        appendPair(m, tube({{1.6f, 0.4f, 0.6f}, {2.8f, 1.3f, 1.4f}, {3.3f, 2.4f, 1.6f}}, {0.7f, 0.55f, 0.3f}, 7, white), glm::mat4(1.0f));
        appendPair(m, ellipsoid({0.45f, 0.7f, 0.3f}, 10, dark), moved({0.72f, 1.1f, 1.72f}));
        m.append(ellipsoid({0.6f, 0.75f, 0.3f}, 10, dark), moved({0.0f, -0.5f, 1.95f}));
        appendPair(m, ellipsoid({0.35f, 0.22f, 0.2f}, 8, pink), moved({1.35f, 0.3f, 1.5f}));
        return m;
    });
    return mesh;
}

// The player's boat: a swan from a carousel, faces +Z, waterline at y = 0.
const MeshPtr& swanMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 white = srgb(0xFFF8EA), shade = srgb(0xF1D9C4), orange = srgb(0xFF8A1E), black = srgb(0x1C1426), gold = srgb(0xF7B733), red = srgb(0xD8352F);
        MeshData m = hullOf({{-5.0f, 1.0f, 1.1f, 2.0f, 2.9f}, {-3.6f, 2.4f, -0.6f, 1.1f, 2.2f}, {-1.0f, 3.0f, -1.2f, 0.9f, 1.9f}, {1.8f, 2.7f, -1.1f, 1.1f, 2.1f}, {4.0f, 1.4f, -0.2f, 1.9f, 2.6f}, {4.9f, 0.4f, 0.8f, 2.2f, 2.5f}},
                            white, gold, red);
        for (int i = 0; i < 3; ++i) { // feathers of the wings
            const float f = static_cast<float>(i);
            appendPair(m, ellipsoid({0.45f, 1.5f - 0.25f * f, 2.9f - 0.5f * f}, 12, i % 2 ? shade : white), moved({2.75f + 0.32f * f, 1.9f + 0.45f * f, -1.2f - 0.7f * f}) * turnedX(0.32f + 0.1f * f));
        }
        m.append(tube({{0.0f, 2.0f, -4.4f}, {0.0f, 3.4f, -5.9f}, {0.0f, 5.0f, -6.6f}}, {1.0f, 0.75f, 0.0f}, 8, white));
        m.append(tube({{0.0f, 1.6f, 3.6f}, {0.0f, 3.8f, 5.1f}, {0.0f, 6.2f, 4.6f}, {0.0f, 8.2f, 3.7f}, {0.0f, 9.6f, 4.3f}}, {1.25f, 0.95f, 0.72f, 0.66f, 0.7f}, 10, white));
        m.append(ellipsoid({1.0f, 0.95f, 1.25f}, 12, white), moved({0.0f, 9.9f, 4.8f}));
        m.append(tube({{0.0f, 9.8f, 5.6f}, {0.0f, 9.5f, 6.6f}, {0.0f, 9.0f, 7.4f}}, {0.6f, 0.45f, 0.0f}, 8, orange));
        appendPair(m, ellipsoid({0.2f, 0.28f, 0.28f}, 8, black), moved({0.86f, 10.15f, 5.2f}));
        for (const float a : {-0.6f, 0.0f, 0.6f}) // its crown
            m.append(tube({{0.45f * std::sin(a), 10.6f, 4.6f}, {1.0f * std::sin(a), 11.8f, 4.5f}}, {0.3f, 0.0f}, 6, gold));
        m.append(bevelBox({1.5f, 1.2f, 0.4f}, 0.2f, red), moved({0.0f, 2.2f, -2.9f}));
        return m;
    });
    return mesh;
}

// A pen as long as an oar: the player bats and draws with it. Along +Z from the grip.
const MeshPtr& penMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 teal = srgb(0x1FB8B0), gold = srgb(0xF7B733), iron = srgb(0x2E2440), cream = srgb(0xFFF1D6);
        MeshData up = models::lathe({{0.3f, -1.4f}, {0.5f, 0.0f}, {0.6f, 3.6f}}, 9, teal);
        up.append(models::lathe({{0.66f, 0.6f}, {0.66f, 1.1f}}, 9, cream));
        up.append(models::lathe({{0.8f, 3.4f}, {0.95f, 4.2f}, {0.8f, 4.9f}}, 9, iron));
        up.append(models::lathe({{1.1f, 4.8f}, {1.35f, 5.9f}, {0.8f, 7.4f}, {0.0f, 9.0f}}, 9, gold));
        MeshData m;
        m.append(up, alongZ());
        return m;
    });
    return mesh;
}

// A mine that pretends to be the dragon: only its eyes can be seen in the dark.
const MeshPtr& decoyMesh()
{
    static const MeshPtr mesh = built([] {
        const vec3 rust = srgb(0xB0492C), iron = srgb(0x4A3A6E), tooth = srgb(0xFFF7E0), black = srgb(0x120A18);
        MeshData m = ellipsoid({5.2f, 5.0f, 4.6f}, 16, rust);
        m.append(models::lathe({{5.1f, -0.7f}, {5.45f, -0.5f}, {5.45f, 0.5f}, {5.1f, 0.7f}}, 16, iron), moved({0.0f, -2.2f, 0.0f}) * sized({0.93f, 1.0f, 0.86f}));
        for (int i = 0; i < 9; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 9.0f, lift = i % 2 ? 0.75f : 0.25f;
            const vec3 way = glm::normalize(vec3(std::cos(a), lift + 0.35f, 0.75f * std::sin(a) - 0.35f));
            m.append(tube({4.2f * way, 6.9f * way}, {0.8f, 0.0f}, 7, iron));
        }
        m.append(evenTube({{-2.6f, -1.6f, 4.0f}, {-1.2f, -2.5f, 4.2f}, {1.2f, -2.5f, 4.2f}, {2.6f, -1.6f, 4.0f}}, 0.4f, 6, black));
        for (const float x : {-1.5f, -0.5f, 0.5f, 1.5f})
            m.append(bevelBox({0.36f, 0.45f, 0.3f}, 0.08f, tooth), moved({x, -2.1f, 4.4f}));
        // A tin nose, horns and ears, so that its shadow is right too.
        m.append(bevelBox({2.6f, 0.9f, 3.4f}, 0.4f, rust), moved({0.0f, -1.0f, 5.6f}));
        appendPair(m, tube({{2.2f, 3.6f, -0.5f}, {3.0f, 5.6f, -1.5f}, {3.4f, 7.6f, -3.0f}}, {0.9f, 0.6f, 0.0f}, 7, srgb(0xF6C667)), glm::mat4(1.0f));
        appendPair(m, tube({{3.4f, 2.2f, 2.6f}, {5.4f, 3.6f, 1.6f}, {6.4f, 5.6f, 0.4f}}, {0.7f, 0.5f, 0.0f}, 6, iron), glm::mat4(1.0f));
        appendPair(m, prism({{4.4f, -2.2f}, {7.4f, -0.6f}, {8.2f, 3.2f}, {4.6f, 1.6f}}, 0.5f, srgb(0xF0643C)), glm::mat4(1.0f));
        return m;
    });
    return mesh;
}

// One of the five strands of the fountain; white, the tint gives the colour. It rises, spreads and hangs over.
const MeshPtr& strandMesh()
{
    static const MeshPtr mesh = built([] {
        std::vector<vec3> points;
        std::vector<float> radii;
        for (int i = 0; i <= 26; ++i) {
            const float s = static_cast<float>(i) / 26.0f, a = 5.5f * s;
            const float out = 1.6f + 2.2f * s + 15.0f * s * s * s;
            const float fall = s > 0.72f ? 190.0f * (s - 0.72f) * (s - 0.72f) : 0.0f;
            points.emplace_back(out * std::sin(a), 38.0f * s - fall, out * std::cos(a));
            radii.push_back((1.75f + 0.45f * std::sin(19.0f * s)) * std::min(1.0f, 3.2f * (1.0f - s) + 0.05f));
        }
        MeshData m = tube(points, radii, 9, vec3(1.0f));
        for (int i = 0; i < 4; ++i) // drops that tear off at its end
            m.append(ellipsoid(vec3(1.3f - 0.22f * static_cast<float>(i)), 8, vec3(1.0f)), moved(points.back() + vec3(-1.6f, -3.0f, 0.8f) * static_cast<float>(i + 1)));
        return m;
    });
    return mesh;
}

// A rope of ink around the neck; radius 1, lies flat.
const MeshPtr& nooseMesh()
{
    static const MeshPtr mesh = built([] {
        MeshData m;
        for (int k = 0; k < 3; ++k) {
            std::vector<vec3> points;
            for (int i = 0; i <= 28; ++i) {
                const float a = kTwoPi * static_cast<float>(i) / 28.0f;
                points.emplace_back(std::sin(a), 0.14f * (static_cast<float>(k) - 1.0f) + 0.05f * std::sin(3.0f * a + static_cast<float>(k)), std::cos(a));
            }
            points.back() = points.front();
            m.append(evenTube(points, 0.085f, 6, k == 1 ? srgb(0xFFF1D6) : srgb(0xF7B733)));
        }
        return m;
    });
    return mesh;
}

// ---------------------------------------------------------------- the face

models::BossPose look(float jaw, float upperLid, float lowerLid, float frown, float brow, float pupil)
{
    models::BossPose pose;
    pose.jaw = jaw;
    pose.upperLid = upperLid;
    pose.lowerLid = lowerLid;
    pose.frown = frown;
    pose.brow = brow;
    pose.pupil = pupil;
    return pose;
}

const models::BossPose kAsleep = look(0.04f, -0.2f, -0.2f, 0.15f, -0.4f, 1.0f);
const models::BossPose kGrim = look(0.12f, 0.45f, -0.85f, 0.42f, -0.2f, 1.0f);
const models::BossPose kThreat = look(0.25f, 0.7f, -0.95f, 0.55f, 0.0f, 0.7f);
const models::BossPose kRoar = look(0.72f, 1.05f, -1.05f, 0.5f, 0.4f, 0.6f);
const models::BossPose kSpit = look(0.55f, 0.5f, -0.6f, 0.6f, -0.3f, 0.5f);
const models::BossPose kDazed = look(0.5f, 1.25f, -1.1f, -0.25f, 1.0f, 2.6f);
const models::BossPose kHurtFace = look(0.65f, -0.1f, -0.25f, 0.7f, -0.4f, 1.0f);

enum class Act {
    Nap, Roar, Slam, Sweep, Stuck, Balls, Rockets, Bite, Dive,   // round 1
    Drink, Search, Loop, Tug, Light,                      // round 2
    Call, Show, Weak, Rear, Stroke, Freeze, Crack         // round 3
};
struct Step {
    Act act;
    int kind = 0;
    float worth = 0.0f; // share of the quality
};

const char* nameOf(RideId id)
{
    switch (id) {
    case RideId::Rockets: return "ROCKETS!";
    case RideId::PirateShip: return "PIRATE SHIP!";
    case RideId::FerrisWheel: return "FERRIS WHEEL!";
    case RideId::Coaster: return "SEA TRAIN!";
    case RideId::GhostHouse: return "GHOSTS!";
    case RideId::InkCircle: return "INK CIRCLE!";
    case RideId::Dragon: break;
    }
    return "";
}

const char* callOf(RideId id)
{
    switch (id) {
    case RideId::Rockets: return "[MOUSE] light all three";
    case RideId::PirateShip: return "[A] [D] in turns: swing it up";
    case RideId::FerrisWheel: return "[DRAG] round and round: spin it";
    case RideId::Coaster: return "hold [SPACE], let go in the green";
    case RideId::GhostHouse: return "press the keys in this order";
    case RideId::InkCircle: return "[DRAG] hold on to the drop";
    case RideId::Dragon: break;
    }
    return "";
}

ImU32 colorOf(RideId id)
{
    switch (id) {
    case RideId::Rockets: return hud::kOrange;
    case RideId::PirateShip: return hud::kGold;
    case RideId::FerrisWheel: return hud::kPink;
    case RideId::Coaster: return hud::kGreen;
    case RideId::GhostHouse: return hud::kTeal;
    case RideId::InkCircle: return hud::kViolet;
    case RideId::Dragon: break;
    }
    return hud::kPaper;
}

constexpr float kWheelTurns = 1.6f; // that the player has to spin
const vec3 kWheelStand(25.0f, 17.0f, 14.0f);

class Dragon final : public Attraction {
public:
    explicit Dragon(std::function<bool(RideId)> restored) : m_restored(std::move(restored)) {}

    RideId id() const override { return RideId::Dragon; }
    const char* name() const override { return "THE DRAGON"; }
    const char* verb() const override { return "EVERYTHING AT ONCE"; }
    ImU32 color() const override { return hud::kRed; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"WAKE IT UP", "[MOUSE] rings 1-2-3   [A] [D] dodge   [SPACE] bat"},
                 {"IT DRINKS THE LIGHT", "[MOUSE] find it   [DRAG] tie it   [SPACE] pull"},
                 {"THE WHOLE PARK", "Do what it says, fast: your rides come to help!"}}};
    }

    void begin(Stage& stage, int round) override;
    void update(Stage& stage, const Input& input, float dt) override;
    bool over() const override { return m_at >= m_script.size(); }
    float quality() const override { return m_most > 0.0f ? glm::clamp(m_got / m_most, 0.0f, 1.0f) : 0.0f; }
    void end(Stage& stage) override
    {
        stage.world.bossRage = 0.0f;
        stage.world.dynamicMeshes.clear();
        m_arms.clear();
        if (m_round < 2 || !over()) // after a victory the bottle stays full
            m_filled = 0.0f;
        m_sunk = m_geyser = 0.0f;
    }

    Shot shot(const Stage&) const override { return m_shot; }
    void addBuilding(World& world, const Stage& stage, float restored) const override;
    void addActors(World& world, const Stage& stage) const override;
    void drawHud(const hud::Canvas& c, const Stage& stage) const override;
    Input autoplay(const Stage& stage, const PassView& view) override;

private:
    struct Ring {
        vec3 place{0.0f};  // on the head, or in the world
        int number = 0;    // 0 = in any order
        bool onHead = true;
        bool done = false;
        vec3 now{0.0f};    // in the world
    };
    enum class ArmMode { Idle, Raise, Strike, Sweep, Stuck, Down, Flail };
    struct Arm {
        Tentacle body;
        ArmMode mode = ArmMode::Idle;
        float share = 0.0f;
        float height = 1.0f;
        float out = 0.0f; // direction in which it rests
        vec3 target{0.0f};
    };
    struct Ball {
        float age = 0.0f, flight = 1.1f;
        bool back = false, big = false, gone = false;
        vec3 from{0.0f};
        float slip = 0.0f; // how badly the player of autoplay() will time it
    };
    struct Shark { float angle = 0.0f; bool done = false; };
    struct Beat { float time; char key; int result = 0; float slip = 0.0f; }; // 1 = good, -1 = missed
    struct Decoy { vec3 place{0.0f}; float lit = 0.0f; bool gone = false; };
    struct Drop { vec3 p{0.0f}, v{0.0f}; int color = 0; float size = 1.0f; };

    // Helpers. Places are in the frame of the fight: +Z from the dragon to the player, away from the railway.
    vec3 at(const vec3& p) const { return mapped(m_frame, p); }
    vec3 along(const vec3& v) const { return glm::mat3(m_frame) * v; }
    float angleOf(const vec3& local) const { const vec3 v = along(local); return std::atan2(v.x, v.z); }
    glm::mat4 head() const;
    vec3 onHead(const vec3& p) const { return mapped(head(), p); }
    float hop() const { return m_jump > 0.0f ? 48.0f * m_jump * (1.0f - m_jump) : 0.0f; }
    vec3 boat(float up = 0.0f) const { return at({m_boatX, up + hop() + 0.4f * std::sin(1.9f * m_clock), kBoatZ + m_boatDrag}); }
    bool every(float period) const { return std::floor(m_clock / period) != std::floor((m_clock - m_dt) / period); }
    float off(const Ray& aim, const vec3& p) const; // from the pointer, in canvas units
    void slow(Stage& stage, float scale);
    void grade(float share);
    void camera(const vec3& eye, const vec3& target, float fov = 0.85f, float follow = 5.0f);
    void struck(Stage& stage, const vec3& p, const vec3& kick, float force);
    void hurt(Stage& stage, const char* word);
    void slip(Stage& stage, const char* word); // a chance is gone, but no heart
    void boom(Stage& stage, const vec3& p, float size);
    void colors(Stage& stage, const vec3& p, float radius, int count);
    void fxStamp(Stage& stage, const vec3& p);
    void limit(float seconds) { m_limit = m_left = seconds; }
    void next(Stage& stage);
    void enter(Stage& stage);
    bool run(Stage& stage, const Input& input);
    RideId helper() const { return static_cast<RideId>(m_script[m_at].kind); }
    Act act() const { return m_script[std::min(m_at, m_script.size() - 1)].act; }

    void setRings(std::vector<vec3> places, bool onHead, bool inOrder, Rng& rng);
    int clickRings(Stage& stage, const Input& input); // the ring that has just been hit, or -1
    int ringsLeft() const;
    bool wind(const Input& input, const vec3& center, float leastRadius); // draws; true when a button is held

    bool runSlam(Stage& stage);
    bool runSweep(Stage& stage, const Input& input);
    float sweepLeft() const; // seconds until the right moment to jump
    bool runStuck(Stage& stage, const Input& input);
    bool stamps() const { return act() == Act::Weak && helper() == RideId::FerrisWheel; }
    bool runBalls(Stage& stage, const Input& input);
    bool runRockets(Stage& stage, const Input& input);
    bool runBite(Stage& stage, const Input& input);
    bool runSearch(Stage& stage, const Input& input);
    bool runLoop(Stage& stage, const Input& input);
    bool runTug(Stage& stage, const Input& input);
    bool runLight(Stage& stage);
    bool runCall(Stage& stage, const Input& input);
    bool runShow(Stage& stage);
    bool runWeak(Stage& stage, const Input& input);
    bool runStroke(Stage& stage, const Input& input);
    bool runCrack(Stage& stage);

    void moveBoat(Stage& stage);
    void moveDragon(Stage& stage);
    void moveArms();
    void moveDrops(Stage& stage);
    void light(Stage& stage, const Input& input);

    vec3 ballPlace(const Ball& ball) const;
    vec3 sharkPlace(size_t i) const;
    vec3 helperRocket(size_t i, float t) const;
    glm::mat4 rideShip() const;
    glm::mat4 rideWheel() const;
    glm::mat4 trainCar(int car) const;
    vec3 circlePlace(float turn) const; // around the head, for the ink circle
    glm::mat4 ghostPlace(int i) const;
    void addWheel(World& world, const glm::mat4& hub, float turn) const;
    void addShip(World& world, const glm::mat4& m) const;
    void eyesInTheDark(World& world, const glm::mat4& m) const; // one of them

    void drawRings(const hud::Canvas& c) const;
    void drawPath(const hud::Canvas& c, ImU32 color, float width) const;
    void drawPrompt(const hud::Canvas& c, const char* line, ImU32 color, float share) const;
    void drawCall(const hud::Canvas& c) const;
    void drawTug(const hud::Canvas& c) const;
    void drawKey(const hud::Canvas& c, const ImVec2& p, float size, char key, ImU32 color) const;

    std::function<bool(RideId)> m_restored;
    glm::mat4 m_frame{1.0f};
    int m_round = 0;
    std::vector<Step> m_script;
    size_t m_at = 0;
    float m_t = 0.0f;     // in the act, time of the player
    float m_w = 0.0f;     // in the act, time of the world
    float m_dt = 0.0f, m_pdt = 0.0f;
    float m_clock = 0.0f;
    float m_rate = 1.0f, m_rateFor = 0.0f; // follows slowMotion(), to know the time of the player
    float m_limit = 0.0f, m_left = 0.0f;
    bool m_flag = false;  // something in this act has happened
    float m_mark = 0.0f;  // when
    float m_got = 0.0f, m_most = 0.0f;
    float m_roundGot = 0.0f, m_roundWorth = 1.0f, m_health = 1.0f, m_shownHealth = 1.0f;
    Shot m_shot;
    int m_cutSteps = 0;

    vec3 m_pos = kHome, m_goal = kHome;
    float m_follow = 3.0f;
    vec3 m_turn{0.0f}, m_turnGoal{0.0f}; // pitch, yaw, roll
    vec3 m_kick{0.0f};                   // pushed back by a blow
    models::BossPose m_pose = kAsleep, m_mood = kAsleep;
    bool m_rolling = false;              // its eyes
    float m_flash = 0.0f, m_gone = 0.0f;
    std::vector<Arm> m_arms;
    int m_arm = 0;

    int m_lane = 0;
    float m_boatX = 0.0f, m_boatDrag = 0.0f, m_boatHit = 0.0f, m_swing = 0.0f, m_swingRest = 0.0f;
    bool m_wasLeft = false, m_wasRight = false, m_wasUp = false, m_wasDown = false, m_wasAction = false;
    char m_key = 0;                      // pressed in this step: A D W S or a blank for the space bar

    std::vector<Ring> m_rings;
    int m_lanes = 0;                     // bits of the ones that get hit
    std::vector<Ball> m_balls;
    std::vector<Shark> m_sharks;
    std::vector<Beat> m_beats;
    std::vector<Decoy> m_decoys;
    std::vector<vec3> m_places;          // where it may hide
    int m_place = 0;
    vec3 m_lastPlace{0.0f};
    float m_found = 0.0f, m_lit = 1.0f;  // how long the light has been on it, and how much of it can be seen
    std::vector<vec3> m_path;            // drawn by the player
    float m_wound = 0.0f;
    vec2 m_lastWay{0.0f};
    float m_noose = 0.0f;                // 0 = none, then its share of being tight
    bool m_freed = false;
    float m_dark = 0.0f, m_darkGoal = 0.0f, m_page = 0.0f;
    std::array<char, 4> m_keys{{'W', 'A', 'S', 'D'}};
    int m_count = 0;                     // presses, keys or swings so far
    char m_lastKey = 0;
    float m_power = 0.0f;                // of the train, or how far the circle is
    vec3 m_from{0.0f}, m_to{0.0f};       // of the last stroke
    float m_stroke = 0.0f;
    int m_tries = 0;
    int m_event = 0;
    std::vector<Drop> m_drops;
    float m_filled = 0.0f;               // the bottle
    float m_sunk = 0.0f;                 // it goes under while the dragon is up
    float m_jump = 0.0f;                 // 0 = on the water, else the share of the jump that is over
    float m_wayRound = 0.0f;             // of the first half of a knot: its sign
    float m_geyser = 0.0f;               // height of the fountain, 0..1

    // The hand of autoplay()
    vec2 m_hand{640.0f, 420.0f};
    float m_handRest = 0.0f, m_handTime = 0.0f, m_handAngle = 0.0f, m_handSlip = 0.0f;
    bool m_handDown = false;
};

// ---------------------------------------------------------------- helpers

glm::mat4 Dragon::head() const
{
    const vec3 p = m_pos + m_kick + vec3(0.0f, 0.7f * std::sin(1.3f * m_clock), 0.0f);
    glm::mat4 m = m_frame * moved(p) * turnedY(m_turn.y) * turnedX(m_turn.x) * turnedZ(m_turn.z);
    return m;
}

float Dragon::off(const Ray& aim, const vec3& p) const
{
    const vec3 way = glm::normalize(p - aim.origin);
    const float c = glm::dot(way, aim.direction);
    return c < 0.3f ? 1e4f : 360.0f / std::tan(0.5f * m_shot.fov) * std::sqrt(std::max(1.0f - c * c, 0.0f)) / c;
}

void Dragon::slow(Stage& stage, float scale)
{
    constexpr float kHold = 0.12f;
    stage.fx.slowMotion(scale, kHold);
    m_rate = scale;
    m_rateFor = kHold;
}

// Counts for the quality and for the health of the dragon.
void Dragon::grade(float share)
{
    const float worth = m_script[m_at].worth;
    m_got += worth * glm::clamp(share, 0.0f, 1.0f);
    m_most += worth;
    m_roundGot += worth * std::max(share, 0.5f);
    m_health = 1.0f - (static_cast<float>(m_round) + std::min(m_roundGot / m_roundWorth, 1.0f)) / 3.0f;
    if (m_round == 2)
        m_health = std::max(m_health, 0.04f); // the last stroke is still to come
}

void Dragon::camera(const vec3& eye, const vec3& target, float fov, float follow)
{
    m_shot.eye = at(eye);
    m_shot.target = at(target);
    m_shot.fov = fov;
    m_shot.follow = follow;
    m_shot.roll = 0.0f;
    m_shot.cut = m_cutSteps > 0;
}

void Dragon::colors(Stage& stage, const vec3& p, float radius, int count)
{
    for (int i = 0; i < 5; ++i)
        stage.fx.shatter(p, radius, count, 1.3f * inkOf(i), 1.1f);
}

void Dragon::fxStamp(Stage& stage, const vec3& p)
{
    Fx& fx = stage.fx;
    fx.hitStop(0.04f);
    fx.shake(0.25f);
    fx.sparks(p, vec3(0.0f, 1.0f, 0.0f), 14);
    fx.shatter(p, 1.4f, 10, 1.5f * inkOf(m_count), 1.0f);
    fx.streak(boat(5.0f), p, 0.12f);
    fx.score(50, p);
    fx.soundAt(Sound::WeakHit, p, 1.0f);
    fx.ripple(at(kHome + vec3(0.0f, 0.0f, 8.0f)), 10.0f, -4.0f);
    fx.splash(at(kHome + vec3(6.0f * std::sin(5.0f * m_clock), 0.0f, 12.0f)), 2.2f);
}

void Dragon::boom(Stage& stage, const vec3& p, float size)
{
    stage.fx.explosion(p, size);
    stage.fx.shatter(p, 1.2f * size, 14, kDarkInk, 1.2f);
    stage.fx.soundAt(Sound::Explosion, p, 0.45f + 0.12f * size);
}

void Dragon::struck(Stage& stage, const vec3& p, const vec3& kick, float force)
{
    m_flash = 1.0f;
    m_kick += kick;
    m_pose = kHurtFace;
    stage.fx.hitStop(0.05f + 0.05f * force);
    stage.fx.shake(0.25f + 0.35f * force);
    stage.fx.sparks(p, along({0.0f, 0.4f, 1.0f}), 10 + static_cast<int>(16.0f * force));
    boom(stage, p, 1.4f + 2.0f * force);
    stage.fx.soundAt(Sound::MonsterHurt, p, 0.6f + 0.4f * force);
}

void Dragon::hurt(Stage& stage, const char* word)
{
    const vec3 p = boat(4.0f);
    stage.fx.hurt(p);
    stage.fx.word(word, boat(9.0f), hud::kRed, 0.9f);
    stage.fx.splash(boat(), 3.0f);
    stage.fx.shatter(p, 2.0f, 24, kDarkInk, 1.2f);
    m_boatHit = 1.0f;
}

void Dragon::slip(Stage& stage, const char* word)
{
    stage.fx.miss();
    stage.fx.shake(0.4f);
    stage.fx.word(word, onHead({0.0f, 36.0f, 8.0f}), hud::kViolet, 1.0f);
    stage.fx.soundAt(Sound::Splash, boat(), 0.9f);
}

void Dragon::setRings(std::vector<vec3> places, bool onHead, bool inOrder, Rng& rng)
{
    m_rings.clear();
    std::vector<int> numbers;
    for (size_t i = 0; i < places.size(); ++i)
        numbers.push_back(static_cast<int>(i) + 1);
    for (size_t i = numbers.size(); i > 1; --i)
        std::swap(numbers[i - 1], numbers[rng.next() % i]);
    for (size_t i = 0; i < places.size(); ++i) {
        Ring ring;
        ring.place = places[i];
        ring.number = inOrder ? numbers[i] : 0;
        ring.onHead = onHead;
        m_rings.push_back(ring);
    }
    for (Ring& ring : m_rings)
        ring.now = ring.onHead ? this->onHead(ring.place) : ring.place;
}

int Dragon::ringsLeft() const
{
    return static_cast<int>(std::count_if(m_rings.begin(), m_rings.end(), [](const Ring& r) { return !r.done; }));
}

int Dragon::clickRings(Stage& stage, const Input& input)
{
    for (Ring& ring : m_rings)
        if (ring.onHead)
            ring.now = onHead(ring.place);
    if (!input.pressed)
        return -1;
    int best = -1, wanted = 1000;
    float nearest = kRingReach;
    for (const Ring& ring : m_rings)
        if (!ring.done)
            wanted = std::min(wanted, ring.number);
    for (size_t i = 0; i < m_rings.size(); ++i) {
        if (m_rings[i].done)
            continue;
        // The right one wins where two lie close to each other.
        const float d = off(input.aim, m_rings[i].now) * (m_rings[i].number == wanted ? 0.6f : 1.0f);
        if (d < nearest) {
            nearest = d;
            best = static_cast<int>(i);
        }
    }
    if (best < 0) {
        stage.fx.miss();
        stage.fx.sound(Sound::Gunshot, 0.25f);
        return -1;
    }
    Ring& ring = m_rings[static_cast<size_t>(best)];
    if (ring.number != wanted) {
        stage.fx.miss();
        stage.fx.word("NOT YET", ring.now, hud::kViolet, 0.45f);
        return -1;
    }
    ring.done = true;
    stage.fx.streak(boat(5.0f), ring.now, 0.12f * m_rate);
    stage.fx.sparks(ring.now, along({0.0f, 0.3f, 1.0f}), 12);
    stage.fx.shatter(ring.now, 1.2f, 8, 1.5f * inkOf(best + m_round), 0.9f);
    stage.fx.soundAt(Sound::WeakHit, ring.now, 0.9f);
    stage.fx.score(60, ring.now);
    stage.fx.shake(0.12f);
    m_flash = std::max(m_flash, 0.5f);
    return best;
}

// Follows the pointer around a place, on the plane that faces the eye.
bool Dragon::wind(const Input& input, const vec3& center, float leastRadius)
{
    if (!input.held) {
        m_path.clear();
        m_wound = 0.0f;
        return false;
    }
    const vec3 normal = glm::normalize(input.aim.origin - center);
    const std::optional<float> t = intersectPlane(input.aim, center, normal);
    if (!t)
        return true;
    const vec3 p = input.aim.at(*t);
    const vec3 right = glm::normalize(glm::cross(vec3(0.0f, 1.0f, 0.0f), normal)), up = glm::cross(normal, right);
    const vec2 way(glm::dot(p - center, right), glm::dot(p - center, up));
    if (m_path.empty() || glm::distance(m_path.back(), p) > 0.5f)
        m_path.push_back(p);
    if (m_path.size() > 200)
        m_path.erase(m_path.begin());
    if (glm::length(way) > leastRadius) {
        if (m_path.size() > 1 && glm::length(m_lastWay) > leastRadius)
            m_wound += std::atan2(m_lastWay.x * way.y - m_lastWay.y * way.x, glm::dot(m_lastWay, way));
        m_lastWay = way;
    } else {
        m_lastWay = vec2(0.0f);
    }
    return true;
}

// ---------------------------------------------------------------- the script

void Dragon::begin(Stage& stage, int round)
{
    m_frame = stage.pad * turnedY(kPi);
    m_round = round;
    if (round == 0) {
        m_got = m_most = 0.0f;
        m_shownHealth = 1.0f;
        m_filled = 0.0f;
        m_pos = m_goal = kHome - vec3(0.0f, 11.0f, 0.0f);
        m_pose = m_mood = kAsleep;
        m_dark = m_sunk = 0.0f;
        m_turn = vec3(0.0f); // it may have been lost in the middle of a blow
    }
    m_geyser = m_jump = 0.0f;
    m_health = 1.0f - static_cast<float>(round) / 3.0f;
    m_roundGot = 0.0f;
    m_clock = 0.0f;
    m_rate = 1.0f;
    m_rateFor = 0.0f;
    m_gone = m_flash = m_noose = m_page = 0.0f;
    m_darkGoal = 0.0f;
    m_kick = vec3(0.0f);
    m_turnGoal = vec3(0.0f);
    m_rolling = m_freed = false;
    m_lane = 0;
    m_boatX = m_boatDrag = m_boatHit = m_swing = m_swingRest = 0.0f;
    m_wasLeft = m_wasRight = m_wasUp = m_wasDown = m_wasAction = false;
    m_rings.clear();
    m_balls.clear();
    m_sharks.clear();
    m_beats.clear();
    m_decoys.clear();
    m_path.clear();
    m_drops.clear();
    m_handDown = false;

    m_arms.clear();
    constexpr float kLength[] = {62.0f, 62.0f, 50.0f, 50.0f};
    const vec3 kRoots[] = {{19.0f, -10.0f, -2.0f}, {-19.0f, -10.0f, -2.0f}, {23.0f, -10.0f, -17.0f}, {-23.0f, -10.0f, -17.0f}};
    for (size_t i = 0; i < 4; ++i) {
        const float side = i % 2 ? -1.0f : 1.0f;
        const float out = angleOf({side, 0.0f, i < 2 ? 0.5f : -0.2f});
        m_arms.push_back({Tentacle(at(kRoots[i]), out, kLength[i], 3.1f, 1.7f * static_cast<float>(i)), ArmMode::Idle, 0.0f, 1.0f, out});
    }
    for (Arm& arm : m_arms) // they are there when the card has gone
        for (int i = 0; i < 90; ++i)
            arm.body.update({round == 0 ? 0.0f : 1.0f, 0.12f, 0.35f, 2.6f, 0.36f}, arm.out, 4.0f, 1.0f / 60.0f);

    m_script.clear();
    if (round == 0) {
        m_script = {{Act::Nap, 0, 1.0f}, {Act::Roar}, {Act::Slam, 1, 0.7f}, {Act::Slam, 2, 0.7f}, {Act::Slam, 5, 0.7f}, {Act::Stuck, 0, 1.2f},
                    {Act::Balls, 0, 2.0f}, {Act::Rockets, 3, 1.5f}, {Act::Sweep, 2, 1.2f}, {Act::Balls, 1, 1.0f}, {Act::Slam, 2, 0.7f}, {Act::Rockets, 4, 1.8f}, {Act::Bite, 0, 2.0f}, {Act::Dive}};
    } else if (round == 1) {
        m_goal = kHome;
        m_script = {{Act::Drink}, {Act::Search, 0, 1.0f}, {Act::Loop, 0, 1.0f}, {Act::Tug, 0, 1.2f}, {Act::Search, 1, 1.0f}, {Act::Loop, 1, 1.0f}, {Act::Tug, 1, 1.2f},
                    {Act::Search, 2, 1.0f}, {Act::Loop, 2, 1.0f}, {Act::Tug, 2, 1.4f}, {Act::Light}};
    } else {
        m_goal = kHome;
        std::vector<RideId> rides;
        for (const bool real : {true, false}) { // fewer than three do not make a finale: then the others come too
            for (const RideId r : {RideId::Rockets, RideId::PirateShip, RideId::GhostHouse, RideId::FerrisWheel, RideId::InkCircle, RideId::Coaster}) {
                const bool there = m_restored && m_restored(r);
                if (there == real && (real || rides.size() < 3))
                    rides.push_back(r);
            }
        }
        for (size_t i = 0; i < rides.size(); ++i) {
            const int kind = static_cast<int>(rides[i]);
            m_script.push_back({Act::Call, kind, 1.0f});
            m_script.push_back({Act::Show, kind});
            m_script.push_back({Act::Weak, kind, 0.7f});
            if (i == 0)
                m_script.push_back({Act::Slam, 2, 0.6f});
            if (i == 1)
                m_script.push_back({Act::Sweep, 1, 0.6f});
            if (i == 2)
                m_script.push_back({Act::Balls, 1, 0.8f});
        }
        m_script.insert(m_script.end(), {{Act::Rear}, {Act::Stroke, 0, 2.0f}, {Act::Freeze}, {Act::Crack}});
    }
    m_roundWorth = 0.0f;
    for (const Step& step : m_script)
        m_roundWorth += step.worth;
    m_at = 0;
    m_cutSteps = 0;
    enter(stage);
    if (round == 0)
        camera({-25.0f, 14.0f, 66.0f}, {0.0f, 12.0f, 0.0f}, 0.8f, 2.6f);
    else
        camera({0.0f, 25.0f, 84.0f}, {0.0f, 15.0f, 4.0f});
}

void Dragon::next(Stage& stage)
{
    const bool wasShow = act() == Act::Show;
    ++m_at;
    if (over())
        return;
    if (wasShow)
        m_cutSteps = 2;
    enter(stage);
}

void Dragon::enter(Stage& stage)
{
    m_t = m_w = m_mark = 0.0f;
    m_left = m_limit = 0.0f;
    m_flag = false;
    m_count = m_event = 0;
    m_rings.clear();
    m_handRest = m_handTime = 0.0f;
    m_handAngle = -0.5f * kPi;
    m_handDown = false;
    Rng& rng = stage.rng;
    m_handSlip = rng.range(-0.12f, 0.12f);
    const int kind = m_script[m_at].kind;
    switch (act()) {
    case Act::Nap:
        setRings({kLeftFin, kCrown, kNose}, true, true, rng);
        limit(9.0f);
        break;
    case Act::Slam: {
        m_lanes = 1 << (m_lane + 1);
        if (kind == 2) { // one more, so that one is left
            const int other = m_lane == 0 ? (rng.uniform() < 0.5f ? 0 : 2) : (rng.uniform() < 0.5f ? 1 : 1 - m_lane);
            m_lanes |= 1 << other;
        }
        break;
    }
    case Act::Stuck:
        limit(3.6f);
        break;
    case Act::Balls: {
        m_balls.clear();
        const std::vector<float> starts = kind == 0 ? std::vector<float>{0.55f, 1.75f, 2.3f, 3.6f} : std::vector<float>{0.5f, 1.05f};
        for (size_t i = 0; i < starts.size(); ++i) {
            Ball ball;
            ball.age = -starts[i];
            ball.big = kind == 0 && i + 1 == starts.size();
            ball.flight = ball.big ? 1.5f : 1.05f;
            ball.slip = rng.range(-0.11f, 0.11f);
            m_balls.push_back(ball);
        }
        break;
    }
    case Act::Rockets: {
        m_sharks.clear();
        std::vector<vec3> places;
        for (int i = 0; i < kind; ++i) {
            m_sharks.push_back({kTwoPi * static_cast<float>(i) / static_cast<float>(kind) + 0.5f});
            places.push_back(vec3(0.0f));
        }
        setRings(places, false, true, rng);
        limit(kind == 3 ? 3.6f : 4.3f);
        break;
    }
    case Act::Bite:
        setRings({kLeftFin, kRightFin, kThroat, kCrown, kNose + vec3(0.0f, 2.0f, 0.0f)}, true, true, rng);
        limit(4.6f);
        break;
    case Act::Search: {
        m_places = {{-34.0f, 0.0f, -2.0f}, {-11.0f, 0.0f, 6.0f}, {12.0f, 0.0f, 3.0f}, {34.0f, 0.0f, -4.0f}};
        for (size_t i = 3; i > 0; --i)
            std::swap(m_places[i], m_places[rng.next() % (i + 1)]);
        if (kind > 0 && glm::distance(m_places[0], m_lastPlace) < 1.0f) // never twice in the same place
            std::swap(m_places[0], m_places[1]);
        m_lastPlace = m_places[0];
        m_place = 0;
        m_decoys.clear();
        for (int i = 0; i <= kind; ++i)
            m_decoys.push_back({m_places[static_cast<size_t>(i) + 1]});
        m_goal = m_places[0] + vec3(0.0f, kHiding, 0.0f);
        m_pos = m_goal - vec3(0.0f, 28.0f, 0.0f);
        m_kick = vec3(0.0f);
        m_found = m_lit = 0.0f;
        m_noose = 0.0f;
        limit(7.0f);
        break;
    }
    case Act::Loop:
        if (m_freed)
            break;
        m_path.clear();
        m_wound = 0.0f;
        m_wayRound = 0.0f;
        limit(kind == 2 ? 6.4f : kind == 1 ? 5.0f : 4.6f);
        break;
    case Act::Tug: {
        m_beats.clear();
        if (m_freed)
            break;
        const std::vector<float> steps = kind == 0 ? std::vector<float>{0.0f, 0.75f, 0.75f, 0.75f, 0.75f}
                                         : kind == 1 ? std::vector<float>{0.0f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f}
                                                     : std::vector<float>{0.0f, 0.65f, 0.42f, 0.85f, 0.42f, 0.42f, 0.85f};
        const char* keys = kind == 0 ? "     " : kind == 1 ? "ADADAD" : " AD  AD";
        float time = 1.35f;
        for (size_t i = 0; i < steps.size(); ++i) {
            time += steps[i];
            m_beats.push_back({time, kind == 2 && i == 6 ? ' ' : keys[i], 0, rng.range(-0.11f, 0.11f)});
        }
        break;
    }
    case Act::Call:
        limit(helper() == RideId::GhostHouse || helper() == RideId::FerrisWheel ? 5.0f : 4.6f);
        m_power = 0.0f;
        m_lastKey = 0;
        m_wound = 0.0f;
        m_path.clear();
        if (helper() == RideId::Rockets) {
            setRings({vec3(0.0f), vec3(0.0f), vec3(0.0f)}, false, false, rng);
        } else if (helper() == RideId::GhostHouse) {
            for (size_t i = 3; i > 0; --i)
                std::swap(m_keys[i], m_keys[rng.next() % (i + 1)]);
        }
        break;
    case Act::Weak: {
        if (m_tries < 0) // the call has failed: there is nothing to hit
            break;
        switch (helper()) {
        case RideId::Rockets: setRings({kLeftEye, kRightEye}, true, false, rng); break;
        case RideId::PirateShip: setRings({kThroat}, true, false, rng); break;
        case RideId::GhostHouse: setRings({kLeftFin, kThroat, kRightFin}, true, true, rng); break;
        case RideId::FerrisWheel: break; // stamped into the sea, see runWeak()
        case RideId::InkCircle: setRings({kLeftFin, kThroat, kRightFin, kCrown}, true, true, rng); break;
        default: setRings({kLeftEye, kThroat, kRightEye}, true, true, rng); break;
        }
        limit(helper() == RideId::FerrisWheel ? 3.0f : 1.5f + 0.75f * static_cast<float>(m_rings.size()));
        break;
    }
    case Act::Stroke:
        limit(5.5f);
        m_path.clear();
        m_stroke = 0.0f;
        break;
    default:
        break;
    }
}

bool Dragon::run(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    const bool wide = m_round == 0 || m_round == 2;
    if (wide)
        camera({0.5f * m_boatX, 25.0f, m_round == 0 ? 84.0f : 80.0f}, {0.12f * m_boatX, 13.4f, 4.0f}, 0.88f);
    switch (act()) {
    case Act::Nap: {
        m_goal = kHome - vec3(0.0f, 11.0f, 0.0f);
        m_mood = kAsleep;
        m_mood.jaw = 0.05f + 0.06f * std::sin(1.7f * m_clock);
        camera({-24.0f + 1.5f * m_t, 15.0f, 64.0f - m_t}, {0.0f, 13.0f, 0.0f}, 0.8f, 3.0f);
        if (every(1.1f))
            fx.puff(onHead(kNose), along({0.0f, 3.0f, 2.0f}), 1.4f);
        const int hit = clickRings(stage, input);
        if (hit >= 0) {
            m_kick += vec3(0.0f, -0.8f, -1.2f);
            fx.soundAt(Sound::Pickup, m_rings[static_cast<size_t>(hit)].now, 0.4f);
        }
        if (ringsLeft() > 0 && m_left > 0.0f)
            return false;
        grade(static_cast<float>(3 - ringsLeft()) / 3.0f * (0.6f + 0.4f * std::min(m_left / 5.0f, 1.0f)));
        return true;
    }
    case Act::Roar: {
        m_goal = kHome;
        m_mood = m_t < 0.35f ? kThreat : kRoar;
        m_mood.jaw += 0.05f * std::sin(43.0f * m_clock);
        m_turnGoal.x = m_t < 0.4f ? 0.2f : -0.16f;
        camera({-21.0f, 13.0f, 62.0f}, {0.0f, 20.0f, 0.0f}, 0.92f, 5.0f);
        if (!m_flag && m_t > 0.45f) {
            m_flag = true;
            fx.splash(at(kBottle), 5.0f);
            fx.soundAt(Sound::BossRoar, onHead(kThroat), 1.0f);
            fx.word("ROAR!", onHead({0.0f, 38.0f, 5.0f}), hud::kRed, 1.4f);
            fx.shake(0.9f);
            for (int i = 0; i < 12; ++i) {
                const float a = kTwoPi * static_cast<float>(i) / 12.0f;
                fx.splash(at(kHome + vec3(15.0f * std::sin(a), 0.0f, 15.0f * std::cos(a))), 2.8f);
            }
            fx.bigWave(at({0.0f, 0.0f, 6.0f}), along({0.0f, 0.0f, 1.0f}), 9.0f, 17.0f); // is gone before it hides the first warning
        }
        if (m_flag && m_t < 1.5f)
            fx.speedLines(0.6f);
        return m_t > 2.0f;
    }
    case Act::Slam: return runSlam(stage);
    case Act::Sweep: return runSweep(stage, input);
    case Act::Stuck: return runStuck(stage, input);
    case Act::Balls: return runBalls(stage, input);
    case Act::Rockets: return runRockets(stage, input);
    case Act::Bite: return runBite(stage, input);
    case Act::Dive:
        m_goal = kHome - vec3(0.0f, m_t > 0.5f ? 46.0f : 0.0f, 0.0f);
        m_follow = 2.6f;
        m_mood = kDazed;
        m_rolling = true;
        m_turnGoal.x = -0.5f;
        camera({10.0f, 16.0f, 66.0f}, {0.0f, 14.0f, 0.0f}, 0.85f, 3.0f);
        if (m_t > 0.8f && m_t < 1.7f && every(0.1f)) {
            const float a = kTwoPi * scatter(m_clock);
            fx.splash(at(kHome + vec3(10.0f * std::sin(a), 0.0f, 10.0f * std::cos(a))), 3.0f);
        }
        return m_t > 2.3f;

    case Act::Drink: {
        const float t = m_t / 2.8f;
        m_goal = kHome + vec3(0.0f, 1.0f, 4.0f);
        m_mood = kRoar;
        m_turnGoal.x = -0.1f + 0.05f * std::sin(20.0f * m_clock);
        camera({0.0f, 18.0f, 74.0f - 14.0f * ease(t)}, {0.0f, 17.0f, 0.0f}, 0.85f, 3.0f);
        fx.whirlpool(at({0.0f, 0.0f, 6.0f}), 24.0f, 0.8f * std::min(2.0f * t, 1.0f));
        m_page = glm::smoothstep(0.1f, 0.75f, t);
        m_darkGoal = t > 0.55f ? 0.94f : 0.0f;
        if (every(0.02f)) { // the colours fly into its mouth
            const float n = 60.0f * m_clock, a = kTwoPi * scatter(n);
            const vec3 from = at({34.0f * std::sin(a), 2.0f + 32.0f * scatter(n + 0.3f), 4.0f + 24.0f * std::cos(a)});
            fx.streak(from, onHead(kThroat), 0.35f);
            fx.shatter(glm::mix(from, onHead(kThroat), scatter(n + 0.7f)), 0.6f, 2, 1.4f * inkOf(static_cast<int>(n)), 0.8f);
        }
        if (!m_flag && m_t > 0.2f) {
            m_flag = true;
            fx.soundAt(Sound::Whirlpool, onHead(kThroat), 1.0f);
        }
        return m_t > 2.8f;
    }
    case Act::Search: return runSearch(stage, input);
    case Act::Loop: return runLoop(stage, input);
    case Act::Tug: return runTug(stage, input);
    case Act::Light: return runLight(stage);

    case Act::Call: return runCall(stage, input);
    case Act::Show: return runShow(stage);
    case Act::Weak: return runWeak(stage, input);
    case Act::Rear:
        m_goal = kHome + vec3(0.0f, 5.0f, 0.0f);
        m_mood = kRoar;
        m_mood.jaw += 0.06f * std::sin(43.0f * m_clock);
        m_turnGoal = {-0.22f, 0.0f, 0.0f};
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Flail;
        camera({0.0f, 14.0f, 74.0f}, {0.0f, 20.0f, 0.0f}, 0.9f, 4.0f);
        fx.speedLines(0.4f);
        if (!m_flag && m_t > 0.3f) {
            m_flag = true;
            fx.soundAt(Sound::BossRoar, onHead(kThroat), 1.2f);
            fx.shake(0.8f);
            fx.ripple(at({0.0f, 0.0f, 6.0f}), 14.0f, -7.0f);
        }
        return m_t > 1.4f;
    case Act::Stroke: return runStroke(stage, input);
    case Act::Freeze: {
        slow(stage, 0.05f);
        m_page = 1.0f;
        camera({0.0f, 16.0f, 70.0f - 6.0f * m_t}, {0.0f, 21.0f, 0.0f}, 0.88f, 6.0f);
        if (m_event == 0) {
            m_event = 1;
            fx.impact(0.18f);
            fx.hitStop(0.12f);
            fx.soundAt(Sound::WeakHit, onHead(kFace), 1.2f);
        }
        if (m_event == 1 && m_t > 1.05f) {
            m_event = 2;
            fx.impact(0.2f);
            fx.shake(1.0f);
            fx.soundAt(Sound::Explosion, onHead(kFace), 1.3f);
        }
        if (m_t < 1.25f)
            return false;
        m_page = 0.0f;
        fx.flash(vec3(1.0f, 0.95f, 0.8f), 0.4f);
        return true;
    }
    case Act::Crack: return runCrack(stage);
    }
    return true;
}

// ---------------------------------------------------------------- round 1

bool Dragon::runSlam(Stage& stage)
{
    Fx& fx = stage.fx;
    const int kind = m_script[m_at].kind;
    const bool stays = kind == 5;
    const float warn = m_round == 2 ? 1.0f : kind == 2 ? 1.15f : 1.05f;
    m_goal = kHome;
    m_mood = m_t < warn ? kThreat : kGrim;
    m_turnGoal = {m_t < warn ? -0.12f : 0.14f, 0.0f, 0.0f};
    int used = 0;
    const bool both = kind == 2;
    for (int lane = 0; lane < 3; ++lane) {
        if (!(m_lanes & (1 << lane)))
            continue;
        const float x = kLane * static_cast<float>(lane - 1);
        // With two of them the left arm takes the left one.
        const size_t which = both ? (used == 0 ? 1u : 0u) : static_cast<size_t>(lane == 0 ? 1 : lane == 2 ? 0 : m_arm);
        ++used;
        Arm& arm = m_arms[which];
        arm.target = {x, 0.6f, kBoatZ};
        if (m_t < warn) {
            arm.mode = ArmMode::Raise;
            arm.height = 1.0f;
        } else if (m_t < warn + kBlow + 0.4f || stays) {
            arm.mode = ArmMode::Strike;
            const float fall = std::min((m_t - warn) / kBlow, 1.0f);
            arm.height = 1.0f - fall * fall;
        } else {
            arm.mode = ArmMode::Idle;
        }
    }
    if (m_event == 0 && m_t > warn - 0.05f) {
        m_event = 1;
        fx.soundAt(Sound::FanShot, boat(), 0.5f);
    }
    if (m_event == 1 && m_t >= warn + kBlow) {
        m_event = 2;
        m_arm = 1 - m_arm;
        bool hit = false;
        for (int lane = 0; lane < 3; ++lane) {
            if (!(m_lanes & (1 << lane)))
                continue;
            const float x = kLane * static_cast<float>(lane - 1);
            for (const float z : {kBoatZ - 9.0f, kBoatZ - 2.0f, kBoatZ + 4.0f})
                fx.splash(at({x, 0.0f, z}), 2.6f);
            fx.ripple(at({x, 0.0f, kBoatZ}), 9.0f, -6.0f);
            hit = hit || std::abs(m_boatX - x) < 0.5f * kLane;
        }
        fx.shake(0.45f);
        fx.hitStop(0.05f);
        fx.soundAt(Sound::Splash, boat(), 1.3f);
        if (hit) {
            hurt(stage, "SMACK!");
            grade(0.0f);
        } else {
            fx.score(80, boat(8.0f));
            grade(1.0f);
        }
    }
    return m_t > warn + kBlow + (stays ? 0.35f : 0.5f);
}

float Dragon::sweepLeft() const
{
    const float side = m_count % 2 ? -1.0f : 1.0f;
    const float cross = m_mark + kSweepWarn + kSweepTime * (kSweepReach - side * m_boatX) / (2.0f * kSweepReach);
    return cross - kJumpLead - m_w;
}

// An arm mows across all three lanes: only a jump helps. The second one comes from the other side.
bool Dragon::runSweep(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    const int passes = m_script[m_at].kind;
    m_goal = kHome;
    m_mood = kThreat;
    if (m_count >= passes) {
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Idle;
        return m_jump <= 0.0f && m_w > m_mark + 0.25f;
    }
    if (input.action && m_jump <= 0.0f) {
        m_jump = 0.001f;
        fx.splash(boat(), 1.8f);
        fx.soundAt(Sound::FanShot, boat(), 0.5f);
    }
    const float side = m_count % 2 ? -1.0f : 1.0f, t = m_w - m_mark - kSweepWarn;
    m_turnGoal = {0.05f, (t < 0.0f ? 0.35f : -0.35f) * side, 0.12f * side};
    Arm& arm = m_arms[m_count % 2 ? 1 : 0];
    arm.mode = ArmMode::Sweep;
    arm.height = t < 0.0f ? 0.22f + 0.1f * std::sin(5.0f * m_w) : 0.0f;
    arm.target = {side * kSweepReach * (1.0f - 2.0f * glm::clamp(t / kSweepTime, 0.0f, 1.0f)), 3.0f, kBoatZ};
    if (t < 0.0f) {
        if (every(0.09f))
            fx.foam(at(vec3(arm.target.x, 0.2f, kBoatZ)), 1.6f);
        return false;
    }
    if (every(0.035f)) {
        const vec3 p = at({arm.target.x, 0.0f, kBoatZ});
        fx.splash(p, 1.7f);
        fx.puff(p, along({-6.0f * side, 5.0f, 0.0f}), 1.0f);
    }
    fx.speedLines(0.3f);
    if (m_event == 0 && side * (arm.target.x - m_boatX) < 0.0f) {
        m_event = 1;
        const bool over = m_jump > 0.08f && m_jump < 0.94f;
        const float worth = m_script[m_at].worth;
        m_script[m_at].worth = worth / static_cast<float>(passes);
        grade(over ? 1.0f : 0.0f);
        m_script[m_at].worth = worth;
        if (over) {
            slow(stage, 0.3f); // a look at it from the air
            fx.score(100, boat(8.0f));
            fx.word("HOP!", boat(10.0f), hud::kGold, 0.8f);
            fx.shake(0.15f);
        } else {
            hurt(stage, "SMACK!");
        }
    }
    if (t < kSweepTime)
        return false;
    arm.mode = ArmMode::Idle;
    ++m_count;
    m_mark = m_w;
    m_event = 0;
    return false;
}

// The arm that has just come down is stuck: three rings along it.
bool Dragon::runStuck(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    size_t which = 0;
    for (size_t i = 0; i < m_arms.size(); ++i)
        if (m_arms[i].mode == ArmMode::Strike || m_arms[i].mode == ArmMode::Stuck)
            which = i;
    Arm& arm = m_arms[which];
    const std::array<float, 3> kSpots{{0.34f, 0.55f, 0.76f}};
    if (m_rings.empty()) {
        arm.mode = ArmMode::Stuck;
        setRings({arm.body.point(kSpots[0]), arm.body.point(kSpots[1]), arm.body.point(kSpots[2])}, false, true, stage.rng);
        fx.word("STUCK!", arm.body.point(0.6f) + vec3(0.0f, 5.0f, 0.0f), hud::kGold, 0.8f);
    }
    for (size_t i = 0; i < 3; ++i)
        m_rings[i].now = arm.body.point(kSpots[i]);
    m_mood = kThreat;
    const float side = arm.target.x;
    if (!m_flag) {
        slow(stage, 0.32f);
        camera({0.6f * side + 6.0f, 21.0f, 72.0f}, {0.6f * side, 9.0f, 14.0f}, 0.8f, 6.0f);
        clickRings(stage, input);
        if (ringsLeft() == 0) {
            m_flag = true;
            m_mark = m_t;
            grade(0.6f + 0.4f * std::min(m_left / 1.6f, 1.0f));
        } else if (m_left <= 0.0f) {
            m_flag = true;
            m_mark = m_t;
            m_event = 100;
            grade(0.25f * static_cast<float>(3 - ringsLeft()));
            arm.mode = ArmMode::Idle;
            slip(stage, "LOOSE AGAIN!");
        }
        return false;
    }
    if (m_event >= 100)
        return m_t > m_mark + 0.6f;
    // It bursts from the tip to the root.
    const int due = static_cast<int>((m_t - m_mark) / 0.09f);
    for (; m_event <= std::min(due, 5); ++m_event) {
        const vec3 p = arm.body.point(0.95f - 0.15f * static_cast<float>(m_event));
        boom(stage, p, 1.6f + 0.25f * static_cast<float>(m_event));
        colors(stage, p, 1.6f, 4);
        fx.shake(0.2f);
        if (m_event == 5) {
            arm.mode = ArmMode::Down;
            struck(stage, onHead(kFace), {0.0f, 0.0f, -4.0f}, 0.4f);
            fx.word("SNAP!", p + vec3(0.0f, 8.0f, 0.0f), hud::kOrange, 1.2f);
        }
    }
    return m_t > m_mark + 1.0f;
}

vec3 Dragon::ballPlace(const Ball& ball) const
{
    const float t = ball.age / ball.flight;
    if (ball.back) {
        const vec3 to = onHead(kNose);
        return glm::mix(ball.from, to, t) + vec3(0.0f, 16.0f * t * (1.0f - t), 0.0f);
    }
    return glm::mix(onHead(kThroat), boat(4.5f), t) + vec3(0.0f, (ball.big ? 52.0f : 30.0f) * t * (1.0f - t), 0.0f);
}

bool Dragon::runBalls(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    m_goal = kHome;
    m_mood = kSpit;
    m_turnGoal = vec3(0.0f);
    const bool swings = input.action && m_swingRest <= 0.0f;
    if (swings) {
        m_swing = 1.0f;
        m_swingRest = 0.28f;
        fx.soundAt(Sound::FanShot, boat(), 0.35f);
    }
    bool batted = false;
    const float share = 1.0f / static_cast<float>(m_balls.size());
    bool busy = false;
    for (Ball& ball : m_balls) {
        if (ball.gone)
            continue;
        busy = true;
        const float before = ball.age;
        ball.age += m_dt;
        if (before < 0.0f && ball.age >= 0.0f) {
            fx.soundAt(Sound::InkBomb, onHead(kThroat), 0.9f);
            fx.shatter(onHead(kThroat), 1.8f, 14, kDarkInk);
            m_kick += vec3(0.0f, 0.0f, -2.0f);
        }
        if (ball.age < 0.0f)
            continue;
        const vec3 p = ballPlace(ball);
        const float left = ball.flight - ball.age;
        if (ball.back) {
            if (every(0.03f))
                fx.trail(p, ball.big ? 1.6f : 1.0f);
            if (left <= 0.0f) {
                ball.gone = true;
                struck(stage, onHead(kNose), {0.0f, 1.0f, ball.big ? -8.0f : -4.0f}, ball.big ? 0.8f : 0.3f);
                colors(stage, onHead(kNose), 2.4f, ball.big ? 14 : 5);
                if (ball.big)
                    fx.word("SPLAT!", onHead({0.0f, 33.0f, 15.0f}), hud::kGold, 1.2f);
            }
            continue;
        }
        if (ball.big && left < 0.55f && left > -0.05f)
            slow(stage, 0.4f); // the great one waits for a great blow
        const float window = ball.big ? 0.8f * kBatWindow : kBatWindow;
        if (swings && !batted && std::abs(left) < window) {
            batted = true;
            const bool perfect = std::abs(left) < 0.1f;
            ball.from = p;
            ball.back = true;
            ball.age = 0.0f;
            ball.flight = 0.42f;
            fx.hitStop(perfect ? 0.08f : 0.04f);
            fx.shake(0.2f);
            fx.sparks(p, along({0.0f, 0.5f, -1.0f}), 16);
            fx.soundAt(Sound::WeakHit, p, 1.0f);
            fx.score(perfect ? 120 : 70, p);
            if (perfect)
                fx.word("PERFECT!", p + vec3(0.0f, 5.0f, 0.0f), hud::kGold, 0.6f);
            const float worth = m_script[m_at].worth;
            m_script[m_at].worth = worth * share;
            grade(perfect ? 1.0f : 0.75f);
            m_script[m_at].worth = worth;
        } else if (left < -0.12f) {
            ball.gone = true;
            hurt(stage, "SPLAT!");
            const float worth = m_script[m_at].worth;
            m_script[m_at].worth = worth * share;
            grade(0.0f);
            m_script[m_at].worth = worth;
        }
    }
    if (swings && !batted)
        fx.miss();
    if (busy)
        m_mark = m_t;
    return m_t > m_mark + 0.3f;
}

// They come out of the sea, hang in the air for the slow part and dance around each other.
vec3 Dragon::sharkPlace(size_t i) const
{
    const float launch = std::min(m_t / 0.6f, 1.0f);
    const float close = m_limit > 0.0f ? 1.0f - m_left / m_limit : 1.0f; // 1 = they are here
    const float count = static_cast<float>(m_sharks.size());
    const float a = m_sharks[i].angle + (count > 3.0f ? -1.5f : 1.1f) * m_t * (0.5f + 0.5f * close);
    const float radius = glm::mix(13.5f, 8.5f, close * close);
    const vec3 hover = vec3(1.45f * radius * std::cos(a) + 0.3f * m_boatX, 19.0f - 6.0f * close + 0.75f * radius * std::sin(a), glm::mix(14.0f, 26.0f, close));
    const float side = i % 2 ? -1.0f : 1.0f;
    const vec3 sea(side * (18.0f + 5.0f * static_cast<float>(i)), -6.0f, -4.0f);
    return at(glm::mix(sea, hover, ease(launch)) + vec3(0.0f, 26.0f * launch * (1.0f - launch), 0.0f));
}

bool Dragon::runRockets(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    m_goal = kHome - vec3(0.0f, 4.0f, 5.0f);
    m_mood = kThreat;
    if (m_event == 0) {
        m_event = 1;
        fx.soundAt(Sound::Whistle, onHead(kFace), 0.4f);
        for (size_t i = 0; i < m_sharks.size(); ++i)
            fx.splash(sharkPlace(i) * vec3(1.0f, 0.0f, 1.0f), 3.0f);
    }
    if (m_t < 0.6f)
        m_left = m_limit; // counts when they can be seen
    for (size_t i = 0; i < m_sharks.size(); ++i) {
        m_rings[i].now = sharkPlace(i);
        m_sharks[i].done = m_rings[i].done;
        if (every(0.035f)) {
            if (m_sharks[i].done)
                fx.puff(sharkPlace(i), along({0.0f, 5.0f, -4.0f}), 0.9f);
            else
                fx.trail(sharkPlace(i) + along({0.0f, 0.0f, -4.0f}), 0.9f);
        }
    }
    if (!m_flag) {
        if (m_t > 0.6f)
            slow(stage, 0.28f);
        camera({0.4f * m_boatX, 20.0f, 78.0f}, {0.2f * m_boatX, 14.8f, 4.0f}, 0.85f, 4.0f);
        if (m_t > 0.5f)
            clickRings(stage, input);
        if (ringsLeft() == 0 || m_left <= 0.0f) {
            m_flag = true;
            m_mark = m_t;
            m_event = 2;
            const float hit = 1.0f - static_cast<float>(ringsLeft()) / static_cast<float>(m_rings.size());
            grade(hit * (0.7f + 0.3f * std::min(m_left / 1.6f, 1.0f)));
            if (ringsLeft() > 0)
                hurt(stage, "KABOOM!");
        }
        return false;
    }
    // One sets off the next.
    const int due = static_cast<int>((m_t - m_mark) / 0.13f);
    for (; m_event - 2 <= due && m_event - 2 < static_cast<int>(m_sharks.size()); ++m_event) {
        const auto i = static_cast<size_t>(m_event - 2);
        const vec3 p = sharkPlace(i);
        boom(stage, p, 3.2f);
        colors(stage, p, 2.4f, 7);
        fx.shake(0.3f);
        fx.hitStop(0.05f);
        if (i + 1 == m_sharks.size() && ringsLeft() == 0) {
            fx.word("KABOOM!", p + vec3(0.0f, 5.0f, 0.0f), hud::kOrange, 1.4f);
            fx.score(150, p);
        }
    }
    if (m_event - 2 >= static_cast<int>(m_sharks.size()) && m_t > m_mark + 0.13f * static_cast<float>(m_sharks.size())) {
        m_rings.clear();
        m_sharks.clear();
    }
    return m_t > m_mark + 1.1f;
}

bool Dragon::runBite(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    if (!m_flag) {
        const bool rears = m_t < 0.55f;
        m_goal = rears ? kHome + vec3(0.0f, 3.0f, -5.0f) : kHome + vec3(0.0f, -3.0f, 15.0f * (1.0f - m_left / m_limit));
        m_follow = rears ? 4.0f : 8.0f;
        m_mood = kRoar;
        m_mood.jaw = rears ? 0.3f : 0.85f;
        m_turnGoal = {rears ? -0.25f : 0.03f, 0.0f, rears ? 0.0f : 0.12f * std::sin(1.6f * m_t)};
        camera({0.5f * m_boatX - 8.0f, 17.0f, 74.0f}, {0.0f, 16.0f, 6.0f}, 0.85f, 5.0f);
        if (rears) {
            m_left = m_limit;
        } else {
            slow(stage, 0.16f);
            clickRings(stage, input);
        }
        if (m_event == 0) {
            m_event = 1;
            fx.soundAt(Sound::BossRoar, onHead(kThroat), 0.8f);
        }
        if (ringsLeft() == 0 || m_left <= 0.0f) {
            m_flag = true;
            m_mark = m_t;
            const bool won = ringsLeft() == 0;
            grade((1.0f - static_cast<float>(ringsLeft()) / 5.0f) * (0.7f + 0.3f * std::min(m_left / 1.3f, 1.0f)));
            if (won) {
                fx.impact(0.14f);
                struck(stage, onHead(kNose), {0.0f, 5.0f, -14.0f}, 1.0f);
                colors(stage, onHead(kFace), 5.0f, 24);
                fx.word("POW!", at({m_boatX > 0.0f ? -23.0f : 23.0f, 33.0f, 0.0f}), hud::kGold, 1.9f);
                fx.score(300, onHead(kFace));
                fx.explosion(onHead(kFace), 5.0f);
            } else {
                hurt(stage, "CHOMP!");
                m_mood.jaw = 0.0f;
            }
        }
        return false;
    }
    m_goal = kHome;
    m_mood = kDazed;
    m_rolling = true;
    m_turnGoal = {-0.45f, 0.0f, 0.25f};
    slow(stage, m_t < m_mark + 0.5f ? 0.3f : 1.0f);
    camera({m_boatX > 0.0f ? -22.0f : 22.0f, 13.0f, 62.0f}, {0.0f, 19.0f, 0.0f}, 0.9f, 6.0f);
    if (every(0.12f) && ringsLeft() == 0)
        boom(stage, onHead({12.0f * (scatter(m_clock) - 0.5f), 12.0f + 22.0f * scatter(m_clock + 0.5f), 8.0f}), 1.8f);
    return m_t > m_mark + 1.2f;
}

// ---------------------------------------------------------------- round 2

bool Dragon::runSearch(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    const int kind = m_script[m_at].kind;
    camera({0.0f, 19.0f, 78.0f}, {0.0f, 12.0f, 0.0f}, 0.9f, 4.0f);
    m_darkGoal = 0.95f;
    m_page = 0.0f;
    m_rolling = false;
    m_freed = false;
    m_noose = 0.0f;
    m_boatDrag = glm::mix(m_boatDrag, 0.0f, std::min(4.0f * m_dt, 1.0f));
    for (Arm& arm : m_arms)
        arm.mode = ArmMode::Down;
    m_mood = kGrim;
    m_mood.jaw = 0.0f;
    m_mood.upperLid = 0.95f;
    m_mood.lowerLid = -1.0f;
    m_mood.frown = 0.3f;
    // The false ones stare; the third time only that tells them apart.
    if (std::fmod(m_t, 1.3f) > 1.02f)
        m_mood.upperLid = m_mood.lowerLid = -0.2f;
    m_turnGoal = {0.3f, 0.0f, 0.0f}; // its nose is under water: that would give it away
    if (m_t < 0.25f)
        return false;
    vec3 place = m_places[static_cast<size_t>(m_place)];
    if (kind == 1) { // all of them swim
        const float sway = 5.0f * std::sin(0.9f * m_t);
        place.x += sway;
        for (size_t i = 0; i < m_decoys.size(); ++i)
            m_decoys[i].place.x = m_places[i + 1].x - (i % 2 ? sway : -sway);
    }
    m_goal = place + vec3(0.0f, kHiding, 0.0f);
    m_follow = 4.0f;

    const vec3 face = onHead({0.0f, 27.0f, 8.0f});
    if (off(input.aim, face) < 0.8f * kLightRadius && m_t > 0.6f) {
        m_found += m_pdt + (input.pressed ? 0.3f : 0.0f); // a click says: this one
        m_lit = std::min(m_lit + 6.0f * m_pdt, 1.0f);
    } else {
        m_lit = std::max(m_lit - 5.0f * m_pdt, 0.0f);
        m_found = std::max(m_found - 0.5f * m_pdt, 0.0f);
    }
    for (Decoy& decoy : m_decoys) {
        if (decoy.gone)
            continue;
        const vec3 p = at(decoy.place + vec3(0.0f, 9.0f, 14.0f));
        decoy.lit = off(input.aim, p) < 0.75f * kLightRadius ? decoy.lit + m_pdt + (input.pressed ? 0.4f : 0.0f) : 0.0f;
        if (decoy.lit > 0.7f) {
            decoy.gone = true;
            ++m_count;
            boom(stage, p, 2.4f);
            fx.word("FAKE!", p + vec3(0.0f, 5.0f, 0.0f), hud::kViolet, 0.9f);
            fx.miss();
            fx.shake(0.3f);
        }
    }
    if (every(0.7f))
        fx.foam(at(place + vec3(4.0f * std::sin(9.0f * m_clock), 0.2f, 14.0f)), 1.2f);

    if (m_found > 0.55f) {
        grade(glm::clamp(0.55f + 0.45f * m_left / 4.6f - 0.2f * static_cast<float>(m_count), 0.1f, 1.0f));
        fx.score(120, face);
        fx.hitStop(0.08f);
        fx.shake(0.3f);
        fx.flash(vec3(1.0f, 0.9f, 0.55f), 0.18f);
        fx.word("FOUND IT!", at(place + vec3(0.0f, 3.0f, 18.0f)), hud::kGold, 0.75f); // below the loop that is drawn next
        fx.soundAt(Sound::MonsterHurt, face, 1.0f);
        for (int i = 0; i < 6; ++i)
            fx.splash(at(place + vec3(11.0f * std::sin(static_cast<float>(i)), 0.0f, 11.0f * std::cos(static_cast<float>(i)))), 3.4f);
        return true;
    }
    if (m_left <= 0.0f) {
        grade(0.0f);
        m_freed = true;
        fx.soundAt(Sound::BossRoar, face, 1.0f);
        hurt(stage, "GOTCHA!");
        return true;
    }
    return false;
}

bool Dragon::runLoop(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    if (m_freed) { // nobody has found it
        grade(0.0f);
        return true;
    }
    for (Decoy& decoy : m_decoys)
        decoy.gone = true;
    m_darkGoal = 0.35f;
    m_mood = kRoar;
    const vec3 place = m_places[static_cast<size_t>(m_place)];
    const vec3 center = onHead({0.0f, 20.0f, 6.0f});
    const float x = glm::mix(place.x, 0.0f, ease(m_t / 1.2f));
    camera({0.35f * x, 20.0f, 82.0f}, {0.6f * x, 18.0f, 0.0f}, 0.9f, 4.0f);
    m_follow = 5.0f;
    m_boatX = glm::mix(m_boatX, 0.0f, std::min(4.0f * m_dt, 1.0f));
    if (!m_flag) {
        // The first time it only turns its head, then it dodges from side to side, and in the end a knot has to hold it.
        const int kind = m_script[m_at].kind;
        const float dodge = kind == 1 ? 13.0f * std::sin(1.7f * m_t) * ease(m_t) : 0.0f;
        m_goal = {x + dodge, 4.0f + 2.0f * std::sin(2.0f * m_t), -2.0f};
        m_follow = kind == 1 ? 16.0f : 5.0f; // the world is slow, it is not
        m_turnGoal = {-0.15f, 0.25f * std::sin(2.5f * m_t), 0.3f * std::sin(3.0f * m_t)};
        slow(stage, 0.3f);
        const float before = std::abs(m_wound);
        wind(input, center, 4.0f);
        if (std::abs(m_wound) > before && every(0.02f))
            fx.shatter(m_path.back(), 0.5f, 1, 1.4f * kInks[1], 0.6f);
        if (kind == 2 && m_wayRound == 0.0f && std::abs(m_wound) > 5.3f) {
            m_wayRound = m_wound > 0.0f ? 1.0f : -1.0f;
            m_wound = 0.0f;
            m_path.clear();
            fx.hitStop(0.05f);
            fx.word("NOW BACK!", onHead({0.0f, 38.0f, 0.0f}), hud::kPink, 0.9f);
            fx.soundAt(Sound::TrackRepair, center, 0.7f);
            m_flash = 0.7f;
        } else if (kind == 2 ? -m_wayRound * m_wound > 5.0f : std::abs(m_wound) > 5.5f) {
            m_flag = true;
            m_mark = m_t;
            m_noose = 0.01f;
            grade(0.6f + 0.4f * std::min(m_left / 2.4f, 1.0f));
            fx.hitStop(0.07f);
            fx.score(120, center);
            fx.soundAt(Sound::PowerUp, center, 0.8f);
        } else if (m_left <= 0.0f) {
            grade(0.0f);
            m_freed = true;
            m_path.clear();
            slip(stage, "IT GOT AWAY!");
            return true;
        }
        return false;
    }
    m_noose = std::min(m_noose + 4.0f * m_pdt, 1.0f);
    if (m_event == 0 && m_noose >= 1.0f) {
        m_event = 1;
        m_path.clear();
        fx.shake(0.3f);
        m_flash = 1.0f;
        fx.sparks(onHead({0.0f, 10.0f, 5.0f}), along({0.0f, 0.4f, 1.0f}), 24);
        fx.word("TIED UP!", onHead({0.0f, 38.0f, 0.0f}), hud::kGold, 1.0f);
        fx.soundAt(Sound::TrackRepair, center, 0.9f);
    }
    return m_t > m_mark + 0.55f;
}

// Whoever pulls in time wins the rope.
bool Dragon::runTug(Stage& stage, const Input&)
{
    Fx& fx = stage.fx;
    const int kind = m_script[m_at].kind;
    if (m_freed) {
        grade(0.0f);
        return m_t > 0.6f;
    }
    m_darkGoal = 0.0f;
    m_noose = 1.0f;
    m_mood = kThreat;
    m_follow = 6.0f;
    const float side = kind == 1 ? -1.0f : 1.0f;
    const vec3 eye = kind == 2 ? vec3(0.0f, 13.0f, 72.0f) : vec3(40.0f * side, 19.0f, 62.0f);
    camera(eye, {0.0f, 13.0f, 10.0f}, 0.88f, 3.2f);
    int good = 0;
    for (const Beat& beat : m_beats)
        good += beat.result > 0 ? 1 : 0;
    m_goal = {0.0f, 0.0f, -6.0f + 1.8f * static_cast<float>(good)};
    m_turnGoal = {0.2f + 0.05f * std::sin(5.0f * m_t), 0.3f * std::sin(1.9f * m_t), 0.22f * std::sin(2.6f * m_t)};

    if (m_key != 0) {
        Beat* nearest = nullptr;
        for (Beat& beat : m_beats)
            if (beat.result == 0 && std::abs(beat.time - m_t) < 0.3f && (!nearest || std::abs(beat.time - m_t) < std::abs(nearest->time - m_t)))
                nearest = &beat;
        if (nearest) {
            const float away = std::abs(nearest->time - m_t);
            nearest->result = away < kBeatWindow && nearest->key == m_key ? 1 : -1;
            if (nearest->result > 0) {
                m_kick += vec3(0.0f, -1.5f, 6.0f);
                m_boatDrag += 1.2f;
                m_flash = 0.7f;
                fx.shake(0.22f);
                fx.hitStop(0.04f);
                fx.splash(boat(), 1.8f);
                fx.soundAt(Sound::WeakHit, boat(), 0.8f);
                fx.score(away < 0.08f ? 80 : 50, boat(8.0f));
            }
        } else {
            fx.miss();
        }
    }
    bool all = true;
    for (Beat& beat : m_beats) {
        if (beat.result == 0 && m_t > beat.time + kBeatWindow)
            beat.result = -1;
        if (beat.result == -1) { // it pulls instead
            beat.result = -2;
            m_kick += vec3(0.0f, 1.0f, -5.0f);
            m_boatDrag -= 3.0f;
            fx.miss();
            fx.soundAt(Sound::Splash, boat(), 0.6f);
        }
        all = all && beat.result != 0;
    }
    m_boatDrag = glm::clamp(m_boatDrag, -9.0f, 7.0f);
    if (!all)
        return false;
    if (!m_flag) {
        m_flag = true;
        m_mark = m_t;
        const float share = static_cast<float>(good) / static_cast<float>(m_beats.size());
        grade(share);
        if (share >= 0.5f) {
            m_event = 1;
            m_kick += vec3(0.0f, 2.0f, 12.0f);
            struck(stage, onHead(kFace), {0.0f, 0.0f, 0.0f}, 0.8f);
            colors(stage, onHead(kThroat), 5.0f, 22); // it spits out what it has drunk
            fx.word("HEAVE!", at({side * -14.0f, 35.0f, -4.0f}), hud::kOrange, 1.3f);
            fx.score(200, onHead(kFace));
            for (int i = 0; i < 5; ++i)
                fx.splash(at({-12.0f + 6.0f * static_cast<float>(i), 0.0f, 14.0f}), 3.0f);
        } else if (good > 0) {
            slip(stage, "TORN!");
        } else {
            hurt(stage, "IT PULLS YOU IN!");
        }
    }
    if (m_event == 1 && m_t < m_mark + 0.45f)
        slow(stage, 0.35f);
    if (m_t > m_mark + 0.35f && kind < 2) {
        m_noose = 0.0f;
        m_goal.y = -40.0f;
        m_mood = kHurtFace;
    }
    return m_t > m_mark + (kind < 2 ? 0.95f : 0.6f);
}

bool Dragon::runLight(Stage& stage)
{
    Fx& fx = stage.fx;
    m_darkGoal = 0.0f;
    if (m_noose > 0.0f) { // the rope tears
        m_noose = 0.0f;
        for (int i = 0; i < 12; ++i) {
            const float b = kTwoPi * static_cast<float>(i) / 12.0f;
            fx.shatter(onHead({10.5f * std::sin(b), 10.0f, 10.5f * std::cos(b) - 3.0f}), 0.8f, 5, srgb(0xF7B733), 1.0f);
        }
    }
    m_mood = kDazed;
    m_mood.jaw = 0.9f;
    m_rolling = true;
    m_goal = kHome + vec3(0.0f, 5.0f, 2.0f);
    m_turnGoal = {-0.5f, 0.0f, 0.0f};
    const float a = 0.45f + 0.2f * m_t;
    camera({62.0f * std::sin(a), 9.0f, 62.0f * std::cos(a)}, {0.0f, 22.0f, 0.0f}, 0.95f, 4.0f);
    if (m_event == 0) {
        m_event = 1;
        fx.soundAt(Sound::BossRoar, onHead(kThroat), 0.9f);
        fx.shake(0.5f);
    }
    if (m_t < 0.7f)
        slow(stage, 0.4f);
    if (m_event == 1 && m_t > 0.7f) {
        m_event = 2;
        fx.impact(0.12f);
        fx.hitStop(0.1f);
        fx.flash(vec3(1.0f, 0.92f, 0.6f), 0.5f);
        fx.word("LIGHT!", onHead({0.0f, 40.0f, 8.0f}), hud::kGold, 1.8f);
        fx.sound(Sound::PowerUp, 1.0f);
    }
    if (m_event == 2) {
        const vec3 mouth = onHead(kThroat);
        const vec3 up = glm::normalize(onHead({0.0f, 30.0f, 38.0f}) - mouth);
        if (every(0.03f)) { // everything flies out again
            const float n = 40.0f * m_clock;
            const vec3 way = glm::normalize(up + 0.5f * vec3(scatter(n) - 0.5f, scatter(n + 0.2f) - 0.5f, scatter(n + 0.4f) - 0.5f));
            fx.shatter(mouth + (4.0f + 26.0f * scatter(n + 0.6f)) * way, 1.6f, 5, 1.5f * inkOf(static_cast<int>(n)), 1.1f);
            fx.streak(mouth, mouth + 46.0f * way, 0.4f);
        }
        if (every(0.32f) && m_t < 2.9f) {
            const float n = 7.0f * m_clock;
            fx.firework(at({60.0f * (scatter(n) - 0.5f), 34.0f + 18.0f * scatter(n + 0.3f), -10.0f}), inkOf(static_cast<int>(n)));
        }
    }
    return m_t > 3.4f;
}

// ---------------------------------------------------------------- round 3

vec3 Dragon::circlePlace(float turn) const
{
    const float a = 0.5f * kPi - kTwoPi * turn;
    return onHead(kFace) + along({17.0f * std::cos(a), 14.0f * std::sin(a), 4.0f});
}

bool Dragon::runCall(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    m_goal = kHome;
    m_follow = 3.0f;
    m_mood = kSpit; // its mouth fills: that is the time that is left
    m_mood.jaw = 0.35f + 0.4f * (1.0f - m_left / m_limit);
    m_rolling = false;
    m_turnGoal = {-0.08f, 0.0f, 0.0f};
    for (Arm& arm : m_arms)
        arm.mode = ArmMode::Idle;
    if (m_event == 0) {
        m_event = 1;
        m_tries = 0;
        fx.sound(Sound::Whistle, 0.5f);
    }
    slow(stage, 0.5f);
    bool done = false;
    switch (helper()) {
    case RideId::Rockets:
        for (size_t i = 0; i < 3; ++i) {
            m_rings[i].now = helperRocket(i, 0.0f);
            if (m_rings[i].done && every(0.03f))
                fx.trail(m_rings[i].now - vec3(0.0f, 3.5f, 0.0f), 0.9f);
        }
        clickRings(stage, input);
        done = ringsLeft() == 0;
        break;
    case RideId::PirateShip:
        if ((m_key == 'A' || m_key == 'D') && m_key != m_lastKey) {
            m_lastKey = m_key;
            ++m_count;
            fx.sound(Sound::FanShot, 0.4f);
            fx.shake(0.08f);
        }
        m_power += (static_cast<float>(m_count) / 6.0f - m_power) * std::min(8.0f * m_pdt, 1.0f);
        done = m_count >= 6;
        break;
    case RideId::GhostHouse:
        if (m_key != 0 && m_key != ' ') {
            if (m_key == m_keys[static_cast<size_t>(m_count)]) {
                ++m_count;
                fx.sound(Sound::Pickup, 0.6f);
                fx.puff(mapped(ghostPlace(m_count - 1), vec3(0.0f)), vec3(0.0f, 3.0f, 0.0f), 1.6f);
            } else {
                fx.miss();
                fx.shake(0.15f);
                m_left -= 0.25f;
            }
        }
        done = m_count >= 4;
        break;
    case RideId::FerrisWheel:
        if (!input.held)
            m_power = std::max(m_power - 0.3f * m_pdt, 0.0f);
        else {
            const float before = m_wound;
            const bool first = m_path.empty();
            wind(input, at(kWheelStand), 2.0f);
            if (!first)
                m_power += std::abs(m_wound - before) / (kWheelTurns * kTwoPi);
            if (m_path.size() > 40)
                m_path.erase(m_path.begin());
        }
        if (!input.held)
            wind(input, at(kWheelStand), 2.0f);
        done = m_power >= 1.0f;
        break;
    case RideId::InkCircle:
        if (input.held && off(input.aim, circlePlace(m_power)) < 75.0f) {
            m_power += m_pdt / 1.7f;
            if (every(0.03f))
                fx.shatter(circlePlace(m_power), 0.8f, 2, 1.4f * kInks[4], 0.8f);
        }
        done = m_power >= 1.0f;
        break;
    default: { // the train builds up steam
        const bool held = input.actionHeld || input.action;
        if (held) {
            m_power += m_pdt / 1.25f;
            if (every(0.05f))
                fx.puff(boat(6.0f), vec3(0.0f, 9.0f, 0.0f), 0.8f + m_power);
            if (m_power > 1.12f) {
                m_power = 0.0f;
                fx.miss();
                fx.word("TOO MUCH!", boat(8.0f), hud::kViolet, 0.6f);
            }
        } else if (m_power > 0.0f) {
            done = m_power > 0.62f && m_power < 0.98f;
            if (!done)
                fx.miss();
            m_power = done ? 1.0f : 0.0f;
        }
        break;
    }
    }
    if (done) {
        grade(0.6f + 0.4f * std::min(m_left / (0.45f * m_limit), 1.0f));
        fx.score(150, boat(10.0f));
        fx.hitStop(0.06f);
        fx.sound(Sound::PowerUp, 0.8f);
        m_tries = 1;
        return true;
    }
    if (m_left > 0.0f)
        return false;
    grade(0.0f);
    m_tries = -1;
    hurt(stage, "TOO LATE!");
    return true;
}

vec3 Dragon::helperRocket(size_t i, float t) const
{
    const float f = static_cast<float>(i) - 1.0f;
    const vec3 stand = at({17.0f * f + 0.3f * m_boatX, 11.0f + 2.5f * std::abs(f) + 1.4f * std::sin(3.0f * m_clock + 2.0f * f), 26.0f - 3.0f * std::abs(f)});
    if (t <= 0.0f)
        return stand;
    const vec3 to = onHead(f < 0.0f ? kLeftEye : f > 0.0f ? kRightEye : kNose);
    const float a = 9.0f * t + 2.1f * static_cast<float>(i), wide = 9.0f * std::sin(kPi * std::min(t, 1.0f));
    return glm::mix(stand, to, t * t) + along({wide * std::cos(a), wide * std::sin(a) + 14.0f * t * (1.0f - t), 0.0f});
}

// In the call it swings beside the dragon, higher and higher; then it comes down on it.
glm::mat4 Dragon::rideShip() const
{
    if (act() == Act::Call) {
        const float swing = (0.15f + 0.75f * m_power) * std::sin(3.4f * m_clock);
        const vec3 pivot(-30.0f, 37.0f, 17.0f);
        return m_frame * moved(pivot) * turnedY(-0.35f) * turnedZ(swing) * moved({0.0f, -27.0f, 0.0f}) * turnedY(0.5f * kPi) * sized(0.95f);
    }
    // A great swing around a place above the head.
    const float t = m_w / 1.05f;
    const float a = t < 1.0f ? glm::mix(-1.75f, -0.42f, t * t) : glm::mix(-0.42f, 1.9f, 1.0f - std::exp(-1.1f * (t - 1.0f)));
    return m_frame * moved({0.0f, 60.0f, 0.0f}) * turnedZ(a) * moved({0.0f, -41.0f, 0.0f}) * turnedY(0.5f * kPi) * sized(1.0f);
}

glm::mat4 Dragon::rideWheel() const
{
    if (act() == Act::Call)
        return m_frame * moved(kWheelStand) * turnedY(-0.25f);
    const float x = 52.0f - 44.0f * m_w;
    const float over = std::exp(-0.004f * x * x);
    return m_frame * moved({x, kWheelRadius + 27.0f * over, 2.0f}) * turnedY(-0.15f);
}

glm::mat4 Dragon::trainCar(int car) const
{
    // Out of the sea, through the mouth, and down behind the dragon.
    const std::array<vec3, 8> kWay{{{-16.0f, -26.0f, 76.0f}, {-10.0f, -8.0f, 58.0f}, {-4.0f, 17.0f, 38.0f}, {0.0f, 18.5f, 12.0f}, {1.0f, 20.0f, -14.0f}, {5.0f, 22.0f, -36.0f}, {12.0f, 4.0f, -56.0f}, {20.0f, -26.0f, -70.0f}}};
    const float s = glm::clamp((m_w - 0.17f * static_cast<float>(car)) / 0.36f, 0.0f, 4.99f);
    const auto i = static_cast<size_t>(s);
    const auto place = [&](float t) {
        const vec3 &a = kWay[i], &b = kWay[i + 1], &c = kWay[i + 2], &d = kWay[std::min(i + 3, kWay.size() - 1)];
        return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t);
    };
    const float t = s - static_cast<float>(i);
    return m_frame * heading(place(t), place(t + 0.02f) - place(t - 0.02f)) * sized(0.8f) * moved({0.0f, -4.0f, 0.0f});
}

glm::mat4 Dragon::ghostPlace(int i) const
{
    const float f = static_cast<float>(i);
    if (act() == Act::Call) {
        const vec3 p((f - 1.5f) * 12.0f, 11.0f + 1.5f * std::sin(3.0f * m_clock + f), 24.0f);
        return m_frame * moved(p) * turnedY(-0.12f * (f - 1.5f)) * sized(1.1f);
    }
    // Round and round; two of them hold its eyes shut in the end.
    const float t = m_w;
    const float a = 0.785f * f + 5.0f * t;
    const float radius = 24.0f - 7.0f * ease(t / 1.2f);
    const vec3 center = m_pos + m_kick;
    vec3 p = center + vec3(radius * std::sin(a), 20.0f + 9.0f * std::sin(1.7f * a + f), 2.0f + radius * std::cos(a));
    float turn = a + 0.5f * kPi, size = 1.25f;
    const float hold = i < 2 ? ease((t - 1.0f) / 0.35f) : 0.0f;
    if (hold > 0.0f) {
        const vec3 eye(glm::inverse(m_frame) * vec4(onHead((i == 0 ? kLeftEye : kRightEye) + vec3(i == 0 ? -0.5f : 0.5f, 0.0f, 2.4f)), 1.0f));
        p = glm::mix(p, eye, hold);
        turn = std::remainder(turn, kTwoPi) * (1.0f - hold);
        size = 1.25f + 0.35f * hold;
    }
    return m_frame * moved(p) * turnedY(turn) * sized(size);
}

bool Dragon::runShow(Stage& stage)
{
    if (m_tries < 0)
        return true;
    Fx& fx = stage.fx;
    m_cutSteps = 1; // these cameras are cuts, and move by themselves
    m_follow = 5.0f;
    m_goal = kHome;
    m_mood = kThreat;
    m_turnGoal = vec3(0.0f);
    const vec3 face = onHead(kFace);
    const auto blow = [&](const char* word, ImU32 color, const vec3& p, const vec3& kick) {
        m_event = 1;
        fx.impact(0.09f);
        struck(stage, p, kick, 1.0f);
        fx.word(word, helper() == RideId::FerrisWheel ? at({-27.0f, 34.0f, 6.0f}) : helper() == RideId::Rockets || helper() == RideId::Coaster ? at({24.0f, 33.0f, 14.0f}) : at({0.0f, 39.0f, 0.0f}), color,
                1.4f);
        fx.score(150, p);
        colors(stage, p, 4.0f, 12);
        m_mark = m_w;
    };
    float length = 2.1f, hit = 1.0f;
    switch (helper()) {
    case RideId::Rockets: {
        const float t = m_w / 0.85f;
        camera({-44.0f + 8.0f * m_w, 12.0f, 44.0f}, {-2.0f, 19.0f, 8.0f}, 0.85f);
        for (size_t i = 0; i < 3; ++i) {
            const float own = t - 0.22f * static_cast<float>(i);
            if (own > 0.0f && own < 1.0f && every(0.012f))
                fx.trail(helperRocket(i, own), 0.75f);
            if (own >= 1.0f && m_event == static_cast<int>(i)) {
                const vec3 p = helperRocket(i, 1.0f);
                fx.firework(p, inkOf(static_cast<int>(i)));
                struck(stage, p, {static_cast<float>(i) * -2.0f + 2.0f, 1.0f, -5.0f}, 0.45f);
                if (i == 2) {
                    blow("BANG!", hud::kOrange, p, {0.0f, 2.0f, -7.0f});
                    m_event = 3;
                } else {
                    m_event = static_cast<int>(i) + 1;
                }
            }
        }
        m_mark = 1.25f;
        length = 2.0f;
        hit = 1.25f;
        break;
    }
    case RideId::PirateShip:
        hit = 1.05f;
        length = 2.2f;
        camera({26.0f, 7.0f + 2.0f * m_w, 54.0f}, {-7.0f + 4.0f * m_w, 21.0f, 0.0f}, 0.98f);
        m_shot.roll = 0.08f;
        if (m_event == 0 && m_w > hit - 0.06f)
            blow("CRASH!", hud::kGold, onHead({-9.0f, 24.0f, 4.0f}), {17.0f, 1.0f, -2.0f});
        if (m_event)
            m_turnGoal = {0.0f, 0.5f, -0.65f};
        break;
    case RideId::GhostHouse: {
        hit = 1.35f;
        length = 2.3f;
        const float a = -0.5f + 0.5f * m_w;
        camera({56.0f * std::sin(a), 22.0f, 56.0f * std::cos(a) - 4.0f}, {0.0f, 20.0f, 0.0f}, 0.88f);
        if (m_event == 0 && m_w > hit)
            blow("BOO!", hud::kTeal, face, {0.0f, 2.0f, -5.0f});
        m_mood = m_event ? kDazed : kThreat;
        m_turnGoal = {0.0f, 0.4f * std::sin(7.0f * m_w), 0.3f * std::sin(9.0f * m_w)};
        if (every(0.06f))
            fx.puff(mapped(ghostPlace(static_cast<int>(50.0f * m_w) % 8), vec3(0.0f)), vec3(0.0f, 2.0f, 0.0f), 0.8f);
        break;
    }
    case RideId::FerrisWheel:
        hit = 1.12f;
        length = 2.3f;
        camera({18.0f - 10.0f * m_w, 9.0f, 66.0f}, {6.0f - 5.0f * m_w, 24.0f, 0.0f}, 1.0f);
        if (every(0.07f)) {
            const vec3 p = mapped(rideWheel(), vec3(0.0f));
            fx.splash({p.x, 0.0f, p.z}, 1.8f);
            fx.shake(0.07f);
        }
        if (m_event == 0 && m_w > hit - 0.05f)
            blow("CRUNCH!", hud::kPink, onHead({0.0f, 33.0f, 0.0f}), {-2.0f, -17.0f, 0.0f});
        if (m_event)
            m_goal.y -= 8.0f; // stays down for what comes next
        break;
    case RideId::InkCircle:
        hit = 1.0f;
        length = 2.1f;
        camera({30.0f - 8.0f * m_w, 44.0f - 8.0f * m_w, 50.0f}, {0.0f, 17.0f, 0.0f}, 0.85f);
        m_turnGoal = {0.0f, 0.3f * std::sin(8.0f * m_w), 0.2f * std::sin(10.0f * m_w)};
        if (m_event == 0 && m_w > hit) {
            blow("SQUEEZE!", hud::kViolet, onHead({0.0f, 14.0f, 6.0f}), {0.0f, -4.0f, 0.0f});
            for (int i = 0; i < 10; ++i)
                fx.shatter(onHead({11.0f * std::sin(0.628f * static_cast<float>(i)), 13.0f, 11.0f * std::cos(0.628f * static_cast<float>(i))}), 1.5f, 8, 1.4f * inkOf(i));
        }
        break;
    default: // the train
        hit = 0.80f;
        length = 2.2f;
        camera({-44.0f, 15.0f + 3.0f * m_w, 40.0f - 8.0f * m_w}, {0.0f, 18.0f, 14.0f - 12.0f * m_w}, 0.95f);
        m_mood = kRoar;
        m_mood.jaw = 1.0f;
        if (m_event == 0) {
            if (m_w > 0.02f && every(0.04f))
                fx.puff(mapped(trainCar(0), models::kFunnelTop), vec3(0.0f, 6.0f, 0.0f), 1.0f);
            if (m_w - m_dt <= 0.0f) {
                fx.sound(Sound::Whistle, 1.0f);
                fx.splash(at({-8.0f, 0.0f, 54.0f}), 5.0f);
            }
            if (m_w > hit)
                blow("CHOO CHOO!", hud::kGreen, onHead(kThroat), {0.0f, 3.0f, -5.0f});
        } else if (every(0.05f) && m_w < 1.5f) {
            boom(stage, onHead({6.0f * (scatter(m_clock) - 0.5f), 16.0f, -11.0f}), 2.0f);
        }
        break;
    }
    if (m_w > hit - 0.2f && m_w < hit + 0.12f)
        slow(stage, 0.22f);
    if (m_w < hit)
        fx.speedLines(0.35f);
    return m_w > length;
}

bool Dragon::runWeak(Stage& stage, const Input& input)
{
    if (m_tries < 0) {
        grade(0.0f);
        return true;
    }
    m_rolling = true;
    m_mood = kDazed;
    m_goal = kHome;
    const float sway = helper() == RideId::PirateShip ? 1.0f : 0.4f;
    m_turnGoal = {-0.05f, 0.35f * sway * std::sin(1.6f * m_t), 0.5f * sway * std::sin(2.2f * m_t + 1.5f)};
    if (!m_flag && stamps()) { // the wheel has pressed it down: keep it there
        m_goal = kHome - vec3(0.0f, 7.0f, 0.0f);
        slow(stage, 0.7f);
        if (input.action) {
            ++m_count;
            m_swing = 1.0f;
            m_kick.y -= 2.6f;
            m_flash = 0.8f;
            m_pose.jaw = 0.0f;
            const float b = 2.4f * static_cast<float>(m_count);
            const vec3 p = onHead(kCrown + vec3(5.0f * std::sin(b), 0.0f, 4.0f));
            fxStamp(stage, p);
        }
        if (m_count < kStamps && m_left > 0.0f)
            return false;
        const float share = std::min(static_cast<float>(m_count) / static_cast<float>(kStamps), 1.0f);
        grade(share * (0.8f + 0.2f * std::min(m_left / 1.0f, 1.0f)));
        m_flag = true;
        m_mark = m_t;
        if (share >= 1.0f) {
            struck(stage, onHead(kFace), {0.0f, -9.0f, 0.0f}, 0.7f);
            stage.fx.word("DUNKED!", at({25.0f, 24.0f, 4.0f}), hud::kPink, 1.0f);
            for (int i = 0; i < 8; ++i)
                stage.fx.splash(at(kHome + vec3(12.0f * std::sin(0.785f * static_cast<float>(i)), 0.0f, 12.0f * std::cos(0.785f * static_cast<float>(i)))), 3.6f);
        }
    } else if (!m_flag) {
        slow(stage, 0.4f);
        clickRings(stage, input);
        if (ringsLeft() > 0 && m_left > 0.0f)
            return false;
        const float share = 1.0f - static_cast<float>(ringsLeft()) / static_cast<float>(m_rings.size());
        grade(share * (0.7f + 0.3f * std::min(m_left / (0.35f * m_limit), 1.0f)));
        m_flag = true;
        m_mark = m_t;
        if (share >= 1.0f) {
            struck(stage, onHead(kFace), {0.0f, 1.0f, -6.0f}, 0.6f);
            colors(stage, onHead(kFace), 4.0f, 8);
        }
    }
    m_rolling = false;
    return m_t > m_mark + 0.35f;
}

bool Dragon::runStroke(Stage& stage, const Input& input)
{
    Fx& fx = stage.fx;
    slow(stage, 0.08f);
    fx.speedLines(0.25f);
    m_mood = kRoar;
    camera({0.0f, 16.0f, 70.0f}, {0.0f, 21.0f, 0.0f}, 0.88f, 5.0f);
    if (m_event == 0) { // it hardly moves from now on
        m_event = 1;
        m_from = onHead({-21.0f, 33.0f, 8.0f});
        m_to = onHead({19.0f, 4.0f, 14.0f});
    }
    if (input.held) {
        const vec3 center = 0.5f * (m_from + m_to);
        const std::optional<float> t = intersectPlane(input.aim, center, glm::normalize(input.aim.origin - center));
        if (t) {
            const vec3 p = input.aim.at(*t), way = m_to - m_from;
            const float s = glm::dot(p - m_from, way) / glm::dot(way, way);
            const float aside = glm::length(p - m_from - s * way);
            if (m_path.empty() && (s > 0.3f || aside > 11.0f)) {
                // has to begin at the start
            } else if (m_path.empty() || glm::distance(p, m_path.back()) > 0.4f) {
                m_path.push_back(p);
                m_stroke = std::max(m_stroke, s);
                if (aside > 15.0f)
                    ++m_count; // far from the line
                fx.sparks(p, along({0.3f, 0.3f, 1.0f}), 2);
                fx.shatter(p, 0.6f, 1, 1.5f * inkOf(static_cast<int>(m_path.size())), 0.7f);
            }
        }
    }
    const bool finished = m_stroke > 0.93f || (!input.held && m_stroke > 0.72f);
    if (finished) {
        grade(1.0f - 0.05f * static_cast<float>(std::min(m_count, 8)) - 0.15f * static_cast<float>(std::max(m_tries - 1, 0)));
        fx.score(500, onHead(kFace));
        m_health = 0.0f;
        return true;
    }
    if (!input.held) {
        m_path.clear();
        m_stroke = 0.0f;
    }
    if (m_left > 0.0f)
        return false;
    hurt(stage, "TOO SLOW!");
    if (m_tries < 2) { // once more
        m_tries = 2;
        limit(4.5f);
        return false;
    }
    grade(0.0f);
    m_health = 0.0f;
    m_path = {m_from, m_to};
    return true;
}

bool Dragon::runCrack(Stage& stage)
{
    Fx& fx = stage.fx;
    m_mood = kHurtFace;
    m_goal = kHome + vec3(0.0f, 2.0f - 5.0f * ease(m_w / 3.0f), 0.0f);
    m_turnGoal = {-0.35f, 0.0f, 0.3f * std::sin(11.0f * m_w) * (1.0f - m_gone)};
    m_gone = glm::smoothstep(0.35f, 2.9f, m_w);
    m_filled = std::max(m_filled, ease((m_w - 0.8f) / 3.5f));
    const float a = 0.09f * m_w, far = 70.0f + 8.0f * ease(m_w / 4.0f);
    camera({far * std::sin(a), 12.0f + 5.0f * m_w, far * std::cos(a)}, {0.0f, 19.0f + 2.3f * m_w, -4.0f}, 0.95f, 3.0f);
    if (m_event == 0) {
        m_event = 1;
        m_path.clear();
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Flail;
        fx.word("FINISHED!", onHead({0.0f, 42.0f, 8.0f}), hud::kGold, 1.4f);
        fx.soundAt(Sound::BossRoar, onHead(kThroat), 0.9f);
        fx.shake(1.0f);
        fx.explosion(onHead(kFace), 5.0f);
    }
    if (m_w < 0.55f)
        slow(stage, 0.45f);
    // It opens along the stroke, from one end to the other.
    if (m_w < 0.5f && every(0.05f)) {
        const vec3 p = glm::mix(m_from, m_to, m_w / 0.5f);
        fx.explosion(p, 2.6f);
        colors(stage, p, 2.0f, 6);
        fx.sparks(p, along({0.0f, 0.5f, 1.0f}), 14);
    }
    m_sunk = 1.0f - ease((m_w - 0.75f) / 0.8f); // what it has guarded comes up again
    m_geyser = ease((m_w - 1.55f) / 0.7f) * (1.0f - ease((m_w - 5.0f) / 1.0f));
    if (m_gone < 1.0f && every(0.017f)) {
        const float n = 60.0f * m_clock;
        fx.shatter(onHead({20.0f * (scatter(n) - 0.5f), 38.0f * scatter(n + 0.3f), 24.0f * scatter(n + 0.6f) - 6.0f}), 2.0f, 6, scatter(n + 0.8f) < 0.4f ? vec3(0.05f, 0.35f, 0.5f) : 1.4f * inkOf(static_cast<int>(n)), 1.3f);
    }
    if (m_w < 2.9f && every(0.21f)) {
        const float n = 5.0f * m_clock;
        boom(stage, onHead({18.0f * (scatter(n) - 0.5f), 4.0f + 30.0f * scatter(n + 0.4f), 12.0f}), 2.0f + 2.4f * scatter(n + 0.7f));
        fx.shake(0.3f);
    }
    if (m_event == 1 && m_w > 1.55f) { // the fountain breaks through
        m_event = 2;
        fx.flash(vec3(1.0f, 0.9f, 0.6f), 0.35f);
        fx.hitStop(0.08f);
        fx.shake(0.8f);
        fx.sound(Sound::PowerUp, 1.0f);
        fx.soundAt(Sound::Splash, at(kHome), 1.5f);
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Down;
        for (int i = 0; i < 8; ++i) {
            const float b = kTwoPi * static_cast<float>(i) / 8.0f;
            fx.splash(at(kHome + vec3(13.0f * std::sin(b), 0.0f, 13.0f * std::cos(b))), 4.0f);
            fx.ripple(at(kHome + vec3(20.0f * std::sin(b), 0.0f, 20.0f * std::cos(b))), 7.0f, -5.0f);
        }
    }
    if (m_event == 2 && m_w < 5.6f) {
        const vec3 mouth = at(kBottle + vec3(0.0f, 27.0f, 0.0f)); // all of it comes back out of the bottle
        if (every(0.034f) && m_drops.size() < 95) {
            for (int i = 0; i < 2; ++i) {
                const float n = 31.0f * m_clock + 0.37f * static_cast<float>(i), b = kTwoPi * scatter(n), out = 3.0f + 13.0f * scatter(n + 0.2f);
                m_drops.push_back({mouth, vec3(out * std::sin(b), 27.0f + 13.0f * scatter(n + 0.5f), out * std::cos(b)), static_cast<int>(97.0f * scatter(n + 0.8f)), 0.6f + 1.2f * scatter(n + 0.9f)});
            }
        }
        if (every(0.02f)) {
            const float n = 50.0f * m_clock;
            fx.shatter(mouth + vec3(0.0f, 24.0f * scatter(n), 0.0f), 2.2f, 6, 1.6f * inkOf(static_cast<int>(n)), 1.2f);
            // It rains colours all around.
            fx.shatter(at({80.0f * (scatter(n + 0.1f) - 0.5f), 34.0f + 14.0f * scatter(n + 0.2f), 60.0f * (scatter(n + 0.3f) - 0.5f)}), 1.5f, 2, 1.6f * inkOf(static_cast<int>(n) + 2), 1.0f);
        }
        if (every(0.36f)) {
            const float n = 11.0f * m_clock;
            fx.firework(at({76.0f * (scatter(n) - 0.5f), 36.0f + 16.0f * scatter(n + 0.3f), -14.0f}), inkOf(static_cast<int>(n)));
        }
    }
    return m_w > 6.0f;
}

// ---------------------------------------------------------------- every step

void Dragon::update(Stage& stage, const Input& input, float dt)
{
    if (over())
        return;
    m_dt = dt;
    m_pdt = std::min(dt / m_rate, 0.05f);
    m_clock += dt;
    m_t += m_pdt;
    m_w += dt;
    m_left = std::max(m_left - m_pdt, 0.0f);

    m_key = 0;
    const auto edge = [&](bool now, bool& was, char key) {
        if (now && !was)
            m_key = key;
        was = now;
    };
    edge(input.left, m_wasLeft, 'A');
    edge(input.right, m_wasRight, 'D');
    edge(input.up, m_wasUp, 'W');
    edge(input.down, m_wasDown, 'S');
    if (input.action)
        m_key = ' ';

    moveBoat(stage);
    m_page = act() == Act::Drink || act() == Act::Freeze ? m_page : std::max(m_page - 2.0f * m_pdt, 0.0f);
    m_follow = 3.0f;
    const bool done = run(stage, input);
    if (done)
        next(stage);
    m_cutSteps = std::max(m_cutSteps - 1, 0);
    moveDragon(stage);
    moveArms();
    moveDrops(stage);
    light(stage, input);
    m_shownHealth += (m_health - m_shownHealth) * std::min(5.0f * m_pdt, 1.0f);

    m_rateFor -= m_pdt;
    if (m_rateFor <= 0.0f)
        m_rate = std::min(m_rate + 3.5f * m_pdt, 1.0f);
}

void Dragon::moveBoat(Stage& stage)
{
    // Between the lanes only where the arms can hit it.
    const bool steers = act() == Act::Slam || (m_round == 0 && act() != Act::Sweep && act() != Act::Bite && act() != Act::Dive) || act() == Act::Balls;
    if (steers && (m_key == 'A' || m_key == 'D')) {
        const int to = glm::clamp(m_lane + (m_key == 'D' ? 1 : -1), -1, 1);
        if (to != m_lane) {
            stage.fx.foam(boat(), 1.4f);
            stage.fx.soundAt(Sound::Splash, boat(), 0.25f);
        }
        m_lane = to;
    }
    if (m_round == 1 || act() == Act::Call) // back to the middle, out of the way
        m_lane = 0;
    m_boatX += (kLane * static_cast<float>(m_lane) - m_boatX) * (1.0f - std::exp(-11.0f * m_pdt));
    if (m_jump > 0.0f) {
        m_jump += m_dt / kJump;
        if (m_jump >= 1.0f) {
            m_jump = 0.0f;
            stage.fx.splash(boat(), 2.4f);
            stage.fx.soundAt(Sound::Splash, boat(), 0.6f);
        }
    }
    m_boatDrag *= std::exp(-0.8f * m_dt);
    m_boatHit = std::max(m_boatHit - 1.3f * m_dt, 0.0f);
    m_swing = std::max(m_swing - 3.6f * m_pdt, 0.0f);
    m_swingRest -= m_pdt;
}

void Dragon::moveDragon(Stage& stage)
{
    const float rate = 1.0f - std::exp(-m_follow * m_dt);
    m_pos += rate * (m_goal - m_pos);
    m_turn += (1.0f - std::exp(-6.0f * m_dt)) * (m_turnGoal - m_turn);
    m_kick *= std::exp(-3.5f * m_dt);
    m_flash = std::max(m_flash - 4.0f * m_dt, 0.0f);
    const auto follow = [this](float& value, float target, float speed) { value += (target - value) * (1.0f - std::exp(-speed * m_dt)); };
    follow(m_pose.jaw, m_mood.jaw, 9.0f);
    follow(m_pose.upperLid, m_mood.upperLid, 14.0f);
    follow(m_pose.lowerLid, m_mood.lowerLid, 14.0f);
    follow(m_pose.frown, m_mood.frown, 8.0f);
    follow(m_pose.brow, m_mood.brow, 8.0f);
    follow(m_pose.pupil, m_mood.pupil, 6.0f);
    const vec3 prey(glm::inverse(head()) * vec4(boat(6.0f), 1.0f));
    const float outwards = std::atan2(models::kBossEyeAxis.x, models::kBossEyeAxis.z);
    for (size_t i = 0; i < 2; ++i) {
        const vec3 line = vec3(i == 0 ? prey.x : -prey.x, prey.y, prey.z) - models::kBossEye;
        vec2 gaze(std::atan2(line.x, line.z) - outwards, std::atan2(line.y, glm::length(vec2(line.x, line.z))));
        gaze = glm::clamp(gaze, vec2(-0.8f, -0.6f), vec2(0.8f, 0.6f));
        if (m_rolling) {
            const float turn = 9.0f * m_clock + 1.6f * static_cast<float>(i);
            gaze = 0.34f * vec2(std::sin(turn), std::cos(turn)) - vec2(0.5f * outwards, 0.0f);
        }
        m_pose.gaze[i] += (gaze - m_pose.gaze[i]) * (1.0f - std::exp(-12.0f * m_dt));
    }
    if (act() != Act::Nap && act() != Act::Crack)
        m_sunk = std::min(m_sunk + 2.0f * m_dt, 1.0f);
    const float wanted = m_round == 0 ? 0.0f : m_round == 1 ? 0.8f : 2.0f;
    stage.world.bossRage += glm::clamp(wanted - stage.world.bossRage, -m_dt, m_dt);
}

void Dragon::moveArms()
{
    if (m_round == 0 && (act() == Act::Nap || act() == Act::Dive))
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Down;
    if (m_round == 0 && act() == Act::Roar)
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Idle;
    if (m_round == 1 && (act() == Act::Tug || act() == Act::Light) && !m_freed)
        for (Arm& arm : m_arms)
            arm.mode = ArmMode::Flail;
    for (size_t i = 0; i < m_arms.size(); ++i) {
        Arm& arm = m_arms[i];
        TentaclePose pose{1.0f, 0.12f, 0.35f, 2.6f, 0.36f};
        float direction = arm.out, rate = 2.2f;
        const bool aims = arm.mode == ArmMode::Raise || arm.mode == ArmMode::Strike || arm.mode == ArmMode::Sweep || arm.mode == ArmMode::Stuck;
        arm.share = glm::clamp(arm.share + (aims ? 2.6f : -2.2f) * m_dt, 0.0f, 1.0f);
        if (arm.share > 0.0f) {
            const vec3 rail = at(arm.target);
            const vec3 way = rail - arm.body.root();
            const vec3 up = way + vec3(-0.35f * way.x, 32.0f, -0.35f * way.z);
            const vec3 raised = arm.body.root() + up * std::min(0.9f * arm.body.reach() / glm::length(up), 1.0f);
            vec3 goal = glm::mix(rail, raised, arm.height);
            if (arm.mode == ArmMode::Raise)
                goal += 0.5f * std::sin(41.0f * m_clock) * along({1.0f, 0.0f, 0.0f});
            if (arm.mode == ArmMode::Stuck)
                goal += 0.7f * std::sin(17.0f * m_t) * along({1.0f, 0.0f, 0.0f});
            arm.body.reachFor(goal, ease(arm.share));
            if (aims) {
                direction = std::atan2(way.x, way.z);
                pose = arm.body.archTo(goal);
                rate = arm.mode == ArmMode::Raise ? 5.0f : 14.0f;
            }
        } else {
            arm.body.reachFor(vec3(0.0f), 0.0f);
        }
        if (arm.mode == ArmMode::Down) {
            pose = {0.0f, 0.3f, 0.6f, 1.2f, 0.2f};
            rate = 3.0f;
        } else if (arm.mode == ArmMode::Flail) {
            const float turn = 4.0f * m_clock + 1.3f * static_cast<float>(i);
            pose = {1.0f, 0.2f + 0.2f * std::sin(turn), 0.5f, 1.6f, 0.9f};
            direction += 0.4f * std::cos(turn);
            rate = 4.0f;
        }
        arm.body.update(pose, direction, rate, m_dt);
    }
}

void Dragon::moveDrops(Stage& stage)
{
    for (Drop& drop : m_drops) {
        drop.v.y -= 24.0f * m_dt;
        drop.p += m_dt * drop.v;
        if (drop.p.y < -1.0f && drop.v.y < 0.0f && drop.color % 4 == 0)
            stage.fx.splash({drop.p.x, 0.0f, drop.p.z}, 0.7f);
    }
    m_drops.erase(std::remove_if(m_drops.begin(), m_drops.end(), [](const Drop& d) { return d.p.y < -1.0f && d.v.y < 0.0f; }), m_drops.end());
}

void Dragon::light(Stage& stage, const Input& input)
{
    m_dark += glm::clamp(m_darkGoal - m_dark, -3.5f * m_pdt, 2.2f * m_pdt);
    if (m_dark > 0.001f)
        stage.fx.dark(m_dark, input.pointer, kLightRadius);
    if (m_page > 0.001f)
        stage.fx.page(m_page);
}

// ---------------------------------------------------------------- what is there to see

void Dragon::addShip(World& world, const glm::mat4& m) const
{
    world.props.push_back(meshProp(shipMesh(), m));
    world.props.push_back(meshProp(riggingMesh(), m));
}

void Dragon::addWheel(World& world, const glm::mat4& hub, float turn) const
{
    world.props.push_back(meshProp(wheelMesh(), hub * turnedZ(turn)));
    world.props.push_back(meshProp(wheelLampMesh(), hub * turnedZ(turn), vec4(1.6f, 1.25f, 0.5f, 1.0f), true));
    for (int i = 0; i < kCabins; ++i) {
        const float a = turn + kTwoPi * static_cast<float>(i) / kCabins;
        world.props.push_back(meshProp(cabinMesh(), hub * moved({kWheelRadius * std::cos(a), kWheelRadius * std::sin(a), 0.0f}), vec4(inkOf(i), 1.0f)));
    }
}

void Dragon::addBuilding(World& world, const Stage& stage, float restored) const
{
    const glm::mat4 frame = stage.pad * turnedY(kPi);
    const float full = std::max(restored, m_filled);
    const float time = stage.time;
    const vec4 lamp = glm::mix(vec4(0.16f, 0.14f, 0.2f, 1.0f), vec4(1.9f, 1.35f, 0.45f, 1.0f), full);
    const float bounce = 1.0f - full;
    for (const float side : {-1.0f, 1.0f}) {
        // The right one has sunk to one side.
        const glm::mat4 tower = frame * moved({17.0f * side, side > 0.0f ? -5.0f * bounce : -0.5f * bounce, -14.0f}) * turnedZ(side > 0.0f ? -0.2f * bounce : 0.05f * bounce);
        world.props.push_back(meshProp(towerMesh(), tower));
        const bool on = full < 0.5f || std::fmod(2.0f * time + side, 2.0f) > 0.3f;
        world.props.push_back(meshProp(towerLampMesh(), tower, on ? lamp : 0.4f * lamp, full > 0.05f));
        // The arch: the left half still stands, the other one hangs down from its tower.
        const glm::mat4 half = tower * moved({0.0f, 24.0f, 0.0f}) * sized({-side, 1.0f, 1.0f}) * turnedZ(side > 0.0f ? -1.15f * bounce : -0.16f * bounce);
        world.props.push_back(meshProp(archMesh(), half));
        world.props.push_back(meshProp(archLampMesh(), half, on ? 0.5f * lamp : lamp, full > 0.05f));
    }
    const glm::mat4 bottle = frame * moved(kBottle - vec3(0.0f, 34.0f * m_sunk, 0.0f)) * turnedX(-0.1f * bounce) * turnedZ(0.12f * bounce);
    world.props.push_back(meshProp(bottleMesh(), bottle));
    if (full > 0.02f) {
        world.props.push_back(meshProp(bandsMesh(), bottle * moved({0.0f, 3.4f, 0.0f}) * sized({1.0f, 13.0f * full, 1.0f}), vec4(1.15f, 1.15f, 1.15f, 1.0f), true));
        for (int i = 0; i < 9 && m_sunk < 0.1f; ++i) { // it bubbles over
            const float t = std::fmod(0.55f * time + 0.111f * static_cast<float>(i), 1.0f), a = 2.4f * static_cast<float>(i);
            const vec3 p(5.5f * t * std::sin(a), 28.0f + 34.0f * t * (1.0f - 1.25f * t), 5.5f * t * std::cos(a));
            world.props.push_back(meshProp(ballMesh(), bottle * moved(p) * sized(full * (0.45f + 0.8f * std::sin(kPi * t))), vec4(1.1f * inkOf(i), 1.0f), true));
        }
    }
    if (full > 0.02f) { // the star of the gate comes out, and flags are hung up
        const float in = hud::easeOutBack(full);
        const float beat = 1.0f + 0.07f * std::sin(4.0f * time);
        const glm::mat4 top = frame * moved({0.0f, 38.0f, -14.0f});
        world.props.push_back(meshProp(signMesh(), top * turnedZ(0.16f * std::sin(1.3f * time)) * sized(in * beat), vec4(1.5f, 1.25f, 0.8f, 1.0f), true));
        world.props.push_back(meshProp(raysMesh(), top * moved({0.0f, 0.0f, -0.6f}) * turnedZ(0.5f * time) * sized(in), vec4(1.5f, 0.35f, 0.6f, 1.0f), true));
        world.props.push_back(meshProp(flagsMesh(), frame * moved({0.0f, 0.0f, -14.0f}) * sized({1.0f, in, 1.0f + 0.6f * std::sin(2.2f * time)})));
    }
    // The wreck becomes a ship again.
    const glm::mat4 ship = frame * moved(glm::mix(vec3(-13.5f, -1.5f, 3.0f), vec3(-13.0f, 0.6f * std::sin(1.4f * time), 5.0f), full)) * turnedY(glm::mix(2.6f, 0.45f, full)) * turnedX(-0.75f * bounce + 0.03f * std::sin(1.1f * time) * full)
                         * turnedZ(0.42f * bounce) * sized(0.8f);
    const vec4 rot = glm::mix(vec4(0.42f, 0.40f, 0.52f, 1.0f), vec4(1.0f), full);
    world.props.push_back(meshProp(shipMesh(), ship, rot));
    world.props.push_back(meshProp(riggingMesh(), ship * turnedZ(0.7f * bounce) * sized({1.0f, 0.55f + 0.45f * full, 1.0f}), rot));
}

void Dragon::eyesInTheDark(World& world, const glm::mat4& m) const
{
    world.props.push_back(meshProp(ballMesh(), m * sized({2.7f, 2.5f, 1.8f}), vec4(9.0f, 5.0f, 1.0f, 1.0f), true));
    world.props.push_back(meshProp(ballMesh(), m * moved({0.0f, 0.0f, 1.5f}) * sized({0.5f, 1.5f, 0.6f}), vec4(0.02f, 0.01f, 0.03f, 1.0f), true));
}

void Dragon::addActors(World& world, const Stage& stage) const
{
    if (m_arms.empty())
        return;
    const float time = stage.time;

    // The dragon
    const glm::mat4 h = head();
    const auto part = [&](ModelId model, const glm::mat4& m, const vec4& tint, bool emissive) {
        world.props.push_back({model, m, tint, m_gone, emissive});
    };
    if (m_gone < 1.0f && m_pos.y > -44.0f) {
        // In the dark it is a black shape with two lights, just like the false ones.
        const bool hides = act() == Act::Search && m_lit < 0.5f;
        const vec4 skin(vec3(act() == Act::Search ? glm::mix(0.05f, 1.0f, m_lit) : 1.0f + 2.2f * m_flash), 1.0f);
        const models::BossParts parts = models::bossParts(m_pose);
        part(ModelId::BossHead, h, skin, false);
        part(ModelId::BossJaw, h * parts.jaw, skin, false);
        vec4 eyes = m_round == 0 ? vec4(1.0f) : m_round == 1 ? vec4(1.15f, 0.62f, 0.5f, 1.0f) : vec4(1.35f, 0.3f, 0.3f, 1.0f);
        if (m_rolling)
            eyes = vec4(3.0f, 1.4f, 0.5f, 1.0f);
        const bool open = m_pose.upperLid > m_pose.lowerLid + 0.08f;
        for (size_t i = 0; i < 2; ++i) {
            if (open && hides)
                eyesInTheDark(world, h * moved({i == 0 ? 5.8f : -5.8f, 27.6f, 8.6f}));
            else if (open) {
                part(ModelId::BossEye, h * parts.eyes[i], eyes, true);
                part(ModelId::BossPupil, h * parts.pupils[i], vec4(1.0f), true);
            }
            part(ModelId::BossLid, h * parts.upperLids[i], skin, false);
            part(ModelId::BossLid, h * parts.lowerLids[i], skin, false);
            part(ModelId::BossBrow, h * parts.brows[i], skin, false);
        }
        if (m_noose > 0.0f) {
            const float radius = glm::mix(24.0f, 10.5f, ease(m_noose));
            world.props.push_back(meshProp(nooseMesh(), h * moved({0.0f, 10.0f, -3.0f}) * turnedX(0.2f) * sized({radius, 8.0f, radius}), vec4(1.3f, 1.2f, 1.1f, 1.0f)));
        }
    }
    // Seen from the left, the arm in front would hide everything.
    const bool fromLeft = act() == Act::Show && (helper() == RideId::Rockets || helper() == RideId::Coaster);
    for (const Arm& arm : m_arms)
        if (!(fromLeft && &arm == &m_arms[1]) && (arm.body.path().back().position.y > -3.0f || arm.body.path()[12].position.y > -3.0f))
            world.dynamicMeshes.push_back(arm.body.mesh());

    // The boat of the player
    const float tilt = 0.03f * (kLane * static_cast<float>(m_lane) - m_boatX);
    const glm::mat4 swan = moved(boat()) * glm::mat4(glm::mat3(m_frame)) * turnedY(kPi + kTwoPi * ease(m_boatHit) * (m_boatHit > 0.0f ? 1.0f : 0.0f)) * turnedZ(1.6f * tilt + 0.05f * std::sin(1.7f * time))
                         * turnedX(0.04f * std::sin(2.3f * time) - 0.05f * m_boatDrag * (act() == Act::Tug ? 1.0f : 0.0f)) * sized(1.12f);
    const bool inTheWay = act() == Act::Show && (helper() == RideId::PirateShip || helper() == RideId::FerrisWheel);
    if (!inTheWay)
        world.props.push_back(meshProp(swanMesh(), swan));
    static const MeshPtr rider = built([] {
        MeshData m = models::riderBody();
        m.append(models::riderUpperArms(), moved(models::kRiderShoulder));
        m.append(models::riderForearms(), moved(models::kRiderShoulder + models::kRiderElbow));
        return m;
    });
    if (!inTheWay)
        world.props.push_back(meshProp(rider, swan * moved({0.0f, 1.7f, -1.2f}) * sized(1.45f)));
    const float swing = m_swing > 0.0f ? glm::mix(-1.9f, 1.4f, m_swing * m_swing) : -1.0f;
    if (!inTheWay)
        world.props.push_back(meshProp(penMesh(), swan * moved({0.0f, 3.6f, 0.4f}) * turnedY(swing) * turnedX(m_swing > 0.0f ? -0.15f : -0.85f) * sized(0.85f)));

    if (act() == Act::Tug && m_noose > 0.0f) { // the rope
        const vec3 a = boat(4.5f), b = onHead({0.0f, 10.0f, 7.0f});
        std::vector<vec3> points;
        std::vector<float> radii;
        const float slack = m_flag ? 0.3f : 1.2f + 1.2f * std::max(-m_kick.z * 0.3f, 0.0f);
        for (int i = 0; i <= 14; ++i) {
            const float t = static_cast<float>(i) / 14.0f;
            points.push_back(glm::mix(a, b, t) + vec3(0.0f, -4.0f * slack * t * (1.0f - t) + 0.25f * std::sin(20.0f * t + 30.0f * time), 0.0f));
            radii.push_back(0.42f);
        }
        world.dynamicMeshes.push_back(tube(points, radii, 7, srgb(0xF7B733)));
    }

    if (m_geyser > 0.02f) { // five colours twist around each other as they shoot up
        const vec3 mouth = at(kBottle + vec3(0.0f, 26.0f - 34.0f * m_sunk, 0.0f));
        for (int k = 0; k < 5; ++k) {
            const float beat = 1.0f + 0.12f * std::sin(13.0f * time + 1.9f * static_cast<float>(k));
            const float wide = 0.15f + 0.85f * m_geyser;
            const glm::mat4 m = moved(mouth) * turnedY(kTwoPi * static_cast<float>(k) / 5.0f + 4.0f * time) * sized({beat * wide, m_geyser, beat * wide});
            world.props.push_back(meshProp(strandMesh(), m, vec4(1.25f * inkOf(k), 1.0f), true));
        }
    }

    // Warnings on the water
    const auto spot = [&](float x, float share) {
        const glm::mat4 m = moved(at({x, 0.9f, kBoatZ})) * turnedY(1.5f * time);
        const float blink = share > 0.7f ? 1.5f + 0.7f * std::sin(38.0f * m_clock) : 1.0f;
        world.props.push_back({ModelId::TargetRing, m * sized({5.6f, 5.6f, 5.6f}), vec4(blink * vec3(1.6f, 0.08f, 0.06f), 0.0f), 0.0f, true});
        const float fill = std::max(4.7f * share, 0.6f);
        world.props.push_back({ModelId::Marker, m * sized({fill, 0.35f, fill}), vec4(blink * vec3(0.12f, 0.01f, 0.05f), 0.0f), 0.0f, true});
    };
    if (act() == Act::Slam && m_event < 2)
        for (int lane = 0; lane < 3; ++lane)
            if (m_lanes & (1 << lane))
                spot(kLane * static_cast<float>(lane - 1), std::min(m_t / 1.25f, 1.0f));

    // Ink
    const float alive = 1.0f - m_gone;
    ink::addBossPool(world.ink, vec3(h[3]) - vec3(0.0f, act() == Act::Search ? 9.0f : 0.0f, 0.0f), alive, time);
    for (const Ball& ball : m_balls) {
        if (act() != Act::Balls || ball.gone)
            continue;
        const float size = ball.big ? 3.4f : 2.1f;
        if (ball.age < 0.0f) {
            if (ball.age > -0.5f)
                ink::addMouthful(world.ink, h * moved({0.0f, 15.0f, 15.5f}), 1.0f + 2.0f * ball.age, time);
            continue;
        }
        const vec3 p = ballPlace(ball);
        world.ink.push_back({p, size});
        for (int i = 1; i < 5; ++i) {
            Ball past = ball;
            past.age = std::max(ball.age - 0.05f * static_cast<float>(i), 0.0f);
            world.ink.push_back({ballPlace(past) + 0.6f * vec3(std::sin(9.0f * ball.age + static_cast<float>(i)), std::cos(7.0f * ball.age + 2.0f * static_cast<float>(i)), 0.0f), size * (0.85f - 0.16f * static_cast<float>(i))});
        }
    }
    if (act() == Act::Call)
        ink::addMouthful(world.ink, h * moved({0.0f, 15.0f, 15.5f}), 1.0f - m_left / m_limit, time);

    for (size_t i = 0; i < m_sharks.size() && act() == Act::Rockets; ++i) {
        const vec3 p = sharkPlace(i);
        glm::mat4 m = heading(p, m_t < 0.45f ? vec3(0.0f, 1.0f, 0.0f) : boat(6.0f) - p);
        if (m_sharks[i].done)
            m = m * turnedZ(9.0f * m_t) * turnedX(0.5f * std::sin(12.0f * m_t));
        world.props.push_back(meshProp(sharkMesh(), m * sized(1.3f), m_sharks[i].done ? vec4(2.0f, 1.2f, 0.8f, 1.0f) : vec4(1.0f)));
    }

    if (act() == Act::Search) {
        for (const Decoy& decoy : m_decoys) {
            if (decoy.gone)
                continue;
            const float up = 13.0f * ease((m_t - 0.25f) / 0.8f) - 7.0f;
            const float shiver = decoy.lit > 0.0f ? 0.4f * std::sin(60.0f * m_clock) * decoy.lit : 0.0f;
            const glm::mat4 m = m_frame * moved(decoy.place + vec3(shiver, up + 0.7f * std::sin(1.4f * time + decoy.place.x), 8.0f));
            world.props.push_back(meshProp(decoyMesh(), m * sized(1.8f), vec4(vec3(decoy.lit > 0.0f ? 1.0f : 0.06f), 1.0f)));
            for (const float side : {-1.0f, 1.0f})
                eyesInTheDark(world, m * moved({5.7f * side, 2.6f, 5.4f}));
        }
    }

    // The rides that help
    if (m_round == 2 && (act() == Act::Call || (act() == Act::Show && m_tries > 0))) {
        const bool call = act() == Act::Call;
        switch (helper()) {
        case RideId::Rockets:
            for (size_t i = 0; i < 3; ++i) {
                const float t = call ? 0.0f : m_w / 0.85f - 0.22f * static_cast<float>(i);
                if (t >= 1.0f)
                    continue;
                const vec3 p = helperRocket(i, std::max(t, 0.0f));
                const vec3 way = t <= 0.0f ? along({0.0f, 1.0f, -0.35f}) : helperRocket(i, t + 0.03f) - p;
                world.props.push_back(meshProp(rocketMesh(), heading(p, way) * turnedZ(5.0f * m_clock * (t > 0.0f ? 1.0f : 0.0f)) * sized(1.35f), vec4(inkOf(static_cast<int>(i)), 1.0f)));
            }
            break;
        case RideId::PirateShip:
            addShip(world, rideShip());
            break;
        case RideId::GhostHouse:
            for (int i = 0; i < (call ? m_count : 8); ++i)
                world.props.push_back(meshProp(ghostMesh(), ghostPlace(i), vec4(i % 2 ? vec3(0.75f, 1.0f, 1.15f) : vec3(1.1f), 1.0f)));
            break;
        case RideId::FerrisWheel: {
            const glm::mat4 hub = rideWheel();
            addWheel(world, hub, call ? 6.0f * m_power + 0.3f * m_clock : (44.0f * m_w) / kWheelRadius);
            break;
        }
        case RideId::InkCircle: {
            const float squeeze = call ? 0.0f : ease(m_w / 1.0f);
            const float shown = call ? m_power : 1.0f;
            if (!call && m_w > 1.0f)
                break;
            for (int i = 0; i < 34; ++i) {
                const float t = static_cast<float>(i) / 34.0f;
                if (t > shown)
                    break;
                const float a = 0.5f * kPi - kTwoPi * t;
                const vec3 flat = onHead({glm::mix(20.0f, 10.0f, squeeze) * std::cos(a), 13.0f, glm::mix(20.0f, 10.0f, squeeze) * std::sin(a) - 2.0f});
                const vec3 p = glm::mix(circlePlace(t), flat, ease(2.0f * squeeze));
                world.props.push_back(meshProp(ballMesh(), moved(p) * sized(1.35f + 0.25f * std::sin(9.0f * m_clock + static_cast<float>(i))), vec4(1.2f * inkOf(i / 2), 1.0f), true));
            }
            break;
        }
        default:
            if (!call) {
                static const MeshPtr engine = built([] { return models::locomotive(); });
                static const MeshPtr carA = built([] { return models::passengerCar(srgb(0xF2C230)); });
                static const MeshPtr carB = built([] { return models::passengerCar(srgb(0x2F9FE0)); });
                for (int i = 0; i < 3; ++i)
                    if (m_w > 0.17f * static_cast<float>(i))
                        world.props.push_back(meshProp(i == 0 ? engine : i == 1 ? carA : carB, trainCar(i)));
            }
            break;
        }
    }
    // Everybody has come for the end.
    if (act() == Act::Rear || act() == Act::Stroke || act() == Act::Freeze || act() == Act::Crack) {
        const float in = act() == Act::Rear ? ease(m_t / 1.0f) : 1.0f;
        addShip(world, m_frame * moved({-42.0f, -18.0f * (1.0f - in) + 0.8f * std::sin(1.7f * time), -4.0f}) * turnedY(0.7f) * sized(0.95f));
        addWheel(world, m_frame * moved({41.0f, 17.0f - 34.0f * (1.0f - in), -10.0f}) * turnedY(-0.3f), 0.7f * time);
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            const vec3 p((i < 2 ? -1.0f : 1.0f) * (25.0f + 7.0f * static_cast<float>(i % 2)), 27.0f + 6.0f * static_cast<float>(i % 2) + 1.8f * std::sin(2.6f * time + f) + 30.0f * (1.0f - in), 6.0f);
            world.props.push_back(meshProp(ghostMesh(), m_frame * moved(p) * turnedY(i < 2 ? 0.5f : -0.5f)));
        }
    }
    for (const Drop& drop : m_drops)
        world.props.push_back(meshProp(ballMesh(), heading(drop.p, drop.v) * sized(drop.size * vec3(0.62f, 0.62f, 1.6f)), vec4(1.15f * inkOf(drop.color), 1.0f), true));
}

// ---------------------------------------------------------------- the display

void Dragon::drawKey(const hud::Canvas& c, const ImVec2& p, float size, char key, ImU32 color) const
{
    const char label[2] = {key, 0};
    const float w = key == ' ' ? 2.5f * size : size, b = 4.0f * c.u;
    c.slab(p.x - 0.5f * w - b, p.y - 0.5f * size - b, w + 2.0f * b, size + 2.0f * b, hud::kInk);
    c.slab(p.x - 0.5f * w, p.y - 0.5f * size, w, size, color);
    c.text(p.x, p.y - (key == ' ' ? 0.24f : 0.36f) * size, (key == ' ' ? 0.48f : 0.72f) * size, hud::kInk, key == ' ' ? "SPACE" : label, hud::Canvas::Align::Center);
}

void Dragon::drawRings(const hud::Canvas& c) const
{
    int wanted = 1000;
    for (const Ring& ring : m_rings)
        if (!ring.done)
            wanted = std::min(wanted, ring.number);
    for (const bool front : {false, true}) {
        for (const Ring& ring : m_rings) {
            const bool now = ring.number == wanted;
            if (ring.done || now != front)
                continue;
            const hud::ScreenPoint at = c.project(ring.now);
            if (!at.visible)
                continue;
            const float in = hud::easeOutBack(std::min(m_t / 0.25f, 1.0f));
            const float r = kRingRadius * c.u * in * (now ? 1.0f + 0.08f * std::sin(12.0f * m_t) : 0.8f);
            const ImU32 color = now ? hud::kOrange : IM_COL32(150, 128, 160, 255);
            const ImVec2 p = at.position;
            c.list->AddCircle(p, r, hud::kInk, 40, 15.0f * c.u);
            c.list->AddCircleFilled(p, 0.62f * r, hud::withAlpha(now ? hud::kRed : hud::kDark, now ? 0.85f : 0.6f), 32);
            c.list->AddCircle(p, r, now ? hud::kPaper : color, 40, 8.0f * c.u);
            if (now) {
                const float share = m_limit > 0.0f ? m_left / m_limit : 1.0f;
                c.list->AddCircle(p, r + 44.0f * share * c.u, color, 44, 4.5f * c.u); // closes with the time
            }
            if (ring.number > 0) {
                const char label[2] = {static_cast<char>('0' + ring.number), 0};
                const float size = (now ? 42.0f : 31.0f) * c.u * in;
                c.text(p.x, p.y - 0.52f * size, size, hud::kPaper, label, hud::Canvas::Align::Center);
            } else {
                c.list->AddCircleFilled(p, 8.0f * c.u, hud::kPaper, 20);
            }
        }
    }
}

void Dragon::drawPath(const hud::Canvas& c, ImU32 color, float width) const
{
    if (m_path.size() < 2)
        return;
    std::vector<ImVec2> points;
    for (const vec3& p : m_path)
        points.push_back(c.project(p).position);
    const float count = static_cast<float>(points.size());
    for (const bool border : {true, false}) { // like a brush: thin at both ends
        for (size_t i = 0; i + 1 < points.size(); ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / count;
            const float w = width * c.u * (0.35f + 0.65f * std::sin(kPi * std::min(t * 1.05f, 1.0f))) + (border ? 9.0f * c.u : 0.0f);
            c.list->AddLine(points[i], points[i + 1], border ? hud::kInk : color, w);
            c.list->AddCircleFilled(points[i + 1], 0.5f * w, border ? hud::kInk : color, 14);
        }
    }
}

void Dragon::drawPrompt(const hud::Canvas& c, const char* line, ImU32 color, float share) const
{
    const float u = c.u, size = 27.0f * u;
    const float w = c.keyLineWidth(line, size) + 60.0f * u, x = 0.5f * (c.width - w), y = c.height - 62.0f * u;
    c.slab(x - 4.0f * u, y - 4.0f * u, w + 8.0f * u, 54.0f * u, hud::kInk);
    c.slab(x, y, w, 46.0f * u, hud::kDark);
    if (share >= 0.0f)
        c.slab(x, y + 40.0f * u, w * share, 6.0f * u, share < 0.3f ? hud::kRed : color);
    c.keyLine(x + 30.0f * u, y + 22.0f * u, size, hud::kPaper, line, m_t);
}

void Dragon::drawCall(const hud::Canvas& c) const
{
    const float u = c.u, share = m_left / m_limit;
    const ImU32 color = colorOf(helper());
    const float in = hud::easeOutBack(std::min(m_t / 0.25f, 1.0f));
    c.text(0.5f * c.width, 74.0f * u, 54.0f * in * u, color, nameOf(helper()), hud::Canvas::Align::Center);
    drawPrompt(c, callOf(helper()), color, share);
    const ImVec2 middle(0.5f * c.width, c.height - 118.0f * u);
    switch (helper()) {
    case RideId::PirateShip: {
        for (const char key : {'A', 'D'}) {
            const bool now = m_lastKey == 0 || m_lastKey != key;
            const float x = middle.x + (key == 'A' ? -240.0f : 240.0f) * u;
            drawKey(c, ImVec2(x, middle.y - 10.0f * u), (now ? 74.0f + 6.0f * std::sin(16.0f * m_t) : 56.0f) * u, key, now ? hud::kGold : IM_COL32(150, 128, 160, 255));
        }
        c.bar(middle.x - 130.0f * u, middle.y - 8.0f * u, 260.0f * u, 24.0f * u, m_power, color, 6);
        break;
    }
    case RideId::GhostHouse:
        for (int i = 0; i < 4; ++i) {
            const bool now = i == m_count;
            drawKey(c, ImVec2(middle.x + (static_cast<float>(i) - 1.5f) * 96.0f * u, middle.y - (now ? 18.0f : 6.0f) * u), (now ? 72.0f : 58.0f) * u, m_keys[static_cast<size_t>(i)],
                    i < m_count ? hud::kGreen : now ? hud::kGold : hud::kPaper);
        }
        break;
    case RideId::FerrisWheel: {
        const hud::ScreenPoint hub = c.project(at(kWheelStand));
        const float r = 108.0f * u;
        c.timeRing(hub.position, r, m_power, color);
        for (int i = 0; i < 3; ++i) {
            const float a = 5.0f * m_t + kTwoPi * static_cast<float>(i) / 3.0f;
            c.arrow(ImVec2(hub.position.x + r * std::cos(a), hub.position.y + r * std::sin(a)), {-std::sin(a), std::cos(a)}, 15.0f * u, hud::kGold);
        }
        break;
    }
    case RideId::InkCircle: {
        for (int i = 0; i < 40; ++i) {
            const float t = static_cast<float>(i) / 40.0f;
            if (t > m_power)
                c.list->AddCircleFilled(c.project(circlePlace(t)).position, 4.0f * u, hud::kPaper, 12);
        }
        const ImVec2 p = c.project(circlePlace(m_power)).position;
        c.list->AddCircleFilled(p, (27.0f + 3.0f * std::sin(12.0f * m_t)) * u, hud::kInk, 32);
        c.list->AddCircleFilled(p, 20.0f * u, color, 32);
        c.list->AddCircle(p, 42.0f * u, hud::kPaper, 40, 4.0f * u);
        break;
    }
    case RideId::Coaster: {
        const float w = 420.0f * u, x = middle.x - 0.5f * w, y = middle.y - 14.0f * u;
        c.bar(x, y, w, 34.0f * u, std::min(m_power / 1.12f, 1.0f), m_power > 0.62f && m_power < 0.98f ? hud::kGreen : hud::kOrange, 1);
        const float a = x + w * 0.62f / 1.12f, b = x + w * 0.98f / 1.12f;
        c.list->AddRect(ImVec2(a, y - 9.0f * u), ImVec2(b, y + 43.0f * u), hud::kInk, 6.0f * u, 0, 10.0f * u);
        c.list->AddRect(ImVec2(a, y - 9.0f * u), ImVec2(b, y + 43.0f * u), hud::kGreen, 6.0f * u, 0, 5.0f * u);
        break;
    }
    default:
        break;
    }
}

void Dragon::drawTug(const hud::Canvas& c) const
{
    const float u = c.u;
    const ImVec2 p(0.5f * c.width, c.height - 120.0f * u);
    const float reach = 290.0f; // units per second
    c.slab(p.x - 60.0f * u, p.y - 36.0f * u, 560.0f * u, 72.0f * u, hud::withAlpha(hud::kInk, 0.75f));
    for (auto beat = m_beats.rbegin(); beat != m_beats.rend(); ++beat) {
        const float x = p.x + reach * (beat->time - m_t) * u;
        if (beat->result != 0 || x > p.x + 480.0f * u)
            continue;
        const bool now = std::abs(beat->time - m_t) < kBeatWindow;
        drawKey(c, ImVec2(x, p.y), (now ? 52.0f : 44.0f) * u, beat->key, now ? hud::kGold : beat->key == 'A' ? hud::kTeal : beat->key == 'D' ? hud::kPink : hud::kPaper);
    }
    c.list->AddCircle(p, 46.0f * u, hud::kInk, 40, 13.0f * u);
    c.list->AddCircle(p, 46.0f * u, m_flash > 0.2f ? hud::kGreen : hud::kGold, 40, 7.0f * u);
    for (size_t i = 0; i < m_beats.size(); ++i) {
        const ImVec2 q(p.x + (static_cast<float>(i) * 24.0f - 12.0f * static_cast<float>(m_beats.size() - 1)) * u, p.y - 66.0f * u);
        c.list->AddCircleFilled(q, 10.0f * u, hud::kInk, 18);
        c.list->AddCircleFilled(q, 7.0f * u, m_beats[i].result > 0 ? hud::kGreen : m_beats[i].result < 0 ? hud::kRed : hud::kPaper, 18);
    }
}

void Dragon::drawHud(const hud::Canvas& c, const Stage&) const
{
    if (over() || m_arms.empty())
        return;
    const float u = c.u;
    const float share = m_limit > 0.0f ? m_left / m_limit : -1.0f;
    const Act now = act();
    if (now == Act::Freeze || now == Act::Stroke || now == Act::Loop)
        drawPath(c, now == Act::Loop ? (m_wayRound != 0.0f ? hud::kPink : hud::kGold) : now == Act::Freeze ? hud::kRed : hud::kPaper, now == Act::Loop ? 11.0f : 26.0f);
    if (now != Act::Freeze && now != Act::Crack && now != Act::Show && now != Act::Light) {
        const float w = 360.0f * u;
        c.bar(0.5f * (c.width - w), 40.0f * u, w, 20.0f * u, m_shownHealth, hud::kRed, 3);
        c.text(0.5f * c.width, 10.0f * u, 24.0f * u, hud::kPaper, "THE DRAGON", hud::Canvas::Align::Center);
    }
    const bool finished = m_flag && (now == Act::Stuck || now == Act::Rockets || now == Act::Bite || now == Act::Weak || now == Act::Loop);
    if (!finished && (now != Act::Bite || m_t > 0.55f) && (now != Act::Rockets || m_t > 0.5f))
        drawRings(c);
    switch (now) {
    case Act::Nap: drawPrompt(c, "[MOUSE] 1 - 2 - 3: tickle it awake", hud::kGold, -1.0f); break;
    case Act::Slam:
        if (m_event < 2)
            drawPrompt(c, "[A] [D] out of the red", hud::kRed, -1.0f);
        break;
    case Act::Sweep: {
        if (m_count >= m_script[m_at].kind)
            break;
        drawPrompt(c, "[SPACE] jump when the ring closes", hud::kTeal, -1.0f);
        const float side = m_count % 2 ? -1.0f : 1.0f, left = sweepLeft();
        for (int i = 0; i < 5; ++i) { // where it will go
            const float t = std::fmod(0.2f * static_cast<float>(i) + 0.9f * m_t, 1.0f);
            const float x = side * (26.0f - 52.0f * t);
            if (side * (x - m_arms[m_count % 2 ? 1 : 0].target.x) > 0.0f)
                continue;
            c.arrow(c.project(at({x, 0.5f, kBoatZ + 3.0f})).position, {-side, 0.0f}, 17.0f * u, hud::kRed);
        }
        if (m_event == 0 && m_jump <= 0.0f && left > -0.3f) {
            const ImVec2 p = c.project(boat(3.0f)).position;
            const float base = 56.0f * u, more = 130.0f * std::max(left, 0.0f) * u;
            c.list->AddCircle(p, base, hud::withAlpha(hud::kPaper, 0.8f), 44, 4.0f * u);
            c.list->AddCircle(p, base + more, hud::kInk, 48, 10.0f * u);
            c.list->AddCircle(p, base + more, left < 0.24f ? hud::kGold : hud::kTeal, 48, 6.0f * u);
        }
        break;
    }
    case Act::Stuck:
        if (!finished)
            drawPrompt(c, "[MOUSE] 1 - 2 - 3", hud::kGold, share);
        break;
    case Act::Rockets:
        if (!finished && m_t > 0.5f)
            drawPrompt(c, "[MOUSE] in order!", hud::kGold, share);
        break;
    case Act::Bite:
        if (!finished && m_t > 0.55f)
            drawPrompt(c, "[MOUSE] 1 - 2 - 3 - 4 - 5", hud::kRed, share);
        break;
    case Act::Balls: {
        drawPrompt(c, "[SPACE] when the ring closes", hud::kViolet, -1.0f);
        for (const Ball& ball : m_balls) {
            if (ball.gone || ball.back || ball.age < 0.0f)
                continue;
            const float left = std::max(ball.flight - ball.age, 0.0f);
            const hud::ScreenPoint p = c.project(boat(4.5f));
            const bool hit = left < (ball.big ? 0.8f : 1.0f) * kBatWindow;
            const float base = (ball.big ? 74.0f : 56.0f) * u;
            c.list->AddCircle(p.position, base, hud::withAlpha(hud::kPaper, 0.8f), 44, 4.0f * u);
            c.list->AddCircle(p.position, base + 150.0f * left * u, hud::kInk, 48, 10.0f * u);
            c.list->AddCircle(p.position, base + 150.0f * left * u, hit ? hud::kGold : hud::kViolet, 48, 6.0f * u);
        }
        break;
    }
    case Act::Search:
        drawPrompt(c, m_script[m_at].kind == 0 ? "[MOUSE] move the light: find it" : m_script[m_at].kind == 1 ? "[MOUSE] they swim: which one is it?" : "[MOUSE] only the real one blinks!", hud::kGold, share);
        break;
    case Act::Loop: {
        if (m_flag || m_freed)
            break;
        const bool back = m_wayRound != 0.0f;
        const int kind = m_script[m_at].kind;
        drawPrompt(c, back ? "[DRAG] and back the other way!" : kind == 2 ? "[DRAG] a knot: once round, then back" : kind == 1 ? "[DRAG] a loop: follow its head!" : "[DRAG] a loop around its head", back ? hud::kPink : hud::kGold, share);
        const float turn = back && m_wayRound < 0.0f ? -1.0f : 1.0f; // on the picture, 1 = clockwise
        const hud::ScreenPoint center = c.project(onHead({0.0f, 20.0f, 6.0f}));
        for (int i = 0; i < 28; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 28.0f;
            c.list->AddCircleFilled(ImVec2(center.position.x + 185.0f * u * std::cos(a), center.position.y + 178.0f * u * std::sin(a)), (back ? 6.5f : 5.0f) * u, hud::withAlpha(back ? hud::kPink : hud::kPaper, 0.85f), 12);
        }
        const float a = turn * 4.2f * m_t - 0.5f * kPi;
        c.arrow(ImVec2(center.position.x + 185.0f * u * std::cos(a), center.position.y + 178.0f * u * std::sin(a)), {-turn * std::sin(a), turn * std::cos(a)}, 20.0f * u, back ? hud::kPink : hud::kGold);
        break;
    }
    case Act::Tug:
        if (m_freed)
            break;
        if (!m_flag)
            drawTug(c);
        drawPrompt(c, m_script[m_at].kind == 0 ? "[SPACE] pull on the beat" : m_script[m_at].kind == 1 ? "[A] [D] left, right, on the beat" : "[A] [D] [SPACE] on the beat", hud::kGold, -1.0f);
        break;
    case Act::Call: drawCall(c); break;
    case Act::Weak:
        if (finished || m_tries < 0)
            break;
        if (stamps()) {
            drawPrompt(c, "[SPACE] again and again: stamp it down!", hud::kPink, share);
            const ImVec2 p(0.5f * c.width, c.height - 120.0f * u);
            const float grow = 1.0f + 0.22f * m_swing;
            drawKey(c, p, 54.0f * grow * u, ' ', m_swing > 0.4f ? hud::kGold : hud::kPaper);
            for (int i = 0; i < kStamps; ++i) {
                const ImVec2 q(p.x + (static_cast<float>(i) - 0.5f * static_cast<float>(kStamps - 1)) * 34.0f * u, p.y - 58.0f * u);
                c.list->AddCircleFilled(q, 14.0f * u, hud::kInk, 20);
                c.list->AddCircleFilled(q, 10.0f * u, i < m_count ? hud::kPink : hud::kPaper, 20);
            }
        } else {
            drawPrompt(c, "[MOUSE] now! hit the rings", hud::kGold, share);
        }
        break;
    case Act::Stroke: {
        c.text(0.5f * c.width, 74.0f * u, 54.0f * u, hud::kGold, "ONE LAST STROKE!", hud::Canvas::Align::Center);
        drawPrompt(c, "[DRAG] from the ring to the arrow", hud::kGold, share);
        const ImVec2 a = c.project(m_from).position, b = c.project(m_to).position;
        for (int i = 1; i < 18; ++i) {
            const float t = static_cast<float>(i) / 18.0f;
            if (t > m_stroke)
                c.list->AddCircleFilled(ImVec2(a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)), 7.0f * u, hud::kPaper, 14);
        }
        const float t = std::fmod(0.9f * m_t, 1.0f);
        const glm::vec2 way = glm::normalize(vec2(b.x - a.x, b.y - a.y) + vec2(1e-3f, 0.0f));
        if (m_path.empty()) {
            const float r = (38.0f + 5.0f * std::sin(10.0f * m_t)) * u;
            c.list->AddCircle(a, r, hud::kInk, 40, 14.0f * u);
            c.list->AddCircle(a, r, hud::kGold, 40, 8.0f * u);
            c.list->AddCircleFilled(a, 15.0f * u, hud::kRed, 24);
            c.arrow(ImVec2(a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)), way, 24.0f * u, hud::kGold);
        }
        c.arrow(b, way, 30.0f * u, hud::kRed);
        break;
    }
    default: break;
    }
}

// ---------------------------------------------------------------- a good player

Input Dragon::autoplay(const Stage&, const PassView& view)
{
    if (over())
        return {};
    const float width = 720.0f * view.projection[1][1] / view.projection[0][0];
    Input input;
    bool down = false;
    const auto reach = [&](const vec2& to, float speed) { m_hand += (to - m_hand) * (1.0f - std::exp(-speed * m_pdt)); };
    m_handRest -= m_pdt;
    m_handTime += m_pdt;
    const auto clickRing = [&](float see) {
        const Ring* wanted = nullptr;
        for (const Ring& ring : m_rings)
            if (!ring.done && (!wanted || ring.number < wanted->number))
                wanted = &ring;
        if (!wanted || m_t < see)
            return;
        const vec2 to = onCanvas(view, wanted->now);
        reach(to, 13.0f);
        if (glm::distance(m_hand, to) < 17.0f && m_handRest <= 0.0f) {
            input.pressed = down = true;
            m_handRest = 0.24f; // to find the next number
        }
    };
    const Act now = act();
    const int kind = m_script[m_at].kind;
    switch (now) {
    case Act::Nap: clickRing(0.7f); break;
    case Act::Stuck:
    case Act::Weak:
        if (stamps() && !m_flag && m_tries > 0) {
            if (m_t > 0.45f && m_handRest <= 0.0f) {
                input.action = true;
                m_handRest = 0.17f;
            }
        } else if (!m_flag) {
            clickRing(0.4f);
        }
        break;
    case Act::Sweep: input.action = m_count < kind && m_jump <= 0.0f && m_event == 0 && sweepLeft() < 0.03f + (m_count % 2 ? -m_handSlip : m_handSlip); break;
    case Act::Rockets: if (!m_flag) clickRing(0.95f); break;
    case Act::Bite: if (!m_flag) clickRing(1.0f); break;
    case Act::Slam: {
        if (m_t < 0.42f || m_event > 1 || !(m_lanes & (1 << (m_lane + 1))) || m_handRest > 0.0f)
            break;
        int best = 0;
        for (int lane = -1; lane <= 1; ++lane)
            if (!(m_lanes & (1 << (lane + 1))) && (best == 0 || std::abs(lane - m_lane) < std::abs(best)))
                best = lane - m_lane;
        (best > 0 ? input.right : input.left) = !(best > 0 ? m_wasRight : m_wasLeft);
        break;
    }
    case Act::Balls:
        for (const Ball& ball : m_balls)
            if (!ball.gone && !ball.back && ball.age > 0.0f && ball.flight - ball.age < 0.04f + ball.slip * (ball.big ? 0.6f : 1.0f) && m_swingRest <= 0.0f)
                input.action = true;
        break;
    case Act::Search: {
        // From one pair of eyes to the next; what turns out to be a mine is left again.
        if (m_t < 0.75f)
            break;
        std::vector<std::pair<vec2, bool>> eyes{{onCanvas(view, onHead({0.0f, 27.0f, 8.0f})), true}};
        for (const Decoy& decoy : m_decoys)
            eyes.push_back({onCanvas(view, at(decoy.place + vec3(0.0f, 9.0f, 14.0f))), false});
        std::sort(eyes.begin(), eyes.end(), [](const auto& a, const auto& b) { return a.first.x < b.first.x; });
        size_t look = std::min(static_cast<size_t>(m_count), eyes.size() - 1);
        if (kind == 2) // it has blinked
            while (m_t > 1.45f && !eyes[look].second)
                look = (look + 1) % eyes.size();
        else
            look = std::min(static_cast<size_t>((m_t - 0.75f) / 0.72f), eyes.size() - 1);
        for (size_t i = 0; i < look && kind != 2; ++i)
            if (eyes[i].second)
                look = i;
        reach(eyes[look].first, kind == 2 && m_t < 1.45f ? 2.0f : 9.0f);
        break;
    }
    case Act::Loop: {
        if (m_flag || m_freed)
            break;
        const vec2 center = onCanvas(view, onHead({0.0f, 20.0f, 6.0f}));
        if (m_t > 0.8f)
            m_handAngle += (m_wayRound < 0.0f ? -4.8f : 4.8f) * m_pdt;
        const float a = m_handAngle;
        const vec2 to = center + vec2((178.0f + 9.0f * std::sin(3.0f * a)) * std::cos(a), 165.0f * std::sin(a));
        reach(to, m_t < 0.8f ? 9.0f : 30.0f);
        down = m_t > 0.75f;
        input.pressed = down && !m_handDown;
        break;
    }
    case Act::Tug:
        for (const Beat& beat : m_beats) {
            if (beat.result != 0 || m_t < beat.time + beat.slip)
                continue;
            if (beat.key == ' ')
                input.action = true;
            else
                (beat.key == 'A' ? input.left : input.right) = !(beat.key == 'A' ? m_wasLeft : m_wasRight);
            break;
        }
        break;
    case Act::Call:
        if (m_t < (helper() == RideId::GhostHouse ? 0.85f : 0.65f) && helper() != RideId::Rockets)
            break;
        switch (helper()) {
        case RideId::Rockets: clickRing(0.55f); break;
        case RideId::PirateShip:
        case RideId::GhostHouse:
            if (m_handRest <= 0.0f) {
                const char key = helper() == RideId::PirateShip ? (m_lastKey == 'A' ? 'D' : 'A') : m_keys[static_cast<size_t>(std::min(m_count, 3))];
                bool& press = key == 'A' ? input.left : key == 'D' ? input.right : key == 'W' ? input.up : input.down;
                press = true;
                m_handRest = helper() == RideId::PirateShip ? 0.2f : 0.36f;
            }
            break;
        case RideId::FerrisWheel: {
            const float a = 7.5f * (m_t - 0.65f);
            reach(onCanvas(view, at(kWheelStand)) + 108.0f * vec2(std::cos(a), std::sin(a)), 24.0f);
            down = m_t > 0.85f;
            input.pressed = down && !m_handDown;
            break;
        }
        case RideId::InkCircle:
            reach(onCanvas(view, circlePlace(m_power)), 14.0f);
            down = glm::distance(m_hand, onCanvas(view, circlePlace(m_power))) < 60.0f;
            input.pressed = down && !m_handDown;
            break;
        default:
            input.actionHeld = m_power < 0.8f;
            input.action = input.actionHeld && m_power <= 0.0f && !m_wasAction;
            m_wasAction = input.actionHeld;
            break;
        }
        break;
    case Act::Stroke: {
        const vec2 a = onCanvas(view, m_from), b = onCanvas(view, m_to);
        if (m_event == 0)
            break;
        const float t = (m_t - 1.0f) / 0.5f;
        reach(t < 0.0f ? a : glm::mix(a, b, ease(t)) + vec2(0.0f, -14.0f * std::sin(kPi * std::min(t, 1.0f))), t < 0.0f ? 8.0f : 28.0f);
        down = t > -0.1f;
        input.pressed = down && !m_handDown;
        break;
    }
    default: break;
    }
    input.held = down;
    input.released = m_handDown && !down;
    m_handDown = down;
    input.pointer = m_hand;
    input.aim = screenRay(m_hand, vec2(width, 720.0f), view.view, view.projection);
    return input;
}

} // namespace

std::unique_ptr<Attraction> makeDragon(std::function<bool(RideId)> restored) { return std::make_unique<Dragon>(std::move(restored)); }

} // namespace park
