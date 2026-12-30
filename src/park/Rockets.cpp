// The rocket range. Round 1: salvos whose weak points are hit in order while time crawls. Round 2: every
// rocket wants another reaction. Round 3: the big one from the roof is taken apart in stages.
#include "park/Attraction.h"

#include "core/ModelKit.h"
#include "park/Solid.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>
#include <vector>

namespace park {

namespace {

using glm::vec2;
using glm::vec3;
using glm::mat4;
using namespace models::kit;
using Mesh = std::shared_ptr<const MeshData>;

constexpr vec3 kEye{0.0f, 11.0f, 23.5f};
constexpr vec3 kLook{0.0f, 13.0f, -10.0f};
constexpr float kFov = 0.95f;
constexpr vec3 kDrum{0.0f, 11.5f, -13.0f};
constexpr vec3 kMascot{0.0f, 27.0f, -15.5f};
constexpr float kMascotScale = 1.7f;
constexpr float kGiantScale = 2.4f;
constexpr float kReach = 60.0f;     // of the pointer around a weak point, in canvas units
constexpr float kFlight = 1.35f;    // from the drum to the place where time slows down
constexpr float kContact = 4.0f;    // a nose that comes this near to the eye has hit the player
constexpr float kRingRadius = 44.0f;
constexpr float kRingEarly = 0.5f;  // share of the way; clicks before this cannot be meant for the ring and cost nothing
constexpr float kHopFlight = 0.12f; // of the spark from one rocket to the next
constexpr float kAside = 11.0f;     // this far from the eye a rocket shoots past
constexpr int kPaints = 6;
constexpr float kBloomLife = 1.25f;
constexpr float kPieceLife = 4.0f;

vec3 toLinear(unsigned hex) { return srgb(hex); }
float smooth(float t)
{
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// ---------------------------------------------------------------- models

struct Paint { unsigned main, nose, fin; };
constexpr std::array<Paint, kPaints> kPaint{{{0xE8303E, 0xFFD23A, 0x2C6BE8}, {0x18B8AE, 0xFF7A30, 0xE8303E}, {0x8E44E0, 0xFFD23A, 0xFF5CA8},
                                             {0xFF8A1E, 0x2C6BE8, 0x7A2FC8}, {0xFF4F9C, 0x3AD6CC, 0xFFC830}, {0x44BC48, 0xE8303E, 0xFFC830}}};
vec3 mainColor(int paint) { return toLinear(kPaint[static_cast<size_t>(paint)].main); }

enum class Mood { Angry, Friendly, Dizzy };

// Radius of the body at a place along it, nose at 4.7.
constexpr std::array<vec2, 10> kHull{{{1.05f, -4.0f}, {1.45f, -3.5f}, {1.8f, -2.4f}, {1.95f, -1.0f}, {1.98f, 0.6f}, {1.85f, 1.8f}, {1.55f, 2.9f}, {1.1f, 3.8f}, {0.55f, 4.45f}, {0.0f, 4.7f}}};
float hullAt(float z)
{
    for (size_t i = 0; i + 1 < kHull.size(); ++i) {
        if (z <= kHull[i + 1].y)
            return glm::mix(kHull[i].x, kHull[i + 1].x, glm::clamp((z - kHull[i].y) / (kHull[i + 1].y - kHull[i].y), 0.0f, 1.0f));
    }
    return 0.0f;
}
MeshData hullPart(float from, float to, float grow, const vec3& color, int segments = 20)
{
    std::vector<vec2> profile;
    const int steps = std::max(static_cast<int>((to - from) / 0.45f), 1);
    for (int i = 0; i <= steps; ++i) {
        const float z = glm::mix(from, to, static_cast<float>(i) / static_cast<float>(steps));
        profile.emplace_back(std::max(hullAt(z), 0.0f) + (hullAt(z) > 0.01f ? grow : 0.0f), z);
    }
    return models::lathe(profile, segments, color);
}

MeshData fin(const vec3& color)
{
    MeshData mesh = prism({{1.0f, -1.2f}, {1.3f, -4.3f}, {3.1f, -5.2f}, {3.55f, -4.7f}, {3.1f, -2.7f}, {1.8f, -0.9f}}, 0.42f, color);
    mesh.append(prism({{2.35f, -3.1f}, {2.5f, -4.4f}, {3.1f, -4.7f}, {2.95f, -3.0f}}, 0.52f, toLinear(0xFFF0D0)));
    return mesh;
}
// A fin model lies in the plane of x and y; this makes y run along the rocket and x outwards at an angle.
mat4 finPose(float degrees)
{
    return glm::rotate(mat4(1.0f), glm::radians(degrees), vec3(0, 0, 1)) * glm::rotate(mat4(1.0f), glm::half_pi<float>(), vec3(1, 0, 0));
}

void addFace(MeshData& mesh, Mood mood)
{
    const vec3 white = toLinear(0xFFFBEE), black = toLinear(0x1C1024), red = toLinear(0x9A1424);
    for (const float side : {-1.0f, 1.0f}) {
        const mat4 eye = place({0.8f * side, 1.12f, 2.75f}, {-24.0f, 16.0f * side, 0.0f});
        mesh.append(ellipsoid({0.66f, 0.8f, 0.5f}, 14, white), eye);
        if (mood == Mood::Dizzy) { // crosses
            for (const float turn : {-45.0f, 45.0f})
                mesh.append(bevelBox({0.13f, 0.52f, 0.1f}, 0.04f, black), eye * place({0.0f, 0.0f, 0.47f}, {0.0f, 0.0f, turn}));
            continue;
        }
        mesh.append(ellipsoid({0.3f, 0.4f, 0.2f}, 10, black), eye * place({-0.12f * side, -0.04f, 0.4f}));
        mesh.append(ellipsoid({0.1f, 0.13f, 0.08f}, 6, white), eye * place({-0.02f * side, 0.12f, 0.58f}));
        if (mood == Mood::Angry)
            mesh.append(bevelBox({0.66f, 0.17f, 0.24f}, 0.07f, black), eye * place({0.0f, 0.6f, 0.26f}, {0.0f, 0.0f, 24.0f * side}));
    }
    // The grin runs around the lower half of the nose.
    std::vector<vec3> lips;
    std::vector<float> thick;
    const float wide = mood == Mood::Angry ? 68.0f : 46.0f;
    for (int i = 0; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 5.0f - 1.0f;
        const float a = glm::radians(wide * t);
        const float z = (mood == Mood::Dizzy ? 2.7f + 0.2f * std::sin(9.0f * t) : 3.25f - 0.95f * t * t);
        const float r = hullAt(z) + 0.02f;
        lips.emplace_back(r * std::sin(a), -r * std::cos(a), z);
        thick.push_back((mood == Mood::Angry ? 0.34f : 0.2f) * std::sqrt(std::max(1.0f - 0.86f * t * t, 0.05f)));
    }
    mesh.append(tube(lips, thick, 8, mood == Mood::Angry ? red : black));
    if (mood != Mood::Angry)
        return;
    for (int i = 1; i < 10; ++i) {
        const vec3 p = lips[static_cast<size_t>(i)];
        const vec3 out = glm::normalize(vec3(p.x, p.y, 0.6f));
        const vec3 q = p + 0.24f * out;
        mesh.append(tube({q + vec3(0.0f, 0.0f, 0.3f), q + vec3(0.0f, 0.0f, 0.02f), q - vec3(0.0f, 0.0f, 0.3f)}, {0.17f, 0.12f, 0.0f}, 5, white));
    }
}

MeshData buildRocket(int paint, Mood mood)
{
    const Paint& p = kPaint[static_cast<size_t>(paint)];
    const vec3 cream = toLinear(0xFFF0D0), gold = toLinear(0xFFC22E), dark = toLinear(0x35263F), main = toLinear(p.main);
    MeshData up; // along +Y
    up.append(hullPart(-4.0f, -2.9f, 0.0f, dark));
    up.append(hullPart(-3.0f, 1.75f, 0.0f, main));
    up.append(hullPart(1.65f, 2.0f, 0.1f, gold));
    up.append(hullPart(1.9f, 4.7f, 0.0f, toLinear(p.nose)));
    up.append(hullPart(-1.05f, -0.35f, 0.08f, cream));
    up.append(hullPart(-2.95f, -2.6f, 0.1f, gold));
    up.append(models::lathe({{0.0f, -3.9f}, {0.75f, -3.9f}, {1.3f, -5.0f}, {1.08f, -5.0f}, {0.6f, -4.1f}, {0.0f, -4.1f}}, 14, dark));
    MeshData mesh;
    mesh.append(up, alongZ());
    for (int i = 0; i < 4; ++i)
        mesh.append(fin(toLinear(p.fin)), finPose(45.0f + 90.0f * static_cast<float>(i)));
    for (int i = 0; i < 12; ++i) { // zigzag of studs around the waist
        const float a = glm::two_pi<float>() * static_cast<float>(i) / 12.0f;
        mesh.append(icosphere(1, i % 2 ? gold : main), glm::scale(place({2.05f * std::cos(a), 2.05f * std::sin(a), -0.7f}), vec3(0.19f)));
    }
    if (mood != Mood::Dizzy) { // stars on the flanks
        std::vector<vec2> star;
        for (int i = 0; i < 10; ++i) {
            const float a = glm::radians(90.0f + 36.0f * static_cast<float>(i)), r = i % 2 ? 0.36f : 0.82f;
            star.emplace_back(r * std::cos(a), r * std::sin(a));
        }
        for (const float side : {-1.0f, 1.0f})
            mesh.append(prism(star, 0.2f, cream), place({1.97f * side, 0.0f, 0.75f}, {0.0f, 90.0f * side, 0.0f}));
    } else { // patches
        for (const float side : {-1.0f, 1.0f}) {
            for (const float turn : {-40.0f, 40.0f})
                mesh.append(bevelBox({0.26f, 0.95f, 0.1f}, 0.05f, cream), place({1.98f * side, 0.15f, 0.6f}, {turn, 0.0f, 0.0f}) * place({}, {0.0f, 90.0f, 0.0f}));
        }
    }
    mesh.append(icosphere(2, toLinear(mood == Mood::Dizzy ? 0x8A7A92 : 0xE8303E)), glm::scale(place({0.0f, 0.0f, 4.65f}), vec3(0.42f)));
    addFace(mesh, mood);
    return mesh;
}

const Mesh& rocketMesh(int paint, Mood mood)
{
    static std::array<std::array<Mesh, 3>, kPaints> meshes;
    Mesh& mesh = meshes[static_cast<size_t>(paint)][static_cast<size_t>(mood)];
    if (!mesh)
        mesh = std::make_shared<const MeshData>(buildRocket(paint, mood));
    return mesh;
}
const Mesh& noseMesh(int paint)
{
    static std::array<Mesh, kPaints> meshes;
    Mesh& mesh = meshes[static_cast<size_t>(paint)];
    if (!mesh) {
        MeshData part;
        part.append(hullPart(1.9f, 4.7f, 0.0f, toLinear(kPaint[static_cast<size_t>(paint)].nose)), alongZ());
        addFace(part, Mood::Dizzy);
        mesh = std::make_shared<const MeshData>(std::move(part));
    }
    return mesh;
}
const Mesh& finMesh(int paint)
{
    static std::array<Mesh, kPaints> meshes;
    Mesh& mesh = meshes[static_cast<size_t>(paint)];
    if (!mesh) {
        MeshData part;
        part.append(fin(toLinear(kPaint[static_cast<size_t>(paint)].fin)), place({-2.2f, 3.0f, 0.0f}));
        mesh = std::make_shared<const MeshData>(std::move(part));
    }
    return mesh;
}
// Half of the hull along its length, for those that open.
const Mesh& shellMesh(int paint)
{
    static std::array<Mesh, kPaints> meshes;
    Mesh& mesh = meshes[static_cast<size_t>(paint)];
    if (!mesh) {
        std::vector<vec2> outline;
        for (int i = 0; i <= 10; ++i)
            outline.push_back(1.95f * vec2(std::cos(0.314159f * static_cast<float>(i)), std::sin(0.314159f * static_cast<float>(i))));
        for (int i = 10; i >= 0; --i)
            outline.push_back(1.55f * vec2(std::cos(0.314159f * static_cast<float>(i)), std::sin(0.314159f * static_cast<float>(i))));
        MeshData part = prism(outline, 5.6f, mainColor(paint));
        for (const float z : {-2.2f, 2.2f})
            part.append(prism({{2.05f, -0.1f}, {2.05f, 0.3f}, {1.5f, 1.5f}, {0.0f, 2.1f}, {-1.5f, 1.5f}, {-2.05f, 0.3f}, {-2.05f, -0.1f}, {-1.6f, 0.1f}, {-1.2f, 1.2f}, {0.0f, 1.7f}, {1.2f, 1.2f}, {1.6f, 0.1f}}, 0.5f, toLinear(0xFFC22E)), place({0.0f, 0.0f, z}));
        mesh = std::make_shared<const MeshData>(std::move(part));
    }
    return mesh;
}

Mesh make(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

const Mesh& armourMesh()
{
    static const Mesh mesh = [] {
        const vec3 steel = toLinear(0xB9C6D6), dark = toLinear(0x5B6478);
        MeshData up;
        for (const vec2 band : {vec2(-2.3f, -1.2f), vec2(-0.9f, 0.4f), vec2(0.7f, 1.8f)}) {
            up.append(hullPart(band.x, band.y, 0.34f, steel, 12));
            up.append(hullPart(band.x - 0.12f, band.x + 0.12f, 0.44f, dark, 12));
        }
        MeshData all;
        all.append(up, alongZ());
        for (int row = 0; row < 3; ++row) {
            for (int i = 0; i < 6; ++i) {
                const float a = glm::radians(60.0f * static_cast<float>(i) + 30.0f * static_cast<float>(row));
                const vec3 out(std::cos(a), std::sin(a), 0.0f);
                const vec3 p = 2.15f * out + vec3(0.0f, 0.0f, -1.7f + 1.5f * static_cast<float>(row));
                all.append(tube({p, p + 0.95f * out}, {0.36f, 0.0f}, 6, toLinear(0xFFC22E)));
            }
        }
        return make(all);
    }();
    return mesh;
}

// A flame that points back from the nozzle, 1 unit long before it is stretched.
const Mesh& flameMesh(bool inner)
{
    static const std::array<Mesh, 2> meshes = [] {
        const auto flame = [](float r, const vec3& color) { return make(tube({{0, 0, 0}, {0, 0, -0.18f}, {0, 0, -0.45f}, {0, 0, -1.0f}}, {0.6f * r, r, 0.72f * r, 0.0f}, 9, color)); };
        return std::array<Mesh, 2>{flame(1.0f, {1.5f, 0.35f, 0.03f}), flame(0.6f, {1.9f, 1.4f, 0.35f})};
    }();
    return meshes[inner ? 1 : 0];
}

const Mesh& miniMesh(int paint)
{
    static std::array<Mesh, kPaints> meshes;
    Mesh& mesh = meshes[static_cast<size_t>(paint)];
    if (!mesh) {
        const Paint& p = kPaint[static_cast<size_t>(paint)];
        MeshData up = models::lathe({{0.4f, -1.2f}, {0.72f, -0.9f}, {0.8f, 0.2f}, {0.6f, 0.9f}, {0.0f, 1.5f}}, 12, toLinear(p.nose));
        up.append(models::lathe({{0.86f, -0.45f}, {0.88f, 0.05f}}, 12, toLinear(0xFFF0D0)));
        MeshData all;
        all.append(up, alongZ());
        for (int i = 0; i < 3; ++i)
            all.append(prism({{0.5f, -0.4f}, {0.5f, -1.2f}, {1.4f, -1.7f}, {1.35f, -1.0f}}, 0.24f, toLinear(p.fin)), finPose(90.0f + 120.0f * static_cast<float>(i)));
        for (const float side : {-1.0f, 1.0f}) {
            all.append(ellipsoid({0.27f, 0.34f, 0.2f}, 8, toLinear(0xFFFBEE)), place({0.32f * side, 0.42f, 0.92f}, {-20.0f, 0.0f, 0.0f}));
            all.append(ellipsoid({0.12f, 0.17f, 0.1f}, 6, toLinear(0x1C1024)), place({0.28f * side, 0.43f, 1.1f}));
        }
        mesh = make(all);
    }
    return mesh;
}

const Mesh& penguinMesh()
{
    static const Mesh mesh = [] {
        const vec3 navy = toLinear(0x26304F), cream = toLinear(0xFFF7E6), orange = toLinear(0xFF8A1E), red = toLinear(0xE8303E);
        MeshData m = ellipsoid({1.15f, 1.5f, 1.05f}, 16, navy);
        m.append(ellipsoid({0.88f, 1.2f, 0.4f}, 14, cream), place({0.0f, -0.15f, 0.76f}));
        m.append(ellipsoid({0.92f, 0.85f, 0.86f}, 16, navy), place({0.0f, 1.75f, 0.0f}));
        for (const float side : {-1.0f, 1.0f}) {
            m.append(ellipsoid({0.4f, 0.48f, 0.24f}, 12, cream), place({0.34f * side, 1.82f, 0.68f}, {0.0f, 20.0f * side, 0.0f}));
            m.append(ellipsoid({0.13f, 0.18f, 0.1f}, 8, toLinear(0x1C1024)), place({0.3f * side, 1.86f, 0.91f}));
            m.append(ellipsoid({0.42f, 0.16f, 0.55f}, 8, orange), place({0.45f * side, -1.45f, 0.5f}));
        }
        m.append(tube({{0.0f, 1.55f, 0.7f}, {0.0f, 1.5f, 1.35f}}, {0.26f, 0.0f}, 8, orange));
        std::vector<vec3> scarf;
        for (int i = 0; i <= 12; ++i)
            scarf.emplace_back(0.95f * std::cos(0.5236f * static_cast<float>(i)), 1.0f, 0.88f * std::sin(0.5236f * static_cast<float>(i)));
        m.append(tube(scarf, std::vector<float>(scarf.size(), 0.26f), 7, red));
        m.append(tube({{0.6f, 1.0f, -0.7f}, {1.1f, 0.9f, -1.3f}, {1.2f, 1.2f, -2.1f}}, {0.24f, 0.28f, 0.3f}, 6, red));
        m.append(models::lathe({{0.95f, 2.2f}, {0.9f, 2.45f}, {0.55f, 2.75f}, {0.0f, 2.85f}}, 12, orange)); // cap of a pilot
        return make(m);
    }();
    return mesh;
}
const Mesh& flipperMesh() // points up from the shoulder
{
    static const Mesh mesh = make([] {
        MeshData m;
        m.append(ellipsoid({0.34f, 0.95f, 0.2f}, 10, toLinear(0x26304F)), place({0.0f, 0.8f, 0.0f}));
        return m;
    }());
    return mesh;
}
const Mesh& parachuteMesh()
{
    static const Mesh mesh = [] {
        MeshData m;
        constexpr int kGores = 10;
        for (int g = 0; g < kGores; ++g) {
            const float a = glm::two_pi<float>() * static_cast<float>(g) / kGores, b = glm::two_pi<float>() * static_cast<float>(g + 1) / kGores;
            const vec3 color = toLinear(g % 2 ? 0xFFF0D0 : 0xFF4F9C);
            const std::array<vec2, 5> arch{{{3.4f, 0.0f}, {3.1f, 1.1f}, {2.2f, 2.1f}, {1.1f, 2.6f}, {0.02f, 2.75f}}};
            for (size_t i = 0; i + 1 < arch.size(); ++i) {
                const auto at = [&](const vec2& p, float angle) { return vec3(p.x * std::sin(angle), p.y, p.x * std::cos(angle)); };
                addPolygon(m, {at(arch[i], a), at(arch[i], b), at(arch[i + 1], b), at(arch[i + 1], a)}, color);
                addPolygon(m, {at(arch[i + 1], a), at(arch[i + 1], b), at(arch[i], b), at(arch[i], a)}, 0.7f * color);
            }
            if (g % 2)
                m.append(tube({{3.3f * std::sin(a), 0.05f, 3.3f * std::cos(a)}, {0.0f, -4.4f, 0.0f}}, {0.07f, 0.07f}, 4, toLinear(0x35263F)));
        }
        return make(m);
    }();
    return mesh;
}

// Armour of the big one: a curved plate around +Y, in the measures of a small rocket.
const Mesh& plateMesh()
{
    static const Mesh mesh = [] {
        const vec3 steel = toLinear(0xC4D0DE), dark = toLinear(0x4C5468);
        const auto patch = [](float inner, float outer, float half, float length, const vec3& color) {
            std::vector<vec2> outline;
            for (int i = 0; i <= 8; ++i) {
                const float a = glm::radians(90.0f + half * (static_cast<float>(i) / 4.0f - 1.0f));
                outline.push_back(outer * vec2(std::cos(a), std::sin(a)));
            }
            for (int i = 8; i >= 0; --i) {
                const float a = glm::radians(90.0f + half * (static_cast<float>(i) / 4.0f - 1.0f));
                outline.push_back(inner * vec2(std::cos(a), std::sin(a)));
            }
            return prism(outline, length, color);
        };
        MeshData m = patch(1.98f, 2.2f, 39.0f, 1.62f, dark);
        m.append(patch(2.1f, 2.34f, 33.0f, 1.34f, steel));
        for (const float x : {-24.0f, 24.0f}) {
            for (const float z : {-0.45f, 0.45f}) {
                const float a = glm::radians(x);
                m.append(icosphere(1, toLinear(0xFFC22E)), glm::scale(place({2.34f * std::sin(a), 2.34f * std::cos(a), z}), vec3(0.14f)));
            }
        }
        m.append(tube({{-0.4f, 2.25f, 0.0f}, {-0.36f, 2.72f, 0.0f}, {0.36f, 2.72f, 0.0f}, {0.4f, 2.25f, 0.0f}}, {0.1f, 0.12f, 0.12f, 0.1f}, 7, toLinear(0xE8303E)));
        return make(m);
    }();
    return mesh;
}
const Mesh& lampMesh() // a weak point of the big one
{
    static const Mesh mesh = make(icosphere(2, vec3(1.0f)));
    return mesh;
}

// A firework as it is drawn in a comic: fat rays that shoot out of the middle, get thin and droop. One mesh for
// every moment of its life; radius 1.
constexpr int kBloomSteps = 14;
const Mesh& bloomMesh(int step)
{
    static std::array<Mesh, kBloomSteps> meshes;
    Mesh& mesh = meshes[static_cast<size_t>(step)];
    if (!mesh) {
        const float t = static_cast<float>(step) / (kBloomSteps - 1);
        const float outer = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t), inner = glm::mix(0.02f, 0.93f, t * t * (2.0f - t)) * outer;
        const float thick = 0.055f * std::sqrt(1.0f - t) + 0.006f;
        MeshData m;
        constexpr int kRays = 34;
        for (int i = 0; i < kRays; ++i) {
            const float z = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / kRays, a = 2.39996f * static_cast<float>(i), wide = std::sqrt(1.0f - z * z);
            const vec3 way = (i % 3 == 0 ? 0.72f : 1.0f) * vec3(wide * std::cos(a), z, wide * std::sin(a));
            const auto at = [&](float r) { return r * way - vec3(0.0f, 0.22f * t * t * r * r, 0.0f); };
            const vec3 color = i % 3 == 0 ? vec3(2.2f, 1.7f, 0.9f) : vec3(1.0f); // gold between the coloured ones
            m.append(tube({at(inner), at(glm::mix(inner, outer, 0.45f)), at(glm::mix(inner, outer, 0.85f)), at(outer)}, {0.004f, 0.55f * thick, thick, 0.0f}, 6, color));
        }
        mesh = make(std::move(m));
    }
    return mesh;
}

// ---------------------------------------------------------------- the building

MeshData bar(const vec2& a, const vec2& b, float half, float depth, const vec3& color)
{
    const vec2 d = b - a;
    MeshData m;
    m.append(bevelBox({0.5f * glm::length(d) + half, half, depth}, 0.12f, color), place(vec3(0.5f * (a + b), 0.0f), {0.0f, 0.0f, glm::degrees(std::atan2(d.y, d.x))}));
    return m;
}

// Lettering from strokes on a field of 2 x 3.
MeshData lettering(const char* text, const vec3& color, const vec3& back)
{
    using Strokes = std::vector<vec2>;
    const auto strokes = [](char c) -> std::vector<Strokes> {
        switch (c) {
        case 'R': return {{{0, 0}, {0, 3}, {1.6f, 3}, {2, 2.3f}, {1.6f, 1.5f}, {0, 1.5f}}, {{1.1f, 1.5f}, {2, 0}}};
        case 'O': return {{{0, 0.5f}, {0, 2.5f}, {0.6f, 3}, {1.4f, 3}, {2, 2.5f}, {2, 0.5f}, {1.4f, 0}, {0.6f, 0}, {0, 0.5f}}};
        case 'C': return {{{2, 2.4f}, {1.4f, 3}, {0.6f, 3}, {0, 2.5f}, {0, 0.5f}, {0.6f, 0}, {1.4f, 0}, {2, 0.6f}}};
        case 'K': return {{{0, 0}, {0, 3}}, {{2, 3}, {0.1f, 1.4f}}, {{0.7f, 1.8f}, {2, 0}}};
        case 'E': return {{{2, 3}, {0, 3}, {0, 0}, {2, 0}}, {{0, 1.5f}, {1.5f, 1.5f}}};
        case 'T': return {{{0, 3}, {2, 3}}, {{1, 3}, {1, 0}}};
        default: return {{{2, 2.5f}, {1.5f, 3}, {0.5f, 3}, {0, 2.3f}, {0.5f, 1.6f}, {1.5f, 1.4f}, {2, 0.7f}, {1.5f, 0}, {0.5f, 0}, {0, 0.5f}}};
        }
    };
    MeshData mesh;
    const int count = static_cast<int>(std::string(text).size());
    constexpr float kPitch = 3.05f;
    for (int i = 0; i < count; ++i) {
        const float middle = static_cast<float>(i) - 0.5f * static_cast<float>(count - 1);
        const mat4 at = place({kPitch * middle, -0.075f * middle * middle, 0.0f}, {0.0f, 0.0f, -3.4f * middle}) * place({-1.0f, -1.5f, 0.0f});
        for (const Strokes& line : strokes(text[i])) {
            for (size_t k = 0; k + 1 < line.size(); ++k) {
                mesh.append(glowing(bar(line[k], line[k + 1], 0.3f, 0.45f, color), Glow::Lamp), at);
                mesh.append(bar(line[k], line[k + 1], 0.52f, 0.3f, back), at * place({0.12f, -0.12f, -0.3f}));
            }
        }
    }
    return mesh;
}

vec2 archAt(float t) // the edge of the front, t from 0 at the left foot to 1 at the right one
{
    constexpr float kHalf = 9.6f, kWall = 11.0f, kRise = 10.0f;
    const float side = kWall / (2.0f * kWall + 32.0f);
    if (t < side)
        return {-kHalf, 2.0f + kWall * t / side};
    if (t > 1.0f - side)
        return {kHalf, 2.0f + kWall * (1.0f - t) / side};
    const float a = glm::pi<float>() * (t - side) / (1.0f - 2.0f * side);
    return {-kHalf * std::cos(a), 2.0f + kWall + kRise * std::sin(a)};
}

const Mesh& deckMesh()
{
    static const Mesh mesh = [] {
        const vec3 wood = toLinear(0xC98A4B), plank = toLinear(0x8E5630), red = toLinear(0xE8303E), cream = toLinear(0xFFF0D0), gold = toLinear(0xFFC22E), navy = toLinear(0x2A3A78);
        constexpr float kWide = 1.42f;
        const auto rim = [&](float r, float a) { return vec3(kWide * r * std::sin(a), 0.0f, -8.5f + r * std::cos(a)); };
        MeshData m;
        const mat4 oval = glm::scale(place({0.0f, 0.0f, -8.5f}), vec3(kWide, 1.0f, 1.0f));
        m.append(models::lathe({{12.6f, -1.2f}, {13.4f, -0.4f}, {13.4f, 0.7f}, {0.0f, 0.7f}}, 32, plank), oval);
        m.append(models::lathe({{13.0f, 0.6f}, {13.0f, 2.0f}, {0.0f, 2.0f}}, 32, wood), oval);
        for (int i = -5; i <= 5; ++i) { // gaps between the boards
            const float x = 3.1f * static_cast<float>(i), reach = 12.6f * std::sqrt(std::max(1.0f - (x / 18.4f) * (x / 18.4f), 0.0f));
            m.append(bevelBox({0.12f, 0.06f, reach}, 0.02f, plank), place({x, 2.02f, -8.5f}));
        }
        constexpr int kPanels = 32;
        for (int i = 0; i < kPanels; ++i) {
            const float a = glm::two_pi<float>() * (static_cast<float>(i) + 0.5f) / kPanels;
            const vec3 p = rim(13.3f, a), q = rim(13.3f, a + 0.05f);
            const float turn = glm::degrees(std::atan2(-(q.z - p.z), q.x - p.x));
            m.append(bevelBox({1.62f, 0.62f, 0.22f}, 0.1f, i % 2 ? red : cream), place(p + vec3(0.0f, 1.35f, 0.0f), {0.0f, turn, 0.0f}));
            if (i % 4 == 0)
                m.append(models::lathe({{0.7f, -2.0f}, {1.25f, -1.6f}, {1.25f, 0.3f}, {0.7f, 0.8f}}, 10, navy), place(rim(13.9f, a)));
        }
        // The counter in front, with a trough for the ducks.
        for (int i = 0; i < 14; ++i)
            m.append(bevelBox({0.95f, 1.0f, 0.5f}, 0.08f, i % 2 ? cream : red), place({-12.35f + 1.9f * static_cast<float>(i), 3.0f, 2.2f}));
        m.append(bevelBox({13.7f, 0.2f, 0.85f}, 0.1f, gold), place({0.0f, 4.1f, 2.2f}));
        for (const float x : {-13.9f, 13.9f}) {
            m.append(models::lathe({{0.85f, 2.0f}, {0.85f, 2.5f}, {0.5f, 2.9f}, {0.5f, 5.2f}, {0.8f, 5.6f}, {0.0f, 5.7f}}, 12, navy), place({x, 0.0f, 2.2f}));
            m.append(icosphere(2, gold), glm::scale(place({x, 6.35f, 2.2f}), vec3(0.85f)));
        }
        return make(m);
    }();
    return mesh;
}

const Mesh& frontMesh()
{
    static const Mesh mesh = [] {
        const vec3 red = toLinear(0xD62839), cream = toLinear(0xFFF0D0), gold = toLinear(0xFFC22E), navy = toLinear(0x2A3A78), violet = toLinear(0x6A2FB0);
        MeshData m;
        // Sunbeams from the middle of the drum to the edge of the arch.
        const vec2 middle(kDrum.x, kDrum.y);
        constexpr int kBeams = 22;
        std::vector<vec2> edge;
        for (int i = 0; i <= kBeams; ++i)
            edge.push_back(archAt(1.0f - static_cast<float>(i) / kBeams));
        for (int i = 0; i < kBeams; ++i)
            m.append(prism({middle, edge[static_cast<size_t>(i)], edge[static_cast<size_t>(i) + 1]}, i % 2 ? 0.9f : 1.2f, i % 2 ? cream : red));
        m.append(prism({middle, edge.back(), edge.front()}, 1.0f, navy));
        std::vector<vec3> frame;
        for (int i = 0; i <= 30; ++i)
            frame.emplace_back(archAt(static_cast<float>(i) / 30.0f), 0.0f);
        m.append(tube(frame, std::vector<float>(frame.size(), 0.85f), 9, navy));
        for (vec3& p : frame)
            p = vec3(middle + 1.055f * (vec2(p) - middle), -0.4f);
        m.append(tube(frame, std::vector<float>(frame.size(), 0.7f), 7, gold));
        // Ring of the drum.
        MeshData ring = models::lathe({{6.5f, -0.6f}, {7.5f, -0.6f}, {7.5f, 1.5f}, {6.9f, 1.9f}, {6.5f, 1.5f}, {6.5f, -0.6f}}, 30, gold);
        m.append(ring, place(vec3(middle, 0.6f)) * alongZ());
        for (int i = 0; i < 12; ++i) {
            const float a = glm::radians(30.0f * static_cast<float>(i));
            m.append(icosphere(1, violet), glm::scale(place({7.2f * std::cos(a), middle.y + 7.2f * std::sin(a), 2.35f}), vec3(0.34f)));
        }
        // Towers at both ends with onion tops.
        for (const float side : {-1.0f, 1.0f}) {
            MeshData tower;
            for (int i = 0; i < 6; ++i)
                tower.append(models::lathe({{1.55f, 2.7f * static_cast<float>(i)}, {1.55f, 2.7f * static_cast<float>(i + 1)}}, 12, i % 2 ? cream : violet));
            tower.append(models::lathe({{1.5f, 16.0f}, {2.1f, 16.3f}, {2.1f, 16.9f}, {1.5f, 17.1f}}, 12, gold));
            tower.append(models::lathe({{1.3f, 17.0f}, {2.2f, 18.3f}, {2.1f, 19.3f}, {1.1f, 20.7f}, {0.3f, 21.8f}, {0.0f, 23.0f}}, 14, red));
            m.append(tower, place({11.4f * side, 2.0f, -0.4f}));
        }
        // Stays that carry the rocket on the roof.
        for (const float side : {-1.0f, 1.0f})
            m.append(tube({{2.6f * side, 21.6f, 0.0f}, {1.1f * side, 26.6f, 0.4f}}, {0.4f, 0.3f}, 7, navy));
        return make(m);
    }();
    return mesh;
}

const Mesh& bulbMesh(int odd)
{
    static const std::array<Mesh, 2> meshes = [] {
        std::array<MeshData, 2> m;
        for (int i = 0; i <= 26; ++i)
            m[static_cast<size_t>(i % 2)].append(icosphere(1, vec3(1.0f)), glm::scale(place(vec3(archAt(static_cast<float>(i) / 26.0f), 0.95f)), vec3(0.42f)));
        for (int i = 0; i < 24; ++i)
            m[static_cast<size_t>(i % 2)].append(icosphere(1, vec3(1.0f)), glm::scale(place({-13.2f + 1.148f * static_cast<float>(i), 3.55f, 18.3f}), vec3(0.24f))); // under the edge of the counter
        return std::array<Mesh, 2>{make(m[0]), make(m[1])};
    }();
    return meshes[static_cast<size_t>(odd)];
}

const Mesh& drumMesh() // turns around +Z
{
    static const Mesh mesh = [] {
        const vec3 navy = toLinear(0x2F4CB0), gold = toLinear(0xFFC22E), dark = toLinear(0x1E1428), red = toLinear(0xE8303E);
        MeshData up = models::lathe({{6.3f, -1.4f}, {6.3f, 1.3f}, {5.9f, 1.7f}, {0.0f, 1.7f}}, 30, navy);
        up.append(models::lathe({{1.7f, 1.6f}, {1.5f, 2.6f}, {0.7f, 3.2f}, {0.0f, 3.3f}}, 16, red));
        for (int i = 0; i < 6; ++i) {
            const float a = glm::radians(60.0f * static_cast<float>(i));
            const mat4 at = place({3.95f * std::sin(a), 0.0f, 3.95f * std::cos(a)});
            up.append(models::lathe({{1.35f, 1.6f}, {1.75f, 1.6f}, {1.75f, 2.9f}, {1.35f, 2.9f}, {1.35f, 1.6f}}, 16, gold), at);
            up.append(models::lathe({{1.4f, 1.65f}, {1.4f, 1.8f}}, 16, dark), at);
            const float b = a + glm::radians(30.0f);
            up.append(icosphere(1, gold), glm::scale(place({5.2f * std::sin(b), 1.7f, 5.2f * std::cos(b)}), vec3(0.45f)));
        }
        MeshData m;
        m.append(up, alongZ());
        return make(m);
    }();
    return mesh;
}

const Mesh& signMesh() // origin on the bar that carries the letters
{
    static const Mesh mesh = make(lettering("ROCKETS", toLinear(0xFFD23A), toLinear(0xB01E3C)));
    return mesh;
}

const Mesh& stallMesh(int kind) // 0 = the counter with shelves, 1 = its canopy
{
    static const std::array<Mesh, 2> meshes = [] {
        const vec3 teal = toLinear(0x18A8A0), cream = toLinear(0xFFF0D0), gold = toLinear(0xFFC22E), navy = toLinear(0x2A3A78), pink = toLinear(0xFF4F9C), wood = toLinear(0x8E5630);
        MeshData m;
        for (int i = 0; i < 5; ++i)
            m.append(bevelBox({0.62f, 1.1f, 2.0f}, 0.08f, i % 2 ? cream : teal), place({-2.48f + 1.24f * static_cast<float>(i), 1.1f, 0.0f}));
        m.append(bevelBox({3.5f, 0.2f, 2.4f}, 0.1f, gold), place({0.0f, 2.35f, 0.0f}));
        m.append(bevelBox({3.0f, 2.9f, 0.2f}, 0.08f, navy), place({0.0f, 5.0f, -1.9f}));
        m.append(bevelBox({2.9f, 0.14f, 0.7f}, 0.05f, wood), place({0.0f, 4.9f, -1.3f}));
        for (const float x : {-3.0f, 3.0f}) {
            for (const float z : {-1.8f, 1.9f})
                m.append(tube({{x, 0.0f, z}, {x, 8.6f, z}}, {0.24f, 0.24f}, 7, cream));
        }
        for (int i = 0; i < 6; ++i) { // prizes: balls and little bears
            const vec3 p(-2.1f + 1.7f * static_cast<float>(i % 3), i < 3 ? 3.2f : 5.7f, i < 3 ? 0.6f : -1.2f);
            if (i % 2) {
                m.append(icosphere(2, i == 1 ? pink : gold), glm::scale(place(p), vec3(0.72f)));
            } else {
                m.append(ellipsoid({0.62f, 0.7f, 0.55f}, 10, i == 2 ? teal : toLinear(0xC98A4B)), place(p));
                for (const float side : {-1.0f, 1.0f})
                    m.append(icosphere(1, i == 2 ? teal : toLinear(0xC98A4B)), glm::scale(place(p + vec3(0.45f * side, 0.62f, 0.0f)), vec3(0.26f)));
            }
        }
        MeshData roof;
        constexpr int kStrips = 8;
        for (int i = 0; i < kStrips; ++i) {
            const float x = -3.5f + (static_cast<float>(i) + 0.5f) * 7.0f / kStrips, half = 3.5f / kStrips;
            const vec3 color = i % 2 ? cream : pink;
            // The side view of a strip: a curved roof, extruded across.
            MeshData strip = prism({{-2.4f, 2.0f}, {-2.4f, 1.7f}, {0.4f, 1.1f}, {2.6f, -0.3f}, {3.0f, -0.2f}, {0.6f, 1.55f}}, 2.0f * half, color);
            roof.append(strip, place({x, 0.0f, 0.0f}, {0.0f, -90.0f, 0.0f}));
            roof.append(prism({{-half, 0.0f}, {-half, -0.7f}, {-0.6f * half, -1.15f}, {0.0f, -1.3f}, {0.6f * half, -1.15f}, {half, -0.7f}, {half, 0.0f}}, 0.24f, color), place({x, -0.05f, 2.85f}));
        }
        for (const float x : {-3.0f, 3.0f})
            roof.append(icosphere(1, gold), glm::scale(place({x, 2.4f, -2.2f}), vec3(0.5f)));
        return std::array<Mesh, 2>{make(m), make(roof)};
    }();
    return meshes[static_cast<size_t>(kind)];
}

const Mesh& targetMesh() // a round target on a stick, turns around its foot
{
    static const Mesh mesh = [] {
        const vec3 red = toLinear(0xE8303E), cream = toLinear(0xFFF0D0), navy = toLinear(0x2A3A78);
        MeshData up = models::lathe({{2.7f, -0.3f}, {2.7f, 0.25f}, {2.35f, 0.4f}, {0.0f, 0.4f}}, 24, navy);
        for (int i = 0; i < 4; ++i)
            up.append(models::lathe({{2.3f - 0.58f * static_cast<float>(i), 0.3f}, {2.25f - 0.58f * static_cast<float>(i), 0.5f + 0.09f * static_cast<float>(i)}, {0.0f, 0.52f + 0.09f * static_cast<float>(i)}}, 24, i % 2 ? red : cream));
        MeshData m;
        m.append(up, place({0.0f, 4.6f, 0.0f}) * alongZ());
        m.append(tube({{0.0f, -0.3f, 0.0f}, {0.0f, 2.2f, 0.0f}}, {0.3f, 0.3f}, 7, navy));
        return make(m);
    }();
    return mesh;
}

const Mesh& duckMesh() // swims towards +X
{
    static const Mesh mesh = [] {
        const vec3 yellow = toLinear(0xFFCB2E), orange = toLinear(0xFF7A1E), black = toLinear(0x1C1024);
        MeshData m = ellipsoid({1.15f, 0.72f, 0.5f}, 14, yellow);
        m.append(tube({{-0.7f, 0.2f, 0.0f}, {-1.55f, 0.75f, 0.0f}}, {0.42f, 0.0f}, 7, yellow));
        m.append(icosphere(2, yellow), glm::scale(place({0.72f, 0.95f, 0.0f}), vec3(0.58f)));
        m.append(ellipsoid({0.42f, 0.16f, 0.3f}, 8, orange), place({1.35f, 0.88f, 0.0f}));
        m.append(ellipsoid({0.62f, 0.38f, 0.16f}, 8, orange), place({-0.1f, 0.05f, 0.46f}, {0.0f, 0.0f, 12.0f}));
        m.append(icosphere(1, black), glm::scale(place({0.92f, 1.1f, 0.5f}), vec3(0.13f)));
        return make(m);
    }();
    return mesh;
}

// ---------------------------------------------------------------- frames

mat4 frameOf(const vec3& position, const vec3& forward, float roll, float scale)
{
    const vec3 z = glm::normalize(forward);
    const vec3 x = glm::normalize(glm::cross(std::abs(z.y) > 0.985f ? vec3(0, 0, -1) : vec3(0, 1, 0), z));
    const mat4 m(glm::vec4(x, 0.0f), glm::vec4(glm::cross(z, x), 0.0f), glm::vec4(z, 0.0f), glm::vec4(position, 1.0f));
    return glm::scale(glm::rotate(m, roll, vec3(0, 0, 1)), vec3(scale));
}
// From one direction to another along the shortest arc; right about it turns level.
vec3 turned(const vec3& from, const vec3& to, float t)
{
    vec3 axis = glm::cross(from, to);
    if (glm::length(axis) < 0.05f)
        axis = glm::dot(from, to) > 0.0f ? vec3(0.0f) : vec3(0.0f, 1.0f, 0.0f);
    if (glm::length(axis) < 1e-4f)
        return to;
    const float angle = std::acos(glm::clamp(glm::dot(from, to), -1.0f, 1.0f));
    return glm::normalize(glm::mat3(glm::rotate(mat4(1.0f), glm::clamp(t, 0.0f, 1.0f) * angle, glm::normalize(axis))) * from);
}
// Towards the player, turned away by some angles.
vec3 facing(const vec3& from, float yaw, float pitch)
{
    const vec3 d = glm::normalize(kEye - from);
    const float a = std::atan2(d.x, d.z) + yaw, b = std::asin(d.y) + pitch;
    return {std::cos(b) * std::sin(a), std::sin(b), std::cos(b) * std::cos(a)};
}

struct Rocket {
    enum class Kind { Painted, Armoured, Split, Passenger, Dud, Captain };
    enum class State { Waiting, Fly, Held, Strike, Flung, Gone };
    Kind kind = Kind::Painted;
    State state = State::Waiting;
    int paint = 0;
    float delay = 0.0f;
    float age = 0.0f;     // in this state, in the time of the world
    float human = 0.0f;   // the same in the time of the player
    vec3 from{0.0f}, over{0.0f}, hold{0.0f};
    float yaw = 0.0f, pitch = 0.0f;
    float curl = 2.4f;
    float near = 0.0f;    // how much of the way to the player is gone since then
    float scale = 1.0f;
    vec3 position{0.0f}, forward{0.0f, 0.0f, 1.0f}, velocity{0.0f};
    float roll = 0.0f;
    float shudder = 0.0f; // after a hit
    int hits = 0;
    // Closing ring
    float ring = 0.0f;    // since it began; below 0 it waits
    int tries = 0;
    // Dragged
    vec2 pull{0.0f};
    bool grabbed = false;
    bool homing = false;
    vec3 goal{0.0f};
    vec3 axis{1.0f, 0.0f, 0.0f}; // it tumbles around this one
    vec3 push{0.0f};      // of a blow
    float doomed = -1.0f; // seconds until its explosion hides it
    vec2 beside{0.0f};    // where a strike goes, seen from the eye; 0 = straight at the player
    int ribbon = -1;
    float puff = 0.0f;

    bool alive() const { return state != State::Gone; }
    mat4 frame() const { return frameOf(position, forward, roll, scale); }
};

struct Ribbon { // smoke behind something that flies
    std::vector<vec3> points;
    std::vector<float> ages;
    float width = 1.0f;
    bool live = true;
};
struct Piece { // of something that burst
    Mesh mesh;
    vec3 position, velocity, axis;
    float angle, spin, scale, age;
    vec3 middle{0.0f}; // of the mesh, around which it turns
    glm::mat3 pose{1.0f};
    int bounces = 0;
};
struct Floater { vec3 position; float side, scale, age; }; // the penguin on its parachute
struct Spot { int rocket; float along; bool hit; };
struct Mini { vec3 goal, position; bool gone; int paint; vec3 aim{0.0f}; };
struct Bloom { vec3 position; float radius; int paint; float age; };
struct Timed { // explosions of a chain
    float at;
    vec3 where;
    int what; // 0 = a rocket, 1 = with a firework, 2 = big, 3 = a small one without pieces
    int paint;
    mat4 frame{0.0f}; // of the rocket that breaks there, if any
};

// What a difficulty changes.
struct Tuning {
    float time;    // for a salvo, of what a calm player needs
    float hop;     // the same for the spark that jumps
    float show;    // seconds that the numbers to remember are seen
    float ring;    // until the closing ring meets the fixed one
    float good, perfect; // how far off a click may be
    int tries;     // rings of an armoured rocket
    float sweep;   // seconds for the small ones
    float dud, plates, points;
    float push, drain; // of the hammering
    int last;      // rings at the end
    float read;    // seconds in which nothing happens but a new rule is explained
};
constexpr Tuning kEasy{1.6f, 2.0f, 3.6f, 2.0f, 0.42f, 0.13f, 3, 7.0f, 7.0f, 11.0f, 10.0f, 0.12f, 0.07f, 4, 5.0f};
constexpr Tuning kNormal{0.63f, 0.67f, 1.9f, 1.3f, 0.21f, 0.075f, 2, 3.0f, 3.0f, 4.3f, 4.0f, 0.072f, 0.23f, 3, 4.5f};
constexpr Tuning kHard{0.52f, 0.54f, 1.4f, 1.1f, 0.152f, 0.06f, 2, 2.4f, 2.4f, 3.0f, 2.8f, 0.062f, 0.30f, 2, 4.0f};
constexpr Tuning kHell{0.48f, 0.5f, 1.0f, 0.96f, 0.14f, 0.052f, 2, 2.2f, 2.1f, 2.6f, 2.5f, 0.061f, 0.32f, 2, 3.5f};

// Every new rule is explained before it counts, and on Easy and Normal the first mistake with it costs nothing.
enum class Rule { Order, Hop, Memory, Armour, Sweep, Friend, Flick, Rip, Stroke, Hammer };
constexpr int kRules = 10;
struct Lesson {
    const char* head = nullptr;
    const char* line = nullptr;
};
constexpr Lesson kOrderLesson{"HIT THE NUMBERS!", "[MOUSE] click 1, then 2, then 3"};
constexpr Lesson kHopLesson{"CATCH THE SPARK!", "[MOUSE] click the red !  It jumps to the next rocket"};
constexpr Lesson kMemoryLesson{"REMEMBER THE NUMBERS!", "They hide soon.  Then [MOUSE] click 1, 2, 3, 4"};
constexpr Lesson kWheelLesson{"NOW THEY MOVE!", "[MOUSE] click 1 to 5 in order"};
constexpr Lesson kArmourLesson{"IT WEARS ARMOUR!", "[MOUSE] click it when the rings meet"};
constexpr Lesson kSweepLesson{"LITTLE ROCKETS!", "[DRAG] hold the button and sweep through all of them"};
constexpr Lesson kFriendLesson{"A FRIEND ON BOARD!", "Never click the penguin!  [MOUSE] only the one with the rings"};
constexpr Lesson kFlickLesson{"THIS ONE IS A DUD!", "[DRAG] pull it along the green arrow, onto the target"};
constexpr Lesson kTwoLesson{"TWO AT ONCE!", "[MOUSE] one after the other, when its rings meet"};
constexpr Lesson kAroundLesson{"DO NOT TOUCH THE PENGUIN!", "[DRAG] sweep around it, through all the little ones"};
constexpr Lesson kCaptainLesson{"THE CAPTAIN!", "[DRAG] pull the smoking rocket towards him"};
constexpr Lesson kRipLesson{"RIP OFF ITS ARMOUR!", "[DRAG] pull each plate along its arrow"};
constexpr Lesson kStrokeLesson{"JOIN 1 TO 6!", "[DRAG] hold the button and draw through the numbers"};
constexpr Lesson kHammerLesson{"IT PUSHES! PUSH BACK!", "[MOUSE] click its nose as fast as you can"};
constexpr Lesson kFinishLesson{"NOW FINISH IT!", "[MOUSE] one click, when the rings meet"};

// What pieces bounce off: the front with its drum, the stalls and the counter.
const std::array<Solid, 4>& scenery()
{
    static const std::array<Solid, 4> solids{{{place({0.0f, 12.0f, -14.6f}), {13.4f, 10.0f, 3.2f}}, {place({-15.4f, 6.5f, -7.6f}), {3.6f, 4.6f, 2.8f}},
                                             {place({15.4f, 6.5f, -7.6f}), {3.6f, 4.6f, 2.8f}}, {place({0.0f, 3.1f, 2.2f}), {13.7f, 1.2f, 0.9f}}}};
    return solids;
}
bool overDeck(const vec3& p) { return glm::length(vec2(p.x / 1.42f, p.z + 8.5f)) < 13.3f; }

// Places of the building that move: the canopy of a stall and the target on its roof.
mat4 stallPose(int i) { return place({i == 0 ? -15.4f : 15.4f, 2.0f, -7.6f}, {0.0f, i == 0 ? 16.0f : -16.0f, 0.0f}) * glm::scale(mat4(1.0f), vec3(0.86f)); }
mat4 canopyPose(int i, float life, float t)
{
    const float ruin = 1.0f - smooth(life), sag = i == 1 ? ruin : 0.25f * ruin, side = i == 0 ? -1.0f : 1.0f;
    return stallPose(i) * place({0.0f, 8.6f - 1.4f * sag, 0.0f}, {9.0f * sag, 0.0f, -15.0f * sag + 0.8f * life * std::sin(1.5f * t + side)});
}
mat4 targetPose(int i, float life, float t, float hit)
{
    const float side = i == 0 ? -1.0f : 1.0f, ruin = 1.0f - smooth(life);
    const vec3 foot(canopyPose(i, life, t) * glm::vec4(0.0f, 1.9f, -2.1f, 1.0f));
    const float swing = 9.0f * life * std::sin(2.2f * t + 2.0f * side) + 34.0f * ruin * side;
    return place(foot, {-38.0f * std::sin(9.0f * hit) * hit, 0.0f, 0.0f}) * place({}, {0.0f, 1440.0f * hit * hit * hit, swing * (1.0f - hit)}) * glm::scale(mat4(1.0f), vec3(0.9f));
}
float swellAt(float time) { return 0.12f * std::sin(0.8f * time); }

// ---------------------------------------------------------------- the ride

class Rockets final : public Attraction {
public:
    RideId id() const override { return RideId::Rockets; }
    const char* name() const override { return "ROCKET RANGE"; }
    const char* verb() const override { return "SLOW DOWN, BURST THEM"; }
    ImU32 color() const override { return hud::kRed; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"CHAIN SALVO", "[MOUSE] hit the weak points in order: 1, 2, 3"},
                 {"WHAT'S INSIDE?", "Every rocket has a trick: read it, then [MOUSE] click or [DRAG] drag"},
                 {"THE BIG ONE", "[DRAG] pull off its armour, then [MOUSE] click its nose"}}};
    }

    void begin(Stage& stage, int round) override;
    void update(Stage& stage, const Input& input, float dt) override;
    bool over() const override { return m_over; }
    float quality() const override { return m_of > 0.0f ? glm::clamp(m_got / m_of, 0.0f, 1.0f) : 0.0f; }
    void end(Stage&) override
    {
        m_life = m_over && m_round == 2 ? 1.0f : 0.0f; // what has been repaired stays so
        m_active = m_bigAway = false;
        clearActors();
    }
    Shot shot(const Stage& stage) const override
    {
        const Shot s = localShot();
        return {stage.at(s.eye), stage.at(s.target), s.fov, s.roll, false, s.follow};
    }
    void addBuilding(World& world, const Stage& stage, float restored) const override;
    void addActors(World& world, const Stage& stage) const override;
    void drawHud(const hud::Canvas& c, const Stage& stage) const override;
    bool hidesPointer() const override { return true; }
    Input autoplay(const Stage& stage, const PassView& view) override;

private:
    enum class Phase { Launch, Window, Chain, Strike, Rest };                                                 // round 1
    enum class Big { TakeOff, Orbit, Plates, Points, Nose, Ring, Ram, Stagger, Shoved, Spiral, Fireworks }; // round 3
    static constexpr int kSalvos = 5;
    static constexpr int kHop = 2, kMemory = 3, kWheel = 4; // the salvos with rules of their own
    static constexpr int kHops = 7;
    static constexpr int kActs = 7;
    static constexpr float kPraise = 3.2f; // seconds that a note without a lesson stays at least
    struct BigNote {
        Lesson what;
        float age = 0.0f; // in the time of the player
        bool lesson = false;
    };

    void clearActors()
    {
        m_rockets.clear();
        m_spots.clear();
        m_minis.clear();
        m_ribbons.clear();
        m_pieces.clear();
        m_chain.clear();
        m_blooms.clear();
        m_floaters.clear();
        m_runaways.clear();
        m_stroke.clear();
        m_hint = nullptr;
        m_fuse = -1.0f;
        m_note = m_nextNote = {};
    }

    // The big words of a new rule. Nothing runs out while they are read, but whoever knows it may begin at once.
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

    Shot localShot() const;
    // Where a point is as seen from the pointer, in canvas units. The ray of the pointer already holds the smoothing of the camera.
    vec2 fromPointer(const vec3& point) const;
    float distanceTo(const vec3& point) const { return glm::length(fromPointer(point)); }
    float strokeTo(const vec3& point) const; // from the way of the pointer in this step
    float unitsPerCanvas(const vec3& point) const;
    // Canvas units between the pointer, or its way in this step, and the picture of a hull. Below 0 it lies on it.
    float hullGap(const vec3& position, const vec3& forward, float scale, bool stroke = false, float from = -4.4f) const;
    vec3 underPointer(const vec3& position, const vec3& forward, float scale, float from = -4.4f) const; // the place of the hull that was clicked
    bool onFriend(const Rocket& r, bool stroke) const;
    static vec3 seatOf(const Rocket& r) { return r.position + r.scale * (3.45f * vec3(glm::normalize(r.frame()[1])) - 0.7f * r.forward); }
    vec3 eyeNow() const { return localShot().eye; }
    float swift() const { return 0.62f + 0.38f * glm::clamp(m_fuse / 0.45f, 0.0f, 1.0f); } // what being quick is worth
    void crawl(Stage& stage, float scale) // for one step
    {
        stage.fx.slowMotion(scale, 0.045f);
        m_scaleNext = scale;
    }

    int launch(Rocket::Kind kind, int paint, const vec3& hold, float yaw, float pitch, float delay);
    // Where a rocket is on its way from the drum to its place, t from 0 to 1, and where it looks.
    static std::pair<vec3, vec3> flight(const Rocket& r, float t);
    float clearance(const Rocket& r, float enough) const; // how far that way stays from the other rockets and the building
    void updateRockets(Stage& stage, float dt);
    void burst(Stage& stage, const Rocket& r, float size);
    void burstAt(Stage& stage, const vec3& p, int paint, float size, const mat4& frame, bool pieces = true);
    void scatter(const vec3& p, int paint, float size, Rng& rng, const mat4& frame);
    void strike(Stage& stage, Rocket& r, const vec2& beside = vec2(0.0f), float wait = 0.0f);
    void updateStrike(Stage& stage, Rocket& r, float dt);
    void updateFlung(Stage& stage, Rocket& r, float dt);
    void updateEffects(Stage& stage, float dt);
    int addRibbon(float width);
    void result(float got, float of)
    {
        m_got += glm::clamp(got, 0.0f, of);
        m_of += of;
    }

    void startSalvo(Stage& stage);
    void updateSalvo(Stage& stage, const Input& input, float dt);
    float hopLimit() const { return m_tune.hop * (m_next == 0 ? 2.1f : 1.45f - 0.04f * static_cast<float>(m_next)); }
    void chainAll(Stage& stage, const vec3& from);
    vec3 spotAt(const Spot& s) const;

    void startAct(Stage& stage);
    void updateActs(Stage& stage, const Input& input, float dt);
    void updateRing(Stage& stage, Rocket& r, bool& pressed);
    void openSplit(Stage& stage, Rocket& r);
    void updateMinis(Stage& stage, const Input& input);
    void updateDud(Stage& stage, Rocket& r, const Input& input, bool& pressed);
    void hurtPassenger(Stage& stage, Rocket& r);
    void release(const Rocket& r, bool rocketToo); // the penguin gets out

    void go(Big state)
    {
        m_big = state;
        m_bigAge = m_bigHuman = 0.0f;
        m_wasPosition = m_giant;
        m_wasForward = m_giantForward;
        m_giantRoll = std::remainder(m_giantRoll, glm::two_pi<float>());
        m_wasRoll = m_giantRoll;
        if (state == Big::Orbit) {
            m_orbitFrom = m_orbit;
            m_orbitTo = m_after == Big::Plates ? 5.53f : m_after == Big::Points ? -5.53f : 4.83f;
        }
    }
    static vec3 orbitAt(float a) { return {33.0f * std::sin(a), 21.5f - 4.0f * std::cos(a), -14.0f + 21.0f * std::cos(a)}; } // around the building
    static vec3 orbitWay(float a, float way) { return glm::normalize(orbitAt(a + 0.05f * way) - orbitAt(a - 0.05f * way)); }
    float orbitStart() const { return m_after == Big::Points ? 1.2f : -1.2f; }
    mat4 giantFrame() const { return frameOf(m_giant, m_giantForward, m_giantRoll, m_giantScale); }
    mat4 platePose(int i) const;
    void dropPlate(int i, const vec3& velocity);
    void updateBig(Stage& stage, const Input& input, float dt);
    void poseGiant(const vec3& position, const vec3& forward, float t, const vec3& around = vec3(0.0f)); // makes a bow on its way
    mat4 giantToPlayer() const; // z along the rocket, y towards the player
    vec3 onGiant(float along, float height) const; // on the side that the player sees; height from -1 to 1
    vec3 plateAt(int i) const { return onGiant(kPlateAlong[static_cast<size_t>(i)], 0.05f); }
    vec3 pointAt(int i) const { return onGiant(kPoints[static_cast<size_t>(i)].x * m_pointFlip, kPoints[static_cast<size_t>(i)].y); }

    static constexpr std::array<float, 3> kPlateAlong{{-1.95f, -0.05f, 1.75f}};
    static constexpr std::array<vec2, 3> kPlateWay{{{-0.45f, -0.89f}, {0.0f, 1.0f}, {0.75f, -0.66f}}}; // on the canvas, y down
    static constexpr std::array<vec2, 6> kPoints{{{-2.7f, -0.35f}, {-1.6f, 0.72f}, {-0.6f, -0.72f}, {0.4f, 0.72f}, {1.4f, -0.68f}, {2.5f, 0.3f}}};

    int m_round = 0;
    bool m_over = false;
    bool m_active = false;
    bool m_bigAway = false;
    Tuning m_tune = kNormal;
    float m_life = 0.0f;        // how much of the building works
    float m_got = 0.0f, m_of = 0.0f;
    float m_age = 0.0f;         // of the round, in the time of the world
    float m_human = 0.0f;       // the same of the player
    float m_step = 0.0f;        // this step in the time of the player
    float m_scaleNow = 1.0f, m_scaleNext = 1.0f;
    float m_drumTurn = 0.0f, m_drumSpeed = 0.0f;
    float m_targetHit = 0.0f;   // the sign that was hit by a dud turns over
    const char* m_hint = nullptr;
    BigNote m_note, m_nextNote;
    std::array<bool, kRules> m_forgiven{};
    float m_warnedAt = -9.0f;   // m_human when the penguin was hit without harm
    float m_struckAt = -9.0f;   // m_human when a rocket last came at the player
    float m_fuse = -1.0f;       // what is left of the time, 0..1; below 0 there is no limit

    Ray m_aim;
    vec2 m_pointer{640.0f, 360.0f}, m_pointerBefore{640.0f, 360.0f};
    bool m_held = false, m_heldBefore = false;
    float m_clickFlash = 0.0f;
    std::vector<vec2> m_stroke;

    std::vector<Rocket> m_rockets;
    std::vector<Ribbon> m_ribbons;
    std::vector<Piece> m_pieces;
    std::vector<Timed> m_chain;
    std::vector<Bloom> m_blooms;
    std::vector<Spot> m_spots;
    std::vector<Floater> m_floaters;
    std::vector<Rocket> m_runaways; // go on without their passenger

    Phase m_phase = Phase::Launch;
    int m_salvo = 0;
    int m_next = 0;
    int m_wrong = 0;
    float m_phaseAge = 0.0f, m_phaseHuman = 0.0f;
    float m_peek = 0.0f;        // the numbers to remember are shown once more
    float m_hopHuman = 0.0f;    // since the spark left for its present place
    int m_late = 0;             // sparks that got away
    vec3 m_hopFrom{0.0f};
    vec3 m_last{0.0f};

    int m_act = 0;
    float m_pause = 0.0f;
    std::vector<Mini> m_minis;
    float m_miniHuman = 0.0f;
    float m_dive = -1.0f;       // since those that are left came down on the player
    int m_duds = 0;             // thrown at the captain
    int m_strokes = 0;
    bool m_sweeping = false;
    int m_sweepPassenger = -1;

    Big m_big = Big::TakeOff;
    float m_bigAge = 0.0f, m_bigHuman = 0.0f;
    Big m_after = Big::Plates;
    vec3 m_giant{0.0f}, m_giantForward{0.0f, 1.0f, 0.0f}, m_wasPosition{0.0f}, m_wasForward{0.0f, 1.0f, 0.0f};
    float m_giantScale = kMascotScale;
    float m_giantRoll = 0.0f;
    float m_giantShudder = 0.0f;
    float m_wasRoll = 0.0f;
    float m_orbit = 0.0f, m_orbitFrom = 0.0f, m_orbitTo = 0.0f;
    int m_giantRibbon = -1;
    std::array<bool, 3> m_plateGone{};
    int m_plate = -1;
    bool m_rammed = false;
    vec2 m_platePull{0.0f}, m_grabAt{0.0f};
    int m_point = 0;
    float m_pointFlip = 1.0f;
    int m_resets = 0;
    std::array<int, 3> m_fails{};
    float m_push = 0.4f;
    vec3 m_leaned{0.0f};        // follows the pushing with some weight
    float m_ring = 0.0f;
    int m_ringTries = 0;
    int m_fired = 0;
    int m_own = 0;              // fireworks of the player

    // The player of the tests and films
    vec2 m_hand{640.0f, 400.0f};
    float m_handClock = 0.0f, m_handPause = 0.0f;
    bool m_handHeld = false;
    float m_handFor = 0.0f; // it has dragged nothing
    vec2 m_handFrom{0.0f}; // where a drag began
};

// ---------------------------------------------------------------- shared

Shot Rockets::localShot() const
{
    Shot s;
    s.eye = kEye;
    s.target = kLook;
    s.fov = kFov;
    if (!m_active)
        return s;
    s.eye.x = 0.7f * std::sin(0.35f * m_human);
    s.follow = 5.0f;
    if (m_round < 2) {
        if (m_scaleNow < 0.5f)
            s.fov = 0.9f;
        return s;
    }
    switch (m_big) {
    case Big::TakeOff:
        s.target = glm::mix(kLook, m_giant, 0.55f);
        break;
    case Big::Ram:
    case Big::Nose:
    case Big::Ring:
        s.target = {0.0f, 17.5f, -1.0f};
        s.fov = 1.05f;
        break;
    case Big::Orbit:
    case Big::Shoved:
        s.target = glm::mix(kLook, m_giant, 0.5f);
        s.fov = 1.08f;
        s.roll = 0.05f * std::sin(m_orbit);
        break;
    case Big::Spiral:
        s.eye = {0.0f, 9.0f, 23.5f};
        s.target = {0.35f * m_giant.x, m_giant.y - 3.0f, m_giant.z};
        s.fov = 1.12f;
        break;
    case Big::Fireworks:
        s.eye = {0.0f, 9.0f, 23.5f};
        s.target = {0.0f, 36.0f, -9.0f};
        s.fov = 1.2f;
        s.follow = 3.0f;
        break;
    default:
        s.target = {0.0f, 12.6f, -4.0f};
        s.fov = 0.95f;
    }
    return s;
}

vec2 Rockets::fromPointer(const vec3& point) const
{
    const Shot s = localShot();
    const vec3 forward = glm::normalize(s.target - s.eye), right = glm::normalize(glm::cross(forward, vec3(0, 1, 0))), up = glm::cross(right, forward);
    const float size = 360.0f / std::tan(0.5f * s.fov);
    const auto canvas = [&](const vec3& d) {
        const float depth = glm::dot(d, forward);
        return depth < 0.1f ? vec2(1e4f) : size * vec2(glm::dot(d, right), -glm::dot(d, up)) / depth;
    };
    return canvas(point - m_aim.origin) - canvas(m_aim.direction);
}

float Rockets::strokeTo(const vec3& point) const
{
    const vec2 now = fromPointer(point), way = m_pointer - m_pointerBefore; // before this step it was at now + way
    const float square = glm::dot(way, way);
    const float t = square > 0.01f ? glm::clamp(-glm::dot(now, way) / square, 0.0f, 1.0f) : 0.0f;
    return glm::length(now + t * way);
}

float Rockets::unitsPerCanvas(const vec3& point) const
{
    return glm::distance(point, kEye) * std::tan(0.5f * kFov) / 360.0f;
}

float Rockets::hullGap(const vec3& position, const vec3& forward, float scale, bool stroke, float from) const
{
    float gap = 1e9f;
    for (float z = from; z < 4.6f; z += 0.4f) {
        const vec3 p = position + scale * z * forward;
        gap = std::min(gap, (stroke ? strokeTo(p) : distanceTo(p)) - hullAt(z) * scale / unitsPerCanvas(p));
    }
    return gap;
}

vec3 Rockets::underPointer(const vec3& position, const vec3& forward, float scale, float from) const
{
    const vec3 way = glm::normalize(m_aim.direction);
    vec3 best = position;
    float nearest = 1e9f;
    for (float z = from; z < 4.6f; z += 0.2f) {
        const vec3 p = position + scale * z * forward, off = m_aim.origin + std::max(glm::dot(p - m_aim.origin, way), 0.0f) * way - p;
        const float r = hullAt(z) * scale, d = glm::length(off);
        if (d - r < nearest) {
            nearest = d - r;
            best = p + off * std::min(r / std::max(d, 1e-3f), 1.0f) - way * std::sqrt(std::max(r * r - d * d, 0.0f));
        }
    }
    return best;
}

// A little less than one sees of the rocket and of the penguin on it.
bool Rockets::onFriend(const Rocket& r, bool stroke) const
{
    const vec3 seat = seatOf(r) + vec3(0.0f, 0.8f * r.scale, 0.0f);
    return hullGap(r.position, r.forward, r.scale, stroke) < -8.0f || (stroke ? strokeTo(seat) : distanceTo(seat)) < 1.3f * r.scale / unitsPerCanvas(seat);
}

void Rockets::begin(Stage& stage, int round)
{
    m_tune = stage.pick(kEasy, kNormal, kHard, kHell);
    if (round == 0) {
        m_got = m_of = 0.0f;
        m_drumTurn = 0.0f;
    }
    clearActors();
    m_forgiven = {};
    m_struckAt = m_warnedAt = -9.0f;
    m_peek = 0.0f;
    m_round = round;
    m_active = true;
    m_over = false;
    m_bigAway = false;
    m_life = 0.35f + 0.3f * static_cast<float>(round);
    m_age = m_human = 0.0f;
    m_scaleNow = m_scaleNext = 1.0f;
    m_held = false;
    m_handClock = m_handPause = 0.0f;
    m_handHeld = false;
    m_salvo = m_act = 0;
    m_sweepPassenger = -1;
    m_dive = -1.0f;
    m_targetHit = 0.0f;
    if (round == 0) {
        startSalvo(stage);
    } else if (round == 1) {
        startAct(stage);
    } else {
        m_plateGone = {};
        m_rammed = false;
        m_plate = -1;
        m_point = m_resets = m_ringTries = m_fired = m_own = 0;
        m_fails = {};
        m_after = Big::Plates;
        m_giant = kMascot;
        m_giantForward = glm::normalize(vec3(0.75f, 0.55f, 0.35f));
        m_giantScale = kMascotScale;
        m_orbit = 0.0f;
        m_giantRoll = m_wasRoll = m_giantShudder = 0.0f;
        m_giantRibbon = -1;
        go(Big::TakeOff);
    }
}

void Rockets::update(Stage& stage, const Input& input, float dt)
{
    m_scaleNow = std::exchange(m_scaleNext, 1.0f);
    m_step = std::min(dt / m_scaleNow, 0.05f);
    m_age += dt;
    m_human += m_step;
    const mat4 toLocal = glm::inverse(stage.pad);
    m_aim = {vec3(toLocal * glm::vec4(input.aim.origin, 1.0f)), glm::mat3(toLocal) * input.aim.direction};
    m_pointerBefore = m_pointer;
    m_pointer = input.pointer;
    m_heldBefore = std::exchange(m_held, input.held);
    if (m_note.what.head)
        m_note.age += m_step;
    if (m_nextNote.what.head && m_note.age >= kPraise)
        m_note = std::exchange(m_nextNote, {});
    else if (m_note.age > (m_note.lesson ? m_tune.read + 0.5f : kPraise))
        m_note = {};
    m_clickFlash = input.pressed ? 1.0f : std::max(m_clickFlash - 6.0f * m_step, 0.0f);
    if (m_held)
        m_stroke.push_back(m_pointer);
    if (m_stroke.size() > (m_held ? 16u : 0u))
        m_stroke.erase(m_stroke.begin(), m_stroke.begin() + (m_held ? 1 : static_cast<int>(std::min<size_t>(m_stroke.size(), 2))));
    m_hint = nullptr;
    m_fuse = -1.0f;

    m_drumSpeed += ((m_life > 0.3f ? 0.35f : 0.0f) - m_drumSpeed) * std::min(1.6f * dt, 1.0f);
    m_drumTurn += m_drumSpeed * dt;
    m_targetHit = std::max(m_targetHit - 0.5f * dt, 0.0f);
    if (m_round == 0)
        updateSalvo(stage, input, dt);
    else if (m_round == 1)
        updateActs(stage, input, dt);
    else
        updateBig(stage, input, dt);
    updateRockets(stage, dt);
    updateEffects(stage, dt);
}

int Rockets::addRibbon(float width)
{
    m_ribbons.push_back({});
    m_ribbons.back().width = width;
    return static_cast<int>(m_ribbons.size()) - 1;
}

int Rockets::launch(Rocket::Kind kind, int paint, const vec3& hold, float yaw, float pitch, float delay)
{
    Rocket r;
    r.kind = kind;
    r.paint = paint;
    r.hold = hold;
    r.yaw = yaw;
    r.pitch = pitch;
    r.delay = delay;
    const float a = m_drumTurn + 1.0472f * static_cast<float>(m_rockets.size());
    r.from = kDrum + vec3(3.95f * std::sin(a), 3.95f * std::cos(a), 2.0f);
    float most = -1.0f;
    Rocket best = r;
    for (int i = 0; i < 252 && most < 5.2f; ++i) { // the first way on which nothing is in its way, or else the best one
        constexpr std::array<float, 3> kWide{{9.0f, 17.0f, 3.0f}}, kNear{{2.0f, 9.0f, 15.0f}};
        const float side = (hold.x >= 0.0f) == (i % 2 == 0) ? 1.0f : -1.0f;
        r.over = {hold.x * 2.6f + side * kWide[static_cast<size_t>(i / 2 % 3)], 27.0f + 3.0f * static_cast<float>(m_rockets.size() % 3), kNear[static_cast<size_t>(i / 6 % 3)]};
        r.curl = i / 18 % 2 ? 0.0f : kind == Rocket::Kind::Dud ? 1.2f : 2.4f;
        r.delay = delay + 0.13f * static_cast<float>(i / 36);
        const float clear = clearance(r, most);
        if (clear > most + 0.05f) {
            most = clear;
            best = r;
        }
    }
    r = best;
    r.position = r.from;
    m_rockets.push_back(r);
    return static_cast<int>(m_rockets.size()) - 1;
}

std::pair<vec3, vec3> Rockets::flight(const Rocket& r, float t)
{
    // Out of the drum, up and around, and from above to its place, with a curl.
    const auto path = [&](float s) {
        const float u = 1.0f - s;
        const vec3 a = r.from, b = r.from + vec3(0.35f * r.over.x, 0.0f, 16.0f), c = r.over, d = r.hold;
        const vec3 p = u * u * u * a + 3.0f * u * u * s * b + 3.0f * u * s * s * c + s * s * s * d;
        const float curl = r.curl * std::sin(glm::pi<float>() * s), turn = 11.0f * s + r.hold.x;
        return p + curl * vec3(std::cos(turn), std::sin(turn), 0.0f);
    };
    const vec3 way = path(std::min(t + 0.02f, 1.02f)) - path(t - 0.02f);
    return {path(t), glm::normalize(glm::mix(glm::normalize(way), facing(r.hold, r.yaw, r.pitch), smooth((t - 0.6f) / 0.4f)) + vec3(0.0f, 0.0f, 0.001f))};
}

float Rockets::clearance(const Rocket& r, float enough) const
{
    const auto at = [](const Rocket& o, float t) { return t >= 1.0f ? std::pair(o.hold, facing(o.hold, o.yaw, o.pitch)) : flight(o, std::max(t, 0.0f)); };
    float least = 5.5f;
    for (float t = 0.15f; t < 2.2f && least > enough; t += 0.04f) {
        const auto [p, way] = at(r, t);
        const float big = r.kind == Rocket::Kind::Captain ? 1.45f : 1.0f;
        for (float a = -5.0f; a < 5.1f; a += 2.0f) {
            const vec3 mine = p + big * a * way;
            for (const Rocket& other : m_rockets) {
                const float then = t + (r.delay - other.delay) / kFlight;
                if (!other.alive() || then < 0.1f)
                    continue;
                const auto [q, there] = at(other, then);
                for (float b = -5.0f; b < 5.1f; b += 2.0f)
                    least = std::min(least, glm::distance(mine, q + b * there) / big);
            }
            if (t > 0.3f && t < 1.0f) {
                if (overDeck(mine))
                    least = std::min(least, mine.y - 3.4f); // the ducks as well
                for (const Solid& s : scenery())
                    least = std::min(least, distance(s, mine) + 2.8f);
            }
        }
    }
    return least;
}

void Rockets::updateRockets(Stage& stage, float dt)
{
    Fx& fx = stage.fx;
    for (Rocket& r : m_rockets) {
        if (!r.alive())
            continue;
        r.age += dt;
        r.human += m_step;
        r.shudder = std::max(r.shudder - 3.0f * m_step, 0.0f);
        if (r.doomed >= 0.0f && (r.doomed -= dt) < 0.0f) {
            r.state = Rocket::State::Gone;
            continue;
        }
        const bool dud = r.kind == Rocket::Kind::Dud;
        switch (r.state) {
        case Rocket::State::Waiting:
            if (r.age < r.delay)
                break;
            r.state = Rocket::State::Fly;
            r.age = r.human = 0.0f;
            r.ribbon = addRibbon(dud ? 0.75f : m_rockets.size() > 4 ? 0.6f : 0.9f);
            m_drumSpeed = 5.5f;
            fx.explosion(stage.at(r.from + vec3(0, 0, 1.5f)), 0.8f);
            fx.soundAt(Sound::InkBomb, stage.at(r.from));
            fx.shake(0.12f);
            break;
        case Rocket::State::Fly: {
            const float t = std::min(r.age / kFlight, 1.0f);
            std::tie(r.position, r.forward) = flight(r, t);
            r.roll = 6.28318f * smooth(t);
            r.scale = glm::mix(0.45f, 1.0f, smooth(3.0f * t)) * (r.kind == Rocket::Kind::Captain ? 1.45f : 1.0f);
            if (t >= 1.0f) {
                r.state = Rocket::State::Held;
                r.age = r.human = 0.0f;
                r.roll = 0.0f;
            }
            break;
        }
        case Rocket::State::Held: {
            r.hold += r.push * dt;
            r.push *= std::exp(-5.0f * dt);
            const vec3 way = kEye - r.hold;
            r.position = r.hold + 0.4f * r.near * way;
            const float t = r.human;
            r.position += vec3(0.12f * std::sin(2.3f * t + r.hold.x), 0.16f * std::sin(3.1f * t + r.hold.x), 0.0f);
            const float shake = 0.12f * r.shudder;
            r.forward = facing(r.position, r.yaw + shake * std::sin(47.0f * t) + (dud ? 0.12f * std::sin(5.0f * t) : 0.0f), r.pitch + shake * std::cos(41.0f * t));
            r.roll = 0.07f * std::sin(2.1f * t + r.hold.x) + (dud ? 0.35f * std::sin(3.7f * t) : 0.0f);
            if (r.grabbed) {
                const float unit = unitsPerCanvas(r.position);
                r.position += unit * vec3(r.pull.x, -r.pull.y, 0.0f);
            }
            break;
        }
        case Rocket::State::Strike:
            updateStrike(stage, r, dt);
            break;
        case Rocket::State::Flung:
            updateFlung(stage, r, dt);
            break;
        case Rocket::State::Gone:
            break;
        }
        const bool burning = r.state == Rocket::State::Fly || r.state == Rocket::State::Held || r.state == Rocket::State::Strike;
        if (r.ribbon >= 0 && burning && !(r.state == Rocket::State::Held && r.age > 0.05f)) {
            Ribbon& ribbon = m_ribbons[static_cast<size_t>(r.ribbon)];
            const vec3 tail = r.position - 5.6f * r.scale * r.forward;
            if (ribbon.points.empty() || glm::distance(ribbon.points.back(), tail) > 1.5f) {
                ribbon.points.push_back(tail);
                ribbon.ages.push_back(0.0f);
            }
        }
        if (r.state == Rocket::State::Gone && r.ribbon >= 0)
            m_ribbons[static_cast<size_t>(r.ribbon)].live = false;
        if (r.state == Rocket::State::Held || r.state == Rocket::State::Strike) {
            r.puff += (dud ? 9.0f : 5.0f) * m_step;
            if (r.puff > 1.0f) {
                r.puff -= 1.0f;
                const vec3 tail = stage.at(r.position - 6.4f * r.scale * r.forward);
                if (dud)
                    fx.puff(tail, stage.along({0.0f, 2.0f, -2.0f}), 0.5f);
                else
                    fx.sparks(tail, stage.along(-r.forward), 2);
            }
        }
    }
}

void Rockets::updateStrike(Stage& stage, Rocket& r, float dt)
{
    Fx& fx = stage.fx;
    constexpr float kCrouch = 0.3f; // it draws back before it leaps
    const vec3 eye = eyeNow(), aim = eye + vec3(r.beside, 0.0f);
    if (r.age < kCrouch) {
        r.forward = turned(r.forward, glm::normalize(aim - r.position), std::min(12.0f * dt, 1.0f));
        r.position -= 7.0f * dt * std::min(kCrouch - r.age, kCrouch) / kCrouch * r.forward;
        r.shudder = 0.5f;
        return;
    }
    if (aim.z - r.position.z > 9.0f)
        r.forward = turned(r.forward, glm::normalize(aim - r.position), std::min(20.0f * dt, 1.0f));
    const float nose = 4.7f * r.scale;
    const vec3 before = r.position + nose * r.forward;
    r.position += std::min(22.0f + 130.0f * (r.age - kCrouch), 75.0f) * dt * r.forward;
    const vec3 now = r.position + nose * r.forward;
    fx.speedLines(0.9f);
    if (distance(before, now, eye) < kContact) {
        burst(stage, r, 0.9f);
        r.state = Rocket::State::Gone;
        fx.sparks(stage.at(now), stage.along(-r.forward), 24);
        fx.hurt(stage.at(now));
        fx.hitStop(0.08f);
        fx.word("OUCH!", stage.at(now), hud::kRed, 1.2f);
    } else if (before.z < eye.z && now.z >= eye.z) { // past the ear
        fx.sound(Sound::FanShot);
        fx.shake(0.25f);
    } else if (r.position.z > eye.z + 9.0f) {
        r.state = Rocket::State::Gone;
    }
}

void Rockets::updateFlung(Stage& stage, Rocket& r, float dt)
{
    Fx& fx = stage.fx;
    constexpr float kTime = 0.55f;
    const vec3 before = r.position;
    Rocket* captain = nullptr;
    for (Rocket& other : m_rockets) {
        if (other.kind == Rocket::Kind::Captain && other.state == Rocket::State::Held && other.doomed < 0.0f)
            captain = &other;
    }
    if (captain)
        r.goal = captain->position;
    if (r.homing) { // leaves as it was flicked and bends to its goal
        const float t = std::min(r.age / kTime, 1.0f), u = 1.0f - t;
        r.position = u * u * r.from + 2.0f * u * t * r.over + t * t * r.goal;
    } else {
        r.velocity.y -= 22.0f * dt;
        r.position += r.velocity * dt;
    }
    r.forward = glm::normalize(glm::mat3(glm::rotate(mat4(1.0f), 11.0f * dt, r.axis)) * r.forward);
    r.roll += 5.0f * dt;
    bool hit = !captain && m_act == 3 && distance(before, r.position, r.goal) < 2.8f;
    if (captain) { // hull against hull
        for (float a = -4.0f; a < 4.7f; a += 1.4f) {
            for (float b = -4.0f; b < 4.7f; b += 1.4f)
                hit = hit || distance(before + a * r.forward, r.position + a * r.forward, captain->position + b * captain->scale * captain->forward) < hullAt(a) + hullAt(b) * captain->scale;
        }
    }
    if (hit) {
        burst(stage, r, 1.0f);
        r.state = Rocket::State::Gone;
        const vec3 p = stage.at(r.position);
        fx.impact(0.1f);
        fx.hitStop(0.09f);
        fx.shake(0.6f);
        result(captain && m_duds > 1 ? 0.5f : 1.0f, 1.0f);
        fx.score(250, p);
        fx.word(captain ? "RETURN TO SENDER!" : "BULLSEYE!", stage.at(r.position + vec3(0.0f, 4.0f, 0.0f)), hud::kGreen, 0.7f);
        if (!captain) {
            m_targetHit = 1.0f;
            return;
        }
        captain->shudder = 1.0f;
        captain->hits = 1;
        captain->push = 14.0f * glm::normalize(r.goal - before);
        captain->doomed = 0.34f; // it reels, then it goes up as well
        const vec3 at = captain->position + 0.8f * glm::normalize(captain->push);
        m_chain.push_back({0.16f, at + vec3(-3.0f, 2.0f, 1.0f), 3, 0});
        m_chain.push_back({0.25f, at + vec3(3.5f, -1.0f, 2.0f), 3, 3});
        m_chain.push_back({0.34f, at, 2, captain->paint, captain->frame()});
        fx.slowMotion(0.45f, 0.4f);
        return;
    }
    const bool stopped = (overDeck(r.position) && r.position.y < 3.8f) ||
                         std::any_of(scenery().begin(), scenery().end(), [&](const Solid& s) { return touch(s, r.position, 1.8f); });
    if (stopped)
        burst(stage, r, 0.8f);
    if (stopped || r.position.y < 0.0f || r.age > 3.0f) {
        r.state = Rocket::State::Gone;
        if (!stopped) {
            const vec3 p = stage.at(r.position);
            fx.splash(p, 2.5f);
            fx.soundAt(Sound::Splash, p);
        }
        fx.miss();
        if (!captain) {
            result(0.35f, 1.0f);
        } else if (m_duds > 1) { // nobody is left who could stop the captain
            result(0.0f, 1.0f);
            strike(stage, *captain);
        }
    }
}

// The nose and the fins come off where they sit on that rocket.
void Rockets::scatter(const vec3& p, int paint, float size, Rng& rng, const mat4& frame)
{
    if (m_pieces.size() > 46)
        return;
    const bool known = frame[3][3] > 0.5f;
    const glm::mat3 pose = known ? glm::mat3(vec3(glm::normalize(frame[0])), vec3(glm::normalize(frame[1])), vec3(glm::normalize(frame[2])))
                                 : glm::mat3(glm::rotate(mat4(1.0f), rng.range(0.0f, 6.28f), glm::normalize(vec3(rng.range(-1.0f, 1.0f), 1.0f, rng.range(-1.0f, 1.0f)))) * finPose(0.0f));
    for (int i = 0; i < 4; ++i) {
        Piece piece{};
        piece.scale = known ? glm::length(vec3(frame[0])) : 0.85f * size;
        const glm::mat3 fins(finPose(45.0f + 90.0f * static_cast<float>(i)));
        piece.mesh = i == 0 ? noseMesh(paint) : finMesh(paint);
        piece.middle = i == 0 ? vec3(0.0f, 0.0f, 3.0f) : vec3(0.0f);
        piece.pose = i == 0 ? pose : pose * fins;
        const vec3 off = i == 0 ? vec3(0.0f, 0.0f, 3.0f) : fins * vec3(2.2f, -3.0f, 0.0f);
        const vec3 out = pose * glm::normalize(off);
        piece.position = p + piece.scale * (pose * off);
        piece.velocity = rng.range(8.0f, 13.0f) * out + vec3(rng.range(-2.0f, 2.0f), rng.range(8.0f, 13.0f), rng.range(-2.0f, 2.0f));
        piece.velocity.z = std::min(piece.velocity.z, piece.position.z > 9.0f ? -6.0f : 5.0f); // not into the eye
        piece.axis = glm::normalize(glm::cross(vec3(0.0f, 1.0f, 0.0f), out) + 0.3f * vec3(rng.range(-1.0f, 1.0f), 0.3f, rng.range(-1.0f, 1.0f)));
        piece.spin = rng.range(5.0f, 11.0f);
        m_pieces.push_back(std::move(piece));
    }
}

void Rockets::burstAt(Stage& stage, const vec3& p, int paint, float size, const mat4& frame, bool pieces)
{
    const vec3 at = stage.at(p);
    Fx& fx = stage.fx;
    fx.explosion(at, 2.6f * size);
    fx.shatter(at, 2.6f * size, 26, mainColor(paint), 1.0f);
    fx.shatter(at, 2.0f * size, 14, toLinear(kPaint[static_cast<size_t>(paint)].nose), 0.9f);
    fx.sparks(at, stage.along({0.0f, 1.0f, 0.2f}), 12);
    for (int i = 0; i < 9; ++i) {
        const float a = 0.698f * static_cast<float>(i) + p.x;
        const vec3 way = stage.along({std::cos(a), std::sin(a), 0.15f});
        fx.streak(at + 2.0f * size * way, at + 11.0f * size * way, 0.35f);
    }
    fx.soundAt(Sound::Explosion, at, 0.8f);
    fx.ripple(stage.at({p.x, 0.0f, p.z}), 6.0f * size, -2.5f);
    if (pieces)
        scatter(p, paint, size, stage.rng, frame);
}
void Rockets::burst(Stage& stage, const Rocket& r, float size) { burstAt(stage, r.position, r.paint, size * r.scale, r.frame()); }

// Straight at the player, or past at some distance. What it hits is decided when it gets there.
void Rockets::strike(Stage& stage, Rocket& r, const vec2& beside, float wait)
{
    if (r.state == Rocket::State::Strike)
        return;
    const bool aimed = beside == vec2(0.0f), again = aimed && m_human - m_struckAt < 3.0f; // never two hearts in one go
    if (aimed && !again)
        m_struckAt = m_human;
    r.state = Rocket::State::Strike;
    r.age = -wait;
    r.human = 0.0f;
    r.beside = again ? kAside * vec2(r.position.x < 0.0f ? -1.0f : 1.0f, 0.3f) : beside;
    r.grabbed = false;
    stage.fx.soundAt(Sound::MonsterHurt, stage.at(r.position), 0.6f);
}

void Rockets::updateEffects(Stage& stage, float dt)
{
    for (Timed& t : m_chain) {
        t.at -= dt;
        if (t.at > 0.0f)
            continue;
        const vec3 p = stage.at(t.where);
        burstAt(stage, t.where, t.paint, t.what == 2 ? 1.7f : t.what == 3 ? 0.65f : 1.0f, t.frame, t.what != 3);
        stage.fx.shake(t.what == 2 ? 0.7f : 0.3f);
        if (t.what == 2) {
            stage.fx.word("KABOOM!", p, hud::kOrange, 1.4f);
            stage.fx.flash({1.0f, 0.8f, 0.4f}, 0.2f);
            stage.fx.firework(p, mainColor(t.paint));
            m_blooms.push_back({t.where, 17.0f, t.paint, 0.0f});
        } else if (t.what == 1) {
            stage.fx.firework(p, toLinear(kPaint[static_cast<size_t>(t.paint)].nose));
            m_blooms.push_back({t.where, 8.5f, t.paint, 0.0f});
        }
    }
    m_chain.erase(std::remove_if(m_chain.begin(), m_chain.end(), [](const Timed& t) { return t.at <= 0.0f; }), m_chain.end());

    for (Bloom& b : m_blooms)
        b.age += dt;
    m_blooms.erase(std::remove_if(m_blooms.begin(), m_blooms.end(), [](const Bloom& b) { return b.age >= kBloomLife; }), m_blooms.end());

    for (Piece& p : m_pieces) {
        p.age += dt;
        p.velocity.y -= 21.0f * dt;
        p.position += p.velocity * dt;
        p.angle += p.spin * dt;
        const float radius = 0.9f * p.scale;
        const vec3 off = p.position - kEye;
        if (const float gap = glm::length(off); gap < 3.0f + 3.0f * p.scale) // around the player, not through
            p.position += off / std::max(gap, 0.1f) * std::min(3.0f + 3.0f * p.scale - gap, 40.0f * dt);
        const bool above = p.position.y > 1.0f && overDeck(p.position);
        if (above && p.position.y < 2.0f + radius && p.velocity.y < 0.0f) {
            p.position.y = 2.0f + radius;
            p.velocity *= vec3(0.65f, -0.42f, 0.65f);
            p.spin *= 0.55f;
            if (++p.bounces == 1)
                stage.fx.puff(stage.at(p.position - vec3(0.0f, radius, 0.0f)), stage.along({0.0f, 1.5f, 0.0f}), 0.5f);
            if (p.bounces > 2)
                p.age = std::max(p.age, kPieceLife - 0.5f);
        }
        for (const Solid& s : scenery()) {
            const vec3 local = p.position - vec3(s.at[3]), over = s.half + radius - glm::abs(local);
            const int axis = over.x < over.y ? (over.x < over.z ? 0 : 2) : (over.y < over.z ? 1 : 2);
            if (over[axis] <= 0.0f)
                continue;
            const float side = local[axis] < 0.0f ? -1.0f : 1.0f;
            p.position[axis] += side * std::min(over[axis], 30.0f * dt); // those that begin inside come out quickly
            if (side * p.velocity[axis] < 0.0f)
                p.velocity[axis] *= -0.45f;
        }
        if (p.position.y < 0.0f && !above && p.age < 90.0f) {
            p.age = 99.0f;
            stage.fx.splash(stage.at({p.position.x, 0.0f, p.position.z}), 0.8f * p.scale);
        }
    }
    m_pieces.erase(std::remove_if(m_pieces.begin(), m_pieces.end(), [](const Piece& p) { return p.age > kPieceLife; }), m_pieces.end());

    for (Floater& f : m_floaters) { // out to the side and down into the sea
        f.age += dt;
        const float drift = smooth(f.age / 1.2f);
        f.position += vec3(f.side * 8.0f * drift + 1.5f * std::cos(2.4f * f.age), f.age < 0.35f ? 5.0f : -3.2f, 1.3f * drift) * dt;
        if (f.position.y < -0.5f) {
            const vec3 p = stage.at({f.position.x, 0.0f, f.position.z});
            stage.fx.splash(p, 1.6f);
            stage.fx.soundAt(Sound::Splash, p, 0.6f);
        }
    }
    m_floaters.erase(std::remove_if(m_floaters.begin(), m_floaters.end(), [](const Floater& f) { return f.position.y < -0.5f; }), m_floaters.end());
    for (Rocket& r : m_runaways) {
        r.age += dt;
        r.forward = turned(r.forward, glm::normalize(vec3(r.forward.x < 0.0f ? -1.0f : 1.0f, 1.6f, 0.15f)), std::min(4.0f * dt, 1.0f));
        r.position += (6.0f + 45.0f * r.age * r.age) * dt * r.forward;
        r.roll += 5.0f * r.age * dt;
        stage.fx.trail(stage.at(r.position - 6.0f * r.scale * r.forward), 0.7f);
    }
    m_runaways.erase(std::remove_if(m_runaways.begin(), m_runaways.end(), [](const Rocket& r) { return r.age > 1.6f; }), m_runaways.end());

    for (Ribbon& r : m_ribbons) {
        const bool aims = m_round == 2 && (m_big == Big::Plates || m_big == Big::Points || m_big == Big::Nose);
        for (float& age : r.ages)
            age += std::max(dt, (aims ? 2.5f : m_round < 2 && m_scaleNow < 0.5f ? 2.0f : 0.8f) * m_step); // in slow motion it must not hide the scene for long
        size_t old = 0;
        while (old < r.ages.size() && r.ages[old] > 1.5f)
            ++old;
        r.ages.erase(r.ages.begin(), r.ages.begin() + static_cast<std::ptrdiff_t>(old));
        r.points.erase(r.points.begin(), r.points.begin() + static_cast<std::ptrdiff_t>(old));
    }
}

// ---------------------------------------------------------------- round 1

vec3 Rockets::spotAt(const Spot& s) const
{
    const Rocket& r = m_rockets[static_cast<size_t>(s.rocket)];
    const vec3 middle = r.position + r.scale * s.along * r.forward;
    vec3 out = kEye - middle;
    out -= glm::dot(out, r.forward) * r.forward;
    const float length = glm::length(out);
    return middle + (length > 0.01f ? hullAt(s.along) * r.scale * out / length : vec3(0.0f));
}

void Rockets::startSalvo(Stage& stage)
{
    m_rockets.clear();
    m_spots.clear();
    m_phase = Phase::Launch;
    m_phaseAge = m_phaseHuman = 0.0f;
    m_next = m_wrong = m_late = 0;
    m_hopHuman = m_peek = 0.0f;
    if (m_salvo != 1)
        teach(m_salvo == 0 ? kOrderLesson : m_salvo == kHop ? kHopLesson : m_salvo == kMemory ? kMemoryLesson : kWheelLesson);
    const int first = static_cast<int>(stage.rng.next() % kPaints);
    const auto paint = [&](int i) { return (first + i) % kPaints; };
    const float flip = stage.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    switch (m_salvo) {
    case 0: // the weak points are on the noses
        for (int i = 0; i < 3; ++i) {
            const float x = static_cast<float>(i - 1);
            launch(Rocket::Kind::Painted, paint(i), {9.4f * x, 11.5f + (i == 1 ? 3.6f : -0.5f), 2.0f}, 0.75f * (x == 0.0f ? flip : -x), 0.0f, 0.5f + 0.24f * static_cast<float>(i));
            m_spots.push_back({i, 2.6f, false});
        }
        break;
    case 1: // tail, side, and one rocket has two
        for (int i = 0; i < 3; ++i) {
            const float x = static_cast<float>(i - 1);
            launch(Rocket::Kind::Painted, paint(i), {i == 1 ? 0.0f : 8.6f * x, i == 1 ? 9.8f : 16.4f, 2.5f}, (i == 1 ? 1.25f * flip : 1.1f * (i == 0 ? 1.0f : -1.0f)), 0.12f, 0.5f + 0.24f * static_cast<float>(i));
        }
        m_spots = {{0, -3.0f, false}, {1, -3.1f, false}, {1, 3.0f, false}, {2, 0.2f, false}};
        break;
    case kHop: { // one spark that jumps on to another rocket whenever it is hit
        constexpr std::array<float, 3> kAlong{{2.7f, -2.9f, 0.2f}};
        for (int i = 0; i < 3; ++i) {
            const float x = static_cast<float>(i - 1);
            launch(Rocket::Kind::Painted, paint(i), {10.0f * x, i == 1 ? 9.8f : 15.8f, 2.0f}, i == 1 ? 1.2f * flip : -0.95f * x, 0.08f, 0.4f + 0.2f * static_cast<float>(i));
        }
        std::array<int, 3> visits{};
        int at = static_cast<int>(stage.rng.next() % 3);
        for (int i = 0; i < kHops; ++i) {
            const size_t k = static_cast<size_t>(at);
            m_spots.push_back({at, kAlong[static_cast<size_t>((visits[k]++ + at) % 3)], false});
            at = (at + 1 + static_cast<int>(stage.rng.next() % 2)) % 3;
        }
        return;
    }
    case kMemory: // the numbers have to be remembered
        for (int i = 0; i < 4; ++i) {
            const float x = i % 2 ? 1.0f : -1.0f;
            launch(Rocket::Kind::Painted, paint(i), {(i < 2 ? 5.8f : 10.4f) * x, i < 2 ? 17.8f : 10.4f, 2.0f}, -0.6f * x, i < 2 ? -0.1f : -0.06f, 0.5f + 0.24f * static_cast<float>(i));
            m_spots.push_back({i, i % 2 ? 0.5f : 2.7f, false});
        }
        break;
    default: // five that wheel around each other
        for (int i = 0; i < 5; ++i) {
            const float a = 1.25664f * static_cast<float>(i + 2); // the lower ones first, out of the way
            launch(Rocket::Kind::Painted, paint(i), {10.6f * std::sin(a), 14.9f + 5.7f * std::cos(a), 1.5f}, 0.9f, 0.0f, 0.4f + 0.3f * static_cast<float>(i));
            m_spots.push_back({i, 1.2f, false});
        }
    }
    for (size_t i = m_spots.size() - 1; i > 0; --i)
        std::swap(m_spots[i], m_spots[stage.rng.next() % (i + 1)]);
}

// They burst in the order in which they were hit.
void Rockets::chainAll(Stage& stage, const vec3& from)
{
    Fx& fx = stage.fx;
    const bool last = m_salvo == kSalvos - 1;
    fx.impact(0.13f);
    fx.hitStop(0.12f);
    std::vector<char> done(m_rockets.size(), 0);
    float at = 0.02f;
    for (const Spot& spot : m_spots) {
        const size_t k = static_cast<size_t>(spot.rocket);
        if (std::exchange(done[k], char(1)))
            continue;
        const vec3 q = m_rockets[k].position;
        fx.streak(from, stage.at(q), 0.2f);
        m_chain.push_back({at, q, last || m_salvo == kHop ? 1 : 0, m_rockets[k].paint, m_rockets[k].frame()});
        at += last ? 0.13f : 0.1f;
    }
    if (last)
        m_chain.push_back({at + 0.1f, {0.0f, 13.0f, 0.0f}, 2, 0});
    else
        fx.word(m_wrong == 0 ? "BOOM!" : "BANG!", stage.at({0.0f, 13.5f, 4.0f}), hud::kOrange, 1.5f);
    fx.slowMotion(0.4f, 0.45f);
    m_scaleNext = 0.4f;
    m_phase = Phase::Chain;
    m_phaseAge = m_phaseHuman = 0.0f;
}

void Rockets::updateSalvo(Stage& stage, const Input& input, float dt)
{
    Fx& fx = stage.fx;
    m_phaseAge += dt;
    m_phaseHuman += m_step;
    const auto to = [&](Phase phase) {
        m_phase = phase;
        m_phaseAge = m_phaseHuman = 0.0f;
    };
    constexpr std::array<float, kSalvos> kTime{{5.2f, 4.6f, 99.0f, 4.4f, 5.4f}};
    const float limit = m_tune.time * kTime[static_cast<size_t>(m_salvo)] + (m_salvo == kMemory ? m_tune.show : 0.0f);
    if (m_salvo == kWheel && m_phase != Phase::Chain) {
        for (size_t i = 0; i < m_rockets.size(); ++i) {
            const float a = 1.25664f * static_cast<float>(i + 2) + (m_phase == Phase::Window ? 0.5f * m_phaseHuman : 0.0f);
            m_rockets[i].hold = {10.6f * std::sin(a), 14.9f + 5.7f * std::cos(a), 1.5f};
        }
    }
    switch (m_phase) {
    case Phase::Launch:
        m_drumSpeed = std::max(m_drumSpeed, 4.0f * std::min(m_phaseAge / 0.5f, 1.0f));
        if (std::all_of(m_rockets.begin(), m_rockets.end(), [](const Rocket& r) { return r.state == Rocket::State::Held; })) {
            to(Phase::Window);
            fx.sound(Sound::Whirlpool, 0.5f);
            fx.flash({1.0f, 0.95f, 0.8f}, 0.12f);
            m_hopHuman = 0.0f;
            m_hopFrom = kDrum + vec3(0.0f, 0.0f, 4.0f);
        }
        break;
    case Phase::Window: {
        crawl(stage, 0.1f);
        m_hopHuman += m_step;
        m_peek = std::max(m_peek - m_step, 0.0f);
        if (reading()) { // the clocks wait
            m_phaseHuman = std::min(m_phaseHuman, 0.45f);
            m_hopHuman = std::min(m_hopHuman, 0.45f);
        }
        m_fuse = m_salvo == kHop ? glm::clamp(1.0f - m_hopHuman / hopLimit(), 0.0f, 1.0f) : 1.0f - m_phaseHuman / limit;
        m_hint = m_salvo == kHop ? "[MOUSE] click the red !" : m_salvo == kMemory ? (m_phaseHuman < m_tune.show && m_next == 0 ? "Remember the numbers!" : "[MOUSE] click them in order, from memory") : "[MOUSE] click them in order: 1, 2, 3 ...";
        for (Rocket& r : m_rockets)
            r.near = m_salvo == kHop ? 0.5f * smooth(m_phaseHuman / 10.0f) : smooth(m_phaseHuman / limit) * (m_salvo == kWheel ? 0.35f : 0.75f);
        if (input.pressed) {
            int best = -1;
            float nearest = 1e9f;
            for (size_t i = 0; i < m_spots.size(); ++i) {
                if (m_salvo == kHop && static_cast<int>(i) != m_next)
                    continue;
                const float d = m_spots[i].hit ? 1e9f : distanceTo(spotAt(m_spots[i])) - (static_cast<int>(i) == m_next ? 8.0f : 0.0f);
                if (d < kReach && d < nearest) {
                    nearest = d;
                    best = static_cast<int>(i);
                }
            }
            if (best == m_next) {
                Spot& s = m_spots[static_cast<size_t>(best)];
                Rocket& r = m_rockets[static_cast<size_t>(s.rocket)];
                const vec3 p = stage.at(spotAt(s));
                s.hit = true;
                r.shudder = 1.0f;
                ++r.hits;
                fx.sparks(p, stage.along({0.0f, 0.4f, 1.0f}), 24);
                fx.shatter(p, 1.0f, 12, {1.0f, 0.8f, 0.2f}, 0.6f);
                fx.sound(Sound::WeakHit);
                fx.score(60 + static_cast<int>(60.0f * m_fuse), p);
                fx.shake(0.18f);
                fx.hitStop(0.045f);
                m_hopFrom = spotAt(s);
                m_hopHuman = 0.0f;
                if (++m_next == static_cast<int>(m_spots.size())) {
                    m_last = spotAt(s);
                    if (m_salvo == kHop)
                        result(1.0f - 0.14f * static_cast<float>(m_late) - 0.06f * static_cast<float>(m_wrong), 1.0f);
                    else
                        result(swift() - 0.2f * static_cast<float>(m_wrong), 1.0f);
                    chainAll(stage, p);
                }
                break;
            }
            ++m_wrong;
            fx.miss();
            fx.sound(Sound::TrackBreak, 0.5f);
            if (best >= 0) {
                m_rockets[static_cast<size_t>(m_spots[static_cast<size_t>(best)].rocket)].shudder = 1.0f;
                fx.word("NOT YET!", stage.at(spotAt(m_spots[static_cast<size_t>(best)])), hud::kViolet, 0.55f);
                if (m_salvo == kMemory)
                    m_peek = 1.5f;
            }
        }
        bool escaped = false;
        if (m_phase == Phase::Window && m_salvo == kHop && m_hopHuman > hopLimit()) { // it jumps on by itself
            m_hopFrom = spotAt(m_spots[static_cast<size_t>(m_next)]);
            fx.word("TOO SLOW!", stage.at(m_hopFrom), hud::kViolet, 0.55f);
            fx.sound(Sound::TrackBreak, 0.4f);
            fx.miss();
            ++m_late;
            m_hopHuman = 0.0f;
            escaped = m_late >= 4;
            if (!escaped && ++m_next == kHops) {
                result(1.0f - 0.14f * static_cast<float>(m_late) - 0.06f * static_cast<float>(m_wrong), 1.0f);
                chainAll(stage, stage.at(m_hopFrom));
                break;
            }
        }
        if (m_phase == Phase::Window && (escaped || m_phaseHuman > limit)) {
            result(0.4f * static_cast<float>(std::max(m_next - m_late, 0)) / static_cast<float>(m_spots.size()), 1.0f);
            fx.miss();
            const Rule rule = m_salvo == kHop ? Rule::Hop : m_salvo == kMemory ? Rule::Memory : Rule::Order;
            bool struck = forgiven(stage, rule, "Be quicker next time:  [MOUSE] click them all"); // one comes straight at the player, the others shoot past; those with a hit go to pieces
            for (size_t i = 0; i < m_rockets.size(); ++i) {
                Rocket& r = m_rockets[i];
                const bool whole = std::any_of(m_spots.begin(), m_spots.end(), [&](const Spot& s) { return s.rocket == static_cast<int>(i) && !s.hit; });
                if (whole && !struck) {
                    strike(stage, r);
                    struck = true;
                } else if (whole) {
                    strike(stage, r, std::abs(r.position.x) < 3.0f ? vec2(0.0f, r.position.y > 11.0f ? kAside : -8.5f) : vec2(r.position.x < 0.0f ? -kAside : kAside, 0.3f * (r.position.y - 11.0f)), 0.12f * static_cast<float>(i));
                } else {
                    m_chain.push_back({0.25f + 0.1f * static_cast<float>(i), r.position, 0, r.paint, r.frame()});
                }
            }
            to(Phase::Strike);
        }
        break;
    }
    case Phase::Chain:
    case Phase::Strike:
        for (Rocket& r : m_rockets) { // each one is gone once its explosion begins
            const bool waits = std::any_of(m_chain.begin(), m_chain.end(), [&](const Timed& t) { return glm::distance(t.where, r.position) < 1.5f && t.at > dt; });
            if (r.state == Rocket::State::Held && !waits)
                r.state = Rocket::State::Gone;
        }
        if (m_phaseAge > (m_salvo == kSalvos - 1 ? 2.9f : 1.3f) && m_chain.empty() &&
            std::none_of(m_rockets.begin(), m_rockets.end(), [](const Rocket& r) { return r.state == Rocket::State::Strike; })) {
            if (++m_salvo >= kSalvos)
                m_over = true;
            else
                startSalvo(stage);
        }
        break;
    case Phase::Rest:
        break;
    }
}

// ---------------------------------------------------------------- round 2

void Rockets::startAct(Stage& stage)
{
    using Kind = Rocket::Kind;
    m_rockets.clear();
    m_minis.clear();
    m_strokes = m_duds = 0;
    m_sweepPassenger = -1;
    m_dive = -1.0f;
    m_pause = 0.0f;
    const int p = static_cast<int>(stage.rng.next() % kPaints);
    const float side = stage.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    switch (m_act) {
    case 0:
        teach(kArmourLesson);
        launch(Kind::Armoured, p, {0.0f, 12.5f, 3.0f}, 0.6f * side, 0.0f, 0.4f);
        break;
    case 1:
        teach(kSweepLesson);
        launch(Kind::Split, p, {0.0f, 12.0f, 2.0f}, 1.2f * side, 0.0f, 0.2f);
        break;
    case 2:
        teach(kFriendLesson);
        launch(Kind::Passenger, 1, {-7.5f * side, 14.0f, 3.0f}, 1.0f * side, 0.05f, 0.15f);
        launch(Kind::Armoured, p, {7.0f * side, 10.9f, 3.0f}, -0.6f * side, 0.0f, 0.45f);
        break;
    case 3:
        teach(kFlickLesson);
        launch(Kind::Dud, 2, {3.5f, 11.0f, 4.0f}, -0.9f, 0.1f, 0.2f);
        break;
    case 4:
        teach(kTwoLesson);
        launch(Kind::Armoured, p, {-8.0f * side, 14.5f, 2.0f}, 0.7f * side, 0.0f, 0.15f);
        launch(Kind::Armoured, (p + 2) % kPaints, {8.0f * side, 10.8f, 2.0f}, -0.7f * side, 0.0f, 0.3f);
        m_rockets.back().ring = -0.95f;
        break;
    case 5:
        teach(kAroundLesson);
        launch(Kind::Split, (p + 1) % kPaints, {0.0f, 13.0f, 9.0f}, 1.2f * side, 0.0f, 0.55f); // hides the other one
        launch(Kind::Passenger, 1, {0.0f, 12.0f, -1.0f}, 1.25f * side, 0.0f, 0.15f);
        m_sweepPassenger = 1;
        break;
    default:
        teach(kCaptainLesson);
        launch(Kind::Captain, 0, {8.0f, 15.0f, 1.0f}, -0.75f, 0.0f, 0.15f);
        launch(Kind::Dud, 2, {-6.0f, 8.5f, 5.0f}, 0.7f, 0.1f, 0.6f);
        m_duds = 1;
    }
}

void Rockets::updateRing(Stage& stage, Rocket& r, bool& pressed)
{
    Fx& fx = stage.fx;
    r.ring += reading() ? 0.0f : m_step;
    const int tries = m_tune.tries + (m_act == 0 ? 1 : 0);
    const float off = r.ring - m_tune.ring, most = static_cast<float>(tries);
    const float near = std::min((static_cast<float>(r.tries) + glm::clamp(r.ring / m_tune.ring, 0.0f, 1.0f)) / most, 1.0f);
    r.near += (near - r.near) * std::min(9.0f * m_step, 1.0f);
    const auto again = [&](const char* word) {
        ++r.tries;
        r.ring = -0.35f;
        r.shudder = 1.0f;
        fx.miss();
        fx.word(word, stage.at(r.position), hud::kViolet, 0.65f);
        if (r.tries >= tries) {
            result(0.0f, 1.0f);
            strike(stage, r, forgiven(stage, Rule::Armour, "[MOUSE] click when the ring is green: NOW!") ? vec2(kAside, 3.0f) : vec2(0.0f));
        }
    };
    if (pressed && r.ring > 0.0f && hullGap(r.position, r.forward, r.scale) < 22.0f) {
        pressed = false;
        const vec3 p = stage.at(underPointer(r.position, r.forward, r.scale));
        if (r.ring < kRingEarly * m_tune.ring) { // just a clang, for those who try whether it can be shot
            fx.sparks(p, stage.along({0.0f, 0.5f, 1.0f}), 8);
            fx.sound(Sound::WeakHit, 0.3f);
            r.shudder = 0.5f;
            return;
        }
        if (std::abs(off) > m_tune.good) { // it bounces off
            fx.sparks(p, stage.along({0.0f, 0.5f, 1.0f}), 14);
            fx.sound(Sound::TrackBreak, 0.6f);
            again(off > 0.0f ? "TOO LATE!" : "TOO SOON!");
            return;
        }
        const bool perfect = std::abs(off) < m_tune.perfect;
        result((perfect ? 1.0f : 0.8f) - 0.35f * static_cast<float>(r.tries), 1.0f);
        fx.score(perfect ? 250 : 150, p);
        fx.word(perfect ? "PERFECT!" : "CRACK!", p, perfect ? hud::kGold : hud::kOrange, perfect ? 1.2f : 1.0f);
        fx.sound(Sound::WeakHit);
        fx.hitStop(perfect ? 0.12f : 0.07f);
        if (perfect)
            fx.impact(0.12f);
        fx.shake(0.5f);
        fx.shatter(p, 2.4f, 24, {0.6f, 0.7f, 0.85f}, 1.2f);
        for (int i = 0; i < 5; ++i) { // plates fly off
            const float a = 1.25664f * static_cast<float>(i);
            const vec3 out(std::cos(a), std::sin(a), 0.0f);
            Piece piece{plateMesh(), r.position + 2.2f * out, 13.0f * out + vec3(0.0f, 5.0f, 1.0f), glm::normalize(vec3(1.0f, std::cos(a), 0.3f)), 0.0f, 8.0f, 0.75f, 0.0f};
            piece.middle = {0.0f, 2.2f, 0.0f};
            piece.pose = glm::mat3(glm::rotate(mat4(1.0f), a - glm::half_pi<float>(), vec3(0, 0, 1)));
            m_pieces.push_back(piece);
        }
        burst(stage, r, 1.15f);
        r.state = Rocket::State::Gone;
        fx.slowMotion(0.35f, 0.3f);
        return;
    }
    if (off > m_tune.good)
        again("TOO LATE!");
}

void Rockets::openSplit(Stage& stage, Rocket& r)
{
    Fx& fx = stage.fx;
    const vec3 p = stage.at(r.position);
    if (m_sweepPassenger < 0) {
        fx.explosion(p, 1.2f);
        fx.shatter(p, 2.0f, 18, mainColor(r.paint), 0.9f);
        fx.word("POP!", p, hud::kTeal, 0.7f);
    } else { // nothing that hides the penguin or looks as if it had been hit
        fx.sparks(p, stage.along({0.0f, 1.0f, 0.3f}), 16);
    }
    fx.sound(Sound::FanShot);
    fx.shake(0.25f);
    for (const float side : {-1.0f, 1.0f}) {
        m_pieces.push_back({shellMesh(r.paint), r.position + vec3(0.0f, 1.5f * side, 0.0f), side > 0.0f ? vec3(4.0f, 75.0f, 0.0f) : vec3(-4.0f, -62.0f, 45.0f), glm::normalize(vec3(1.0f, 0.2f, 0.3f)), 0.0f, 9.0f * side, 1.0f, 0.0f}); // quick, for time crawls now
        m_pieces.back().pose = glm::mat3(vec3(glm::normalize(r.frame()[0])), vec3(glm::normalize(r.frame()[1])), r.forward) * glm::mat3(glm::rotate(mat4(1.0f), side > 0.0f ? 0.0f : glm::pi<float>(), vec3(0, 0, 1)));
    }
    r.state = Rocket::State::Gone;
    m_miniHuman = 0.0f;
    m_sweeping = false;
    const bool circle = m_sweepPassenger >= 0;
    const int count = circle ? 8 : 7;
    const float turn = stage.rng.range(0.0f, 6.28f), flip = stage.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    for (int i = 0; i < count; ++i) {
        vec3 goal;
        if (circle) {
            const float a = turn + 0.72f * static_cast<float>(i) * flip;
            goal = {10.4f * std::cos(a), 14.2f + 6.7f * std::sin(a), 1.0f};
        } else {
            const float t = static_cast<float>(i) / static_cast<float>(count - 1);
            goal = {flip * (-12.5f + 25.0f * t), 12.8f + 4.6f * std::sin(7.4f * t), 2.0f};
        }
        m_minis.push_back({goal, glm::mix(r.position, goal, 0.45f), false, i % kPaints});
    }
}

void Rockets::hurtPassenger(Stage& stage, Rocket& r)
{
    const vec3 p = stage.at(r.position);
    if (m_human - m_warnedAt < 1.2f) // still the same mistake
        return;
    if (forgiven(stage, Rule::Friend, "That is a friend.  Keep the mouse away from the penguin")) {
        m_warnedAt = m_human;
        r.shudder = 1.0f;
        stage.fx.word("CAREFUL!", p, hud::kRed, 1.0f);
        stage.fx.sound(Sound::MonsterHurt, 0.5f);
        stage.fx.miss();
        return;
    }
    stage.fx.word("NOT HIM!", p, hud::kRed, 1.2f);
    stage.fx.hurt(p);
    result(0.0f, 0.6f);
    burst(stage, r, 0.8f);
    release(r, false);
    r.state = Rocket::State::Gone;
}

void Rockets::release(const Rocket& r, bool rocketToo)
{
    const float side = std::abs(r.position.x) > 3.0f ? (r.position.x < 0.0f ? -1.0f : 1.0f) : -1.0f;
    m_floaters.push_back({seatOf(r), side, 1.25f * r.scale, 0.0f});
    if (rocketToo) {
        m_runaways.push_back(r);
        m_runaways.back().age = 0.0f;
    }
}

void Rockets::updateMinis(Stage& stage, const Input& input)
{
    constexpr float kOpen = 0.4f;
    const float kTime = m_tune.sweep;
    Fx& fx = stage.fx;
    if (m_dive >= 0.0f) { // those that are left come down on the player
        const vec3 eye = eyeNow();
        m_hint = nullptr;
        m_dive += m_step;
        bool hurt = false;
        for (Mini& m : m_minis) {
            if (m.gone)
                continue;
            const vec3 before = m.position;
            m.position += std::min(50.0f * m_dive * m_dive * 6.0f + 4.0f, 62.0f) * m_step * m.aim;
            fx.trail(stage.at(m.position - 1.5f * m.aim), 0.4f);
            if (distance(before + 1.7f * m.aim, m.position + 1.7f * m.aim, eye) < 0.8f * kContact) {
                fx.explosion(stage.at(m.position), 1.0f);
                fx.shatter(stage.at(m.position), 1.0f, 14, mainColor(m.paint), 0.8f);
                if (!hurt) {
                    fx.word("OUCH!", stage.at(m.position), hud::kRed, 1.2f);
                    fx.hurt(stage.at(m.position));
                }
                hurt = m.gone = true;
            } else if (m.position.z > eye.z + 3.0f) {
                m.gone = true;
            }
        }
        return;
    }
    m_miniHuman += m_step;
    if (reading())
        m_miniHuman = std::min(m_miniHuman, 0.6f);
    const float open = hud::easeOutBack(std::min(m_miniHuman / kOpen, 1.0f));
    const float near = 0.3f * smooth(m_miniHuman / kTime);
    int left = 0;
    for (Mini& m : m_minis) {
        if (m.gone)
            continue;
        m.position = glm::mix(m.position, m.goal + near * (kEye - m.goal), m_miniHuman < kOpen ? glm::clamp(open * 14.0f * m_step, 0.0f, 1.0f) : 1.0f);
        ++left;
    }
    if (left == 0)
        return;
    crawl(stage, 0.12f);
    m_fuse = 1.0f - m_miniHuman / kTime;
    if (m_miniHuman < 0.25f)
        return;
    if (input.held) {
        Rocket* friendly = m_sweepPassenger >= 0 ? &m_rockets[static_cast<size_t>(m_sweepPassenger)] : nullptr;
        if (friendly && friendly->state == Rocket::State::Held && onFriend(*friendly, true))
            hurtPassenger(stage, *friendly);
        for (Mini& m : m_minis) {
            if (m.gone || strokeTo(m.position) > kReach)
                continue;
            if (!m_sweeping)
                ++m_strokes;
            m_sweeping = true;
            m.gone = true;
            --left;
            const vec3 p = stage.at(m.position);
            fx.explosion(p, 1.1f);
            fx.shatter(p, 1.1f, 14, mainColor(m.paint), 0.8f);
            fx.score(40, p);
            fx.sound(Sound::Pickup, 0.8f);
            fx.shake(0.14f);
            fx.hitStop(0.03f);
        }
        if (left == 0) {
            const vec3 p = stage.at({0.0f, 13.0f, 3.0f});
            result((m_strokes == 1 ? 1.0f : m_strokes == 2 ? 0.75f : 0.5f) * swift(), 1.0f);
            fx.score(m_strokes == 1 ? 250 : 100, p);
            fx.word(m_strokes == 1 ? "CLEAN SWEEP!" : "SWEPT!", p, hud::kTeal, 1.1f);
            fx.impact(m_strokes == 1 ? 0.12f : 0.0f);
            fx.hitStop(0.08f);
            fx.shake(0.4f);
            for (size_t i = 0; i < m_minis.size(); i += 2) // the sparks of the stroke go off once more
                m_chain.push_back({0.06f + 0.05f * static_cast<float>(i), m_minis[i].position + vec3(0.0f, 1.0f, -2.0f), 3, m_minis[i].paint});
        }
    } else {
        m_sweeping = false;
    }
    if (left > 0 && m_miniHuman > kTime) {
        result(left <= 2 ? 0.4f : 0.0f, 1.0f);
        fx.miss();
        fx.sound(Sound::MonsterHurt, 0.6f);
        m_dive = 0.0f;
        bool aside = left <= 2 || forgiven(stage, Rule::Sweep, "[DRAG] hold the button down and touch them all"); // one or two only make one duck
        for (Mini& m : m_minis) {
            if (m.gone)
                continue;
            const vec2 out = glm::normalize(vec2(m.position.x, m.position.y - 9.0f) + vec2(0.01f, 0.0f));
            const vec3 aim = eyeNow() + (aside ? vec3(7.0f * out, 0.0f) : vec3(0.0f));
            m.aim = glm::normalize(aim - m.position);
            aside = true; // only one is aimed: never two hearts in one go
        }
    }
}

void Rockets::updateDud(Stage& stage, Rocket& r, const Input& input, bool& pressed)
{
    const float kTime = m_tune.dud;
    Fx& fx = stage.fx;
    r.goal = vec3(place({0.0f, swellAt(stage.time), 0.0f}) * targetPose(0, m_life, stage.time, m_targetHit) * glm::vec4(0.0f, 4.6f, 0.4f, 1.0f));
    for (const Rocket& other : m_rockets) {
        if (other.kind == Rocket::Kind::Captain && other.alive())
            r.goal = other.position;
    }
    if (reading())
        r.human = std::min(r.human, 0.6f);
    m_fuse = 1.0f - r.human / kTime;
    r.near = 0.6f * smooth(r.human / kTime);
    if (pressed && !r.grabbed && hullGap(r.position, r.forward, r.scale) < 26.0f) {
        pressed = false;
        r.grabbed = true;
        r.pull = {};
        m_grabAt = m_pointer;
        fx.sound(Sound::Pickup, 0.7f);
        fx.puff(stage.at(r.position), stage.along({0.0f, 1.0f, 0.0f}), 0.6f);
    }
    if (r.grabbed) {
        r.pull = m_pointer - m_grabAt;
        const float length = glm::length(r.pull);
        if (length > 110.0f || (!input.held && length > 40.0f)) {
            const float unit = unitsPerCanvas(r.position);
            const vec3 seen = unit * vec3(r.pull.x, -r.pull.y, 0.0f);
            // The wish on the canvas, against the way to the target there.
            const vec2 wish = fromPointer(r.goal);
            const bool well = glm::dot(glm::normalize(wish), r.pull / length) > 0.25f;
            r.state = Rocket::State::Flung;
            r.age = r.human = 0.0f;
            r.grabbed = false;
            r.homing = well;
            r.velocity = 34.0f * glm::normalize(seen) + vec3(0.0f, 6.0f, well ? 0.0f : -16.0f);
            r.from = r.position;
            r.over = r.position + 0.3f * r.velocity;
            r.axis = glm::normalize(glm::cross(vec3(0.0f, 0.0f, 1.0f), glm::normalize(seen)) + vec3(0.0f, 0.0f, 0.2f));
            const vec3 p = stage.at(r.position);
            fx.sound(Sound::FanShot);
            fx.streak(p, stage.at(r.position + 0.2f * r.velocity), 0.3f);
            fx.shake(0.25f);
            return;
        }
        if (!input.held)
            r.grabbed = false;
    }
    if (r.human > kTime) {
        result(0.0f, 1.0f);
        strike(stage, r, forgiven(stage, Rule::Flick, "[DRAG] grab the smoking rocket and pull it along the arrow") ? vec2(kAside, 3.0f) : vec2(0.0f));
        for (Rocket& other : m_rockets) {
            if (other.kind == Rocket::Kind::Captain && other.alive()) {
                strike(stage, other, {11.0f, 3.0f}, 0.2f);
            }
        }
    }
}

void Rockets::updateActs(Stage& stage, const Input& input, float dt)
{
    using Kind = Rocket::Kind;
    using State = Rocket::State;
    Fx& fx = stage.fx;
    bool pressed = input.pressed;
    bool minis = std::any_of(m_minis.begin(), m_minis.end(), [](const Mini& m) { return !m.gone; });
    bool waits = false; // for something of the player
    for (size_t i = 0; i < m_rockets.size(); ++i) { // friends last: a click belongs to the enemy beside them
        Rocket& r = m_rockets[i];
        if (r.state != State::Held || r.kind == Kind::Passenger)
            continue;
        switch (r.kind) {
        case Kind::Armoured:
            waits = true;
            m_hint = "[MOUSE] click it when the rings meet";
            updateRing(stage, r, pressed);
            break;
        case Kind::Split:
            waits = true;
            if (r.human > 0.25f) {
                openSplit(stage, r);
                minis = true;
            }
            break;
        case Kind::Dud:
            waits = true;
            m_hint = m_act == 3 ? "[DRAG] pull it along the arrow, onto the target" : "[DRAG] pull it along the arrow, at the captain";
            updateDud(stage, r, input, pressed);
            break;
        default:
            break;
        }
    }
    if (minis) {
        m_hint = m_sweepPassenger >= 0 ? "[DRAG] around the penguin, through all of them" : "[DRAG] hold the button, through all of them";
        waits = true;
        updateMinis(stage, input);
    }
    for (Rocket& r : m_rockets) {
        if (r.state != State::Held || r.kind != Kind::Passenger)
            continue;
        waits = true;
        r.near = 0.12f * smooth(r.human / 4.0f);
        const bool flying = std::any_of(m_rockets.begin(), m_rockets.end(), [&](const Rocket& o) { return &o != &r && (o.state == State::Fly || o.state == State::Waiting || o.state == State::Held); });
        if (pressed && m_sweepPassenger < 0 && onFriend(r, false)) {
            pressed = false;
            hurtPassenger(stage, r);
        } else if (r.human > 1.4f && !flying && !std::any_of(m_minis.begin(), m_minis.end(), [](const Mini& m) { return !m.gone; })) {
            const vec3 p = stage.at(r.position - vec3(0.0f, 3.2f, 0.0f));
            fx.word("THANKS!", p, hud::kGreen, 0.8f);
            fx.score(100, p);
            fx.sound(Sound::PowerUp, 0.6f);
            release(r, true);
            r.state = State::Gone;
        }
    }
    if (pressed && waits && !minis && std::any_of(m_rockets.begin(), m_rockets.end(), [](const Rocket& r) { return r.state == State::Held; }))
        fx.miss();
    if (waits && !minis)
        crawl(stage, 0.16f);

    // The captain is still there but the dud is gone: one more.
    const bool captain = std::any_of(m_rockets.begin(), m_rockets.end(), [](const Rocket& r) { return r.kind == Kind::Captain && r.state == State::Held && r.doomed < 0.0f; });
    const bool dud = std::any_of(m_rockets.begin(), m_rockets.end(), [](const Rocket& r) { return r.kind == Kind::Dud && r.alive(); });
    if (captain && !dud && m_duds == 1) {
        ++m_duds;
        launch(Kind::Dud, 2, {-6.0f, 8.5f, 5.0f}, 0.7f, 0.1f, 0.1f);
        fx.word("ONCE MORE!", stage.at({-6.0f, 14.0f, 5.0f}), hud::kGreen, 0.7f);
    }

    const bool busy = std::any_of(m_rockets.begin(), m_rockets.end(), [](const Rocket& r) { return r.alive(); });
    if (busy || minis || !m_chain.empty())
        return;
    m_pause += dt;
    if (m_pause < (m_act == kActs - 1 ? 1.7f : 0.75f))
        return;
    if (++m_act >= kActs)
        m_over = true;
    else
        startAct(stage);
}

// ---------------------------------------------------------------- round 3

void Rockets::poseGiant(const vec3& position, const vec3& forward, float t, const vec3& around)
{
    const float s = smooth(t);
    m_giant = glm::mix(m_wasPosition, position, s) + std::sin(glm::pi<float>() * s) * around;
    m_giantForward = turned(m_wasForward, forward, s);
    m_giantRoll = m_wasRoll * (1.0f - s);
}

mat4 Rockets::giantToPlayer() const
{
    const vec3 z = m_giantForward;
    vec3 y = kEye - m_giant;
    y = glm::normalize(y - glm::dot(y, z) * z);
    return mat4(glm::vec4(glm::cross(y, z), 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(m_giant, 1.0f));
}

vec3 Rockets::onGiant(float along, float height) const
{
    const mat4 m = giantToPlayer();
    vec3 side(m[0]);
    if (side.y < 0.0f)
        side = -side;
    const float r = hullAt(along) * m_giantScale;
    return m_giant + m_giantScale * along * m_giantForward + r * (std::sqrt(std::max(1.0f - height * height, 0.0f)) * vec3(m[1]) + height * side);
}

// The plates sit on the left flank of the rocket.
mat4 Rockets::platePose(int i) const
{
    const float on = m_big == Big::TakeOff ? hud::easeOutBack(glm::clamp((m_bigAge - 1.1f - 0.25f * static_cast<float>(i)) / 0.3f, 0.0f, 1.0f)) : 1.0f; // it puts them on
    mat4 m = giantFrame() * place({}, {0.0f, 0.0f, 90.0f}) * place({0.0f, 7.0f * (1.0f - on), kPlateAlong[static_cast<size_t>(i)]}) * glm::scale(mat4(1.0f), vec3(std::max(on, 0.01f)));
    if (i == m_plate) { // it follows the hand
        const float unit = unitsPerCanvas(plateAt(i));
        m = glm::translate(mat4(1.0f), 0.75f * unit * vec3(m_platePull.x, -m_platePull.y, 0.25f * glm::length(m_platePull))) * m;
    }
    return m;
}

void Rockets::dropPlate(int i, const vec3& velocity)
{
    const mat4 m = platePose(i);
    Piece piece{plateMesh(), vec3(m * glm::vec4(0.0f, 2.2f, 0.0f, 1.0f)), velocity, glm::normalize(vec3(velocity.y, -velocity.x, 0.4f * glm::length(velocity))), 0.0f, 9.0f, kGiantScale, 0.0f};
    piece.middle = {0.0f, 2.2f, 0.0f};
    piece.pose = glm::mat3(vec3(glm::normalize(m[0])), vec3(glm::normalize(m[1])), vec3(glm::normalize(m[2])));
    m_pieces.push_back(piece);
    m_plateGone[static_cast<size_t>(i)] = true;
}

void Rockets::updateBig(Stage& stage, const Input& input, float dt)
{
    Fx& fx = stage.fx;
    m_bigAge += dt;
    m_bigHuman += m_step;
    m_giantShudder = std::max(m_giantShudder - 3.0f * m_step, 0.0f);
    if (reading() && (m_big == Big::Plates || m_big == Big::Points || m_big == Big::Nose))
        m_bigHuman = std::min(m_bigHuman, 1.0f);
    const auto spare = [&](Rule rule, size_t part, const char* line) { // it only growls, and the same thing comes again
        if (!forgiven(stage, rule, line))
            return false;
        fx.miss();
        fx.sound(Sound::BossRoar, 0.7f);
        fx.word("GRRR!", stage.at(m_giant + vec3(0.0f, 5.0f, 4.0f)), hud::kViolet, 1.0f);
        fx.shake(0.4f);
        m_giantShudder = 1.0f;
        m_plate = -1;
        m_point = 0;
        m_bigHuman = 0.0f;
        ++m_fails[part];
        return true;
    };
    const auto ram = [&](Big next) { // it has had enough and charges
        m_after = next;
        m_plate = -1;
        m_point = 0;
        fx.miss();
        fx.sound(Sound::BossRoar, 0.8f);
        go(Big::Ram);
    };
    if (m_giantRibbon >= 0 && m_big != Big::Fireworks) {
        Ribbon& ribbon = m_ribbons[static_cast<size_t>(m_giantRibbon)];
        const vec3 tail = m_giant - 5.7f * m_giantScale * m_giantForward;
        if (ribbon.points.empty() || glm::distance(ribbon.points.back(), tail) > 2.6f) {
            ribbon.points.push_back(tail);
            ribbon.ages.push_back(0.0f);
        }
    }
    switch (m_big) {
    case Big::TakeOff: {
        const float t = m_bigAge;
        if (t < 0.9f) { // the figure on the roof wakes up
            m_giantShudder = 1.0f;
            fx.shake(1.6f * dt);
            if (std::floor(t * 14.0f) != std::floor((t - dt) * 14.0f))
                fx.puff(stage.at(m_giant - 7.0f * m_giantForward), stage.along({-3.0f, -2.0f, 3.0f}), 1.4f);
            break;
        }
        if (!m_bigAway) {
            m_bigAway = true;
            m_giantRibbon = addRibbon(1.8f);
            fx.word("IT'S ALIVE!", stage.at(m_giant), hud::kRed, 1.2f);
            fx.explosion(stage.at(m_giant - 5.0f * m_giantForward), 3.0f);
            fx.sound(Sound::BossRoar);
            fx.shake(0.6f);
        }
        const float s = std::min((t - 0.9f) / 1.1f, 1.0f);
        const vec3 before = m_giant;
        m_giant = glm::mix(glm::mix(kMascot, vec3(18.0f, 39.0f, -2.0f), s), glm::mix(vec3(18.0f, 39.0f, -2.0f), orbitAt(1.3f), s), s);
        if (glm::distance(before, m_giant) > 0.001f)
            m_giantForward = turned(m_giantForward, glm::normalize(m_giant - before), std::min(9.0f * dt, 1.0f));
        m_giantScale = glm::mix(kMascotScale, kGiantScale, smooth(s));
        for (int i = 0; i < 3; ++i) { // the plates snap on
            const float on = 1.35f + 0.25f * static_cast<float>(i);
            if (t >= on && t - dt < on) {
                fx.sparks(stage.at(plateAt(i)), stage.along({0.0f, 0.5f, 1.0f}), 10);
                fx.sound(Sound::TrackRepair, 0.6f);
            }
        }
        if (s >= 1.0f) {
            m_orbit = 1.3f;
            go(Big::Orbit);
        }
        break;
    }
    case Big::Orbit: { // once around the building, then to its place
        constexpr float kTime = 2.4f;
        const float t = std::min(m_bigAge / kTime, 1.0f);
        m_orbit = glm::mix(m_orbitFrom, m_orbitTo, glm::mix(t, smooth(t), 0.6f));
        const float blend = smooth(m_bigAge / 0.45f);
        m_giant = glm::mix(m_wasPosition, orbitAt(m_orbit), blend);
        m_giantForward = turned(m_wasForward, orbitWay(m_orbit, m_orbitTo > m_orbitFrom ? 1.0f : -1.0f), blend);
        m_giantRoll += 2.2f * dt;
        fx.speedLines(0.45f);
        m_hint = "[MOUSE] tag it while it flies!";
        if (input.pressed && m_giantShudder < 0.1f && hullGap(m_giant, m_giantForward, m_giantScale) < 25.0f) { // a bonus, so that nobody only waits
            const vec3 p = stage.at(underPointer(m_giant, m_giantForward, m_giantScale));
            fx.score(50, p);
            fx.sparks(p, stage.along({0.0f, 0.6f, 1.0f}), 20);
            fx.shatter(p, 1.6f, 10, mainColor(0), 0.9f);
            fx.word("TAG!", p, hud::kTeal, 0.6f);
            fx.sound(Sound::WeakHit, 0.7f);
            fx.shake(0.15f);
            m_giantShudder = 1.0f;
        }
        if (t >= 1.0f) {
            go(m_after);
            m_plate = -1;
            m_point = 0;
            m_push = 0.5f;
            fx.sound(Sound::Whirlpool, 0.6f);
            const size_t k = m_big == Big::Plates ? 0 : m_big == Big::Points ? 1 : 2;
            if (m_fails[k] == 0)
                teach(k == 0 ? kRipLesson : k == 1 ? kStrokeLesson : kHammerLesson);
        }
        break;
    }
    case Big::Plates: {
        const float kTime = m_tune.plates;
        const float arrive = std::min(m_bigAge / 0.6f, 1.0f);
        const vec3 place(0.0f, 13.2f, 2.0f + 2.0f * smooth(m_bigHuman / kTime));
        poseGiant(place + vec3(0.0f, 0.3f * std::sin(2.0f * m_bigHuman), 0.0f), glm::normalize(vec3(1.0f, 0.08f, 0.12f)), arrive, {0.0f, 4.0f, 4.0f});
        { // the flank with the plates turns to the player
            const mat4 level = frameOf(m_giant, m_giantForward, 0.0f, 1.0f);
            const vec3 out(giantToPlayer()[1]);
            const float turn = std::atan2(glm::dot(out, vec3(level[1])), glm::dot(out, vec3(level[0]))) - glm::pi<float>();
            m_giantRoll = m_wasRoll + std::remainder(turn - m_wasRoll, glm::two_pi<float>()) * smooth(arrive);
        }
        if (arrive < 1.0f)
            break;
        crawl(stage, 0.12f);
        m_hint = "[DRAG] pull the plates off along the arrows";
        m_fuse = 1.0f - m_bigHuman / kTime;
        if (input.pressed && m_plate < 0) {
            float nearest = 105.0f;
            for (int i = 0; i < 3; ++i) {
                const float d = m_plateGone[static_cast<size_t>(i)] ? 1e9f : distanceTo(plateAt(i));
                if (d < nearest) {
                    nearest = d;
                    m_plate = i;
                }
            }
            m_grabAt = m_pointer;
            m_platePull = {};
            if (m_plate >= 0)
                fx.sound(Sound::TrackRepair, 0.6f);
        }
        if (m_plate >= 0) {
            const vec2 way = kPlateWay[static_cast<size_t>(m_plate)];
            const float along = glm::dot(m_pointer - m_grabAt, way);
            m_platePull = way * glm::clamp(along, 0.0f, 160.0f);
            const vec3 p = stage.at(plateAt(m_plate));
            if (along > 40.0f && std::floor(m_human * 18.0f) != std::floor((m_human - m_step) * 18.0f))
                fx.sparks(p, stage.along({way.x, -way.y, 0.8f}), 3);
            if (along > 105.0f) {
                dropPlate(m_plate, vec3(26.0f * way.x, -20.0f * way.y + 9.0f, 5.0f));
                fx.score(150, p);
                fx.word("RRRIP!", stage.at(plateAt(m_plate) + vec3(4.5f * way.x, -4.5f * way.y, 0.0f)), hud::kOrange, 0.65f);
                fx.sparks(p, stage.along({way.x, -way.y, 0.8f}), 40);
                fx.shatter(p, 2.5f, 22, {0.7f, 0.8f, 0.95f}, 1.2f);
                fx.explosion(p, 1.3f);
                fx.sound(Sound::TrackBreak);
                fx.hitStop(0.08f);
                fx.shake(0.4f);
                m_giantShudder = 1.0f;
                m_plate = -1;
                if (m_plateGone[0] && m_plateGone[1] && m_plateGone[2]) {
                    result(1.5f * (swift() - 0.35f * static_cast<float>(m_fails[0])), 1.5f);
                    fx.impact(0.1f);
                    m_after = Big::Points;
                    go(Big::Shoved);
                }
                break;
            }
            if (!input.held)
                m_plate = -1;
        }
        if (m_big == Big::Plates && m_bigHuman > kTime && !spare(Rule::Rip, 0, "Once more:  [DRAG] pull the plates along the arrows")) {
            const bool again = ++m_fails[0] < 2;
            if (!again)
                result(0.0f, 1.5f);
            ram(again ? Big::Plates : Big::Points);
        }
        break;
    }
    case Big::Points: {
        const float kTime = m_tune.points;
        const float arrive = std::min(m_bigAge / 0.6f, 1.0f);
        m_pointFlip = -1.0f; // it now looks to the left, and the stroke still goes from left to right
        poseGiant(vec3(0.0f, 13.2f + 0.3f * std::sin(2.0f * m_bigHuman), 2.0f + 2.0f * smooth(m_bigHuman / kTime)), glm::normalize(vec3(-1.0f, 0.12f, 0.1f)), arrive, {0.0f, 4.0f, 4.0f});
        if (arrive < 1.0f)
            break;
        crawl(stage, 0.08f);
        m_hint = "[DRAG] hold the button, from 1 to 6";
        m_fuse = 1.0f - m_bigHuman / kTime;
        if (input.held) {
            while (m_point < 6 && strokeTo(pointAt(m_point)) < kReach) {
                const vec3 p = stage.at(pointAt(m_point));
                ++m_point;
                fx.sparks(p, stage.along({0.0f, 0.5f, 1.0f}), 12);
                fx.sound(Sound::WeakHit, 0.7f);
                fx.score(40, p);
                fx.shake(0.1f);
            }
        } else if (m_heldBefore && m_point > 0) { // whoever lets go does not have to begin again
            m_point = std::max(m_point - stage.pick(0, 0, 1), 0);
            ++m_resets;
            fx.miss();
            fx.sound(Sound::TrackBreak, 0.5f);
        }
        if (m_point == 6) {
            result(1.5f * (swift() - 0.12f * static_cast<float>(m_resets) - 0.35f * static_cast<float>(m_fails[1])), 1.5f);
            for (int i = 0; i < 6; ++i)
                m_chain.push_back({0.02f + 0.075f * static_cast<float>(i), pointAt(i), 3, i % kPaints});
            fx.word("KRAKOOM!", stage.at(m_giant + vec3(0.0f, 5.0f, 5.0f)), hud::kGold, 1.2f);
            fx.impact(0.14f);
            fx.hitStop(0.12f);
            fx.flash({1.0f, 0.9f, 0.5f}, 0.2f);
            fx.sound(Sound::Thunder);
            fx.shake(0.7f);
            m_giantShudder = 1.0f;
            m_after = Big::Nose;
            go(Big::Stagger);
        } else if (m_bigHuman > kTime && !spare(Rule::Stroke, 1, "Once more:  [DRAG] hold the button, from 1 to 6")) {
            const bool again = ++m_fails[1] < 2;
            if (!again)
                result(0.0f, 1.5f);
            ram(again ? Big::Points : Big::Nose);
        }
        break;
    }
    case Big::Nose: { // it pushes against the player, who pushes back
        const float arrive = std::min(m_bigAge / 0.45f, 1.0f);
        const float close = 1.0f - glm::clamp(m_push, 0.0f, 1.0f);
        const vec3 place = glm::mix(vec3(1.0f, 25.7f, 1.5f), vec3(0.6f, 20.5f, 4.0f), close); // from above, clear of the roof
        m_leaned = arrive < 1.0f ? place : m_leaned + (place - m_leaned) * std::min(14.0f * m_step, 1.0f);
        poseGiant(m_leaned, facing(m_leaned, -0.3f, -0.25f), arrive, {0.0f, 5.0f, 9.0f});
        if (arrive < 1.0f)
            break;
        crawl(stage, 0.3f);
        fx.speedLines(0.7f);
        m_hint = "[MOUSE] [MOUSE] [MOUSE] hammer the nose!";
        if (m_bigHuman > 1.8f)
            m_push -= m_tune.drain * m_step;
        if (input.pressed && hullGap(m_giant, m_giantForward, m_giantScale, false, 1.9f) < 18.0f) {
            m_push += m_tune.push;
            m_giantShudder = 1.0f;
            const vec3 p = stage.at(underPointer(m_giant, m_giantForward, m_giantScale, 1.9f));
            fx.sparks(p, stage.along(m_giantForward), 12);
            fx.shatter(p, 0.8f, 5, {1.0f, 0.75f, 0.2f}, 0.7f);
            fx.score(15, p);
            fx.shake(0.16f);
            fx.sound(Sound::MonsterHurt, 0.5f);
        }
        if (m_push >= 1.0f) {
            fx.word("CRACK!", stage.at(m_giant + 12.0f * m_giantForward), hud::kOrange, 1.2f);
            fx.hitStop(0.08f);
            fx.sound(Sound::TrackBreak);
            m_ring = -0.45f;
            teach(kFinishLesson);
            go(Big::Ring);
        } else if (m_push <= 0.0f && spare(Rule::Hammer, 2, "Faster!  [MOUSE] [MOUSE] [MOUSE] keep clicking its nose")) {
            m_push = 0.5f;
        } else if (m_push <= 0.0f) {
            ++m_fails[2];
            m_push = 0.5f;
            if (m_fails[2] >= 2)
                result(0.0f, 1.5f);
            ram(m_fails[2] < 2 ? Big::Nose : Big::Spiral); // the second time its own nose breaks
        }
        break;
    }
    case Big::Ring: {
        const vec3 place = vec3(1.0f, 25.7f, 1.5f) + 0.25f * vec3(std::sin(2.6f * m_bigHuman), std::sin(3.7f * m_bigHuman), 0.0f); // dazed
        poseGiant(place, facing(place, -0.3f, -0.25f), m_bigHuman / 0.35f);
        crawl(stage, 0.1f);
        m_hint = "[MOUSE] once, when the rings meet!";
        m_ring = reading() ? std::min(m_ring + m_step, 0.0f) : m_ring + m_step;
        const float off = m_ring - m_tune.ring;
        const vec3 nose = m_giant + 4.6f * m_giantScale * m_giantForward;
        const bool meant = input.pressed && hullGap(m_giant, m_giantForward, m_giantScale, false, 1.5f) < 30.0f;
        if (meant && std::abs(off) < m_tune.good) {
            const bool perfect = std::abs(off) < m_tune.perfect;
            result(1.5f * ((perfect ? 1.0f : 0.85f) - 0.25f * static_cast<float>(m_ringTries) - 0.35f * static_cast<float>(m_fails[2])), 1.5f);
            fx.score(perfect ? 600 : 400, stage.at(nose));
            fx.word(perfect ? "PERFECT!" : "GOTCHA!", stage.at(nose), hud::kGold, 1.6f);
            fx.impact(0.2f);
            fx.hitStop(0.15f);
            fx.flash({1.0f, 1.0f, 0.9f}, 0.25f);
            fx.explosion(stage.at(nose), 3.0f);
            fx.sound(Sound::WeakHit);
            fx.sound(Sound::MonsterDown);
            fx.shake(0.9f);
            fx.slowMotion(0.25f, 0.35f);
            go(Big::Spiral);
        } else if ((meant && m_ring > kRingEarly * m_tune.ring) || off > m_tune.good) {
            fx.word(off > 0.0f ? "TOO LATE!" : "TOO SOON!", stage.at(nose), hud::kViolet, 0.8f);
            fx.miss();
            m_ring = -0.35f;
            if (++m_ringTries >= m_tune.last) {
                result(0.2f, 1.5f);
                ram(Big::Spiral); // finishes itself on the player
            }
        }
        break;
    }
    case Big::Ram: { // draws back, then comes straight at the player
        constexpr float kCrouch = 0.5f;
        const vec3 eye = eyeNow();
        m_giantShudder = std::max(m_giantShudder, 0.5f);
        if (m_bigAge < kCrouch) {
            const vec3 place(0.0f, 21.0f, 3.0f);
            poseGiant(place, glm::normalize(eye - place), m_bigAge / kCrouch);
            break;
        }
        const float nose = 4.7f * m_giantScale;
        const vec3 before = m_giant + nose * m_giantForward;
        m_giantForward = glm::normalize(eye - m_giant);
        m_giant += std::min(10.0f + 160.0f * (m_bigAge - kCrouch), 70.0f) * dt * m_giantForward;
        fx.speedLines(1.0f);
        const vec3 now = m_giant + nose * m_giantForward;
        if (distance(before, now, eye) > kContact)
            break;
        const vec3 p = stage.at(now);
        fx.explosion(stage.at(now - 5.0f * m_giantForward), 1.6f);
        fx.sparks(p, stage.along(-m_giantForward), 30);
        fx.word("RAMMED!", p, hud::kRed, 1.3f);
        fx.hurt(p);
        fx.hitStop(0.12f);
        fx.shake(0.6f);
        if (m_after == Big::Points) { // the blow shakes off what is left of the armour
            for (int i = 0; i < 3; ++i) {
                if (!m_plateGone[static_cast<size_t>(i)])
                    dropPlate(i, vec3(9.0f * static_cast<float>(i - 1), 16.0f, -6.0f));
            }
        }
        m_rammed = true;
        go(m_after == Big::Spiral ? Big::Spiral : Big::Shoved);
        break;
    }
    case Big::Stagger: // held up while its weak points go off
        m_giantShudder = 1.0f;
        m_giant.y += 1.2f * dt;
        if (m_bigAge > 0.62f)
            go(Big::Shoved);
        break;
    case Big::Shoved: { // away from the player, tumbling
        const float t = std::min(m_bigAge / (m_rammed ? 0.95f : 0.75f), 1.0f);
        const vec3 away = orbitAt(orbitStart());
        const float out = 1.0f - (1.0f - t) * (1.0f - t);
        const vec3 over = m_rammed ? vec3(0.0f, 36.0f, 8.0f) : vec3(0.95f * away.x, 24.0f, 12.0f); // bounces off, up and back; or clear of the stalls
        m_giant = glm::mix(glm::mix(m_wasPosition, over, out), glm::mix(over, away, out), out);
        m_giantForward = turned(m_wasForward, orbitWay(orbitStart(), m_after == Big::Points ? -1.0f : 1.0f), smooth(t));
        m_giantRoll += 9.0f * dt * (1.0f - smooth(t));
        if (t >= 1.0f && m_chain.empty()) {
            m_orbit = orbitStart();
            m_rammed = false;
            go(Big::Orbit);
        }
        break;
    }
    case Big::Spiral: {
        constexpr float kTime = 2.5f;
        const float t = std::min(m_bigAge / kTime, 1.0f);
        const float a = 1.2f + 15.0f * t * t, r = 3.0f + 8.0f * std::sin(3.14159f * std::min(1.2f * t, 1.0f));
        const vec3 before = m_giant, goal(r * std::sin(a), 23.0f + 23.0f * t * t, 6.0f - 4.0f * t + 0.4f * r * std::cos(a));
        m_giant = glm::mix(m_wasPosition, goal, smooth(4.0f * t));
        const vec3 way = m_giant - before;
        if (glm::length(way) > 0.001f)
            m_giantForward = glm::normalize(m_giantForward + std::min(7.0f * dt, 0.6f) * (glm::normalize(way) + vec3(0.0f, 0.5f, 0.0f)));
        m_giantRoll += 6.0f * dt;
        fx.speedLines(0.6f * t);
        if (std::floor(m_bigAge * 9.0f) != std::floor((m_bigAge - dt) * 9.0f)) { // it falls to bits on the way
            const vec3 p = m_giant + m_giantScale * (stage.rng.range(-3.5f, 3.0f) * m_giantForward + 1.7f * glm::normalize(vec3(std::sin(9.0f * m_bigAge), std::cos(9.0f * m_bigAge), 0.6f)));
            fx.explosion(stage.at(p), stage.rng.range(1.0f, 1.8f));
            fx.shatter(stage.at(p), 1.5f, 8, mainColor(m_fired++ % kPaints), 1.0f);
            fx.soundAt(Sound::Explosion, stage.at(p), 0.3f);
        }
        if (t >= 1.0f) {
            const vec3 p = stage.at(m_giant);
            fx.impact(0.2f);
            fx.hitStop(0.15f);
            fx.flash({1.0f, 0.95f, 0.75f}, 0.35f);
            fx.shake(1.0f);
            m_blooms.push_back({m_giant, 34.0f, 0, 0.0f});
            m_blooms.push_back({m_giant, 21.0f, 1, -0.12f});
            fx.explosion(p, 7.0f);
            fx.explosion(p, 4.0f);
            for (int i = 0; i < kPaints; ++i)
                fx.shatter(p, 5.0f, 40, mainColor(i), 1.6f);
            fx.word("KABOOOOM!", stage.at(m_giant - vec3(0.0f, 17.0f, 0.0f)), hud::kRed, 1.6f);
            fx.sound(Sound::Explosion);
            fx.sound(Sound::Thunder);
            fx.slowMotion(0.3f, 0.6f);
            for (int i = 0; i < 4; ++i)
                scatter(m_giant, i, 1.8f, stage.rng, mat4(0.0f));
            for (int i = 0; i < 40; ++i) { // rays all around
                const float z = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / 40.0f, turn = 2.39996f * static_cast<float>(i), wide = std::sqrt(1.0f - z * z);
                const vec3 ray(wide * std::cos(turn), z, wide * std::sin(turn));
                fx.streak(p + 5.0f * ray, p + 38.0f * ray, 0.9f);
            }
            for (int i = 0; i < 6; ++i) // the blow reaches the sea
                fx.ripple(stage.at({20.0f * std::sin(1.047f * static_cast<float>(i)), 0.0f, 20.0f * std::cos(1.047f * static_cast<float>(i))}), 7.0f, -3.0f);
            m_ribbons[static_cast<size_t>(m_giantRibbon)].live = false;
            m_fired = 0;
            go(Big::Fireworks);
        }
        break;
    }
    case Big::Fireworks:
        if (m_fired < 23 && m_bigAge > 0.12f + 0.135f * static_cast<float>(m_fired)) { // two rings, then a crown
            const float a = 2.39996f * static_cast<float>(m_fired), r = m_fired < 8 ? 12.0f : 22.0f;
            const vec3 p(r * std::cos(a), 40.0f + 0.55f * r * std::sin(a), -9.0f + stage.rng.range(-5.0f, 5.0f));
            fx.firework(stage.at(p), 1.2f * mainColor(m_fired % kPaints));
            m_blooms.push_back({p, stage.rng.range(10.0f, 15.0f), m_fired % kPaints, 0.0f});
            fx.shake(0.12f);
            ++m_fired;
        }
        if (m_bigAge > 0.8f && m_bigAge < 5.0f)
            m_hint = "[MOUSE] light up the sky!";
        if (input.pressed && m_bigAge > 0.3f && m_own < 16) { // the player has earned the rest of the show
            const vec3 p = m_aim.origin + 50.0f * glm::normalize(m_aim.direction);
            const int paint = (m_own++ * 5 + 2) % kPaints;
            fx.streak(stage.at(kDrum + vec3(0.0f, 9.0f, 0.0f)), stage.at(p), 0.35f);
            fx.firework(stage.at(p), 1.2f * mainColor(paint));
            m_blooms.push_back({p, 15.0f, paint, 0.0f});
            m_blooms.push_back({p, 7.5f, (paint + 3) % kPaints, -0.1f});
            fx.score(25, stage.at(p));
            fx.shake(0.15f);
        }
        if (m_bigAge > 5.4f)
            m_over = true;
        break;
    }
    if (m_giantRibbon >= 0 && m_big != Big::Fireworks && m_big != Big::TakeOff && std::floor(m_age * 20.0f) != std::floor((m_age - dt) * 20.0f))
        fx.trail(stage.at(m_giant - 6.2f * m_giantScale * m_giantForward), 1.4f);
}

// ---------------------------------------------------------------- pictures

void Rockets::addBuilding(World& world, const Stage& stage, float restored) const
{
    const float life = std::max(restored, m_life);
    const float ruin = 1.0f - smooth(life);
    const float t = stage.time * (life > 0.05f ? 1.0f : 0.0f);
    const mat4& pad = stage.pad;
    const auto add = [&](const Mesh& mesh, const mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool shines = false) { world.props.push_back(meshProp(mesh, pad * m, tint, shines)); };
    const mat4 raft = place({0.0f, swellAt(stage.time), 0.0f});
    add(deckMesh(), raft);
    const mat4 front = raft * place({0.0f, 0.0f, -15.5f}, {0.0f, 0.0f, 0.0f});
    add(frontMesh(), front);
    for (int odd = 0; odd < 2; ++odd) {
        const bool on = life > 0.3f && (std::fmod(3.0f * t, 2.0f) < 1.0f) == (odd == 0);
        const vec3 lit = on ? vec3(2.2f, 1.55f, 0.5f) : vec3(0.8f, 0.42f, 0.1f);
        add(bulbMesh(odd), front, life > 0.3f ? glm::vec4(lit, 1.0f) : glm::vec4(0.55f, 0.5f, 0.45f, 1.0f), life > 0.3f);
    }
    // The drum with the noses of those that wait inside.
    const float turn = m_active ? m_drumTurn : 0.5f * life * t;
    const mat4 drum = raft * place(kDrum + vec3(0.0f, -1.6f * ruin, 0.0f), {5.0f * ruin, 0.0f, 0.0f}) * glm::rotate(mat4(1.0f), -turn, vec3(0, 0, 1));
    add(drumMesh(), drum);
    for (int i = 0; i < 6; ++i) {
        if (ruin > 0.5f && i % 3 == 1)
            continue;
        const float a = 1.0472f * static_cast<float>(i);
        const float push = 0.35f * life * std::max(std::sin(1.7f * t + 2.0f * a), 0.0f);
        const mat4 m = drum * place({3.95f * std::sin(a), 3.95f * std::cos(a), 1.6f + push}) * glm::rotate(mat4(1.0f), turn, vec3(0, 0, 1));
        add(rocketMesh(i, Mood::Friendly), glm::scale(m, vec3(0.56f)));
    }
    // Lettering, which hangs from one end in the ruin.
    add(signMesh(), raft * place({0.0f, 21.2f + 0.15f * life * std::sin(2.0f * t), -13.6f}) * place({-10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -17.0f * ruin}) * place({10.0f, 0.0f, 0.0f}));
    if (!m_bigAway) {
        const vec3 way = glm::normalize(vec3(0.75f, 0.55f - 0.9f * ruin, 0.35f));
        const float shake = m_active && m_round == 2 && m_big == Big::TakeOff ? 0.18f * std::sin(70.0f * m_bigAge) : 0.0f;
        add(rocketMesh(0, Mood::Angry), raft * frameOf(kMascot + vec3(shake, -0.8f * ruin, shake), way, 0.12f * life * std::sin(1.3f * t), kMascotScale));
    }
    for (int i = 0; i < 2; ++i) {
        add(stallMesh(0), raft * stallPose(i));
        add(stallMesh(1), raft * canopyPose(i, life, t));
        add(targetMesh(), raft * targetPose(i, life, t, i == 0 ? m_targetHit : 0.0f)); // the left one is what the duds are thrown at
    }
    for (int i = 0; i < 5; ++i) { // ducks swim along behind the counter, dive at its end and come up at the other
        if (ruin > 0.5f && i % 2)
            continue;
        const float n = static_cast<float>(i), run = std::fmod(0.05f * t + 0.2f * n, 1.0f), x = 25.0f * (run - 0.5f);
        const float dive = smooth((std::abs(x) - 10.6f) / 1.7f), wave = std::sin(5.0f * t + n);
        const float tip = ruin > 0.5f ? 14.0f * (n - 2.0f) : 7.0f * wave - 38.0f * dive * (1.0f - dive) * 4.0f * (x > 0.0f ? 1.0f : -1.0f);
        add(duckMesh(), raft * place({x, 4.95f + 0.16f * std::abs(wave) - 2.35f * dive, 0.6f}, {0.0f, 0.0f, tip}));
    }
}

void Rockets::addActors(World& world, const Stage& stage) const
{
    const mat4& pad = stage.pad;
    const auto add = [&](const Mesh& mesh, const mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool shines = false) { world.props.push_back(meshProp(mesh, pad * m, tint, shines)); };
    const auto flame = [&](const mat4& rocket, float length, float phase) {
        const float flicker = 1.0f + 0.22f * std::sin(31.0f * m_human + phase) + 0.12f * std::sin(53.0f * m_human + phase);
        const mat4 at = rocket * place({0.0f, 0.0f, -4.85f});
        add(flameMesh(false), glm::scale(at, vec3(1.15f, 1.15f, length * flicker)), {1.0f, 1.0f, 1.0f, 1.0f}, true);
        add(flameMesh(true), glm::scale(at, vec3(1.15f, 1.15f, 0.72f * length * flicker)), {1.0f, 1.0f, 1.0f, 0.0f}, true);
    };
    const auto penguin = [&](const mat4& p) {
        add(penguinMesh(), p);
        for (const float side : {-1.0f, 1.0f})
            add(flipperMesh(), p * place({1.0f * side, 0.65f, 0.0f}, {0.0f, 0.0f, -side * (42.0f + 32.0f * std::sin(13.0f * m_human + side))}));
    };
    for (const Rocket& r : m_rockets) {
        if (!r.alive() || r.state == Rocket::State::Waiting)
            continue;
        const mat4 m = r.frame();
        const bool passenger = r.kind == Rocket::Kind::Passenger;
        const Mood mood = passenger ? Mood::Friendly : r.kind == Rocket::Kind::Dud || r.hits > 0 ? Mood::Dizzy : Mood::Angry;
        glm::vec4 tint(1.0f);
        if (r.kind == Rocket::Kind::Dud)
            tint = {0.72f, 0.7f, 0.78f, 1.0f};
        if (r.shudder > 0.6f)
            tint = {1.8f, 1.6f, 1.3f, 1.0f};
        add(rocketMesh(r.paint, mood), m, tint);
        if (r.kind == Rocket::Kind::Armoured || r.kind == Rocket::Kind::Captain)
            add(armourMesh(), m, r.kind == Rocket::Kind::Captain ? glm::vec4(1.5f, 1.05f, 0.35f, 1.0f) : tint);
        if (r.kind != Rocket::Kind::Dud)
            flame(m, r.state == Rocket::State::Strike && r.age > 0.3f ? 6.0f : 3.6f, r.hold.x);
        if (passenger) {
            const vec3 seat = seatOf(r), look = kEye - seat;
            penguin(frameOf(seat, vec3(look.x, 0.0f, look.z), 0.12f * std::sin(6.0f * m_human), 1.25f * r.scale));
        }
    }
    for (const Rocket& r : m_runaways) {
        add(rocketMesh(r.paint, Mood::Friendly), r.frame());
        flame(r.frame(), 5.0f, r.hold.x);
    }
    for (const Floater& f : m_floaters) { // the parachute opens after a small jump
        const vec3 look = kEye - f.position;
        const float open = hud::easeOutBack(glm::clamp((f.age - 0.25f) / 0.35f, 0.0f, 1.0f));
        const mat4 p = frameOf(f.position, vec3(look.x, 0.0f, look.z), 0.16f * std::sin(2.4f * f.age), f.scale);
        penguin(p);
        if (open > 0.0f)
            add(parachuteMesh(), p * place({0.0f, 1.5f + 4.5f * open, 0.0f}) * glm::scale(mat4(1.0f), vec3(0.3f + 0.7f * open, open, 0.3f + 0.7f * open)));
    }
    for (const Mini& mini : m_minis) {
        if (mini.gone)
            continue;
        const vec3 way = m_dive >= 0.0f ? mini.aim : facing(mini.position, 0.5f * std::sin(3.0f * m_human + mini.goal.x), 0.0f);
        add(miniMesh(mini.paint), glm::scale(frameOf(mini.position, way, 0.3f * std::sin(5.0f * m_human + mini.goal.x), 1.0f), vec3(1.15f)));
    }
    for (const Bloom& b : m_blooms) {
        if (b.age >= 0.0f)
            add(bloomMesh(std::min(static_cast<int>(b.age / kBloomLife * kBloomSteps), kBloomSteps - 1)), glm::scale(place(b.position), vec3(b.radius)), glm::vec4(1.5f * mainColor(b.paint) + 0.05f, 1.0f), true);
    }
    for (const Piece& p : m_pieces)
        add(p.mesh, glm::scale(glm::rotate(glm::translate(mat4(1.0f), p.position), p.angle, p.axis) * mat4(p.pose), vec3(p.scale * std::min((kPieceLife - p.age) / 0.35f, 1.0f))) * glm::translate(mat4(1.0f), -p.middle));

    if (m_bigAway && m_big != Big::Fireworks) {
        const float shake = 0.35f * m_giantShudder;
        const vec3 at = m_giant + shake * vec3(std::sin(61.0f * m_human), std::cos(53.0f * m_human), 0.0f);
        const mat4 m = frameOf(at, m_giantForward, m_giantRoll, m_giantScale);
        const bool beaten = m_big == Big::Spiral;
        add(rocketMesh(0, beaten ? Mood::Dizzy : Mood::Angry), m, m_giantShudder > 0.75f ? glm::vec4(1.7f, 1.5f, 1.3f, 1.0f) : glm::vec4(1.0f));
        flame(m, beaten ? 5.0f : 3.4f, 0.0f);
        for (int i = 0; i < 3; ++i) {
            if (!m_plateGone[static_cast<size_t>(i)])
                add(plateMesh(), glm::translate(mat4(1.0f), at - m_giant) * platePose(i), i == m_plate ? glm::vec4(1.4f, 1.3f, 1.1f, 1.0f) : glm::vec4(1.0f));
        }
        if (m_big == Big::Points) {
            for (int i = 0; i < 6; ++i)
                add(lampMesh(), glm::scale(glm::translate(mat4(1.0f), pointAt(i)), vec3(0.62f)), i < m_point ? glm::vec4(0.4f, 2.0f, 1.8f, 1.0f) : glm::vec4(2.2f, 1.3f, 0.2f, 1.0f), true);
        }
    }

    for (const Ribbon& r : m_ribbons) { // fat comic smoke, wide where it is old
        if (r.points.size() < 3)
            continue;
        std::vector<vec3> points;
        std::vector<float> radii;
        const auto flush = [&] {
            if (points.size() > 2) {
                radii.front() = radii.back() = 0.05f;
                world.dynamicMeshes.push_back(tube(points, radii, 9, toLinear(0xFFF4E2)));
            }
            points.clear();
            radii.clear();
        };
        constexpr int kSpans = 3; // it flies far in one step: a smooth curve goes through the points
        const int last = static_cast<int>(r.points.size()) - 1;
        const auto point = [&](int i) { return r.points[static_cast<size_t>(glm::clamp(i, 0, last))]; };
        for (int k = 0; k <= last * kSpans; ++k) {
            const int i = std::min(k / kSpans, last - 1);
            const float t = static_cast<float>(k - i * kSpans) / kSpans;
            const vec3 a = point(i - 1), b = point(i), c = point(i + 1), d = point(i + 2);
            const vec3 p = 0.5f * (2.0f * b + t * (c - a) + t * t * (2.0f * a - 5.0f * b + 4.0f * c - d) + t * t * t * (3.0f * b - a - 3.0f * c + d));
            const float old = glm::mix(r.ages[static_cast<size_t>(i)], r.ages[static_cast<size_t>(i + 1)], t) / 1.5f;
            const float lump = 0.75f + 0.45f * std::abs(std::sin(0.75f * static_cast<float>(k) + 9.0f * r.points[0].x));
            const float clear = smooth((glm::distance(p, kEye) - 11.0f) / 11.0f); // thin in front of the player
            if (clear < 0.04f) { // and not even a thread close to the eye
                flush();
                continue;
            }
            points.push_back(stage.at(p + vec3(0.0f, 1.2f * old, 0.0f)));
            radii.push_back(0.05f + clear * r.width * lump * (0.4f + 0.75f * std::sin(3.14159f * std::min(0.12f + 0.88f * old, 1.0f))));
        }
        flush();
    }
}

ImVec2 at(const hud::Canvas& c, const Stage& stage, const vec3& p) { return c.project(stage.at(p)).position; }

void circle(const hud::Canvas& c, const ImVec2& p, float radius, ImU32 color, float thick, float alpha = 1.0f)
{
    c.list->AddCircle(p, radius * c.u, hud::withAlpha(hud::kInk, alpha), 48, (thick + 5.0f) * c.u);
    c.list->AddCircle(p, radius * c.u, hud::withAlpha(color, alpha), 48, thick * c.u);
}
// A weak point: a ring with ticks that turn, and a sign in the middle.
void mark(const hud::Canvas& c, const ImVec2& p, float radius, ImU32 color, const char* sign, float turn, bool strong)
{
    c.list->AddCircleFilled(p, radius * c.u, hud::withAlpha(strong ? color : hud::kInk, strong ? 0.42f : 0.38f), 40);
    circle(c, p, radius, color, strong ? 6.0f : 4.0f);
    for (int i = 0; i < 4; ++i) {
        const float a = turn + 1.5708f * static_cast<float>(i);
        const ImVec2 d(std::cos(a), std::sin(a));
        const float from = (radius + 2.0f) * c.u, to = (radius + 13.0f) * c.u;
        c.list->AddLine(ImVec2(p.x + from * d.x, p.y + from * d.y), ImVec2(p.x + to * d.x, p.y + to * d.y), hud::kInk, 9.0f * c.u);
        c.list->AddLine(ImVec2(p.x + from * d.x, p.y + from * d.y), ImVec2(p.x + (to - 2.0f * c.u) * d.x, p.y + (to - 2.0f * c.u) * d.y), color, 5.0f * c.u);
    }
    if (sign)
        c.text(p.x, p.y - 0.72f * radius * c.u, 1.4f * radius * c.u, strong ? hud::kPaper : IM_COL32(230, 214, 200, 255), sign, hud::Canvas::Align::Center);
}
void closing(const hud::Canvas& c, const ImVec2& p, float ring, float size, const Tuning& tune)
{
    if (ring < 0.0f)
        return;
    const float off = ring - tune.ring;
    const bool now = std::abs(off) < tune.good;
    c.list->AddCircleFilled(p, size * c.u, hud::withAlpha(now ? hud::kGreen : hud::kInk, now ? 0.55f : 0.3f), 48);
    circle(c, p, size, now ? hud::kGreen : hud::kPaper, 6.0f);
    circle(c, p, size * (1.0f + 2.1f * std::max(-off, -0.12f) / tune.ring), now ? hud::kGold : hud::kRed, 7.0f);
    if (now) // beside the sight of the player, which lies in the middle
        c.text(p.x, p.y - (size + 50.0f) * c.u, 40.0f * c.u, hud::kPaper, "NOW!", hud::Canvas::Align::Center);
}
void wayArrow(const hud::Canvas& c, const ImVec2& from, const vec2& way, float length, ImU32 color)
{
    const ImVec2 a(from.x + 30.0f * c.u * way.x, from.y + 30.0f * c.u * way.y), b(from.x + length * c.u * way.x, from.y + length * c.u * way.y);
    c.list->AddLine(a, b, hud::kInk, 20.0f * c.u);
    c.list->AddLine(a, b, color, 11.0f * c.u);
    c.arrow(b, way, 24.0f * c.u, color);
}

void Rockets::drawHud(const hud::Canvas& c, const Stage& stage) const
{
    const float u = c.u;
    const float pulse = 0.5f + 0.5f * std::sin(9.0f * m_human);
    if (m_round == 0 && m_phase == Phase::Window && m_salvo == kHop && m_next < kHops) {
        const ImVec2 p = at(c, stage, spotAt(m_spots[static_cast<size_t>(m_next)])), q = at(c, stage, m_hopFrom);
        if (m_hopHuman < 0.4f) { // the bolt shows the eye where to go
            const float head = std::min(m_hopHuman / kHopFlight, 1.0f), alpha = 1.0f - smooth((m_hopHuman - 0.18f) / 0.22f);
            std::array<ImVec2, 9> bolt;
            for (size_t i = 0; i < bolt.size(); ++i) {
                const float t = head * static_cast<float>(i) / static_cast<float>(bolt.size() - 1);
                const float off = i == 0 || i + 1 == bolt.size() ? 0.0f : (i % 2 ? 17.0f : -17.0f) * u * (0.7f + 0.3f * std::sin(70.0f * m_human + static_cast<float>(i)));
                bolt[i] = ImVec2(glm::mix(q.x, p.x, t) + off, glm::mix(q.y, p.y, t) + off);
            }
            c.list->AddPolyline(bolt.data(), static_cast<int>(bolt.size()), hud::withAlpha(hud::kInk, alpha), 21.0f * u);
            c.list->AddPolyline(bolt.data(), static_cast<int>(bolt.size()), hud::withAlpha(hud::kGold, alpha), 13.0f * u);
            c.list->AddPolyline(bolt.data(), static_cast<int>(bolt.size()), hud::withAlpha(hud::kPaper, alpha), 5.0f * u);
        }
        if (m_hopHuman > kHopFlight) {
            circle(c, p, 38.0f + 62.0f * m_fuse, m_fuse < 0.35f ? hud::kRed : hud::kPaper, 5.0f); // the time that is left
            mark(c, p, 36.0f + 5.0f * pulse, hud::kRed, "!", 4.0f * m_human, true);
        }
        for (int i = 0; i < kHops; ++i) { // how many are left
            const ImVec2 dot(0.5f * c.width + 34.0f * u * (static_cast<float>(i) - 0.5f * (kHops - 1)), 76.0f * u);
            c.list->AddCircleFilled(dot, 12.0f * u, hud::kInk, 20);
            c.list->AddCircleFilled(dot, 8.0f * u, m_spots[static_cast<size_t>(i)].hit ? hud::kGreen : i < m_next ? hud::kViolet : i == m_next ? hud::kGold : IM_COL32(110, 98, 124, 255), 20);
        }
    }
    if (m_round == 0 && m_phase == Phase::Window && m_salvo != kHop) {
        const bool hidden = m_salvo == kMemory && (m_phaseHuman > m_tune.show || m_next > 0) && m_peek <= 0.0f;
        for (size_t k = m_spots.size(); k-- > 0;) {
            const Spot& s = m_spots[k];
            const ImVec2 p = at(c, stage, spotAt(s));
            if (s.hit) {
                c.list->AddCircleFilled(p, 19.0f * u, hud::kInk, 24);
                c.list->AddCircleFilled(p, 14.0f * u, hud::kGreen, 24);
                continue;
            }
            const char number[2] = {hidden ? '?' : static_cast<char>('1' + k), 0};
            const bool next = !hidden && static_cast<int>(k) == m_next;
            const float drop = 1.0f + 1.6f * (1.0f - smooth(m_phaseHuman / 0.25f)); // they snap into place
            mark(c, p, (next ? 36.0f + 5.0f * pulse : 33.0f) * drop, next ? hud::kRed : hidden ? hud::kViolet : hud::kOrange, number, 1.6f * m_human, next || hidden);
        }
    }
    if (m_round == 1) {
        for (const Rocket& r : m_rockets) {
            if (r.state != Rocket::State::Held)
                continue;
            const ImVec2 p = at(c, stage, r.position);
            if (r.kind == Rocket::Kind::Armoured)
                closing(c, p, r.ring, kRingRadius, m_tune);
            if (r.kind == Rocket::Kind::Passenger) {
                const ImVec2 b(p.x, p.y + 112.0f * u); // below, where it hides nobody
                c.list->AddTriangleFilled(ImVec2(b.x - 13.0f * u, b.y - 20.0f * u), ImVec2(b.x + 13.0f * u, b.y - 20.0f * u), ImVec2(b.x, b.y - 48.0f * u), hud::kInk);
                c.slab(b.x - 74.0f * u, b.y - 24.0f * u, 148.0f * u, 48.0f * u, hud::kInk);
                c.slab(b.x - 69.0f * u, b.y - 19.0f * u, 138.0f * u, 38.0f * u, hud::kGreen);
                c.text(b.x, b.y - 14.0f * u, 28.0f * u, hud::kPaper, "FRIEND!", hud::Canvas::Align::Center);
            }
            if (r.kind == Rocket::Kind::Captain && r.doomed < 0.0f)
                mark(c, p, 46.0f, hud::kGold, "!", 0.8f * m_human, true);
            if (r.kind == Rocket::Kind::Dud) {
                const ImVec2 q = at(c, stage, r.goal);
                const vec2 way = glm::normalize(vec2(q.x - p.x, q.y - p.y) + vec2(0.001f));
                if (m_act == 3)
                    mark(c, q, 34.0f + 5.0f * pulse, hud::kGold, nullptr, m_human, true);
                circle(c, p, 58.0f + 5.0f * pulse, r.grabbed ? hud::kGold : hud::kGreen, 6.0f);
                wayArrow(c, p, way, 118.0f + 16.0f * pulse, hud::kGreen);
            }
        }
        const Mini* before = nullptr;
        for (const Mini& m : m_minis) { // the way through them
            if (m_dive >= 0.0f)
                break;
            if (m.gone) {
                before = nullptr;
                continue;
            }
            const ImVec2 p = at(c, stage, m.position);
            if (before && m_miniHuman > 0.35f) {
                const ImVec2 q = at(c, stage, before->position);
                for (int i = 1; i < 6; ++i) {
                    const float t = static_cast<float>(i) / 6.0f;
                    const ImVec2 dot(glm::mix(q.x, p.x, t), glm::mix(q.y, p.y, t));
                    c.list->AddCircleFilled(dot, 6.0f * u, hud::kInk, 12);
                    c.list->AddCircleFilled(dot, 3.6f * u, hud::kTeal, 12);
                }
            }
            circle(c, p, 36.0f, hud::kTeal, 4.0f);
            before = &m;
        }
    }
    if (m_round == 2) {
        if (m_big == Big::Plates && m_fuse >= 0.0f) {
            for (int i = 0; i < 3; ++i) {
                if (m_plateGone[static_cast<size_t>(i)])
                    continue;
                const vec2 way = kPlateWay[static_cast<size_t>(i)];
                ImVec2 p = at(c, stage, plateAt(i));
                if (i == m_plate)
                    p = ImVec2(p.x + m_platePull.x * u, p.y + m_platePull.y * u);
                circle(c, p, 32.0f + 4.0f * pulse, i == m_plate ? hud::kGold : hud::kOrange, 6.0f);
                wayArrow(c, p, way, 104.0f + 14.0f * pulse, i == m_plate ? hud::kGold : hud::kOrange);
            }
        }
        if (m_big == Big::Points && m_fuse >= 0.0f) {
            std::vector<ImVec2> line;
            for (int i = 0; i < 6; ++i) {
                const ImVec2 p = at(c, stage, pointAt(i));
                if (i > 0) {
                    const ImVec2 q = at(c, stage, pointAt(i - 1));
                    for (int k = 2; k < 7; ++k) {
                        const float t = static_cast<float>(k) / 8.0f;
                        c.list->AddCircleFilled(ImVec2(glm::mix(q.x, p.x, t), glm::mix(q.y, p.y, t)), 4.5f * u, hud::kPaper, 10);
                    }
                }
                if (i < m_point) { // lightning between those that are joined
                    if (!line.empty()) {
                        const ImVec2 q = line.back();
                        for (int k = 1; k < 5; ++k) {
                            const float t = static_cast<float>(k) / 5.0f, off = 13.0f * u * std::sin(40.0f * m_human + 2.4f * static_cast<float>(k + 5 * i));
                            line.emplace_back(glm::mix(q.x, p.x, t) + off, glm::mix(q.y, p.y, t) + (k % 2 ? off : -off));
                        }
                    }
                    line.push_back(p);
                }
            }
            if (m_point > 0)
                line.push_back(ImVec2(m_pointer.x * u, m_pointer.y * u));
            if (line.size() > 1) {
                c.list->AddPolyline(line.data(), static_cast<int>(line.size()), hud::kInk, 17.0f * u);
                c.list->AddPolyline(line.data(), static_cast<int>(line.size()), hud::kTeal, 10.0f * u);
                c.list->AddPolyline(line.data(), static_cast<int>(line.size()), hud::kPaper, 4.0f * u);
            }
            for (int i = 5; i >= 0; --i) {
                const char number[2] = {static_cast<char>('1' + i), 0};
                mark(c, at(c, stage, pointAt(i)), i == m_point ? 33.0f + 5.0f * pulse : 27.0f, i < m_point ? hud::kTeal : i == m_point ? hud::kRed : hud::kOrange, number, m_human, i <= m_point);
            }
        }
        if (m_big == Big::Nose && m_bigAge > 0.45f) {
            const float x = 0.5f * c.width - 230.0f * u;
            c.bar(x, c.height - 178.0f * u, 460.0f * u, 30.0f * u, glm::clamp(m_push, 0.0f, 1.0f), m_push < 0.25f ? hud::kRed : hud::kOrange, 4);
            const ImVec2 p = at(c, stage, m_giant + 4.6f * m_giantScale * m_giantForward);
            const float beat = std::fmod(5.0f * m_human, 1.0f);
            circle(c, p, 58.0f + 34.0f * beat, hud::kRed, 7.0f, 1.0f - beat);
            circle(c, p, 58.0f, hud::kGold, 6.0f);
        }
        if (m_big == Big::Ring)
            closing(c, at(c, stage, m_giant + 4.6f * m_giantScale * m_giantForward), m_ring, 62.0f, m_tune);
    }

    if (m_fuse >= 0.0f) { // a fuse that burns down
        const float half = 190.0f * u, x = 0.5f * c.width - half, y = 36.0f * u, end = x + 2.0f * half * glm::clamp(m_fuse, 0.0f, 1.0f);
        const ImU32 color = m_fuse < 0.3f ? hud::kRed : hud::kGold;
        c.list->AddLine(ImVec2(x, y), ImVec2(x + 2.0f * half, y), hud::withAlpha(hud::kInk, 0.45f), 9.0f * u);
        c.list->AddLine(ImVec2(x, y), ImVec2(end, y), hud::kInk, 17.0f * u);
        c.list->AddLine(ImVec2(x, y), ImVec2(end, y), color, 9.0f * u);
        c.list->AddCircleFilled(ImVec2(x - 6.0f * u, y), 18.0f * u, hud::kInk, 24);
        c.list->AddCircleFilled(ImVec2(x - 11.0f * u, y - 5.0f * u), 4.5f * u, hud::kPaper, 12);
        for (int i = 0; i < 6; ++i) {
            const float a = 1.0472f * static_cast<float>(i) + 9.0f * m_human, r = (13.0f + 5.0f * std::sin(23.0f * m_human + static_cast<float>(3 * i))) * u;
            c.list->AddLine(ImVec2(end, y), ImVec2(end + r * std::cos(a), y + r * std::sin(a)), hud::kInk, 7.0f * u);
        }
        for (int i = 0; i < 6; ++i) {
            const float a = 1.0472f * static_cast<float>(i) + 9.0f * m_human, r = (13.0f + 5.0f * std::sin(23.0f * m_human + static_cast<float>(3 * i))) * u;
            c.list->AddLine(ImVec2(end, y), ImVec2(end + r * std::cos(a), y + r * std::sin(a)), hud::kOrange, 3.5f * u);
        }
    }
    if (m_note.what.head) { // on the counter, where nothing else happens
        const float in = hud::easeOutBack(std::min(m_note.age / 0.22f, 1.0f));
        const float head = 46.0f * u, size = 30.0f * u, line = c.keyLineWidth(m_note.what.line, size);
        const float w = std::max(c.measure(m_note.what.head, head).x, line) + 80.0f * u, x = 0.5f * c.width, y = c.height - (132.0f * in - 6.0f) * u;
        const ImU32 color = m_note.lesson ? hud::kRed : hud::kGreen;
        c.slab(x - 0.5f * w - 5.0f * u, y - 5.0f * u, w + 10.0f * u, 124.0f * u, hud::kInk);
        c.slab(x - 0.5f * w, y, w, 114.0f * u, color);
        c.slab(x - 0.5f * w, y + 56.0f * u, w, 58.0f * u, hud::kDark);
        c.text(x, y + 5.0f * u, head, hud::kPaper, m_note.what.head, hud::Canvas::Align::Center);
        c.keyLine(x - 0.5f * line, y + 85.0f * u, size, hud::kPaper, m_note.what.line, m_note.age);
    } else if (m_hint) {
        const float size = 27.0f * u, width = c.keyLineWidth(m_hint, size), y = c.height - 46.0f * u;
        c.slab(0.5f * (c.width - width) - 26.0f * u, y - 25.0f * u, width + 52.0f * u, 50.0f * u, hud::kDark);
        c.keyLine(0.5f * (c.width - width), y, size, hud::kPaper, m_hint, m_human);
    }

    // The hand: a stroke like a slash and a sight.
    for (size_t i = 1; i < m_stroke.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(m_stroke.size());
        c.list->AddLine(ImVec2(m_stroke[i - 1].x * u, m_stroke[i - 1].y * u), ImVec2(m_stroke[i].x * u, m_stroke[i].y * u), hud::kInk, (17.0f * t + 3.0f) * u);
    }
    for (size_t i = 1; i < m_stroke.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(m_stroke.size());
        c.list->AddLine(ImVec2(m_stroke[i - 1].x * u, m_stroke[i - 1].y * u), ImVec2(m_stroke[i].x * u, m_stroke[i].y * u), hud::kPaper, 12.0f * t * u);
    }
    const ImVec2 p(m_pointer.x * u, m_pointer.y * u);
    const float r = 17.0f - 5.0f * m_clickFlash - (m_held ? 3.0f : 0.0f);
    circle(c, p, r, m_held ? hud::kGold : hud::kPaper, 4.0f);
    for (int i = 0; i < 4; ++i) {
        const ImVec2 d(i == 0 ? 1.0f : i == 1 ? -1.0f : 0.0f, i == 2 ? 1.0f : i == 3 ? -1.0f : 0.0f);
        const ImVec2 a(p.x + (r - 3.0f) * u * d.x, p.y + (r - 3.0f) * u * d.y), b(p.x + (r + 11.0f) * u * d.x, p.y + (r + 11.0f) * u * d.y);
        c.list->AddLine(a, b, hud::kInk, 8.0f * u);
        c.list->AddLine(a, b, m_held ? hud::kGold : hud::kPaper, 4.0f * u);
    }
    c.list->AddCircleFilled(p, 4.5f * u, hud::kInk, 12);
    c.list->AddCircleFilled(p, 2.8f * u, hud::kRed, 12);
}

// ---------------------------------------------------------------- the good player

Input Rockets::autoplay(const Stage& stage, const PassView& view)
{
    const float step = glm::clamp(m_human - m_handClock, 0.0f, 0.05f);
    m_handClock = m_human;
    m_handPause -= step;
    const auto canvas = [&](const vec3& p) { return onCanvas(view, stage.at(p)); };
    vec2 goal(640.0f, 380.0f);
    bool hold = false, click = false;
    float speed = 11.0f; // how eagerly the hand follows its goal
    const auto tap = [&](const vec2& p, float pause) { // a click once the hand is there
        goal = p;
        if (glm::distance(m_hand, p) < 15.0f && m_handPause <= 0.0f && !m_handHeld) {
            click = true;
            m_handPause = pause;
        }
    };
    const auto drag = [&](const vec2& from, const vec2& to, bool taken) {
        m_handFor = m_handHeld && !taken ? m_handFor + step : 0.0f;
        if (m_handFor > 0.6f) { // nothing came along: let go and try again
            goal = from;
        } else if (!m_handHeld) {
            goal = from;
            if (glm::distance(m_hand, from) < 18.0f && m_handPause <= 0.0f) {
                hold = click = true;
                m_handFrom = m_hand;
                m_handPause = 0.25f;
            }
        } else {
            goal = to;
            hold = true;
            speed = 9.0f;
        }
    };

    if (m_round == 0) {
        if (m_salvo == kHop ? m_hopHuman < 0.3f : m_phaseHuman < 0.42f)
            goal = m_hand; // it has to see first
        else if (m_phase == Phase::Window && m_next < static_cast<int>(m_spots.size()))
            tap(canvas(spotAt(m_spots[static_cast<size_t>(m_next)])), 0.22f);
    } else if (m_round == 1) {
        const auto open = [](const Mini& m) { return !m.gone; };
        const auto next = std::find_if(m_minis.begin(), m_minis.end(), open);
        if (next != m_minis.end()) {
            if (m_miniHuman > 0.55f && m_dive < 0.0f) {
                if (m_handHeld) {
                    vec2 to = canvas(next->position);
                    if (next + 1 != m_minis.end()) // a little ahead, which makes the stroke round
                        to = glm::mix(to, canvas((next + 1)->position), 0.12f);
                    goal = to;
                    hold = true;
                    speed = 15.0f;
                } else {
                    drag(canvas(next->position), canvas(next->position), true);
                }
            }
        } else {
            const Rocket* wanted = nullptr;
            for (const Rocket& r : m_rockets) {
                if (r.state != Rocket::State::Held || r.kind == Rocket::Kind::Passenger || r.kind == Rocket::Kind::Split || r.kind == Rocket::Kind::Captain)
                    continue;
                if (!wanted || r.ring > wanted->ring)
                    wanted = &r;
            }
            if (wanted && wanted->kind == Rocket::Kind::Armoured) {
                goal = canvas(wanted->position);
                const float early = 0.07f * std::sin(static_cast<float>(7 * wanted->paint + 3 * m_act + 5 * wanted->tries + 11 * m_salvo)); // nobody is exact
                if (wanted->ring > m_tune.ring - 0.04f + early && glm::distance(m_hand, goal) < 40.0f)
                    tap(m_hand, 0.3f);
            } else if (wanted && (wanted->human > 0.5f || wanted->grabbed)) {
                const vec2 from = canvas(wanted->position), way = canvas(wanted->goal) - from;
                drag(from, m_handFrom + 190.0f * glm::normalize(way + vec2(0.01f)), wanted->grabbed);
            }
        }
    } else if (m_big == Big::Plates && m_bigAge > 0.5f && m_bigHuman > 0.9f) {
        int i = m_plate;
        for (int k = 0; k < 3 && i < 0; ++k) {
            if (!m_plateGone[static_cast<size_t>(k)])
                i = k;
        }
        if (i >= 0) {
            if (m_handHeld && m_plate < 0 && m_handPause <= 0.0f)
                hold = false; // it came off: lift the hand
            else
                drag(canvas(plateAt(i)), m_handFrom + 185.0f * kPlateWay[static_cast<size_t>(i)], m_plate >= 0);
        }
    } else if (m_big == Big::Points && m_bigHuman > 0.95f && m_point < 6) {
        drag(canvas(pointAt(m_point)), canvas(pointAt(m_point)), m_point > 0);
        if (m_handHeld)
            speed = 12.0f;
    } else if (m_big == Big::Nose && m_bigHuman > 0.65f) {
        const vec3 nose = m_giant + 3.8f * m_giantScale * m_giantForward;
        goal = canvas(nose) + vec2(12.0f * std::sin(17.0f * m_human), 10.0f * std::cos(13.0f * m_human));
        if (glm::distance(m_hand, goal) < 90.0f && m_handPause <= 0.0f && !m_handHeld) {
            click = true;
            m_handPause = 0.155f;
        }
    } else if (m_big == Big::Orbit) {
        goal = canvas(m_giant);
        if (glm::distance(m_hand, goal) < 60.0f && m_handPause <= 0.0f && m_bigAge > 0.8f) {
            click = !m_handHeld;
            m_handPause = 0.6f;
        }
    } else if (m_big == Big::Fireworks) {
        const float a = 2.4f * static_cast<float>(m_own) + 0.4f;
        if (m_bigAge > 1.1f && m_bigAge < 4.9f)
            tap(vec2(640.0f + 330.0f * std::cos(a), 270.0f + 130.0f * std::sin(a)), 0.3f);
    } else if (m_big == Big::Ring) {
        goal = canvas(m_giant + 4.4f * m_giantScale * m_giantForward);
        if (m_ring > m_tune.ring - 0.04f + 0.07f * std::sin(static_cast<float>(5 * m_ringTries + 3 * m_resets) + 40.0f * m_push) && m_ring < m_tune.ring + 0.2f && !m_handHeld)
            click = true;
    }

    if (!click || hold) {
        const vec2 way = goal - m_hand;
        const float length = glm::length(way);
        if (length > 0.01f)
            m_hand += way * (std::min(length * (1.0f - std::exp(-speed * step)) + 140.0f * step, std::min(length, 2300.0f * step)) / length);
    }
    const float aspect = view.projection[1][1] / view.projection[0][0];
    Input input;
    input.pointer = m_hand;
    input.aim = screenRay(m_hand, {720.0f * aspect, 720.0f}, view.view, view.projection);
    input.pressed = click && !m_handHeld;
    input.held = hold || click;
    input.released = m_handHeld && !input.held;
    m_handHeld = input.held;
    return input;
}

} // namespace

std::unique_ptr<Attraction> makeRockets() { return std::make_unique<Rockets>(); }

} // namespace park
