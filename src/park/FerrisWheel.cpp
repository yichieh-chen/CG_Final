// The ferris wheel, a ride without a single shot. The hands catch passengers that fall out of the gondolas, then turn the
// wheel so that everybody gets the right gondola, and at last the wheel runs away over the sea with the player inside.
#include "park/Attraction.h"
#include "park/Solid.h"

#include "core/ModelKit.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace park {

namespace {

using namespace models::kit;
using hud::Canvas;
using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kPi = glm::pi<float>();
constexpr float kTurn = glm::two_pi<float>();
constexpr int kGondolas = 8;
constexpr float kStep = kTurn / kGondolas;
constexpr float kRim = 18.0f;
constexpr float kRimZ = 4.6f;      // half its width: the gondolas hang between the two rims
constexpr float kHubY = 27.0f;
constexpr float kDeck = 1.2f;      // height of its planks
constexpr float kBurstLife = 1.0f; // of a firework
constexpr float kSeat = -4.2f;     // middle of the passengers, below the pivot of a gondola
constexpr float kAboard = 0.8f, kOutside = 1.55f; // their size in a gondola and in front of the wheel
constexpr float kTrestleZ = 7.0f, kFootZ = 9.4f;  // its top and its feet
constexpr int kColors = 4;         // heart, star, moon, clover
constexpr std::array<int, kGondolas> kLayout{{0, 1, 2, 3, 1, 0, 3, 2}}; // red is opposite to gold, blue to green
constexpr std::array<int, kColors> kOpposite{{1, 0, 3, 2}};
constexpr std::array<ImU32, kColors> kInks{{hud::kRed, hud::kGold, hud::kBlue, hud::kGreen}};
constexpr int kPeople = 6; // plain ones; then those with a part to play
enum Who { kStrongman = kPeople, kUmbrella, kQueen, kStrongAboard, kLadyAboard, kFigures }; // aboard: without weights and umbrella

const glm::vec3 kUp(0.0f, 1.0f, 0.0f), kAxis(0.0f, 0.0f, 1.0f);
const glm::vec3 kCream = srgb(0xFFF1D6), kRed = srgb(0xEE2F2B), kGold = srgb(0xFFC013), kBlue = srgb(0x2869F2), kGreen = srgb(0x22BE4E), kTeal = srgb(0x14A89C),
                kIron = srgb(0x2E2440), kWood = srgb(0xC07A42), kDarkWood = srgb(0x8A4E2C), kSkin = srgb(0xFFC28E), kPink = srgb(0xFF5CA8), kViolet = srgb(0x7A2FD0);
const std::array<glm::vec3, kColors> kPaints{{kRed, kGold, kBlue, kGreen}};

glm::mat4 moved(const glm::vec3& p) { return glm::translate(glm::mat4(1.0f), p); }
glm::mat4 turned(float angle, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), angle, axis); }
glm::mat4 sized(const glm::vec3& s) { return glm::scale(glm::mat4(1.0f), s); }
glm::mat4 sized(float s) { return sized(glm::vec3(s)); }
glm::vec3 onRing(float radius, float angle, float z = 0.0f) { return {radius * std::cos(angle), radius * std::sin(angle), z}; }
float wrapped(float a) { return a - kTurn * std::floor((a + kPi) / kTurn); } // -pi..pi
float smooth(float t)
{
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
MeshPtr share(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

// ---- Models ----------------------------------------------------------------------------------------------------------

MeshData rod(const glm::vec3& a, const glm::vec3& b, float radius, const glm::vec3& color, int segments = 6)
{
    return tube({a, b}, {radius, radius}, segments, color);
}

// A pole with stripes as on a stick of rock.
void addCandy(MeshData& mesh, const glm::vec3& a, const glm::vec3& b, float radius, int stripes, const glm::vec3& first, const glm::vec3& second)
{
    for (int i = 0; i < stripes; ++i) {
        const float n = static_cast<float>(stripes);
        mesh.append(rod(glm::mix(a, b, static_cast<float>(i) / n), glm::mix(a, b, static_cast<float>(i + 1) / n), radius, i % 2 ? second : first, 8));
    }
}

// The signs of the four kinds of gondolas, about 1 in radius, counter-clockwise.
const std::vector<glm::vec2>& signOutline(int kind)
{
    static const std::array<std::vector<glm::vec2>, kColors> outlines = [] {
        std::array<std::vector<glm::vec2>, kColors> o;
        for (int i = 0; i < 22; ++i) {
            const float a = -kTurn * static_cast<float>(i) / 22.0f, s = std::sin(a);
            o[0].push_back(1.02f * glm::vec2(s * s * s, 0.8125f * std::cos(a) - 0.3125f * std::cos(2.0f * a) - 0.125f * std::cos(3.0f * a) - 0.0625f * std::cos(4.0f * a)));
        }
        for (int i = 0; i < 10; ++i)
            o[1].push_back(glm::vec2(onRing(i % 2 ? 0.5f : 1.1f, 0.5f * kPi + 0.2f * kPi * static_cast<float>(i))));
        for (int i = 0; i <= 14; ++i)
            o[2].push_back(glm::vec2(onRing(1.0f, glm::radians(glm::mix(50.0f, 310.0f, static_cast<float>(i) / 14.0f)))));
        for (int i = 1; i < 10; ++i)
            o[2].push_back(glm::vec2(0.55f, 0.0f) + glm::vec2(onRing(0.772f, glm::radians(glm::mix(277.0f, 83.0f, static_cast<float>(i) / 10.0f)))));
        for (int i = 0; i < 32; ++i) {
            const float a = kTurn * static_cast<float>(i) / 32.0f;
            o[3].push_back(glm::vec2(onRing(0.36f + 0.68f * std::pow(std::abs(std::sin(2.0f * a)), 0.7f), a)));
        }
        return o;
    }();
    return outlines[static_cast<size_t>(kind)];
}

// A round tent roof with stripes and scallops along its edge; from y = 0 up.
MeshData tentRoof(float radius, float height, int panels, const glm::vec3& a, const glm::vec3& b)
{
    MeshData mesh;
    for (int i = 0; i < panels; ++i) {
        const float from = kTurn * static_cast<float>(i) / static_cast<float>(panels), to = kTurn * static_cast<float>(i + 1) / static_cast<float>(panels);
        const auto at = [](float r, float angle, float y) { return glm::vec3(r * std::sin(angle), y, r * std::cos(angle)); };
        const glm::vec3& color = i % 2 ? b : a;
        const glm::vec3 top(0.0f, height, 0.0f), foot(0.0f, 0.2f * height, 0.0f);
        const glm::vec3 l0 = at(radius, from, 0.0f), r0 = at(radius, to, 0.0f), l1 = at(0.55f * radius, from, 0.52f * height), r1 = at(0.55f * radius, to, 0.52f * height);
        addPolygon(mesh, {l0, r0, r1, l1}, color);
        addPolygon(mesh, {l1, r1, top}, color);
        addPolygon(mesh, {r0, l0, foot}, 0.6f * color);
        const glm::vec3 drop = at(1.02f * radius, 0.5f * (from + to), -0.27f * height), l2 = at(1.02f * radius, glm::mix(from, to, 0.12f), -0.16f * height), r2 = at(1.02f * radius, glm::mix(from, to, 0.88f), -0.16f * height);
        addPolygon(mesh, {l0, l2, drop, r2, r0}, color);
        addPolygon(mesh, {r0, r2, drop, l2, l0}, color);
    }
    return mesh;
}

// Hangs from the origin.
const MeshPtr& gondolaMesh(int kind)
{
    static const std::array<MeshPtr, kColors> meshes = [] {
        std::array<MeshPtr, kColors> all;
        for (int k = 0; k < kColors; ++k) {
            const glm::vec3 paint = kPaints[static_cast<size_t>(k)];
            MeshData mesh = models::lathe({{0.0f, -6.6f}, {1.5f, -6.6f}, {2.45f, -6.1f}, {2.95f, -5.2f}, {3.1f, -4.2f}, {2.75f, -4.2f}, {2.55f, -5.1f}, {1.9f, -5.7f}, {0.0f, -5.7f}}, 14, paint);
            mesh.append(models::lathe({{2.7f, -4.32f}, {3.3f, -4.32f}, {3.38f, -4.05f}, {3.3f, -3.8f}, {2.7f, -3.8f}, {2.7f, -4.32f}}, 14, kCream));
            mesh.append(models::lathe({{0.0f, -7.0f}, {0.5f, -6.85f}, {0.85f, -6.5f}, {0.0f, -6.4f}}, 8, kGold));
            for (int i = 0; i < 4; ++i) {
                const float a = 0.25f * kPi + 0.5f * kPi * static_cast<float>(i);
                const glm::vec3 foot(2.75f * std::cos(a), -4.0f, 2.75f * std::sin(a));
                mesh.append(rod(foot, foot + glm::vec3(0.0f, 2.35f, 0.0f), 0.17f, kGold));
            }
            mesh.append(tentRoof(3.65f, 1.55f, 12, paint, kCream), moved({0.0f, -1.7f, 0.0f}));
            mesh.append(rod({0.0f, -0.4f, 0.0f}, {0.0f, 0.3f, 0.0f}, 0.3f, kIron));
            mesh.append(tube({{0.0f, 0.0f, -0.9f}, {0.0f, 0.0f, 0.9f}}, {0.62f, 0.62f}, 8, kIron)); // the sleeve on its bar
            for (const float side : {1.0f, -1.0f}) { // its sign, on a plate in front and behind
                const glm::mat4 way = turned(side > 0.0f ? 0.0f : kPi, kUp) * place({0.0f, -5.25f, 2.8f}, {9.0f, 0.0f, 0.0f});
                mesh.append(models::cylinder(1.42f, 1.32f, 0.3f, 18, kCream), way * alongZ());
                std::vector<glm::vec2> sign = signOutline(k);
                for (glm::vec2& p : sign)
                    p *= 0.98f;
                mesh.append(prism(sign, 0.3f, k == 1 ? srgb(0xF08A00) : 0.92f * paint), way * moved({0.0f, 0.0f, 0.36f}));
            }
            all[static_cast<size_t>(k)] = share(std::move(mesh));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(kind)];
}

void addRing(MeshData& mesh, float radius, float z, float thick, int arcs, const glm::vec3& a, const glm::vec3& b, bool broken)
{
    for (int i = 0; i < arcs; ++i) {
        if (broken && i * 24 / arcs >= 2 && i * 24 / arcs < 5)
            continue;
        std::vector<glm::vec3> points;
        const int spans = std::max(48 / arcs, 2);
        for (int k = 0; k <= spans; ++k)
            points.push_back(onRing(radius, kTurn * (static_cast<float>(i) + static_cast<float>(k) / static_cast<float>(spans)) / static_cast<float>(arcs), z));
        mesh.append(tube(points, std::vector<float>(points.size(), thick), 6, i % 2 ? b : a));
    }
}

const MeshPtr& wheelMesh(bool broken)
{
    static const std::array<MeshPtr, 2> meshes = [] {
        std::array<MeshPtr, 2> all;
        for (int m = 0; m < 2; ++m) {
            MeshData mesh;
            const auto gone = [m](int spoke) { return m == 1 && (spoke == 2 || spoke == 3 || spoke == 9); };
            for (const float side : {-1.0f, 1.0f}) {
                const float rim = side * kRimZ, ring = side * 4.4f, hub = side * 2.8f;
                addRing(mesh, kRim, rim, 0.58f, 24, kRed, kCream, m == 1);
                addRing(mesh, 12.4f, ring, 0.34f, 12, kTeal, kTeal, m == 1);
                addRing(mesh, 6.4f, side * 3.42f, 0.34f, 12, kGold, kGold, false);
                for (int i = 0; i < 16; ++i) {
                    if (gone(i))
                        continue;
                    const float a = kTurn * static_cast<float>(i) / 16.0f;
                    const bool main = i % 2 == 0;
                    mesh.append(rod(onRing(2.6f, a, hub), onRing(12.4f, a, ring), main ? 0.36f : 0.18f, main ? kTeal : kCream));
                    if (main) // nothing in front of the gondolas
                        continue;
                    mesh.append(rod(onRing(12.4f, a, ring), onRing(kRim, a, rim), 0.18f, kCream));
                    for (const float to : {-kTurn / 32.0f, kTurn / 32.0f})
                        mesh.append(rod(onRing(12.4f, a, ring), onRing(kRim, a + to, rim), 0.16f, kCream, 5));
                }
            }
            for (int i = 0; i < 16; ++i) {
                if (gone(i))
                    continue;
                const float a = kTurn * static_cast<float>(i) / 16.0f;
                if (i % 2) // out of the way of the gondolas
                    mesh.append(rod(onRing(12.4f, a, -4.4f), onRing(12.4f, a, 4.4f), 0.22f, kTeal));
                else
                    mesh.append(rod(onRing(kRim, a, -kRimZ - 0.5f), onRing(kRim, a, kRimZ + 0.5f), 0.5f, kGold, 8));
            }
            mesh.append(models::lathe({{0.0f, -3.4f}, {2.6f, -3.4f}, {3.1f, -2.9f}, {3.1f, 2.9f}, {2.6f, 3.4f}, {0.0f, 3.4f}}, 16, kRed), alongZ());
            all[static_cast<size_t>(m)] = share(std::move(mesh));
        }
        return all;
    }();
    return meshes[broken ? 1 : 0];
}

constexpr std::array<float, 3> kBulbRings{{6.4f, 12.4f, kRim}};

const MeshPtr& bulbMesh(int ring)
{
    static const std::array<MeshPtr, 3> meshes = [] {
        std::array<MeshPtr, 3> all;
        const std::array<glm::vec3, 4> colors{{glm::vec3(1.0f, 0.75f, 0.12f), glm::vec3(1.0f, 0.18f, 0.35f), glm::vec3(0.2f, 0.9f, 0.85f), glm::vec3(1.0f, 0.95f, 0.75f)}};
        for (int r = 0; r < 3; ++r) {
            MeshData mesh;
            const int count = 8 + 12 * r;
            for (int i = 0; i < count; ++i)
                for (const float side : {-1.0f, 1.0f}) {
                    const float z = side * (r == 0 ? 3.95f : r == 1 ? 4.95f : kRimZ + 0.7f);
                    mesh.append(icosphere(1, colors[static_cast<size_t>(i) % 4]), moved(onRing(kBulbRings[static_cast<size_t>(r)], kTurn * (static_cast<float>(i) + 0.5f) / static_cast<float>(count), z)) * sized(r == 2 ? 0.62f : 0.5f));
                }
            all[static_cast<size_t>(r)] = share(std::move(mesh));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(ring)];
}

constexpr float kFaceZ = 8.9f;
// A sun with a face on both ends of the axle: 0 asleep, 1 glad, 2 in fear.
const MeshPtr& faceMesh(int mood)
{
    static const std::array<MeshPtr, 3> meshes = [] {
        std::array<MeshPtr, 3> all;
        for (int m = 0; m < 3; ++m) {
            MeshData half;
            std::vector<glm::vec2> rays;
            for (int i = 0; i < 24; ++i)
                rays.push_back(glm::vec2(onRing(i % 2 ? 2.75f : 3.9f, kTurn * static_cast<float>(i) / 24.0f)));
            half.append(prism(rays, 0.5f, srgb(0xFF8A12)));
            half.append(ellipsoid({2.75f, 2.75f, 0.85f}, 18, kGold), moved({0.0f, 0.0f, 0.25f}));
            for (const float x : {-1.0f, 1.0f}) {
                if (m == 0) {
                    half.append(tube({{x - 0.55f, 0.55f, 1.0f}, {x, 0.3f, 1.12f}, {x + 0.55f, 0.55f, 1.0f}}, {0.14f, 0.16f, 0.14f}, 5, kIron));
                } else {
                    const float s = m == 2 ? 1.3f : 1.0f;
                    half.append(ellipsoid({0.52f * s, 0.72f * s, 0.3f}, 10, kCream), moved({x, 0.6f, 0.92f}));
                    half.append(ellipsoid(m == 2 ? glm::vec3(0.2f, 0.22f, 0.2f) : glm::vec3(0.32f, 0.46f, 0.2f), 8, kIron), moved({x * 0.94f, 0.62f, 1.15f}));
                }
                half.append(ellipsoid({0.5f, 0.32f, 0.2f}, 8, srgb(0xFF6A3A)), moved({1.75f * x, -0.35f, 0.75f}));
            }
            if (m == 1)
                half.append(prism({{-1.3f, -0.5f}, {-0.9f, -1.3f}, {0.0f, -1.7f}, {0.9f, -1.3f}, {1.3f, -0.5f}, {0.0f, -0.75f}}, 0.4f, srgb(0x9A1020)), moved({0.0f, 0.0f, 0.95f}));
            else
                half.append(ellipsoid(m == 2 ? glm::vec3(0.65f, 0.75f, 0.25f) : glm::vec3(0.3f, 0.3f, 0.2f), 10, srgb(0x9A1020)), moved({0.0f, -1.1f, 0.95f}));
            MeshData mesh;
            mesh.append(half, moved({0.0f, 0.0f, kFaceZ}));
            mesh.append(half, turned(kPi, kUp) * moved({0.0f, 0.0f, kFaceZ}));
            mesh.append(rod({0.0f, 0.0f, -kFaceZ}, {0.0f, 0.0f, kFaceZ}, 0.95f, kIron, 12)); // the axle, it lies in the trestles
            all[static_cast<size_t>(m)] = share(std::move(mesh));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(mood)];
}

// The pier with the two trestles; everything but the wheel.
const MeshPtr& pierMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        m.append(bevelBox({14.5f, 0.5f, 10.6f}, 0.16f, kDarkWood), moved({0.0f, 0.55f, 0.0f}));
        for (int i = 0; i < 15; ++i)
            m.append(bevelBox({0.88f, 0.16f, 10.4f}, 0.07f, i % 2 ? kWood : srgb(0xD8935A)), moved({-13.3f + 1.9f * static_cast<float>(i), 1.04f, 0.0f}));
        for (const float x : {-13.0f, -4.5f, 4.5f, 13.0f})
            for (const float z : {-9.2f, 9.2f}) {
                m.append(models::cylinder(0.75f, 0.75f, 10.0f, 8, kDarkWood), moved({x, -9.8f, z}));
                m.append(models::cylinder(0.95f, 0.95f, 0.5f, 8, kCream), moved({x, -0.45f, z}));
            }
        for (const float s : {-1.0f, 1.0f}) { // pennants around the edge
            for (int i = 0; i < 14; ++i) {
                const float x = -13.0f + 2.0f * static_cast<float>(i);
                m.append(prism({{-0.95f, 0.0f}, {0.0f, -1.35f}, {0.95f, 0.0f}}, 0.16f, i % 2 ? kCream : kRed), moved({x, 0.95f, s * 10.75f}));
            }
            for (int i = 0; i < 10; ++i)
                m.append(prism({{-0.95f, 0.0f}, {0.0f, -1.35f}, {0.95f, 0.0f}}, 0.16f, i % 2 ? kCream : kRed), moved({s * 14.65f, 0.95f, -9.0f + 2.0f * static_cast<float>(i)}) * turned(0.5f * kPi, kUp));
            m.append(bevelBox({14.7f, 0.2f, 0.2f}, 0.06f, kGold), moved({0.0f, 1.1f, s * 10.7f}));
            m.append(bevelBox({0.2f, 0.2f, 10.7f}, 0.06f, kGold), moved({s * 14.6f, 1.1f, 0.0f}));
            // A trestle
            const glm::vec3 top(0.0f, kHubY - 0.6f, s * kTrestleZ);
            for (const float side : {-1.0f, 1.0f}) {
                const glm::vec3 foot(side * 9.6f, kDeck, s * kFootZ);
                addCandy(m, foot, top, 0.72f, 11, kCream, kPink);
                m.append(bevelBox({1.6f, 0.55f, 1.05f}, 0.2f, kTeal), moved({foot.x, kDeck + 0.3f, foot.z}));
            }
            const auto leg = [&](float side, float t) { return glm::mix(glm::vec3(side * 9.6f, kDeck, s * kFootZ), top, t); };
            m.append(rod(leg(-1.0f, 0.36f), leg(1.0f, 0.36f), 0.38f, kTeal, 8));
            m.append(rod(leg(-1.0f, 0.66f), leg(1.0f, 0.66f), 0.32f, kTeal, 8));
            m.append(rod(leg(-1.0f, 0.36f), leg(1.0f, 0.66f), 0.2f, kGold));
            m.append(rod(leg(1.0f, 0.36f), leg(-1.0f, 0.66f), 0.2f, kGold));
            std::vector<glm::vec2> cradle; // open above: the axle only lies in it
            for (int i = 0; i <= 10; ++i)
                cradle.push_back(glm::vec2(onRing(2.1f, kPi + kPi * static_cast<float>(i) / 10.0f)));
            for (int i = 0; i <= 8; ++i)
                cradle.push_back(glm::vec2(onRing(1.05f, -kPi * static_cast<float>(i) / 8.0f)));
            m.append(prism(cradle, 1.6f, kBlue), moved({0.0f, kHubY, s * kTrestleZ}));
            // Lamps at the corners, with a line of flags between them
            for (const float side : {-1.0f, 1.0f}) {
                const glm::vec3 p(side * 13.6f, kDeck, s * 9.8f);
                m.append(models::lathe({{0.5f, 0.0f}, {0.5f, 0.5f}, {0.2f, 0.8f}, {0.16f, 5.6f}}, 8, kIron), moved(p));
                m.append(glowing(ellipsoid(glm::vec3(0.72f), 10, srgb(0xFFE08A)), Glow::Lamp), moved(p + glm::vec3(0.0f, 6.2f, 0.0f)));
                m.append(models::cylinder(0.85f, 0.1f, 0.5f, 8, kRed), moved(p + glm::vec3(0.0f, 6.7f, 0.0f)));
            }
        }
        for (const float x : {-1.0f, 1.0f}) { // railings at the ends, open where the people come aboard
            for (int i = 0; i < 6; ++i)
                m.append(rod({x * 13.9f, kDeck, -6.0f + 2.4f * static_cast<float>(i)}, {x * 13.9f, kDeck + 1.7f, -6.0f + 2.4f * static_cast<float>(i)}, 0.13f, kCream, 5));
            m.append(rod({x * 13.9f, kDeck + 1.75f, -7.6f}, {x * 13.9f, kDeck + 1.75f, 7.6f}, 0.2f, kRed));
        }
        // The ticket booth
        const glm::mat4 booth = moved({-11.3f, kDeck, 5.4f});
        m.append(bevelBox({1.75f, 1.0f, 1.6f}, 0.15f, kTeal), booth * moved({0.0f, 1.0f, 0.0f}));
        m.append(bevelBox({1.95f, 0.14f, 1.95f}, 0.06f, kGold), booth * moved({0.0f, 2.05f, 0.1f}));
        for (const float x : {-1.0f, 1.0f})
            for (const float z : {-1.0f, 1.0f})
                m.append(rod({1.55f * x, 2.1f, 1.4f * z}, {1.55f * x, 4.2f, 1.4f * z}, 0.15f, kCream), booth);
        m.append(tentRoof(2.75f, 1.5f, 10, kGold, kRed), booth * moved({0.0f, 4.2f, 0.0f}));
        m.append(prism(signOutline(1), 0.25f, kGold), booth * moved({0.0f, 1.0f, 1.7f}) * sized(0.8f));
        // Steps down to the water on the other side
        for (int i = 0; i < 3; ++i)
            m.append(bevelBox({2.6f, 0.2f, 0.7f}, 0.07f, kWood), moved({9.0f, 0.75f - 0.55f * static_cast<float>(i), -11.2f - 1.1f * static_cast<float>(i)}));
        return share(std::move(m));
    }();
    return mesh;
}

// People stand on y = 0, are about 3.6 tall and look along +Z. They throw their arms up, which is right for
// falling as well as for cheering.
MeshData person(const glm::vec3& shirt, const glm::vec3& trousers, const glm::vec3& hair, float wide)
{
    MeshData m;
    m.append(models::lathe({{0.5f * wide, 0.75f}, {0.72f * wide, 1.0f}, {0.66f * wide, 1.7f}, {0.4f, 2.15f}, {0.0f, 2.25f}}, 10, shirt));
    m.append(models::lathe({{0.0f, 0.6f}, {0.52f * wide, 0.65f}, {0.74f * wide, 1.05f}, {0.0f, 1.1f}}, 10, trousers));
    for (const float x : {-1.0f, 1.0f}) {
        m.append(tube({{0.3f * wide * x, 0.85f, 0.0f}, {0.42f * wide * x, 0.2f, 0.05f}}, {0.26f, 0.2f}, 6, trousers));
        m.append(ellipsoid({0.26f, 0.2f, 0.42f}, 8, kIron), moved({0.44f * wide * x, 0.12f, 0.16f}));
        m.append(tube({{0.45f * wide * x, 1.8f, 0.0f}, {(0.4f + 0.62f * wide) * x, 2.2f, 0.05f}, {(0.55f + 0.66f * wide) * x, 2.95f, 0.1f}}, {0.23f, 0.21f, 0.17f}, 6, shirt));
        m.append(ellipsoid(glm::vec3(0.27f), 8, kSkin), moved({(0.56f + 0.67f * wide) * x, 3.12f, 0.1f}));
        m.append(ellipsoid({0.13f, 0.19f, 0.1f}, 6, kIron), moved({0.25f * x, 2.88f, 0.6f}));
    }
    m.append(ellipsoid({0.68f, 0.7f, 0.66f}, 12, kSkin), moved({0.0f, 2.75f, 0.0f}));
    m.append(ellipsoid({0.16f, 0.2f, 0.1f}, 6, srgb(0x8A1020)), moved({0.0f, 2.45f, 0.6f}));
    m.append(ellipsoid({0.74f, 0.52f, 0.7f}, 12, hair), moved({0.0f, 3.02f, -0.12f}));
    return m;
}

const MeshPtr& personMesh(int who)
{
    static const std::array<MeshPtr, kFigures> meshes = [] {
        std::array<MeshPtr, kFigures> all;
        const std::array<glm::vec3, kPeople> shirts{{kGold, kPink, kGreen, srgb(0xFF7A1C), kTeal, srgb(0x9A5CF0)}};
        const std::array<glm::vec3, kPeople> trousers{{kBlue, kRed, srgb(0x3A4A9A), kGreen, kRed, kGold}};
        const std::array<glm::vec3, kPeople> hairs{{srgb(0x6A3418), srgb(0xFFB020), srgb(0x2A1A30), srgb(0xD0481A), srgb(0x4A2A1A), srgb(0x2A1A30)}};
        for (int i = 0; i < kPeople; ++i) {
            const size_t k = static_cast<size_t>(i);
            MeshData m = person(shirts[k], trousers[k], hairs[k], i == 4 ? 1.2f : 1.0f);
            switch (i) {
            case 0: // a cap
                m.append(models::lathe({{0.0f, 0.0f}, {0.78f, 0.0f}, {0.7f, 0.35f}, {0.0f, 0.6f}}, 10, kRed), place({0.0f, 3.15f, 0.0f}));
                m.append(bevelBox({0.5f, 0.07f, 0.4f}, 0.04f, kRed), moved({0.0f, 3.2f, 0.85f}));
                break;
            case 1: // pigtails
                for (const float x : {-1.0f, 1.0f})
                    m.append(ellipsoid({0.27f, 0.42f, 0.27f}, 8, hairs[k]), moved({0.9f * x, 2.85f, -0.1f}));
                break;
            case 2: // a woollen hat
                m.append(models::lathe({{0.0f, 0.0f}, {0.8f, 0.0f}, {0.8f, 0.25f}, {0.6f, 0.65f}, {0.0f, 0.85f}}, 10, kCream), moved({0.0f, 3.05f, 0.0f}));
                m.append(ellipsoid(glm::vec3(0.27f), 8, kRed), moved({0.0f, 4.0f, 0.0f}));
                break;
            case 3: // a knot
                m.append(ellipsoid(glm::vec3(0.36f), 8, hairs[k]), moved({0.0f, 3.65f, -0.1f}));
                break;
            case 4: // a straw hat
                m.append(models::lathe({{0.0f, 0.0f}, {1.15f, 0.0f}, {1.15f, 0.1f}, {0.66f, 0.14f}, {0.6f, 0.6f}, {0.0f, 0.65f}}, 12, srgb(0xFFDE7A)), moved({0.0f, 3.2f, 0.0f}));
                break;
            default: // a ribbon
                for (const float x : {-1.0f, 1.0f})
                    m.append(ellipsoid({0.4f, 0.26f, 0.16f}, 8, kRed), place({0.36f * x, 3.6f, 0.1f}, {0.0f, 0.0f, 24.0f * x}));
            }
            all[k] = share(std::move(m));
        }
        MeshData strong = person(kRed, kRed, srgb(0x2A1A30), 1.75f);
        for (const float y : {1.15f, 1.65f})
            strong.append(models::lathe({{1.1f, y - 0.1f}, {1.27f, y}, {1.1f, y + 0.12f}, {1.1f, y - 0.1f}}, 12, kCream));
        for (const float x : {-1.0f, 1.0f})
            strong.append(tube({{0.0f, 2.62f, 0.68f}, {0.4f * x, 2.55f, 0.66f}, {0.68f * x, 2.78f, 0.55f}}, {0.13f, 0.13f, 0.05f}, 6, srgb(0x2A1A30)));
        all[kStrongAboard] = share(MeshData(strong));
        strong.append(rod({-3.0f, 3.35f, 0.1f}, {3.0f, 3.35f, 0.1f}, 0.13f, srgb(0xC9D3DE))); // with his weights
        for (const float x : {-1.0f, 1.0f})
            strong.append(ellipsoid(glm::vec3(0.88f), 12, kIron), moved({3.0f * x, 3.35f, 0.1f}));
        all[kStrongman] = share(std::move(strong));

        MeshData lady = person(kViolet, kViolet, srgb(0xE8E0F0), 1.05f);
        lady.append(models::lathe({{1.15f, 0.3f}, {0.6f, 1.4f}, {0.0f, 1.5f}}, 12, kViolet));
        all[kLadyAboard] = share(MeshData(lady));
        lady.append(rod({1.25f, 2.6f, 0.1f}, {1.25f, 5.4f, 0.1f}, 0.09f, kIron));
        lady.append(tentRoof(2.7f, 1.35f, 12, kPink, kCream), moved({1.25f, 4.4f, 0.1f}));
        all[kUmbrella] = share(std::move(lady));

        MeshData queen = person(kRed, kRed, srgb(0xF0E8F8), 1.15f);
        queen.append(models::lathe({{1.35f, 0.1f}, {0.7f, 1.3f}, {0.0f, 1.45f}}, 12, kRed));
        queen.append(models::lathe({{1.2f, 0.05f}, {1.5f, 0.05f}, {1.5f, 0.45f}, {1.2f, 0.45f}, {1.2f, 0.05f}}, 12, kCream));
        std::vector<glm::vec2> crown{{-0.75f, 0.0f}, {0.75f, 0.0f}, {0.95f, 1.0f}, {0.42f, 0.5f}, {0.0f, 1.2f}, {-0.42f, 0.5f}, {-0.95f, 1.0f}};
        queen.append(prism(crown, 0.75f, kGold), moved({0.0f, 3.35f, 0.0f}));
        for (const float x : {-0.95f, 0.0f, 0.95f})
            queen.append(ellipsoid(glm::vec3(0.19f), 8, kRed), moved({x, x == 0.0f ? 4.62f : 4.42f, 0.0f}));
        all[kQueen] = share(std::move(queen));
        return all;
    }();
    return meshes[static_cast<size_t>(who)];
}

int aboard(int who) { return who == kStrongman ? static_cast<int>(kStrongAboard) : who == kUmbrella ? static_cast<int>(kLadyAboard) : who; }

const MeshPtr& chickMesh()
{
    static const MeshPtr mesh = [] {
        const glm::vec3 down = srgb(0xFFE24A);
        MeshData m = ellipsoid({1.15f, 1.1f, 1.1f}, 12, down);
        m.append(ellipsoid(glm::vec3(0.85f), 12, down), moved({0.0f, 1.35f, 0.25f}));
        for (const float x : {-1.0f, 1.0f}) {
            m.append(ellipsoid({0.17f, 0.24f, 0.12f}, 6, kIron), moved({0.36f * x, 1.55f, 1.02f}));
            m.append(ellipsoid({0.35f, 0.13f, 0.5f}, 6, srgb(0xFF8A12)), moved({0.5f * x, -1.15f, 0.3f}));
        }
        m.append(tube({{0.0f, 1.25f, 0.9f}, {0.0f, 1.18f, 1.6f}}, {0.34f, 0.0f}, 6, srgb(0xFF8A12)));
        m.append(tube({{0.0f, 2.1f, 0.2f}, {0.15f, 2.6f, 0.0f}}, {0.14f, 0.0f}, 5, down));
        return share(std::move(m));
    }();
    return mesh;
}

const MeshPtr& chickWingMesh() // reaches along +X
{
    static const MeshPtr mesh = share([] {
        MeshData m;
        m.append(ellipsoid({0.85f, 0.2f, 0.55f}, 8, srgb(0xFFC41E)), moved({0.8f, 0.0f, 0.0f}));
        return m;
    }());
    return mesh;
}

const MeshPtr& bombMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m = ellipsoid(glm::vec3(1.9f), 16, srgb(0x3A1458));
        m.append(models::cylinder(0.7f, 0.6f, 0.6f, 10, kGold), moved({0.0f, 1.65f, 0.0f}));
        m.append(tube({{0.0f, 2.2f, 0.0f}, {0.3f, 2.8f, 0.0f}, {0.9f, 3.0f, 0.0f}}, {0.14f, 0.13f, 0.12f}, 5, kCream));
        for (const float x : {-1.0f, 1.0f}) {
            m.append(ellipsoid({0.46f, 0.4f, 0.2f}, 8, kGold), place({0.68f * x, 0.4f, 1.68f}, {-12.0f, 0.0f, 24.0f * x}));
            m.append(ellipsoid({0.16f, 0.2f, 0.15f}, 6, kIron), moved({0.62f * x, 0.36f, 1.88f}));
        }
        m.append(prism({{-0.95f, -0.35f}, {-0.6f, -0.8f}, {0.6f, -0.8f}, {0.95f, -0.35f}, {0.5f, -0.5f}, {0.25f, -0.3f}, {0.0f, -0.5f}, {-0.25f, -0.3f}, {-0.5f, -0.5f}}, 0.4f, kCream), moved({0.0f, 0.0f, 1.7f}));
        return share(std::move(m));
    }();
    return mesh;
}

// The back of a white cartoon glove, fingers up, origin in the palm.
const MeshPtr& gloveMesh(bool shut)
{
    static const std::array<MeshPtr, 2> meshes = [] {
        std::array<MeshPtr, 2> all;
        const glm::vec3 white = srgb(0xFFFDF6);
        for (int k = 0; k < 2; ++k) {
            const bool fist = k == 1;
            MeshData m = ellipsoid({1.75f, 1.65f, 0.85f}, 16, white);
            for (int i = 0; i < 3; ++i) {
                const float a = glm::radians(fist ? 26.0f - 26.0f * static_cast<float>(i) : 30.0f - 30.0f * static_cast<float>(i));
                const glm::vec3 way(-std::sin(a), std::cos(a), 0.0f);
                if (fist)
                    m.append(tube({1.1f * way, 1.9f * way, 2.15f * way + glm::vec3(0.0f, -0.1f, -0.9f)}, {0.62f, 0.68f, 0.6f}, 9, white));
                else
                    m.append(tube({1.0f * way, 2.3f * way, 3.3f * way, 3.75f * way}, {0.6f, 0.68f, 0.64f, 0.3f}, 9, white));
                m.append(tube({glm::vec3(0.0f, -0.55f, 0.8f) + 0.35f * way, glm::vec3(0.0f, -0.3f, 0.8f) + 1.05f * way}, {0.11f, 0.13f}, 5, kIron));
            }
            const glm::vec3 thumb = fist ? glm::vec3(1.5f, 0.9f, -0.5f) : glm::vec3(3.0f, 0.75f, 0.0f);
            m.append(tube({{0.9f, -0.6f, 0.0f}, 0.62f * thumb + glm::vec3(0.35f, -0.15f, 0.0f), thumb}, {0.62f, 0.66f, 0.42f}, 9, white));
            m.append(models::lathe({{0.95f, -0.45f}, {1.35f, -0.5f}, {1.5f, 0.0f}, {1.35f, 0.5f}, {0.95f, 0.45f}, {0.95f, -0.45f}}, 14, kRed), moved({0.0f, -1.85f, 0.0f}));
            m.append(models::cylinder(1.05f, 0.95f, 1.0f, 12, kGold), moved({0.0f, -3.2f, 0.0f}));
            all[static_cast<size_t>(k)] = share(std::move(m));
        }
        return all;
    }();
    return meshes[shut ? 1 : 0];
}

const MeshPtr& buoyRingMesh()
{
    static const MeshPtr mesh = share(models::lifebuoy());
    return mesh;
}

// Swims towards -X, waterline at y = 0.
const MeshPtr& whaleMesh()
{
    static const MeshPtr mesh = [] {
        const glm::vec3 blue = srgb(0x2F7FE0), belly = srgb(0xE8F6FF);
        MeshData m = ellipsoid({6.8f, 3.6f, 3.7f}, 22, blue);
        m.append(ellipsoid({6.2f, 2.9f, 3.45f}, 20, belly), moved({-0.75f, -0.95f, 0.0f}));
        m.append(tube({{4.6f, 0.3f, 0.0f}, {8.0f, 1.0f, 0.0f}, {9.9f, 3.0f, 0.0f}}, {2.2f, 1.1f, 0.6f}, 10, blue));
        for (const float z : {-1.0f, 1.0f}) {
            m.append(ellipsoid({1.1f, 0.35f, 2.0f}, 10, blue), place({10.4f, 3.6f, 1.6f * z}, {0.0f, -24.0f * z, 24.0f}));
            m.append(ellipsoid({1.5f, 0.3f, 2.0f}, 10, srgb(0x1F5CB8)), place({-1.0f, -0.9f, 4.3f * z}, {24.0f * z, 0.0f, 0.0f}));
            m.append(ellipsoid({0.55f, 0.66f, 0.3f}, 10, kCream), place({-4.1f, 1.1f, 2.85f * z}, {0.0f, -34.0f * z, 0.0f}));
            m.append(ellipsoid({0.28f, 0.4f, 0.2f}, 8, kIron), place({-4.35f, 1.1f, 3.05f * z}, {0.0f, -34.0f * z, 0.0f}));
        }
        m.append(models::lathe({{0.5f, 0.0f}, {0.9f, 0.0f}, {0.8f, 0.35f}, {0.5f, 0.35f}, {0.5f, 0.0f}}, 10, srgb(0x1F5CB8)), moved({-1.4f, 3.35f, 0.0f}));
        return share(std::move(m));
    }();
    return mesh;
}

// A round rowing boat with two frightened people.
const MeshPtr& dinghyMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        const glm::mat4 oval = sized({1.0f, 1.0f, 1.7f});
        m.append(models::lathe({{0.0f, -1.0f}, {1.6f, -0.9f}, {2.5f, 0.2f}, {2.8f, 1.5f}, {2.45f, 1.5f}, {2.2f, 0.4f}, {0.0f, 0.3f}}, 14, srgb(0xFF7A1C)), oval);
        m.append(models::lathe({{2.35f, 1.4f}, {2.95f, 1.4f}, {2.95f, 1.8f}, {2.35f, 1.8f}, {2.35f, 1.4f}}, 14, kCream), oval);
        m.append(*personMesh(0), moved({0.0f, 0.1f, -1.7f}) * turned(-0.5f * kPi, kUp) * sized(0.72f));
        m.append(*personMesh(5), moved({0.0f, 0.1f, 1.7f}) * turned(-0.5f * kPi, kUp) * sized(0.72f));
        return share(std::move(m));
    }();
    return mesh;
}

// Sails along -Z, 28 long.
const MeshPtr& ferryMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        const std::vector<glm::vec2> deck{{-4.4f, -13.0f}, {4.4f, -13.0f}, {5.0f, -8.0f}, {5.0f, 7.0f}, {2.6f, 12.0f}, {0.0f, 14.5f}, {-2.6f, 12.0f}, {-5.0f, 7.0f}, {-5.0f, -8.0f}};
        const glm::mat4 flat = turned(-0.5f * kPi, glm::vec3(1.0f, 0.0f, 0.0f));
        m.append(prism(deck, 4.6f, kBlue), moved({0.0f, 1.0f, 0.0f}) * flat);
        m.append(prism(deck, 0.7f, kCream), moved({0.0f, 3.5f, 0.0f}) * flat * sized({1.05f, 1.03f, 1.0f}));
        m.append(prism(deck, 1.0f, kRed), moved({0.0f, -0.1f, 0.0f}) * flat * sized({1.02f, 1.01f, 1.0f}));
        m.append(bevelBox({3.9f, 1.7f, 8.6f}, 0.3f, kCream), moved({0.0f, 5.4f, 1.2f}));
        m.append(bevelBox({4.3f, 0.25f, 9.2f}, 0.1f, kTeal), moved({0.0f, 7.2f, 1.2f}));
        m.append(bevelBox({3.0f, 1.4f, 5.2f}, 0.3f, kCream), moved({0.0f, 8.6f, 0.2f}));
        m.append(bevelBox({3.4f, 0.25f, 5.8f}, 0.1f, kTeal), moved({0.0f, 10.1f, 0.2f}));
        for (const float x : {-1.0f, 1.0f}) {
            for (int i = 0; i < 6; ++i)
                m.append(glowing(bevelBox({0.12f, 0.75f, 0.85f}, 0.05f, srgb(0xFFE08A)), Glow::Window), moved({3.95f * x, 5.6f, -5.6f + 2.7f * static_cast<float>(i)}));
            for (int i = 0; i < 4; ++i)
                m.append(glowing(ellipsoid({0.12f, 0.6f, 0.6f}, 10, srgb(0xFFE08A)), Glow::Window), moved({3.05f * x, 8.7f, -3.4f + 2.4f * static_cast<float>(i)}));
        }
        for (const float z : {-2.2f, 2.4f}) {
            addCandy(m, {0.0f, 10.2f, z}, {0.0f, 15.0f, z + 0.7f}, 1.15f, 3, kRed, kCream);
            m.append(models::cylinder(1.35f, 1.35f, 0.6f, 10, kIron), moved({0.0f, 14.9f, z + 0.7f}));
        }
        return share(std::move(m));
    }();
    return mesh;
}

const MeshPtr& foamLinesMesh() // drawn water that rushes past, one tile along X
{
    static const MeshPtr mesh = [] {
        MeshData m;
        Rng rng(77);
        for (int i = 0; i < 44; ++i) {
            const float length = rng.range(1.2f, 4.6f), wide = rng.range(0.10f, 0.26f);
            m.append(models::box({length, 0.03f, wide}, glm::vec3(1.0f)), moved({rng.range(0.0f, 60.0f), 0.0f, rng.range(-46.0f, 16.0f)}));
        }
        return share(std::move(m));
    }();
    return mesh;
}

const MeshPtr& tideEyesMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (const float z : {-1.0f, 1.0f}) {
            m.append(ellipsoid({0.9f, 1.9f, 1.6f}, 12, srgb(0xFFF6C8)), place({0.0f, 0.0f, 3.1f * z}, {18.0f * z, 0.0f, 0.0f}));
            m.append(ellipsoid({0.5f, 0.85f, 0.55f}, 10, srgb(0x2A0A40)), moved({0.65f, -0.2f, 2.8f * z}));
        }
        return share(std::move(m));
    }();
    return mesh;
}

const MeshPtr& gullPart(int part)
{
    static const std::array<MeshPtr, 3> meshes{{share(models::gullBody()), share(models::gullInnerWing()), share(models::gullOuterWing())}};
    return meshes[static_cast<size_t>(part)];
}

// A firework drawn with a thick pen, radius 1. First whole rays, then only their ends, at last loose stars.
const MeshPtr& burstMesh(int stage)
{
    static const std::array<MeshPtr, 3> meshes = [] {
        std::array<MeshPtr, 3> all;
        constexpr int kRays = 30;
        for (int k = 0; k < 3; ++k) {
            MeshData m;
            for (int i = 0; i < kRays; ++i) {
                const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(kRays), a = 2.39996f * static_cast<float>(i);
                const float flat = std::sqrt(1.0f - y * y), reach = i % 3 == 0 ? 0.68f : 1.0f;
                const glm::vec3 way = reach * glm::vec3(flat * std::cos(a), y, flat * std::sin(a));
                const glm::vec3 color = i % 3 == 0 ? glm::vec3(1.0f, 0.93f, 0.7f) : glm::vec3(1.0f);
                if (k < 2)
                    m.append(tube({(k == 0 ? 0.15f : 0.62f) * way, way}, {0.006f, k == 0 ? 0.034f : 0.024f}, 5, color));
                m.append(icosphere(0, color), moved(way) * sized(k == 2 ? 0.045f : 0.06f));
            }
            all[static_cast<size_t>(k)] = share(std::move(m));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(stage)];
}

// In front of the pier, rises towards +X and ends at the origin. Two rails for the two rims; the gondolas pass between them.
constexpr float kRailLow = 4.4f, kRailRise = 5.0f, kRailLength = 14.0f;
float railTop(float x) // -kRailLength..0
{
    const float t = 1.0f + x / kRailLength;
    return kRailLow + kRailRise * t * t;
}

const MeshPtr& rampMesh()
{
    static const MeshPtr mesh = [] {
        MeshData m;
        for (const float z : {-kRimZ - 0.1f, kRimZ + 0.1f}) {
            std::vector<glm::vec2> side{{-kRailLength - 4.0f, -1.5f}, {0.0f, -1.5f}};
            for (int i = 0; i <= 8; ++i) {
                const float x = -kRailLength * static_cast<float>(i) / 8.0f;
                side.emplace_back(x, railTop(x));
            }
            m.append(prism(side, 1.1f, kGold), moved({0.0f, 0.0f, z}));
            for (int i = 0; i < 4; ++i) {
                const float x = -11.0f + 3.0f * static_cast<float>(i), low = railTop(x) - 2.3f;
                m.append(prism({{x - 0.9f, low}, {x + 0.1f, low}, {x + 1.0f, low + 1.5f}, {x, low + 1.5f}}, 1.2f, kRed), moved({0.0f, 0.0f, z}));
            }
        }
        for (const float s : {-1.0f, 1.0f}) { // flags beside its end
            m.append(rod({-0.4f, -1.5f, s * 7.0f}, {-0.4f, 11.0f, s * 7.0f}, 0.2f, kCream));
            m.append(prism({{0.0f, 0.0f}, {-3.4f, 1.1f}, {0.0f, 2.2f}}, 0.16f, kPink), moved({-0.4f, 8.6f, s * 7.0f}));
        }
        return share(std::move(m));
    }();
    return mesh;
}

// ---- Drawing over the picture ------------------------------------------------------------------------------------------

void drawSign(const Canvas& c, const ImVec2& p, float radius, int kind, ImU32 color)
{
    const std::vector<glm::vec2>& outline = signOutline(kind);
    std::vector<ImVec2> points;
    for (auto it = outline.rbegin(); it != outline.rend(); ++it)
        points.emplace_back(p.x + radius * it->x, p.y - radius * it->y);
    const int n = static_cast<int>(points.size());
    c.list->AddConcavePolyFilled(points.data(), n, color);
    c.list->AddPolyline(points.data(), n, hud::kInk, 3.0f * c.u, ImDrawFlags_Closed);
}

// A headline that jumps in and leaves again.
void headline(const Canvas& c, float age, float life, ImU32 color, const char* text, float size = 52.0f, float y = 134.0f)
{
    if (age < 0.0f || age > life)
        return;
    const float grow = hud::easeOutBack(std::min(age / 0.22f, 1.0f));
    const float alpha = std::min((life - age) / 0.25f, 1.0f);
    c.text(0.5f * c.width, (y - 0.5f * size * grow) * c.u, size * grow * c.u, color, text, Canvas::Align::Center, alpha);
}

// What to do now, on a board that nobody overlooks. y is its middle.
void sign(const Canvas& c, float y, float size, ImU32 color, const char* line, float time)
{
    const float s = size * c.u, w = c.keyLineWidth(line, s), x = 0.5f * (c.width - w), pad = 24.0f * c.u, edge = 5.0f * c.u;
    c.slab(x - pad - edge, y * c.u - s - edge, w + 2.0f * pad + 2.0f * edge, 2.0f * s + 2.0f * edge, hud::kInk);
    c.slab(x - pad, y * c.u - s, w + 2.0f * pad, 2.0f * s, color);
    c.keyLine(x, y * c.u, s, hud::kPaper, line, time);
}

// Two circles that meet at the right moment.
void beatRing(const Canvas& c, const ImVec2& p, float left, float lead, bool now)
{
    const float share = glm::clamp(left / lead, 0.0f, 1.0f);
    c.list->AddCircle(p, 34.0f * c.u, hud::kInk, 40, 10.0f * c.u);
    c.list->AddCircle(p, 34.0f * c.u, now ? hud::kGreen : hud::kGold, 40, 5.0f * c.u);
    c.list->AddCircle(p, (34.0f + 80.0f * share) * c.u, hud::kInk, 48, 7.0f * c.u);
    c.list->AddCircle(p, (34.0f + 80.0f * share) * c.u, now ? hud::kGreen : hud::kPaper, 48, 3.5f * c.u);
}

// A curved arrow around a point. from and to are angles on the screen, clockwise.
void curl(const Canvas& c, const ImVec2& p, float radius, float from, float to, float thick, ImU32 color)
{
    for (int pass = 0; pass < 2; ++pass) {
        c.list->PathArcTo(p, radius, std::min(from, to), std::max(from, to), 40);
        c.list->PathStroke(pass ? color : hud::kInk, 0, (thick + (pass ? 0.0f : 6.0f)) * c.u);
    }
    const float side = to > from ? 1.0f : -1.0f;
    c.arrow(ImVec2(p.x + radius * std::cos(to), p.y + radius * std::sin(to)), {-side * std::sin(to), side * std::cos(to)}, 2.2f * thick * c.u, color);
}

// ---- Rules -------------------------------------------------------------------------------------------------------------

// Round 1. Positions are in the front frame: the wheel turns in the plane z = 0, the camera looks along -Z.
constexpr float kCatchZ = 13.0f;     // everything falls in this plane, in front of the pier
constexpr float kFlick = 280.0f;     // canvas units per second; slower ones only let go
constexpr float kShake = 0.8f;       // a gondola warns for so long
constexpr int kSpareBuoys = 3;
constexpr std::array<float, 2> kGusts{{9.0f, 19.4f}};
constexpr float kGustWarning = 0.9f, kGustTime = 1.5f;
constexpr float kDiveOut = 0.32f;    // seconds between the spokes
constexpr int kSeats = 3;            // in a gondola
constexpr int kPlaces = 9;           // on the pier
constexpr float kFuse = 3.4f;        // of a bomb in the hand
constexpr int kMostCatches = 5;       // of the same one: no endless juggling
constexpr float kPatience = 3.5f;    // of a passenger there
constexpr int kBird = kFigures, kBomb = kFigures + 1; // more things that fall
struct Drop { float at; int what; int level = 0; }; // level: from which difficulty on
constexpr int kAny = -1;
constexpr std::array<Drop, 22> kRain{{{0.3f, kAny}, {2.6f, kAny}, {4.8f, kUmbrella}, {5.8f, kAny}, {7.0f, kAny, 1}, {8.2f, kStrongman}, {10.4f, kBird}, {11.2f, kAny, 1}, {12.4f, kUmbrella},
                                      {13.0f, kAny}, {14.4f, kAny, 1}, {15.4f, kBomb}, {16.4f, kAny, 2}, {17.4f, kStrongman}, {18.6f, kAny}, {19.4f, kAny, 1}, {20.4f, kBomb}, {21.4f, kUmbrella},
                                      {22.2f, kAny, 2}, {23.0f, kBird}, {24.2f, kAny}, {24.9f, kAny}}};
constexpr int kLastFall = 3;         // people in the gondola that breaks off
constexpr float kCreak = 2.8f;       // seconds until it does

// Round 2
constexpr float kGateSpeed = 0.75f;
struct Wish { int bottom, top, kind; float patience; }; // 0: one, 1: two at once, 2: the queen, 3: in a faded world, 4: in a hurry
constexpr std::array<Wish, 11> kWishes{{{1, 0, 0, 9.5f}, {1, 0, 0, 6.8f}, {0, 1, 0, 6.2f}, {1, 1, 1, 7.6f}, {1, 0, 4, 5.0f}, {0, 1, 4, 4.8f}, {1, 0, 4, 4.6f}, {1, 1, 1, 6.8f}, {1, 0, 2, 7.0f}, {1, 0, 3, 5.4f}, {0, 1, 3, 4.8f}}};
constexpr int kAllWishes = 14;       // the queen has two
constexpr int kMostFallen = 4;       // then the round is cut short
constexpr std::array<const char*, kColors> kSigns{{"HEART", "STAR", "MOON", "CLOVER"}};
constexpr int kFaded = 9;             // from this wave on without colours
constexpr float kBump = 0.4f;
constexpr float kLeap = 0.5f;         // into the gondola
constexpr float kPhotoTime = 0.8f;

// Round 3. It is played in the frame of the pad: the wheel rolls towards +X, the camera is on the side of the railway.
constexpr float kRollY = 23.0f;      // height of the hub while it rolls: the gondolas paddle in the water
constexpr float kRollZ = -20.0f;     // beside the pier
constexpr float kHopHeight = 17.0f;  // the gondolas have to get over it as well
float hopTime(float speed, float far) { return glm::clamp(far / std::max(speed, 1.0f), 0.0375f * far, 0.053f * far); } // about the same distance at each speed
constexpr float kLeapTime = 1.8f;
constexpr float kLead = 2.6f;        // seconds in which one sees what comes
enum Seg { kBreak, kSpinUp, kHops, kWind, kFerry, kRun, kFlight, kHome };
enum Thing { kDinghy, kBuoy, kWhale };
constexpr float kPatrol = 0.6f;      // size of the buoys
constexpr std::array<Drop, 7> kSeaWay{{{0.3f, kDinghy}, {3.9f, kBuoy}, {7.0f, kWhale}, {11.4f, kBuoy}, {14.4f, kDinghy, 1}, {16.6f, kBuoy, 1}, {18.8f, kWhale, 2}}};
// How many of them come on this difficulty.
float seaWay(const Stage& stage)
{
    return static_cast<float>(std::count_if(kSeaWay.begin(), kSeaWay.end(), [&](const Drop& d) { return d.level <= stage.pick(0, 1, 2); }));
}
constexpr float kTideSpeed = 17.0f;
constexpr float kFallOver = 1.05f;   // radians of tilt: the end of the axle is in the water
constexpr float kUnsteady = 0.5f;    // from here on it topples
constexpr float kWindTime = 6.0f;
constexpr float kWindPatience = 5.0f; // so long each of the two lessons before the first gust waits for the right key
constexpr float kRecover = 2.0f;     // after a fall it rights itself for so long
constexpr float kRampEnd = 17.0f;    // in front of the middle of the pier
constexpr float kRampBest = 9.0f;
constexpr float kJumpEarly = 24.0f;  // so far before the end of the ramp one can jump
constexpr float kLeapTop = 58.0f;    // of the hub on the way out of the stand and back: over the trestle, gondolas included

class FerrisWheel final : public Attraction {
public:
    RideId id() const override { return RideId::FerrisWheel; }
    const char* name() const override { return "FERRIS WHEEL"; }
    const char* verb() const override { return "CATCH AND THROW"; }
    ImU32 color() const override { return hud::kPink; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"RAINING PASSENGERS", "[DRAG] grab falling guests, swipe them into a gondola"},
                 {"WRONG COLOUR!", "Turn the wheel with [A] [D]   Bring the wanted sign to the ring"},
                 {"RUNAWAY WHEEL", "Draw circles with the mouse = speed   [SPACE] hop"}}};
    }

    void begin(Stage& stage, int round) override
    {
        m_round = round;
        m_playing = true;
        m_over = false;
        m_home = false;
        m_age = m_doneAge = 0.0f;
        m_done = false;
        m_clock = {};
        m_pops.clear();
        m_trace.clear();
        m_bot = {};
        m_hub = {0.0f, kHubY, 0.0f};
        m_tilt = m_tiltSpeed = m_hop = m_hopSpeed = m_squash = 0.0f;
        m_quality[static_cast<size_t>(round)] = 0.0f;
        m_spared = 0.0f;
        for (Gondola& g : m_gondolas)
            g = {};
        if (round == 0) {
            m_quality = {};
            m_hurts = 0;
            m_mistaken = {};
            m_known = {};
            m_waited = {};
            m_rainAge = 0.0f;
            m_alone = m_bombSeen = false;
            m_lastLost = 0;
            m_angle = 0.2f;
            m_spin = 0.0f;
            m_fallers.clear();
            m_landing.clear();
            m_dip = 0.0f;
            m_look = 26.0f;
            m_side = -1.0f;
            m_nextDrop = m_saved = m_fumbles = m_lastSaved = m_treats = m_onPier = 0;
            m_lastSlow = -10.0f;
            m_style = 0.0f;
            m_tired = false;
            m_buoys = stage.pick(kSpareBuoys, 1, 0);
            m_finale = 0;
            m_rings = {0.25f, 0.0f, 0.0f};
            m_hand = {0.0f, 20.0f, kCatchZ};
        } else if (round == 1) {
            m_angle = 0.5f * kStep;
            m_spin = 0.0f;
            m_wave = -1;
            m_guests.clear();
            m_aboard = m_fallen = 0;
            m_pause = 0.0f;
            m_joy = m_charge = m_fade = m_photo = 0.0f;
            m_finale = 0;
            m_rings = {0.6f, 0.0f, 0.0f};
            nextWave(stage);
        } else {
            for (int i = 0; i < kGondolas; ++i)
                board(i, i % kPeople, false);
            board(2, kQueen, false);
            for (Gondola& g : m_gondolas)
                g.glad = 0.0f;
            m_spin = 0.0f;
            m_seg = kBreak;
            m_segAge = 0.0f;
            m_energy = 0.12f;
            m_speed = 0.0f;
            m_way = 0.0f;
            m_pier = 0.0f;
            m_gap = 62.0f;
            m_turning = 0.0f;
            m_things.clear();
            m_nextThing = m_cleared = 0;
            m_upright = m_braked = m_finish = 0.0f;
            m_ferry = {};
            m_gapPush = m_safe = m_drop = 0.0f;
            m_fell = false;
            m_hopWish = 0.0f;
            m_rings = {0.3f, 0.0f, 0.0f};
        }
    }

    void update(Stage& stage, const Input& input, float dt) override
    {
        const float real = m_clock.real(dt);
        m_real = real;
        m_age += dt;
        m_teaches = false;
        m_spared = std::max(m_spared - real, 0.0f);
        for (Gondola& g : m_gondolas) { // they swing like bells
            g.push += (-9.0f * g.swing - 1.3f * g.push) * dt;
            g.swing += g.push * dt;
        }
        for (Pop& pop : m_pops) {
            pop.wait -= dt;
            if (pop.gone)
                pop.age += dt;
            if (pop.wait <= 0.0f && !pop.gone) {
                pop.gone = true;
                stage.fx.firework(out(stage, pop.where), pop.color);
                stage.fx.shake(0.12f);
            }
        }
        m_pops.erase(std::remove_if(m_pops.begin(), m_pops.end(), [](const Pop& pop) { return pop.age > kBurstLife; }), m_pops.end());
        if (m_round == 0)
            updateRain(stage, input, dt, real);
        else if (m_round == 1)
            updateOrder(stage, input, dt, real);
        else
            updateRunaway(stage, input, dt, real);
        if (m_done && (m_doneAge += real) > m_doneFor) {
            m_over = true;
            m_home = m_round == 2;
        }
        m_clock.pass(real);
    }

    bool over() const override { return m_over; }

    float quality() const override
    {
        float sum = 0.0f;
        for (int i = 0; i <= m_round; ++i)
            sum += m_quality[static_cast<size_t>(i)];
        return glm::clamp(sum / static_cast<float>(m_round + 1) - 0.06f * static_cast<float>(m_hurts), 0.0f, 1.0f);
    }

    void end(Stage&) override // the rides change nothing in the world but the props of a step
    {
        m_playing = false;
        m_fallers.clear();
        m_landing.clear();
        m_guests.clear();
        m_things.clear();
        m_pops.clear();
    }

    Shot shot(const Stage& stage) const override
    {
        glm::vec3 eye(0.0f, 27.0f, 62.0f), target(0.0f, 22.0f, 0.0f);
        Shot shot;
        shot.fov = 0.95f;
        shot.follow = 4.0f;
        if (m_round == 0) { // follows whoever falls, first from the left, then from the right
            eye = {11.0f * m_side, m_look - 1.0f, 50.0f};
            target = {1.5f * m_side, m_look, 0.0f};
            shot.follow = 3.0f;
            if (m_finale == 1)
                eye = {9.0f * m_side, 38.0f, 38.0f}, target = {0.6f * m_wreck.x, m_wreck.y - 5.0f, 0.0f};
            else if (m_finale >= 2)
                eye = {5.0f * m_side, m_look - 1.0f, 55.0f}, target = {0.15f * m_wreck.x, m_look, 0.0f}, shot.follow = 4.0f;
            if (m_done)
                eye = {-12.0f, 13.0f, 47.0f}, target = {0.0f, 26.0f, 0.0f}, shot.follow = 2.0f, shot.fov = 1.05f;
        } else if (m_round == 1) {
            orderShot(shot, eye, target);
        } else {
            runawayShot(shot, eye, target);
        }
        shot.eye = out(stage, eye);
        shot.target = out(stage, target);
        return shot;
    }

    void addBuilding(World& world, const Stage& stage, float restored) const override
    {
        if (m_playing) {
            const bool sea = m_round == 2;
            const glm::mat4 pier = stage.pad * moved({sea ? m_pier : 0.0f, 0.0f, 0.0f}) * turned(kPi, kUp);
            if (!sea || (m_pier < 150.0f && m_pier > -150.0f))
                world.props.push_back(meshProp(pierMesh(), pier));
            const glm::mat4 body = frame(stage) * bodyAt() * sized({1.0f + 0.5f * m_squash, 1.0f - m_squash, 1.0f});
            const int mood = sea && m_seg != kHome ? 2 : m_round == 0 && !m_done ? 2 : 1;
            const float bright = sea ? 1.6f : 1.0f; // that side lies in the shade
            addWheel(world, body, m_angle, false, mood, m_rings, stage.time, bright);
            for (int i = 0; i < kGondolas; ++i) {
                const Gondola& g = m_gondolas[static_cast<size_t>(i)];
                if (g.lost)
                    continue;
                const glm::mat4 hang = body * moved(onRing(kRim, m_angle + kStep * static_cast<float>(i))) * turned(g.swing, kAxis);
                world.props.push_back(meshProp(gondolaMesh(kLayout[static_cast<size_t>(i)]), hang, glm::vec4(glm::vec3(bright * (1.0f + 0.7f * g.glad)), 1.0f)));
            }
            return;
        }
        const float t = m_home ? 1.0f : restored;
        const float ruin = 1.0f - smooth(t);
        const glm::mat4 pier = stage.pad * turned(kPi, kUp);
        world.props.push_back(meshProp(pierMesh(), pier));
        // The ruin has slipped off its axle and lost two gondolas; one of them drifts beside it.
        const glm::mat4 body = (m_home ? stage.pad : pier) * moved({-2.0f * ruin, kHubY - 5.0f * ruin, 1.2f * ruin}) * turned(0.16f * ruin, glm::vec3(1.0f, 0.0f, 0.0f)) * turned(-0.1f * ruin, kAxis);
        const float angle = 0.2f + 0.22f * t * stage.time * (t > 0.99f ? 1.0f : 0.0f);
        const float glow = smooth(2.0f * t - 1.0f);
        addWheel(world, body, angle, t < 0.5f, t < 0.5f ? 0 : 1, {glow, glow, glow}, stage.time);
        for (int i = 0; i < kGondolas; ++i) {
            const float k = static_cast<float>(i);
            glm::mat4 hang = body * moved(onRing(kRim, angle + kStep * k)) * turned(-0.1f * ruin * k * std::sin(2.6f * k) + 0.06f * t * std::sin(1.7f * stage.time + k), kAxis);
            if (i == 1 && t < 0.5f) {
                hang = pier * moved({19.0f, 4.4f + 0.3f * std::sin(stage.time), 8.0f}) * turned(0.6f, kAxis) * turned(0.5f, kUp);
            } else if (i == 6 && t < 0.5f) {
                continue;
            }
            world.props.push_back(meshProp(gondolaMesh(kLayout[static_cast<size_t>(i)]), hang));
            if (t > 0.5f)
                world.props.push_back(meshProp(personMesh(i % kPeople), hang * moved({0.0f, -5.6f + 0.12f * std::abs(std::sin(4.0f * stage.time + k)), 0.0f}) * sized(kAboard * smooth(3.0f * t - 1.5f))));
        }
    }

    void addActors(World& world, const Stage& stage) const override
    {
        const glm::mat4 base = frame(stage);
        const glm::mat4 body = base * bodyAt() * sized({1.0f + 0.5f * m_squash, 1.0f - m_squash, 1.0f});
        for (int i = 0; i < kGondolas; ++i) { // who sits in the gondolas
            const Gondola& g = m_gondolas[static_cast<size_t>(i)];
            if (g.lost)
                continue;
            const glm::mat4 hang = body * moved(onRing(kRim, m_angle + kStep * static_cast<float>(i))) * turned(g.swing, kAxis);
            const bool leaves = m_round == 0 && std::any_of(m_fallers.begin(), m_fallers.end(), [i](const Faller& f) { return f.state == Fall::Shaking && f.gondola == i; });
            for (int k = 0; k < g.count; ++k) {
                const bool alone = g.count == 1 && !leaves;
                const float phase = 1.7f * static_cast<float>(i + 3 * k), bounce = 0.2f * std::abs(std::sin(6.0f * stage.time + phase));
                const glm::vec3 p = alone ? glm::vec3(0.0f, bounce, 0.0f) : k == 0 ? glm::vec3(-1.1f, bounce, -0.8f) : k == 1 ? glm::vec3(1.1f, bounce, 0.8f) : glm::vec3(1.0f, bounce, -1.5f);
                world.props.push_back(meshProp(personMesh(aboard(g.who[static_cast<size_t>(k)])), hang * moved(p + glm::vec3(0.0f, -5.6f, 0.0f)) * turned(0.12f * std::sin(3.0f * stage.time + phase), kAxis) * sized(kAboard)));
            }
        }
        for (const Pop& pop : m_pops) {
            if (!pop.gone)
                continue;
            const float t = pop.age / kBurstLife, open = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
            const glm::mat4 at = base * moved(pop.where - glm::vec3(0.0f, 5.0f * t * t, 0.0f)) * turned(7.0f * pop.where.x, kUp) * sized(3.0f + 10.0f * open);
            world.props.push_back(meshProp(burstMesh(t < 0.4f ? 0 : t < 0.72f ? 1 : 2), at, glm::vec4(1.15f * pop.color, 1.0f), true));
        }
        if (m_round == 0)
            addRain(world, stage, base);
        else if (m_round == 1)
            addOrder(world, stage, base);
        else
            addRunaway(world, stage, base);
    }

    void drawHud(const Canvas& c, const Stage& stage) const override
    {
        if (m_round == 0)
            drawRain(c, stage);
        else if (m_round == 1)
            drawOrder(c, stage);
        else
            drawRunaway(c, stage);
        if (m_spared > 0.0f)
            sign(c, 206.0f, 24.0f, hud::kTeal, "NO HEART LOST: THE FIRST ONE IS FREE", 0.0f);
    }

    bool hidesPointer() const override { return m_round == 0; }

    Input autoplay(const Stage& stage, const PassView& view) override
    {
        const float aspect = view.projection[1][1] / view.projection[0][0];
        const glm::vec2 size(720.0f * aspect, 720.0f);
        if (m_bot.fresh) {
            m_bot.fresh = false;
            m_bot.p = 0.5f * size;
        }
        m_bot.since += m_real;
        Input input;
        if (m_round == 0)
            input = playRain(stage, view, size);
        else if (m_round == 1)
            input = playOrder();
        else
            input = playRunaway(size);
        m_bot.p = glm::clamp(m_bot.p, glm::vec2(4.0f), size - 4.0f);
        input.pointer = m_bot.p;
        input.aim = screenRay(m_bot.p, size, view.view, view.projection);
        return input;
    }

private:
    struct Gondola {
        float swing = 0.0f, push = 0.0f; // angle and its speed
        int count = 0;
        std::array<int, kSeats> who{};
        bool lost = false;
        float glad = 0.0f; // shines for a moment
    };
    enum class Fall { Shaking, Falling, Held, Thrown, Flung, Swimming, Gone };
    struct Faller {
        int what = 0;
        Fall state = Fall::Shaking;
        glm::vec3 p{0.0f}, v{0.0f};
        float age = 0.0f; // in this state
        float turn = 0.0f, turning = 0.0f, phase = 0.0f;
        int gondola = 0;  // from which or into which
        glm::vec3 from{0.0f};
        float flight = 1.0f;
        int place = 0; // in the glove
        int catches = 0;
        bool warned = false;
        bool last = false; // one of the finale
        bool buoy = false; // got one
        bool person() const { return what < kFigures; }
    };
    struct Landing { // from a gondola to the pier
        int who = 0, place = 0;
        glm::vec3 from{0.0f};
        float age = 0.0f;
    };
    struct Guest {
        int color = 0;
        int who = 0;
        bool top = false;
        bool queen = false;
        int state = 0; // 0 waits, 1 jumps, 2 aboard, 3 falls, 4 gone, 5 wants to the top
        float left = 1.0f, patience = 1.0f, age = 0.0f;
        int gondola = 0;
        bool thrilled = false;
        glm::vec3 p{0.0f}, v{0.0f}; // while falling
    };
    struct Floating {
        int kind = kDinghy;
        bool judged = false, hit = false, spouted = false, afloat = false;
        float age = 0.0f;
        glm::vec3 p{0.0f, 0.0f, kRollZ}, v{0.0f}; // p.x is x
        float over = 0.0f; // how high the wheel was above it
        float turn = 0.0f;
    };
    struct FerryBoat {
        bool here = false;
        float x = 0.0f, z = 0.0f;
        bool crashed = false, gone = false;
        float nearest = 99.0f;
        float rock = 0.0f;
    };
    struct Pop {
        float wait = 0.0f;
        glm::vec3 where{0.0f}, color{1.0f};
        bool gone = false;
        float age = 0.0f; // since it burst
    };
    // Follows what slowMotion() does to the steps, for all that has to do with the hand of the player.
    struct Clock {
        float slow = 1.0f, left = 0.0f;
        float real(float dt) const { return dt / slow; }
        void pass(float real)
        {
            left -= real;
            if (left <= 0.0f)
                slow = std::min(slow + 3.5f * real, 1.0f);
        }
    };
    struct Bot {
        bool fresh = true;
        glm::vec2 p{640.0f, 360.0f}, way{0.0f};
        float since = 0.0f, wait = 0.0f;
        int step = 0;
        bool held = false;
    };

    // ---- Shared ----
    // The wheel as it is drawn, but for its squash; in the frame of frame().
    glm::mat4 bodyAt() const { return moved({m_hub.x, 0.0f, m_hub.z}) * turned(m_tilt, glm::vec3(1.0f, 0.0f, 0.0f)) * moved({0.0f, m_hub.y + m_hop, 0.0f}); }
    // Does a rim or a gondola touch one of these? hit(solid) decides for boxes, near(point) for the rims.
    template <typename Near, typename Hit>
    bool wheelTouches(const Near& near, const Hit& hit, glm::vec3& where) const
    {
        const glm::mat4 body = bodyAt();
        for (int i = 0; i < 72; ++i) {
            for (const float z : {-kRimZ, kRimZ}) {
                const glm::vec3 p(body * glm::vec4(onRing(kRim, kTurn * static_cast<float>(i) / 72.0f, z), 1.0f));
                if (near(p)) {
                    where = p;
                    return true;
                }
            }
        }
        for (int i = 0; i < kGondolas; ++i) {
            const Solid bowl{body * moved(onRing(kRim, m_angle + kStep * static_cast<float>(i))) * turned(m_gondolas[static_cast<size_t>(i)].swing, kAxis) * moved({0.0f, -5.0f, 0.0f}), {2.1f, 1.1f, 2.1f}};
            if (hit(bowl)) {
                where = glm::vec3(bowl.at[3]);
                return true;
            }
        }
        return false;
    }
    bool wheelTouches(const std::vector<Solid>& things, glm::vec3& where) const
    {
        for (const Solid& s : things)
            if (wheelTouches([&s](const glm::vec3& p) { return distance(s, p) < 0.45f; }, [&s](const Solid& g) { return touch(s, g); }, where))
                return true;
        return false;
    }
    glm::mat4 frame(const Stage& stage) const { return m_round == 2 ? stage.pad : stage.pad * turned(kPi, kUp); }
    glm::vec3 out(const Stage& stage, const glm::vec3& p) const { return m_round == 2 ? stage.at(p) : stage.at({-p.x, p.y, -p.z}); }
    glm::vec3 outWay(const Stage& stage, const glm::vec3& v) const { return m_round == 2 ? stage.along(v) : stage.along({-v.x, v.y, -v.z}); }
    // What can cost a heart. The first mistake with each rule is free but on Hard. Returns whether it was.
    enum Rule { kDrown, kExplode, kWreck, kWrong, kPicture, kCrash, kChomp, kTopple, kFerryHit, kSplat, kRules };
    bool hurt(Stage& stage, const glm::vec3& where, Rule rule)
    {
        const bool spared = !m_mistaken[rule] && stage.difficulty < Difficulty::Hard;
        m_mistaken[rule] = true;
        m_spared = spared ? 3.2f : 0.0f;
        if (spared)
            return true;
        ++m_hurts;
        stage.fx.hurt(where);
        return false;
    }
    // The first time the world almost stands still until the player does what the sign says; not for ever.
    enum Lesson { kGrab, kThrow, kGrabBomb, kThrowBomb, kHop, kBrake, kRamp, kLessons };
    void teach(Stage& stage, Lesson lesson, bool now, bool done)
    {
        if (done || m_waited[lesson] > 4.0f)
            m_known[lesson] = true;
        if (m_known[lesson] || !now)
            return;
        m_waited[lesson] += m_real;
        slow(stage, 0.05f, 0.08f);
        m_teaches = true;
    }
    void slow(Stage& stage, float scale, float seconds)
    {
        if (m_teaches)
            return;
        stage.fx.slowMotion(scale, seconds);
        m_clock.slow = scale;
        m_clock.left = seconds;
    }
    glm::vec3 pivot(int i) const { return m_hub + onRing(kRim, m_angle + kStep * static_cast<float>(i)); }
    glm::vec3 seat(int i) const
    {
        const float s = m_gondolas[static_cast<size_t>(i)].swing;
        return pivot(i) + glm::vec3(-kSeat * std::sin(s), kSeat * std::cos(s), 0.0f);
    }
    void board(int i, int who, bool jolt = true)
    {
        Gondola& g = m_gondolas[static_cast<size_t>(i)];
        if (g.count < kSeats)
            g.who[static_cast<size_t>(g.count++)] = who;
        else
            g.who[kSeats - 1] = who;
        g.glad = 1.0f;
        if (jolt)
            g.push += 1.6f;
    }
    // Head first between the spokes, over the lip of the gondola and under its roof. 0..1
    static glm::vec3 divePath(const glm::vec3& from, const glm::vec3& to, float t, float arc)
    {
        const glm::vec3 door = to + glm::vec3(0.0f, 1.5f, 6.6f);
        if (t < 0.7f) {
            const float s = t / 0.7f;
            return glm::mix(from, door, s) + glm::vec3(0.0f, arc * 4.0f * s * (1.0f - s), 0.0f);
        }
        const float s = (t - 0.7f) / 0.3f;
        return glm::mix(door, to, glm::vec3(s, s * s * s, s));
    }
    static float diveLean(float t) { return -1.35f * smooth(t / 0.65f) * (1.0f - smooth((t - 0.86f) / 0.14f)); }
    static glm::vec3 pierPlace(int i) { return i < 5 ? glm::vec3(-5.9f + 2.9f * static_cast<float>(i), kDeck, 8.5f) : glm::vec3(-4.4f + 2.9f * static_cast<float>(i - 5), kDeck, 5.9f); }
    void finish(float seconds)
    {
        m_done = true;
        m_doneAge = 0.0f;
        m_doneFor = seconds;
    }
    void fireworks(int count, float gap, float first)
    {
        const std::array<glm::vec3, 5> colors{{{1.0f, 0.2f, 0.15f}, {1.0f, 0.7f, 0.1f}, {0.15f, 0.6f, 1.0f}, {0.2f, 0.95f, 0.4f}, {1.0f, 0.25f, 0.7f}}};
        for (int i = 0; i < count; ++i) {
            const float a = 2.4f * static_cast<float>(i) + 0.6f;
            m_pops.push_back({first + gap * static_cast<float>(i), glm::vec3(0.0f, kHubY + 4.0f, 0.0f) + onRing(i % 3 == 0 ? 15.0f : 25.0f, a, m_round == 2 ? (i % 2 ? -10.0f : -20.0f) : i % 2 ? 6.0f : -8.0f), colors[static_cast<size_t>(i) % 5]});
        }
    }
    static void addWheel(World& world, const glm::mat4& body, float angle, bool broken, int mood, const std::array<float, 3>& rings, float time, float bright = 1.0f)
    {
        const glm::mat4 wheel = body * turned(angle, kAxis);
        world.props.push_back(meshProp(wheelMesh(broken), wheel, glm::vec4(glm::vec3(bright), 1.0f)));
        for (int r = 0; r < (broken ? 1 : 3); ++r) { // the outer ones have come off a ruin
            const float light = rings[static_cast<size_t>(r)];
            const float pulse = 0.85f + 0.25f * std::sin(9.0f * time - 2.0f * static_cast<float>(r));
            if (light > 0.05f)
                world.props.push_back(meshProp(bulbMesh(r), wheel, glm::vec4(glm::vec3((0.4f + 0.9f * light) * pulse), 1.0f), true));
            else
                world.props.push_back(meshProp(bulbMesh(r), wheel, glm::vec4(0.42f, 0.4f, 0.5f, 1.0f)));
        }
        world.props.push_back(meshProp(faceMesh(mood), body, glm::vec4(glm::vec3(bright), 1.0f)));
    }

    // ---- Round 1: raining passengers ----
    bool canTake(int i) const // not those behind the legs of the stand
    {
        const Gondola& g = m_gondolas[static_cast<size_t>(i)];
        return !g.lost && g.count < kSeats && std::sin(m_angle + kStep * static_cast<float>(i)) > -0.78f && !(m_finale == 1 && i == m_wreckIndex);
    }
    int heldCount() const
    {
        return static_cast<int>(std::count_if(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.state == Fall::Held; }));
    }
    // Where a point lies in the plane of the glove, seen from the eye.
    glm::vec2 inPlane(const glm::vec3& p) const
    {
        const float t = (kCatchZ - m_eye.z) / (p.z - m_eye.z);
        return glm::vec2(m_eye) + t * (glm::vec2(p) - glm::vec2(m_eye));
    }
    float canvasPerUnit() const { return 360.0f / (std::tan(0.475f) * std::max(m_eye.z - kCatchZ, 1.0f)); }
    // The gusts blow to one side, then to the other. Strength -1..1; also what comes: a warning.
    float gust(float ahead = 0.0f) const
    {
        for (size_t i = 0; i < kGusts.size(); ++i)
            if (const float t = m_rainAge + ahead - kGusts[i] * m_pace; m_finale == 0 && t > 0.0f && t < kGustTime)
                return (i % 2 ? -1.0f : 1.0f) * std::sin(kPi * t / kGustTime);
        return 0.0f;
    }

    void updateRain(Stage& stage, const Input& input, float dt, float real)
    {
        Fx& fx = stage.fx;
        const bool backwards = m_nextDrop >= 10;
        m_pace = stage.pick(1.0f, 0.75f, 0.61f, 0.54f);
        m_reach = stage.pick(5.2f, 4.0f, 3.4f, 3.0f);
        // Before they cost anything: how to grab and to throw a guest, then the same with a bomb
        for (const Faller& f : m_fallers) {
            const bool bomb = f.what == kBomb;
            if (!f.person() && !bomb)
                continue;
            const bool held = f.state == Fall::Held;
            if (f.state == Fall::Falling || held)
                teach(stage, bomb ? kGrabBomb : kGrab, f.age > 0.9f, held);
            if (held || f.state == Fall::Thrown || f.state == Fall::Flung)
                teach(stage, bomb ? kThrowBomb : kThrow, held && f.age > 0.05f, !held);
        }
        const float wanted = m_finale > 0 && !m_done ? 0.0f : m_done ? 1.1f : backwards ? stage.pick(-0.28f, -0.32f, -0.4f, -0.47f) : stage.pick(0.2f, 0.24f, 0.3f, 0.34f);
        m_spin += (wanted - m_spin) * std::min(1.8f * dt, 1.0f);
        m_angle += m_spin * dt;
        for (Gondola& g : m_gondolas)
            g.glad = std::max(g.glad - 1.6f * dt, 0.0f);
        m_side += ((backwards ? 1.0f : -1.0f) - m_side) * std::min(0.9f * real, 1.0f);
        float low = 30.0f;
        for (const Faller& f : m_fallers)
            if (f.state == Fall::Falling || f.state == Fall::Held)
                low = std::min(low, f.p.y);
        const float look = m_done ? 26.0f : m_finale == 2 && !m_spilled ? 42.0f : glm::mix(16.0f, m_finale >= 2 ? 40.0f : 28.0f, smooth((low - 4.0f) / (m_finale >= 2 ? 36.0f : 20.0f)));
        m_look += (look - m_look) * std::min(2.5f * dt, 1.0f);
        const float blow = gust();
        if (blow != 0.0f) {
            for (Gondola& g : m_gondolas)
                g.push += 7.0f * blow * dt;
            if (stage.rng.uniform() < 40.0f * dt) {
                const glm::vec3 from(-30.0f * glm::sign(blow), stage.rng.range(2.0f, 46.0f), stage.rng.range(9.0f, 20.0f));
                fx.streak(out(stage, from), out(stage, from + glm::vec3(44.0f * glm::sign(blow), stage.rng.range(-2.0f, 2.0f), 0.0f)), 0.4f);
            }
        }

        // The glove
        const glm::mat4 inward = glm::inverse(frame(stage));
        m_eye = glm::vec3(inward * glm::vec4(input.aim.origin, 1.0f));
        const glm::vec3 way = glm::mat3(inward) * input.aim.direction;
        glm::vec3 aimed = m_hand;
        if (way.z < -0.05f)
            aimed = m_eye + way * ((kCatchZ - m_eye.z) / way.z);
        const bool heavy = std::any_of(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.state == Fall::Held && f.what == kStrongman; });
        m_hand += (aimed - m_hand) * (1.0f - std::exp(-(heavy ? 13.0f : 45.0f) * real));
        m_trace.push_back({input.pointer, real});
        float kept = 0.0f;
        for (size_t i = m_trace.size(); i-- > 0;) {
            kept += m_trace[i].seconds;
            if (kept > 0.1f) {
                m_trace.erase(m_trace.begin(), m_trace.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }

        rainScript(stage, dt);
        const float scale = canvasPerUnit();
        m_grip = input.held ? 1.0f : 0.0f;
        m_dip *= std::exp(-8.0f * real);

        // Catching: the nearest one with a click, more of them while the button stays down
        // or when it runs into them, so nobody is punished for pressing early.
        if (!input.held)
            m_tired = false;
        if (input.pressed || (input.held && !m_tired && heldCount() < 3)) {
            int best = -1;
            const bool empty = heldCount() == 0;
            float nearest = scale * m_reach * (input.pressed || !empty || m_finale > 0 ? 1.0f : 0.75f);
            for (size_t i = 0; i < m_fallers.size(); ++i) {
                const Faller& f = m_fallers[i];
                const bool scoop = !empty;
                if (f.state != Fall::Falling || f.age < kDiveOut || f.catches >= kMostCatches || (scoop && !f.person()))
                    continue;
                const float d = scale * glm::distance(inPlane(f.p + glm::vec3(0.0f, 0.4f, 0.0f)), glm::vec2(aimed));
                if (d < nearest)
                    nearest = d, best = static_cast<int>(i);
            }
            if (best >= 0)
                grab(stage, m_fallers[static_cast<size_t>(best)]);
        }
        if ((input.released || !input.held) && heldCount() > 0)
            letGo(stage, scale);

        for (Faller& f : m_fallers)
            moveFaller(stage, f, dt, real);
        m_fallers.erase(std::remove_if(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.state == Fall::Gone; }), m_fallers.end());

        // At the pier the saved ones get off.
        for (int i = 0; i < kGondolas; ++i) {
            Gondola& g = m_gondolas[static_cast<size_t>(i)];
            if (g.count > 0 && !m_done && m_finale == 0 && std::abs(wrapped(m_angle + kStep * static_cast<float>(i) + 0.5f * kPi)) < 0.12f) {
                for (int k = 0; k < g.count; ++k)
                    getOff(i, g.who[static_cast<size_t>(k)], 0.15f * static_cast<float>(k));
                g.count = 0;
                fx.soundAt(Sound::Pickup, out(stage, {0.0f, 3.0f, 0.0f}), 0.6f);
            }
        }
        for (Landing& l : m_landing)
            if ((l.age += dt) > 0.6f)
                m_pierWho[static_cast<size_t>(l.place)] = l.who;
        m_landing.erase(std::remove_if(m_landing.begin(), m_landing.end(), [](const Landing& l) { return l.age > 0.6f; }), m_landing.end());
        const float people = stage.pick(12.0f, 16.0f, 18.0f) + static_cast<float>(kLastFall);
        m_quality[0] = std::max((0.6f * static_cast<float>(m_saved) + 0.25f * m_style) / people + 0.15f * static_cast<float>(m_treats) / 4.0f - 0.02f * static_cast<float>(m_fumbles), 0.0f);
    }

    void getOff(int gondola, int who, float wait)
    {
        if (m_onPier >= kPlaces) // the pier is full: the rest go for another round
            return;
        m_pierWho[static_cast<size_t>(m_onPier)] = kAny;
        m_landing.push_back({who, m_onPier++, seat(gondola), -wait});
    }

    void rainScript(Stage& stage, float dt)
    {
        Fx& fx = stage.fx;
        if (m_finale == 0) {
            if (m_alone && m_fallers.empty())
                m_alone = false;
            if (!m_alone) // the first guest and the first bomb have the stage for themselves
                m_rainAge += dt;
            while (m_nextDrop < static_cast<int>(kRain.size()) && kRain[static_cast<size_t>(m_nextDrop)].level > stage.pick(0, 1, 2))
                ++m_nextDrop;
            const bool all = m_nextDrop >= static_cast<int>(kRain.size());
            const bool firstBomb = !all && !m_bombSeen && kRain[static_cast<size_t>(m_nextDrop)].what == kBomb;
            if (firstBomb && m_rainAge >= m_pace * kRain[static_cast<size_t>(m_nextDrop)].at)
                m_alone = true;
            if (!all && m_rainAge >= m_pace * kRain[static_cast<size_t>(m_nextDrop)].at && (!firstBomb || m_fallers.empty())) {
                if (firstBomb)
                    m_bombSeen = true;
                if (m_nextDrop == 0 || firstBomb)
                    m_alone = true;
                Faller f;
                f.what = kRain[static_cast<size_t>(m_nextDrop)].what;
                if (f.what == kAny)
                    f.what = static_cast<int>(stage.rng.next() % kPeople);
                f.gondola = shakyGondola(stage.rng);
                f.phase = stage.rng.range(0.0f, kTurn);
                m_fallers.push_back(f);
                ++m_nextDrop;
                m_gondolas[static_cast<size_t>(f.gondola)].push += 3.0f;
                fx.soundAt(Sound::TrackBreak, out(stage, pivot(f.gondola)), 0.35f);
            }
            if (all && m_fallers.empty()) {
                m_finale = 1;
                m_finaleAge = 0.0f;
                float best = -2.0f; // the highest gondola breaks off
                for (int i = 0; i < kGondolas; ++i) {
                    const float high = std::sin(m_angle + kStep * static_cast<float>(i) + 2.0f * m_spin);
                    if (high > best)
                        best = high, m_wreckIndex = i;
                }
                for (int i = 0; i < kGondolas; ++i) { // they move up, or there might be no place for the last three
                    Gondola& g = m_gondolas[static_cast<size_t>(i)];
                    if (g.count > 1) {
                        while (g.count > 1)
                            getOff(i, g.who[static_cast<size_t>(--g.count)], 0.0f);
                    }
                }
            }
            return;
        }
        m_finaleAge += dt;
        Gondola& g = m_gondolas[static_cast<size_t>(m_wreckIndex)];
        if (m_finale == 1) {
            m_wreck = pivot(m_wreckIndex);
            if (g.count > 0)
                getOff(m_wreckIndex, g.who[0], 0.0f);
            g.count = 0;
            if (std::fmod(m_finaleAge, 0.3f) < dt) { // it creaks
                g.push += std::fmod(m_finaleAge, 0.6f) < 0.3f ? 3.2f : -3.2f;
                fx.sparks(out(stage, m_wreck), glm::vec3(0.0f, 1.0f, 0.0f), 14);
                fx.shake(0.16f);
                fx.soundAt(Sound::TrackBreak, out(stage, m_wreck), 0.5f);
            }
            if (m_finaleAge > kCreak) {
                m_finale = 2;
                m_finaleAge = 0.0f;
                g.lost = true;
                m_wreckSpeed = {0.0f, 24.0f, 0.0f}; // like a cork: up between the rims, then over the front one
                m_wreckFrom = m_wreck.y;
                m_spilled = false;
                fx.word("SNAP!", out(stage, m_wreck + glm::vec3(-9.0f * m_side, 1.0f, 6.0f)), hud::kRed, 1.0f);
                fx.hitStop(0.1f);
                fx.shake(0.6f);
                fx.explosion(out(stage, m_wreck), 1.4f);
            }
        } else if (m_finale == 2) {
            m_wreckSpeed.y -= 30.0f * dt;
            m_wreckSpeed.z = m_spilled && m_wreck.z < 20.0f ? 17.0f : 0.0f;
            m_wreck += m_wreckSpeed * dt;
            if (!m_spilled && m_wreck.y > m_wreckFrom + 7.3f) { // clear of the wheel: out they fly
                m_spilled = true;
                const float side = m_wreck.x > 0.0f ? -1.0f : 1.0f;
                for (int k = 0; k < kLastFall; ++k) {
                    Faller f;
                    f.what = k == 1 ? static_cast<int>(kQueen) : (k == 0 ? 2 : 4);
                    f.state = Fall::Falling;
                    f.last = true;
                    f.warned = true;
                    f.p = m_wreck + glm::vec3(0.0f, kSeat, 2.0f);
                    f.v = {side * (7.0f * static_cast<float>(k) - 3.0f), 7.0f + 3.5f * static_cast<float>(k), 0.0f};
                    f.turning = 2.0f + static_cast<float>(k);
                    m_fallers.push_back(f);
                }
                fx.word("HEEELP!", out(stage, m_wreck + glm::vec3(0.0f, 3.0f, 8.0f)), hud::kOrange, 0.8f);
                slow(stage, stage.pick(0.3f, 0.45f, 0.6f, 0.66f), stage.pick(4.5f, 3.8f, 3.0f, 2.7f));
            }
            if (m_wreck.y < 3.6f) {
                m_wreck.y = 3.6f;
                m_finale = 3;
                m_finaleAge = 0.0f;
                const glm::vec3 p = out(stage, {m_wreck.x, 0.0f, m_wreck.z});
                fx.splash(p, 3.5f);
                fx.ripple(p, 9.0f, -8.0f);
                for (const float side : {-1.0f, 1.0f}) // no big wave: it would hide the party
                    fx.splash(p + outWay(stage, {6.0f * side, 0.0f, 2.0f}), 2.2f);
                fx.word("KASPLOSH!", p + glm::vec3(0.0f, 3.0f, 0.0f), hud::kBlue, 0.9f);
                fx.shake(0.7f);
                fx.soundAt(Sound::Splash, p, 1.0f);
            }
        }
        if (m_finale >= 2 && !m_done && std::none_of(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.last && f.state != Fall::Swimming; }) && m_finale == 3) {
            finish(m_lastSaved == kLastFall ? 2.6f : 1.6f);
            if (m_lastSaved == kLastFall) {
                fx.impact(0.12f);
                fx.hitStop(0.1f);
                fx.shake(0.6f);
                fx.word("ALL SAVED!", out(stage, {0.0f, kHubY, 8.0f}), hud::kPink, 1.5f);
                fx.score(500, out(stage, {0.0f, kHubY + 8.0f, 8.0f}));
                fx.sound(Sound::PowerUp);
                fireworks(9, 0.22f, 0.15f);
                m_rings[1] = 1.0f;
            } else {
                fireworks(2, 0.3f, 0.1f);
            }
        }
    }

    // One in the upper half, not always the same.
    int shakyGondola(Rng& rng)
    {
        std::vector<int> high;
        for (int i = 0; i < kGondolas; ++i) {
            const float a = m_angle + kStep * static_cast<float>(i);
            if (std::sin(a) > 0.35f && i != m_lastShaky && m_gondolas[static_cast<size_t>(i)].count < 2)
                high.push_back(i);
        }
        if (high.empty()) { // the highest one, whoever sits there
            int top = 0;
            for (int i = 1; i < kGondolas; ++i)
                if (pivot(i).y > pivot(top).y)
                    top = i;
            high.push_back(top);
        }
        m_lastShaky = high[rng.next() % high.size()];
        return m_lastShaky;
    }

    void grab(Stage& stage, Faller& f)
    {
        f.place = heldCount();
        if (++f.catches > 1)
            ++m_fumbles;
        else if (f.person()) // early ones look better
            m_style += f.last ? 1.0f : glm::clamp((f.p.y - 4.0f) / 16.0f, 0.2f, 1.0f);
        f.state = Fall::Held;
        f.age = 0.0f;
        m_dip = f.what == kStrongman ? 2.2f : 1.0f; // the hand gives way
        const glm::vec3 p = out(stage, f.p);
        stage.fx.soundAt(Sound::Pickup, p, 0.8f);
        stage.fx.hitStop(0.04f);
        stage.fx.sparks(p, glm::vec3(0.0f, 1.0f, 0.0f), 6);
        if (f.person() && f.p.y < 9.0f && !f.last) {
            stage.fx.score(50, p);
            stage.fx.word("PHEW!", p + glm::vec3(0.0f, 4.0f, 0.0f), hud::kTeal, 0.8f);
        } else if (f.place > 0) {
            stage.fx.word(f.place == 1 ? "TWO!" : "THREE!", p + glm::vec3(0.0f, 4.0f, 0.0f), hud::kOrange, 0.9f);
        }
        if (f.last && f.place < 2)
            slow(stage, stage.pick(0.3f, 0.45f, 0.6f, 0.66f), stage.pick(2.2f, 1.8f, 1.4f, 1.2f));
    }

    // A flick throws, everything else only opens the hand.
    void letGo(Stage& stage, float scale)
    {
        Fx& fx = stage.fx;
        glm::vec2 flick(0.0f);
        float seconds = 0.0f;
        for (size_t i = 1; i < m_trace.size(); ++i)
            seconds += m_trace[i].seconds;
        if (seconds > 0.001f)
            flick = (m_trace.back().p - m_trace.front().p) / seconds;
        const float speed = glm::length(flick);
        const glm::vec2 way = speed > 1.0f ? glm::vec2(flick.x, -flick.y) / speed : glm::vec2(0.0f);
        const bool thrown = speed > kFlick;

        struct Choice { float value; int gondola; };
        std::vector<Choice> choices;
        Choice closest{-1.0f, kAny};
        for (int i = 0; i < kGondolas; ++i) {
            if (!canTake(i))
                continue;
            const glm::vec2 to = inPlane(seat(i)) - glm::vec2(m_hand);
            const float d = scale * glm::length(to);
            if (d < 110.0f)
                choices.push_back({2.0f - 0.001f * d, i}); // right above it
            else if (thrown && glm::dot(to, way) > 0.5f * glm::length(to))
                choices.push_back({glm::dot(to, way) / glm::length(to) - 0.0009f * d, i});
            if (thrown && d < 280.0f && 1.0f / d > closest.value)
                closest = {1.0f / d, i};
        }
        if (choices.empty() && closest.gondola != kAny)
            choices.push_back(closest); // badly aimed, but near enough
        std::sort(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) { return a.value > b.value; });
        size_t next = 0;
        int people = 0;
        for (Faller& f : m_fallers) {
            if (f.state != Fall::Held)
                continue;
            f.age = 0.0f;
            f.v = thrown ? glm::vec3(std::min(speed, 1800.0f) / scale * way * 0.5f, 0.0f) * glm::vec3(1.0f, way.y > 0.0f ? 0.6f : 1.0f, 1.0f) : glm::vec3(0.0f, 2.0f, 0.0f);
            if (f.person()) {
                ++people;
                f.state = Fall::Falling;
                if (next < choices.size()) {
                    f.gondola = choices[next++].gondola;
                    f.state = Fall::Thrown;
                    f.from = f.p;
                    f.flight = 0.36f + 0.013f * glm::distance(f.p, seat(f.gondola));
                    fx.soundAt(Sound::FishLeap, out(stage, f.p), 0.7f);
                }
            } else if (f.what == kBomb && thrown) {
                f.state = Fall::Flung;
                f.v = {38.0f * way, 5.0f};
                fx.soundAt(Sound::FishLeap, out(stage, f.p), 0.8f);
            } else if (f.what == kBird) { // flies off, however it is let go
                f.state = Fall::Flung;
                f.v = {thrown ? 14.0f * way.x : 0.0f, 15.0f, 0.0f};
                ++m_treats;
                fx.score(150, out(stage, f.p));
                fx.word("TWEET!", out(stage, f.p + glm::vec3(0.0f, 3.0f, 0.0f)), hud::kGold, 0.9f);
                fx.soundAt(Sound::PowerUp, out(stage, f.p), 0.6f);
            } else {
                f.state = Fall::Falling;
            }
        }
        if (people > 1 && next > 1) {
            fx.score(100 * people, out(stage, m_hand));
            fx.word(people == 2 ? "DOUBLE THROW!" : "TRIPLE THROW!", out(stage, {glm::clamp(m_hand.x, -10.0f, 10.0f), std::min(m_hand.y + 5.0f, 34.0f), kCatchZ}), hud::kOrange, 1.1f);
            slow(stage, 0.3f, 0.5f);
        }
    }

    void moveFaller(Stage& stage, Faller& f, float dt, float real)
    {
        Fx& fx = stage.fx;
        f.age += dt;
        f.turn += f.turning * dt;
        switch (f.state) {
        case Fall::Shaking: {
            Gondola& g = m_gondolas[static_cast<size_t>(f.gondola)];
            g.push += 26.0f * std::sin(34.0f * f.age) * dt;
            f.p = seat(f.gondola) + glm::vec3(0.0f, 1.45f * smooth(f.age / kShake), 0.8f);
            if (f.age > kShake) {
                f.state = Fall::Falling;
                f.age = 0.0f;
                f.v = {stage.rng.range(-3.5f, 3.5f), f.what == kUmbrella ? 2.0f : 8.0f, 0.0f};
                f.turning = f.what == kUmbrella || f.what == kBird ? 0.0f : stage.rng.range(1.4f, 2.6f) * (stage.rng.uniform() < 0.5f ? -1.0f : 1.0f);
                g.push += f.turning > 0.0f ? 2.5f : -2.5f;
                fx.puff(out(stage, f.p + glm::vec3(0.0f, 0.0f, 3.0f)), glm::vec3(0.0f), 0.6f);
            }
            break;
        }
        case Fall::Falling: {
            if (!f.last && f.age < kDiveOut) { // head first out between the spokes
                f.p.z += 26.0f * dt;
                f.turn = 0.0f;
                break;
            }
            const float hard = f.last ? 1.0f : stage.pick(0.85f, 1.5f, 2.05f, 2.5f) + 0.12f * static_cast<float>(m_nextDrop) / static_cast<float>(kRain.size());
            const float most = hard * (f.what == kStrongman ? 15.5f : f.what == kUmbrella ? 4.6f : f.what == kBird ? 6.5f : f.what == kBomb ? 8.0f : f.last ? 9.0f : 10.0f);
            const float pull = f.what == kStrongman ? 22.0f : 13.0f;
            f.v.y = std::max(f.v.y - pull * dt, -most);
            f.v.x += stage.pick(8.0f, 13.0f, 19.0f, 27.0f) * (f.what == kUmbrella ? 1.5f : f.what == kStrongman ? 0.5f : 1.0f) * gust() * dt;
            f.v.x *= std::exp(-0.7f * dt);
            f.p += f.v * dt;
            f.p.z += (kCatchZ - f.p.z) * std::min(3.5f * dt, 1.0f);
            if (f.what == kUmbrella)
                f.p.x += 5.0f * std::cos(1.5f * f.age + f.phase) * dt, f.turn = 0.28f * std::cos(1.5f * f.age + f.phase);
            if (f.what == kBird)
                f.p.x += 7.0f * std::cos(4.2f * f.age + f.phase) * dt;
            f.p.x = glm::clamp(f.p.x, -23.0f, 23.0f);
            if (f.p.y < 10.0f && f.v.y < 0.0f && !f.warned && f.what != kUmbrella && m_age - m_lastSlow > 3.0f) {
                f.warned = true; // the last chance
                m_lastSlow = m_age;
                slow(stage, stage.pick(0.3f, 0.42f, 0.55f, 0.66f), stage.pick(1.0f, 0.85f, 0.75f, 0.65f));
            }
            if (f.p.y < 0.4f)
                fallsIntoSea(stage, f);
            break;
        }
        case Fall::Held: {
            const glm::vec3 place = m_hand + glm::vec3(f.place == 1 ? -3.4f : f.place == 2 ? 3.4f : 0.0f, 2.2f + (f.place > 0 ? 0.6f : 0.0f) - m_dip, -0.6f);
            f.p += (place - f.p) * (1.0f - std::exp(-30.0f * real));
            f.turn += (0.0f - wrapped(f.turn)) * std::min(14.0f * real, 1.0f);
            f.turn = wrapped(f.turn);
            f.turning = 0.0f;
            if (f.what != kBomb && f.age > kPatience) { // nobody wants to be carried about for ever
                f.state = Fall::Falling;
                f.age = 0.0f;
                f.v = {0.0f, 5.0f, 0.0f};
                m_tired = true; // the hand has to open first
                fx.word("LET GO!", out(stage, f.p + glm::vec3(0.0f, 3.0f, 0.0f)), hud::kRed, 0.8f);
            }
            if (f.what == kBomb) {
                if (std::fmod(f.age, 0.06f) < dt)
                    fx.sparks(out(stage, f.p + glm::vec3(0.9f, 3.0f, 0.0f)), glm::vec3(0.0f, 1.0f, 0.0f), 3);
                if (f.age > kFuse) {
                    f.state = Fall::Gone;
                    fx.explosion(out(stage, f.p), 3.0f);
                    fx.word("TOO LATE!", out(stage, f.p), hud::kRed);
                    hurt(stage, out(stage, f.p), kExplode);
                }
            }
            break;
        }
        case Fall::Thrown: {
            const float t = std::min(f.age / f.flight, 1.0f);
            const glm::vec3 to = seat(f.gondola);
            f.p = divePath(f.from, to, t, 2.0f);
            f.turn = kTurn * smooth(t / 0.65f) * (to.x > f.from.x ? -1.0f : 1.0f);
            if (std::fmod(f.age, 0.05f) < dt)
                fx.foam(out(stage, f.p), 0.5f);
            if (t < 1.0f)
                break;
            f.state = Fall::Gone;
            board(f.gondola, f.what);
            ++m_saved;
            if (f.last)
                ++m_lastSaved;
            const glm::vec3 p = out(stage, to);
            fx.score(100, p + glm::vec3(0.0f, 4.0f, 0.0f));
            m_gondolas[static_cast<size_t>(f.gondola)].push += (f.what == kStrongman ? 3.0f : 1.2f) * (to.x > f.from.x ? 1.0f : -1.0f);
            fx.shatter(p, 2.4f, 18, kPaints[static_cast<size_t>(kLayout[static_cast<size_t>(f.gondola)])], 0.8f);
            fx.soundAt(Sound::PowerUp, p, 0.5f);
            fx.shake(f.what == kStrongman ? 0.35f : 0.12f);
            m_rings[0] = std::min(0.25f + 0.08f * static_cast<float>(m_saved), 1.0f);
            break;
        }
        case Fall::Flung:
            f.turn += 9.0f * dt;
            f.p += f.v * dt;
            if (f.what == kBird) {
                f.turn = 0.0f;
                f.v += glm::vec3(4.0f, 5.0f, 0.0f) * dt;
                if (f.age > 2.4f)
                    f.state = Fall::Gone;
            } else {
                if (std::fmod(f.age, 0.03f) < dt)
                    fx.trail(out(stage, f.p), 0.7f);
                if (f.age > 0.5f) {
                    f.state = Fall::Gone;
                    ++m_treats;
                    fx.firework(out(stage, f.p), {0.7f, 0.2f, 1.0f});
                    fx.explosion(out(stage, f.p), 2.2f);
                    fx.word("BOOM!", out(stage, f.p), hud::kViolet, 1.1f);
                    fx.score(200, out(stage, f.p + glm::vec3(0.0f, 4.0f, 0.0f)));
                    fx.shake(0.45f);
                    slow(stage, 0.4f, 0.25f);
                }
            }
            break;
        case Fall::Swimming:
            f.p.y = -1.2f + stage.waterHeight(glm::vec2(out(stage, f.p).x, out(stage, f.p).z)) - 2.0f * std::sin(std::min(8.0f * f.age, kPi)) - (f.buoy || !f.person() ? 0.0f : 2.4f * f.age);
            f.turn = 0.12f * std::sin(3.0f * f.age);
            if (f.age > 2.4f)
                f.state = Fall::Gone;
            break;
        case Fall::Gone: break;
        }
    }

    void fallsIntoSea(Stage& stage, Faller& f)
    {
        Fx& fx = stage.fx;
        const glm::vec3 p = out(stage, {f.p.x, 0.0f, f.p.z});
        fx.miss();
        fx.splash(p, f.what == kStrongman ? 3.0f : 1.8f);
        fx.soundAt(Sound::Splash, p, 0.9f);
        f.age = 0.0f;
        f.turning = 0.0f;
        f.state = Fall::Swimming;
        if (f.what == kBomb) {
            f.state = Fall::Gone;
            fx.explosion(p, 3.2f);
            fx.word("KABOOM!", p + glm::vec3(0.0f, 5.0f, 0.0f), hud::kRed);
            hurt(stage, p, kExplode);
        } else if (f.what == kBird) {
            fx.word("POOR CHICK", p + glm::vec3(0.0f, 4.0f, 0.0f), hud::kGold, 0.7f);
        } else if (m_buoys > 0) {
            --m_buoys;
            f.buoy = true;
            fx.word("LIFEBUOY!", p + glm::vec3(0.0f, 5.0f, 0.0f), hud::kOrange, 0.8f);
        } else {
            fx.word("GLUB...", p + glm::vec3(0.0f, 5.0f, 0.0f), hud::kRed, 0.9f);
            if (!f.last)
                hurt(stage, p, kDrown);
            else if (m_lastLost++ == 0) // three at once are hard: only one of them counts
                hurt(stage, p, kWreck);
        }
    }

    void addChick(World& world, const glm::mat4& m, float flap) const
    {
        world.props.push_back(meshProp(chickMesh(), m));
        for (const float side : {-1.0f, 1.0f})
            world.props.push_back(meshProp(chickWingMesh(), m * moved({0.95f * side, 0.2f, 0.0f}) * turned(side > 0.0f ? 0.0f : kPi, kUp) * turned(0.9f * std::sin(flap), kAxis)));
    }

    void addRain(World& world, const Stage& stage, const glm::mat4& base) const
    {
        for (const Faller& f : m_fallers) {
            if (f.state == Fall::Gone)
                continue;
            // Small in the gondolas, big in front of the wheel, and head first in between.
            float size = kOutside, lean = 0.0f;
            glm::mat4 at = base * moved(f.p);
            if (f.state == Fall::Shaking) {
                size = kAboard;
                lean = 1.2f * smooth(2.0f * f.age / kShake - 1.0f) + 0.15f * std::sin(40.0f * f.age);
                at = at * turned(m_gondolas[static_cast<size_t>(f.gondola)].swing, kAxis);
            } else if (f.state == Fall::Falling && !f.last && f.catches == 0) {
                size = glm::mix(kAboard, kOutside, smooth((f.age - 0.2f) / 0.3f));
                lean = 1.35f * (1.0f - smooth((f.age - 0.75f * kDiveOut) / 0.25f));
            } else if (f.state == Fall::Falling && f.last && f.catches == 0) {
                size = glm::mix(kAboard, kOutside, smooth(f.age / 0.4f));
            } else if (f.state == Fall::Thrown) {
                const float t = std::min(f.age / f.flight, 1.0f);
                size = glm::mix(kOutside, kAboard, smooth(t / 0.65f));
                lean = diveLean(t);
            }
            at = at * turned(f.turn, kAxis) * turned(lean, glm::vec3(1.0f, 0.0f, 0.0f));
            if (f.what == kBird) {
                addChick(world, at * sized(0.74f * size), (f.state == Fall::Falling ? 34.0f : 20.0f) * stage.time);
            } else if (f.what == kBomb) {
                const float pulse = (1.0f + 0.07f * std::sin(18.0f * stage.time)) * size / kOutside;
                world.props.push_back(meshProp(bombMesh(), at * sized(pulse), glm::vec4(glm::vec3(1.0f + 0.7f * std::max(std::sin(18.0f * stage.time), 0.0f)), 1.0f)));
            } else {
                const bool packed = f.state == Fall::Shaking || f.state == Fall::Thrown || (f.state == Fall::Falling && f.age < 0.45f && f.catches == 0);
                world.props.push_back(meshProp(personMesh(packed ? aboard(f.what) : f.what), at * sized(size) * moved({0.0f, -1.7f, 0.0f})));
                if (f.state == Fall::Swimming && f.buoy) // thrown to them
                    world.props.push_back(meshProp(buoyRingMesh(), base * moved(f.p + glm::vec3(0.0f, 1.3f + 16.0f * (1.0f - smooth(f.age / 0.35f)), 0.0f)) * sized(1.1f)));
            }
        }
        for (int i = 0; i < m_onPier; ++i) { // the saved ones cheer
            if (m_pierWho[static_cast<size_t>(i)] == kAny)
                continue;
            const float hop = 0.7f * std::abs(std::sin(5.0f * stage.time + 1.3f * static_cast<float>(i)));
            world.props.push_back(meshProp(personMesh(aboard(m_pierWho[static_cast<size_t>(i)])), base * moved(pierPlace(i) + glm::vec3(0.0f, hop, 0.0f)) * sized(0.85f)));
        }
        for (const Landing& l : m_landing) {
            const float t = glm::clamp(l.age / 0.6f, 0.0f, 1.0f);
            const glm::vec3 p = glm::mix(l.from + glm::vec3(0.0f, -1.4f, 0.0f), pierPlace(l.place), t) + glm::vec3(0.0f, 9.0f * t * (1.0f - t), 0.0f);
            world.props.push_back(meshProp(personMesh(aboard(l.who)), base * moved(p) * sized(glm::mix(kAboard, 0.85f, t))));
        }
        if (m_finale == 2) {
            world.props.push_back(meshProp(gondolaMesh(kLayout[static_cast<size_t>(m_wreckIndex)]), base * moved(m_wreck) * turned(m_spilled ? 0.9f * std::max(m_finaleAge - 0.5f, 0.0f) : 0.0f, kAxis)));
        } else if (m_finale == 3) { // it swims
            const glm::vec3 p(m_wreck.x, 3.2f + 0.4f * std::sin(2.5f * m_finaleAge) - 4.0f * std::exp(-4.0f * m_finaleAge) * std::sin(9.0f * m_finaleAge), m_wreck.z);
            world.props.push_back(meshProp(gondolaMesh(kLayout[static_cast<size_t>(m_wreckIndex)]), base * moved(p) * turned(0.35f + 0.08f * std::sin(2.0f * m_finaleAge), kAxis)));
        }
        if (!m_done) {
            const float tilt = glm::clamp(-0.02f * m_hand.x, -0.4f, 0.4f);
            world.props.push_back(meshProp(gloveMesh(m_grip > 0.5f), base * moved(m_hand + glm::vec3(0.0f, -0.6f - m_dip, 1.4f)) * turned(tilt, kAxis) * sized(1.2f * glm::vec3(1.0f + 0.12f * m_dip, 1.0f - 0.12f * m_dip, 1.0f))));
        }
    }

    void drawRain(const Canvas& c, const Stage& stage) const
    {
        const float u = c.u;
        const bool holds = heldCount() > 0;
        const bool person = std::any_of(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.state == Fall::Held && f.person(); });
        if (person) { // where one could go
            for (int i = 0; i < kGondolas; ++i) {
                if (!canTake(i))
                    continue;
                const hud::ScreenPoint p = c.project(out(stage, seat(i)));
                const float r = (46.0f + 4.0f * std::sin(10.0f * m_age)) * u;
                c.list->AddCircle(p.position, r, hud::kInk, 40, 9.0f * u);
                c.list->AddCircle(p.position, r, hud::kGreen, 40, 5.0f * u);
            }
        }
        const float reach = canvasPerUnit() * m_reach; // of the hand, canvas units
        for (const Faller& f : m_fallers) {
            const hud::ScreenPoint p = c.project(out(stage, f.p));
            if (f.state == Fall::Falling && f.person() && f.age > 0.1f && f.age < 1.3f && f.catches == 0) {
                static constexpr std::array<const char*, 6> kCries{{"HEEELP!", "AAAH!", "MAMA!", "WHOOPS!", "EEEK!", "OH NO!"}};
                const char* cry = f.what == kStrongman ? "TOO HEAVY!" : f.what == kUmbrella ? "OH DEAR..." : kCries[static_cast<size_t>(f.what) % kCries.size()];
                c.text(p.position.x + (p.position.x > 0.5f * c.width ? 74.0f : -74.0f) * u, p.position.y - 58.0f * u, 25.0f * u, hud::kPaper, cry, p.position.x > 0.5f * c.width ? Canvas::Align::Left : Canvas::Align::Right, std::min(4.0f * (1.3f - f.age), 1.0f));
            }
            if (f.state == Fall::Shaking) {
                const float r = (24.0f + 5.0f * std::sin(26.0f * f.age)) * u;
                const ImVec2 q(p.position.x, p.position.y - 74.0f * u);
                c.list->AddCircleFilled(q, r + 4.0f * u, hud::kInk, 30);
                c.list->AddCircleFilled(q, r, f.what == kBomb ? hud::kViolet : f.what == kStrongman ? hud::kRed : hud::kOrange, 30);
                c.text(q.x, q.y - 18.0f * u, 36.0f * u, hud::kPaper, "!", Canvas::Align::Center);
            } else if (f.state == Fall::Falling) {
                if (f.p.y >= 13.0f && f.what != kBomb) { // here one can grab; lifts them off the spokes behind
                    const float r = reach * (1.0f + 0.6f * std::max(1.0f - 4.0f * f.age, 0.0f)) * u;
                    c.list->AddCircle(p.position, r, hud::kInk, 44, 6.0f * u);
                    c.list->AddCircle(p.position, r, f.what == kBird ? hud::kGold : hud::kPaper, 44, 3.0f * u);
                } else { // hurry
                    const float r = (reach + 6.0f * std::sin(16.0f * m_age)) * u;
                    c.list->AddCircle(p.position, r, hud::kInk, 44, 8.0f * u);
                    c.list->AddCircle(p.position, r, f.what == kBomb ? hud::kViolet : hud::kRed, 44, 4.0f * u);
                }
                if (f.what == kBomb && f.age < 2.2f)
                    c.text(p.position.x, p.position.y + (p.position.y < 170.0f * u ? 70.0f : -98.0f) * u, 24.0f * u, hud::kViolet, "FLING IT AWAY!", Canvas::Align::Center);
                if (f.what == kBird && f.age < 2.2f)
                    c.text(p.position.x, p.position.y + (p.position.y < 170.0f * u ? 70.0f : -98.0f) * u, 24.0f * u, hud::kGold, "CATCH IT!", Canvas::Align::Center);
            } else if (f.state == Fall::Held && f.what == kBomb) {
                c.timeRing(ImVec2(p.position.x, p.position.y), 66.0f * u, 1.0f - f.age / kFuse, hud::kRed);
            } else if (f.state == Fall::Held && f.what == kBird) {
                c.arrow(ImVec2(p.position.x, p.position.y - (96.0f + 8.0f * std::sin(9.0f * m_age)) * u), {0.0f, -1.0f}, 26.0f * u, hud::kGold);
            }
        }
        // Lifebuoys, then the number of the saved
        for (int i = 0; i < stage.pick(kSpareBuoys, 1, 0); ++i) {
            const ImVec2 p((196.0f + 42.0f * static_cast<float>(i)) * u, 40.0f * u);
            const bool left = i < m_buoys;
            c.list->AddCircle(p, 12.0f * u, hud::kInk, 30, 15.0f * u);
            for (int k = 0; k < 8; ++k) {
                c.list->PathArcTo(p, 12.0f * u, kTurn * static_cast<float>(k) / 8.0f, kTurn * static_cast<float>(k + 1) / 8.0f, 6);
                c.list->PathStroke(!left ? IM_COL32(90, 74, 104, 255) : k % 2 ? hud::kPaper : hud::kRed, 0, 9.0f * u);
            }
        }
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "SAVED %d", m_saved);
        c.text((188.0f + 42.0f * static_cast<float>(stage.pick(kSpareBuoys, 1, 0))) * u, 26.0f * u, 28.0f * u, hud::kPaper, buffer);
        const float coming = gust(kGustWarning) != 0.0f ? gust(kGustWarning) : gust();
        if (coming != 0.0f) {
            const float side = glm::sign(coming), push = std::fmod(2.4f * m_age, 1.0f);
            c.text(0.5f * c.width, 96.0f * u, 36.0f * u, hud::kTeal, "GUST! IT BLOWS THEM ASIDE", Canvas::Align::Center);
            for (int i = 0; i < 3; ++i)
                c.arrow(ImVec2(0.5f * c.width + side * (280.0f + 46.0f * (static_cast<float>(i) + push)) * u, 116.0f * u), {side, 0.0f}, 24.0f * u, hud::kTeal);
        }
        const bool bomb = std::any_of(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.what == kBomb && (f.state == Fall::Falling || f.state == Fall::Held); });
        const bool bombHeld = std::any_of(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.what == kBomb && f.state == Fall::Held; });
        const bool falls = std::any_of(m_fallers.begin(), m_fallers.end(), [](const Faller& f) { return f.last && f.state == Fall::Falling; });
        constexpr float kLine = 672.0f;
        if (m_finale > 0 && !m_done && holds && !falls)
            sign(c, kLine, 32.0f, hud::kGreen, "NOW SWIPE TO THE GREEN RINGS AND LET GO", m_age);
        else if (m_finale == 1 || (m_finale > 1 && falls) || (m_finale == 2 && !m_spilled))
            sign(c, kLine, 32.0f, hud::kRed, "THREE FALL AT ONCE!  HOLD  [DRAG]  OVER ALL THREE", m_age);
        else if (bombHeld)
            sign(c, kLine, 34.0f, hud::kRed, "SWIPE THE BOMB AWAY AND LET GO!", m_age);
        else if (bomb)
            sign(c, kLine, 34.0f, hud::kViolet, "A BOMB!  GRAB IT  [DRAG]", m_age);
        else if (m_finale == 0 && person && m_saved < 3)
            sign(c, kLine, 32.0f, hud::kGreen, "SWIPE TO A GREEN RING AND LET GO", m_age);
        else if (m_finale == 0 && m_saved < 3)
            sign(c, kLine, 32.0f, hud::kOrange, "GRAB THE FALLING GUEST: HOLD  [DRAG]", m_age);
    }

    // Goes to the lowest one, takes a moment, flicks.
    Input playRain(const Stage& stage, const PassView& view, const glm::vec2& size)
    {
        Input input;
        const auto go = [&](const glm::vec2& to) {
            const glm::vec2 d = to - m_bot.p;
            const float far = glm::length(d);
            if (far > 0.01f)
                m_bot.p += d / far * std::min(far, std::min(16.0f * far, 1900.0f) * m_real);
            return far;
        };
        const Faller* wanted = nullptr;
        float worst = 1e9f;
        bool holds = false, more = false;
        const Faller* hand = nullptr;
        for (const Faller& f : m_fallers) {
            if (f.state == Fall::Held)
                holds = true, hand = &f;
            if (f.state != Fall::Falling || f.age < (f.last ? 0.45f : 0.75f))
                continue;
            if (f.last)
                more = true;
            const float hurry = f.p.y / std::max(-f.v.y, 3.0f);
            if (hurry < worst)
                worst = hurry, wanted = &f;
        }
        if (holds && more && hand->last) { // sweep up the next one with the hand closed
            go(onCanvas(view, out(stage, wanted->p + 0.06f * wanted->v)));
            input.held = m_bot.held = true;
            m_bot.step = 0;
            m_bot.wait = 0.0f;
            return input;
        }
        if (holds) {
            m_bot.wait += m_real;
            input.held = true;
            if (m_bot.step == 0) {
                if (m_bot.wait < 0.16f)
                    return input;
                m_bot.step = 1;
                m_bot.wait = 0.0f;
                glm::vec2 to = m_bot.p + glm::vec2(0.0f, -300.0f);
                if (hand->what == kBomb) {
                    to = m_bot.p + glm::vec2(m_bot.p.x < 0.5f * size.x ? -300.0f : 300.0f, -140.0f);
                } else if (hand->person()) {
                    float nearest = 1e9f;
                    for (int i = 0; i < kGondolas; ++i) {
                        const glm::vec2 g = onCanvas(view, out(stage, seat(i)));
                        const float d = glm::distance(g, m_bot.p);
                        if (canTake(i) && d > 110.0f && d < nearest)
                            nearest = d, to = g;
                    }
                }
                m_bot.way = glm::normalize(to - m_bot.p);
            }
            m_bot.p += 1500.0f * std::min(m_bot.wait / 0.05f + 0.2f, 1.0f) * m_real * m_bot.way;
            if (m_bot.wait > 0.13f) {
                input.held = m_bot.held = false;
                input.released = true;
                m_bot.step = 0;
                m_bot.wait = 0.0f;
            }
            return input;
        }
        m_bot.step = 0;
        if (m_bot.held) { // it slipped away
            m_bot.held = false;
            input.released = true;
            m_bot.wait = -0.1f;
            return input;
        }
        m_bot.wait = std::min(m_bot.wait + m_real, 0.0f);
        if (!wanted) {
            go(0.5f * size + glm::vec2(60.0f * std::sin(m_bot.since), 60.0f));
            m_bot.wait = 0.0f;
            return input;
        }
        const float far = go(onCanvas(view, out(stage, wanted->p + 0.05f * wanted->v)));
        if (far < 26.0f && m_bot.wait >= 0.0f) {
            input.pressed = input.held = m_bot.held = true;
            m_bot.wait = 0.0f;
        }
        return input;
    }

    // ---- Round 2: the right gondola for everybody ----
    static float gateOf(bool top) { return top ? 0.5f * kPi : -0.5f * kPi; }
    // How far the wheel has to turn until a gondola of this colour is at the gate, and which one it is.
    float wayTo(int color, bool top, int* which = nullptr) const
    {
        float best = 10.0f;
        for (int i = 0; i < kGondolas; ++i) {
            if (kLayout[static_cast<size_t>(i)] != color)
                continue;
            const float d = wrapped(gateOf(top) - m_angle - kStep * static_cast<float>(i));
            if (std::abs(d) < std::abs(best)) {
                best = d;
                if (which)
                    *which = i;
            }
        }
        return best;
    }
    static glm::vec3 standOf(const Guest& g)
    {
        return g.top ? glm::vec3(7.5f, 41.0f, 10.5f) : glm::vec3(4.6f, kDeck, 8.8f);
    }

    void nextWave(Stage& stage)
    {
        m_waveAge = 0.0f;
        m_lastBoard = -10.0f; // counts from the beginning of a wave
        ++m_wave;
        if (m_fallen >= kMostFallen || m_wave >= static_cast<int>(kWishes.size())) {
            m_wave = static_cast<int>(kWishes.size());
            m_finale = 1;
            m_finaleAge = 0.0f;
            return;
        }
        const Wish& wish = kWishes[static_cast<size_t>(m_wave)];
        int below = kAny;
        for (int i = 0; i < wish.bottom + wish.top; ++i) {
            Guest g;
            g.top = i >= wish.bottom;
            g.queen = wish.kind == 2;
            g.who = g.queen ? static_cast<int>(kQueen) : (m_wave * 2 + i) % kPeople;
            g.patience = g.left = stage.pick(1.4f, 0.48f, 0.38f, 0.32f) * (wish.patience + (i > 0 ? 1.0f : 0.0f));
            if (below != kAny) { // two at once: the first pair fits together
                g.color = m_wave == 3 ? kOpposite[static_cast<size_t>(below)] : (kOpposite[static_cast<size_t>(below)] + 1 + static_cast<int>(stage.rng.next() % 2u)) % kColors;
            } else { // never one that is there already
                do {
                    g.color = static_cast<int>(stage.rng.next() % kColors);
                } while (std::abs(wayTo(g.color, g.top)) < 0.8f * kStep || g.color == m_lastColor);
                m_lastColor = below = g.color;
            }
            m_guests.push_back(g);
        }
        if (m_wave == kFaded) {
            stage.fx.word("SLURP!", out(stage, {0.0f, kHubY, 9.0f}), hud::kViolet, 1.2f);
            stage.fx.sound(Sound::Whirlpool, 0.7f);
            stage.fx.shake(0.4f);
        }
    }

    void updateOrder(Stage& stage, const Input& input, float dt, float real)
    {
        Fx& fx = stage.fx;
        m_waveAge += dt;
        for (Gondola& g : m_gondolas)
            g.glad = std::max(g.glad - 1.2f * dt, 0.0f);
        const bool spinning = m_finale == 1;

        // The wheel: heavy, but it comes to rest where a gondola is at the gate.
        const float push = (input.left ? 1.0f : 0.0f) - (input.right ? 1.0f : 0.0f);
        const float most = spinning ? 3.4f : 1.35f;
        const glm::mat4 inward = glm::inverse(frame(stage));
        const glm::vec3 eye(inward * glm::vec4(input.aim.origin, 1.0f)), way = glm::mat3(inward) * input.aim.direction;
        bool dragged = false;
        if (way.z < -0.05f) {
            const glm::vec3 p = eye - way * (eye.z / way.z);
            const float a = std::atan2(p.y - kHubY, p.x);
            if (input.held && !input.pressed && glm::distance(glm::vec2(p), glm::vec2(m_hub)) > 2.0f) {
                dragged = true;
                const float wanted = glm::clamp(wrapped(a - m_dragAngle) / std::max(real, 0.001f), -most, most);
                m_spin += (wanted - m_spin) * std::min((spinning ? 3.0f : 14.0f) * dt, 1.0f);
            }
            m_dragAngle = a;
        }
        if (push != 0.0f) {
            m_spin = glm::clamp(m_spin + push * (spinning ? 3.0f : 3.4f) * dt, -most, most);
        } else if (!dragged) {
            m_spin *= std::exp(-(spinning ? 0.5f : 2.6f) * dt);
            const float off = wrapped(kGondolas * m_angle) / kGondolas; // the gates lie in the same grid
            if (!spinning && std::abs(m_spin) < 0.5f)
                m_spin += (-7.0f * off - 3.2f * m_spin) * dt;
        }
        if (m_done)
            m_spin += (3.0f * (m_spin < 0.0f ? -1.0f : 1.0f) - m_spin) * std::min(2.0f * dt, 1.0f);
        const float before = std::floor(m_angle / kStep);
        m_angle += m_spin * dt;
        if (std::floor(m_angle / kStep) != before)
            fx.soundAt(Sound::WeakHit, out(stage, {0.0f, 6.0f, 0.0f}), 0.18f); // the ratchet
        for (Gondola& g : m_gondolas)
            g.push += -0.9f * m_spin * dt;

        const float fade = m_finale == 0 && m_wave >= kFaded ? 1.0f : 0.0f;
        m_fade += glm::clamp(fade - m_fade, -1.6f * dt, 1.6f * dt);
        if (m_fade > 0.0f)
            fx.page(0.94f * smooth(m_fade));

        for (Guest& g : m_guests)
            moveGuest(stage, g, dt, real);
        m_guests.erase(std::remove_if(m_guests.begin(), m_guests.end(), [](const Guest& g) { return g.state == 4; }), m_guests.end());
        if (m_guests.empty() && m_finale == 0) {
            if ((m_pause += dt) > 0.35f) {
                m_pause = 0.0f;
                nextWave(stage);
            }
        }

        if (spinning && !m_done) { // everybody is aboard: once around, as fast as it goes
            m_finaleAge += dt;
            const float speed = std::abs(m_spin);
            m_charge = glm::clamp(m_charge + (speed > 0.9f ? 0.2f * speed : -0.15f) * dt, 0.0f, 1.0f);
            for (int r = 0; r < 3; ++r)
                m_rings[static_cast<size_t>(r)] = glm::clamp(3.0f * m_charge - static_cast<float>(r) + 0.1f, 0.0f, 1.0f);
            if (speed > 1.2f) {
                fx.speedLines(std::min(0.25f * speed, 0.8f));
                const int i = static_cast<int>(stage.rng.next() % kGondolas);
                if (stage.rng.uniform() < 26.0f * dt)
                    fx.shatter(out(stage, pivot(i)), 0.8f, 2, kPaints[static_cast<size_t>(kLayout[static_cast<size_t>(i)])], 0.8f);
            }
            if (m_charge >= 1.0f || m_finaleAge > 7.0f) {
                const bool full = m_charge >= 1.0f;
                finish(full ? 2.8f : 1.2f);
                if (full) {
                    slow(stage, 0.25f, 0.6f);
                    fx.impact(0.13f);
                    fx.hitStop(0.1f);
                    fx.shake(0.8f);
                    fx.word("WHEEEEE!", out(stage, {0.0f, kHubY, 9.0f}), hud::kPink, 1.7f);
                    fx.score(500, out(stage, {0.0f, kHubY + 9.0f, 9.0f}));
                    fx.sound(Sound::Win, 0.7f);
                    for (int i = 0; i < kGondolas; ++i)
                        m_pops.push_back({0.09f * static_cast<float>(i), m_hub + onRing(kRim + 5.0f, m_angle + kStep * static_cast<float>(i), 2.0f), kPaints[static_cast<size_t>(kLayout[static_cast<size_t>(i)])]});
                    fireworks(5, 0.3f, 0.9f);
                }
            }
        }
        // Quick ones are worth more.
        m_quality[1] = (0.46f * static_cast<float>(m_aboard) + 0.42f * m_joy) / static_cast<float>(kAllWishes) + 0.12f * (m_done ? m_charge : 0.0f);
    }

    void moveGuest(Stage& stage, Guest& g, float dt, float real)
    {
        Fx& fx = stage.fx;
        g.age += dt;
        const glm::vec3 stand = standOf(g);
        if (g.state == 0) {
            if (g.age < 0.5f)
                return;
            // The clock of a new kind of wish starts when one has read what it is; the first guest of all waits longer.
            const bool fresh = m_wave == 0 || m_wave == 2 || m_wave == 3 || m_wave == 4 || m_wave == 8 || m_wave == kFaded;
            if (g.age > (m_wave == 0 ? 7.0f : fresh ? 3.0f : 0.5f))
                g.left -= dt;
            int which = 0;
            const float off = std::abs(wayTo(g.color, g.top, &which));
            const bool fits = off < stage.pick(0.26f, 0.2f, 0.18f, 0.165f) && std::abs(m_spin) < kGateSpeed;
            if (!fits && g.left < 1.4f && off < 0.9f && !g.thrilled) { // it is coming!
                g.thrilled = true;
                slow(stage, 0.4f, 0.8f);
            }
            const bool late = g.left <= 0.0f && off < 0.34f; // he still makes it
            int wrong = 0;
            float beside = 10.0f;
            for (int i = 0; i < kGondolas; ++i)
                if (const float d = std::abs(wrapped(gateOf(g.top) - m_angle - kStep * static_cast<float>(i))); d < beside)
                    beside = d, wrong = i;
            if (fits || late || (g.left <= 0.0f && beside < 0.4f)) { // out of patience: into the nearest one
                g.age = 0.0f;
                g.state = fits || late ? 1 : 3;
                g.gondola = g.state == 1 ? which : wrong;
                fx.soundAt(Sound::FishLeap, out(stage, stand), 0.7f);
            }
        } else if (g.state == 1 && g.age > kLeap) {
            const glm::vec3 p = out(stage, seat(g.gondola));
            const float speed = g.left / g.patience;
            m_joy += std::min(1.15f * std::max(speed, 0.0f), 1.0f);
            ++m_aboard;
            board(g.gondola, g.who);
            fx.score(100 + 10 * static_cast<int>(10.0f * std::max(speed, 0.0f)), p + glm::vec3(0.0f, 5.0f, 0.0f));
            fx.shatter(p, 2.6f, 22, kPaints[static_cast<size_t>(g.color)], 0.9f);
            fx.soundAt(Sound::PowerUp, p, 0.6f);
            fx.shake(0.15f);
            static constexpr std::array<const char*, 5> kThanks{{"YAY!", "WHEE!", "THANKS!", "HOORAY!", "YIPPEE!"}};
            fx.word(g.queen ? "SPLENDID!" : kThanks[static_cast<size_t>(m_aboard) % kThanks.size()], p + glm::vec3(0.0f, 1.0f, 0.0f), kInks[static_cast<size_t>(g.color)], 0.65f);
            m_rings[0] = 1.0f;
            m_rings[1] = 0.1f * static_cast<float>(m_aboard);
            if (m_waveAge - m_lastBoard < 0.7f && kWishes[static_cast<size_t>(std::min(m_wave, static_cast<int>(kWishes.size()) - 1))].kind == 1) {
                fx.word("BOTH AT ONCE!", out(stage, {0.0f, kHubY, 9.0f}), hud::kOrange, 1.2f);
                fx.score(200, out(stage, {0.0f, kHubY + 7.0f, 9.0f}));
                fx.hitStop(0.08f);
                slow(stage, 0.35f, 0.4f);
            }
            m_lastBoard = m_waveAge;
            g.state = g.queen ? 5 : 4;
            g.age = 0.0f;
            g.left = g.patience = stage.pick(14.0f, 8.5f, 6.5f, 5.4f);
            m_photo = 0.0f;
        } else if (g.state == 5) { // up with her, and hold still for the picture
            if (g.age > 1.5f)
                g.left -= dt;
            const float off = std::abs(wrapped(0.5f * kPi - m_angle - kStep * static_cast<float>(g.gondola)));
            m_photo = glm::clamp(m_photo + (off < 0.28f && std::abs(m_spin) < 0.75f ? real : -0.6f * real) / kPhotoTime, 0.0f, 1.0f);
            const glm::vec3 p = out(stage, seat(g.gondola) + glm::vec3(0.0f, 1.0f, 4.0f));
            if (m_photo >= 1.0f) {
                g.state = 4;
                ++m_aboard;
                m_joy += std::min(1.3f * g.left / g.patience, 1.0f);
                fx.flash(glm::vec3(1.0f), 0.35f);
                fx.hitStop(0.12f);
                slow(stage, 0.25f, 0.7f);
                fx.word("SMILE!", p + glm::vec3(0.0f, -7.0f, 0.0f), hud::kPink, 1.3f);
                fx.score(300, p);
                fx.firework(out(stage, {-14.0f, 44.0f, -4.0f}), {1.0f, 0.75f, 0.1f});
                fx.firework(out(stage, {14.0f, 44.0f, -4.0f}), {1.0f, 0.3f, 0.6f});
            } else if (g.left <= 0.0f) {
                g.state = 4;
                fx.word("HMPH!", p, hud::kRed, 1.1f);
                hurt(stage, p, kPicture);
            }
        } else if (g.state == 3) { // against the outside of the wrong one, then into the sea
            const glm::vec3 wall = seat(g.gondola) + glm::vec3(0.0f, -0.2f, 4.3f);
            if (g.age < kBump) {
                const float t = g.age / kBump;
                g.p = glm::mix(stand + glm::vec3(0.0f, 2.4f, 0.0f), wall, t) + glm::vec3(0.0f, 7.0f * t * (1.0f - t), 0.0f);
                return;
            }
            if (g.age - dt < kBump) {
                g.p = wall;
                g.v = {3.0f, 8.0f, 14.0f};
                Gondola& hit = m_gondolas[static_cast<size_t>(g.gondola)];
                hit.push += 5.0f;
                ++m_fallen;
                const glm::vec3 p = out(stage, wall);
                fx.miss();
                fx.hitStop(0.06f);
                fx.shake(0.3f);
                fx.shatter(p, 1.5f, 16, kPaints[static_cast<size_t>(kLayout[static_cast<size_t>(g.gondola)])], 0.9f);
                fx.word("WRONG ONE!", p + glm::vec3(0.0f, 1.0f, 0.0f), hud::kRed, 0.9f);
                fx.soundAt(Sound::WeakHit, p, 1.0f);
                hurt(stage, p, kWrong);
            }
            g.v.y -= 30.0f * dt;
            g.v.z *= std::exp(-0.6f * dt);
            g.p += g.v * dt;
            if (g.p.y < 0.0f) {
                g.state = 4;
                fx.splash(out(stage, {g.p.x, 0.0f, g.p.z}), 2.2f);
                fx.soundAt(Sound::Splash, out(stage, g.p), 0.9f);
            }
        }
    }

    void addGull(World& world, const glm::mat4& at, float phase) const
    {
        const float arm = 0.12f + 0.62f * std::sin(phase), hand = -0.24f + 0.55f * std::sin(phase - 1.2f);
        world.props.push_back(meshProp(gullPart(0), at));
        for (const float side : {1.0f, -1.0f}) {
            const glm::mat4 inner = at * sized({side, 1.0f, 1.0f}) * moved(models::kGullShoulder) * turned(arm, kAxis);
            world.props.push_back(meshProp(gullPart(1), inner));
            world.props.push_back(meshProp(gullPart(2), inner * moved(models::kGullWrist) * turned(hand, kAxis)));
        }
    }

    void addOrder(World& world, const Stage& stage, const glm::mat4& base) const
    {
        const auto stands = [&](int who, const glm::vec3& p, float hop, float turn, float size = 1.4f, float rock = 0.0f) {
            world.props.push_back(meshProp(personMesh(who), base * moved(p + glm::vec3(0.0f, hop, 0.0f)) * turned(turn, kUp) * turned(rock, kAxis) * sized(size)));
        };
        const auto flies = [&](int who, const glm::vec3& middle, float turn, float lean, float size) {
            world.props.push_back(meshProp(personMesh(who), base * moved(middle) * turned(turn, kAxis) * turned(lean, glm::vec3(1.0f, 0.0f, 0.0f)) * sized(size) * moved({0.0f, -1.7f, 0.0f})));
        };
        for (const Guest& g : m_guests) {
            const glm::vec3 stand = standOf(g);
            const float hurry = 1.0f - g.left / g.patience;
            if (g.state == 0) {
                if (g.top) { // a gull brings this one
                    const float in = smooth(g.age / 0.45f);
                    const glm::vec3 p = stand + glm::vec3(18.0f * (1.0f - in), 6.0f * (1.0f - in) + 0.5f * std::sin(3.0f * stage.time), 0.0f);
                    stands(g.who, p, 0.0f, 0.4f * std::sin(6.0f * stage.time), 1.4f, 0.25f * std::sin(4.0f * stage.time) + 0.6f * (1.0f - in));
                    addGull(world, base * moved(p + glm::vec3(0.0f, 6.7f, -0.4f)) * turned(-0.9f, kUp) * sized(1.25f), 11.0f * stage.time);
                } else { // from the queue behind the leg
                    const float in = smooth(g.age / 0.5f);
                    const float beat = (5.0f + 7.0f * hurry) * stage.time;
                    const glm::vec3 from = queuePlace(0.0f); // around the leg of the stand
                    stands(g.who, {glm::mix(from.x, stand.x, in), kDeck, glm::mix(from.z, stand.z, smooth(2.0f * in - 1.0f))}, (0.35f + 0.7f * hurry) * std::abs(std::sin(beat)), -0.4f, glm::mix(1.15f, 1.4f, in), (0.1f + 0.15f * hurry) * std::sin(beat));
                }
            } else if (g.state == 1) {
                const float t = std::min(g.age / kLeap, 1.0f);
                flies(aboard(g.who), divePath(stand + glm::vec3(0.0f, 2.4f, 0.0f), seat(g.gondola), t, 1.5f), -kTurn * smooth(t / 0.65f), diveLean(t), glm::mix(1.4f, kAboard, smooth(t / 0.65f)));
            } else if (g.state == 3) {
                flies(g.who, g.p, g.age < kBump ? 0.0f : 9.0f * (g.age - kBump), g.age < kBump ? -1.2f * g.age / kBump : -1.2f, 1.2f);
            }
            if (g.top && g.state == 1) // the gull flies on
                addGull(world, base * moved(stand + glm::vec3(-20.0f * g.age, 6.7f + 14.0f * g.age, -0.4f)) * turned(-1.4f, kUp) * sized(1.25f), 14.0f * stage.time);
        }
        int place = 0; // the queue behind moves up
        const bool moves = m_wave >= 0 && m_wave < static_cast<int>(kWishes.size()) && kWishes[static_cast<size_t>(m_wave)].bottom > 0;
        const float behind = moves ? 1.0f - smooth(m_waveAge / 0.5f) : 0.0f;
        for (int w = m_wave + 1; w < static_cast<int>(kWishes.size()) && place < 3; ++w) {
            if (kWishes[static_cast<size_t>(w)].bottom == 0)
                continue;
            const int who = kWishes[static_cast<size_t>(w)].kind == 2 ? static_cast<int>(kQueen) : (w * 2) % kPeople;
            stands(who, queuePlace(static_cast<float>(place) + behind), 0.2f * std::abs(std::sin(4.0f * stage.time + 2.0f * static_cast<float>(place))), -0.5f, 1.15f, 0.08f * std::sin(2.0f * stage.time + static_cast<float>(place)));
            ++place;
        }
    }
    static glm::vec3 queuePlace(float i) { return {11.7f, kDeck, 5.6f - 3.7f * i}; }

    // Each wave from another side: below, above, both, and with the queen.
    void orderShot(Shot& shot, glm::vec3& eye, glm::vec3& target) const
    {
        eye = {0.0f, 28.0f, 60.0f};
        target = {0.0f, 25.5f, 0.0f};
        shot.follow = 3.4f;
        if (m_finale == 1) {
            eye = {-13.0f, 9.0f, 50.0f}, target = {0.0f, 24.5f, 0.0f}, shot.fov = 1.02f, shot.follow = 2.2f;
            return;
        }
        if (m_wave < 0 || m_wave >= static_cast<int>(kWishes.size()))
            return;
        const Wish& wish = kWishes[static_cast<size_t>(m_wave)];
        if (wish.kind == 4) { // up and down by turns: both gates stay in sight
            eye = {7.0f, 27.0f, 56.0f};
            return;
        }
        const auto queen = std::find_if(m_guests.begin(), m_guests.end(), [](const Guest& g) { return g.state == 5; });
        if (queen != m_guests.end()) {
            const glm::vec3 s = seat(queen->gondola);
            eye = {6.0f, 14.0f + 0.6f * s.y, 46.0f - 0.35f * s.y}, target = {0.4f * s.x, 11.0f + 0.62f * s.y, 0.0f};
        } else if (wish.top == 0) {
            const float side = m_wave % 2 ? -1.0f : 1.0f;
            eye = {(wish.kind == 2 ? 11.0f : 8.0f) * side, 15.0f, 45.0f}, target = {1.0f, 18.5f, 0.0f};
        } else if (wish.bottom == 0) {
            eye = {9.0f, 36.0f, 47.0f}, target = {2.0f, 34.5f, 0.0f};
        }
    }

    void drawOrder(const Canvas& c, const Stage& stage) const
    {
        const float u = c.u;
        const bool faded = m_fade > 0.4f;
        if (faded) { // the plates of the gondolas, drawn with a thick pen
            for (int i = 0; i < kGondolas; ++i) {
                const float s = m_gondolas[static_cast<size_t>(i)].swing;
                const hud::ScreenPoint p = c.project(out(stage, pivot(i) + glm::vec3(5.25f * std::sin(s), -5.25f * std::cos(s), 3.2f)));
                c.list->AddCircleFilled(p.position, 24.0f * u, hud::kInk, 30);
                c.list->AddCircleFilled(p.position, 20.5f * u, hud::kPaper, 30);
                drawSign(c, p.position, 13.5f * u, kLayout[static_cast<size_t>(i)], IM_COL32(120, 112, 118, 255));
            }
        }
        for (const Guest& g : m_guests) {
            if (g.state == 5) {
                const hud::ScreenPoint p = c.project(out(stage, seat(g.gondola)));
                const hud::ScreenPoint top = c.project(out(stage, {0.0f, kHubY + kRim + kSeat, 0.0f}));
                c.timeRing(p.position, 62.0f * u, g.left / g.patience, g.left < 2.5f ? hud::kRed : hud::kGold);
                c.list->AddCircle(top.position, 74.0f * u, hud::kInk, 48, 9.0f * u);
                c.list->AddCircle(top.position, 74.0f * u, hud::kPink, 48, 5.0f * u);
                if (m_photo > 0.0f) {
                    c.list->PathArcTo(top.position, 86.0f * u, -0.5f * kPi, -0.5f * kPi + kTurn * m_photo, 48);
                    c.list->PathStroke(hud::kGreen, 0, 10.0f * u);
                }
                c.text(top.position.x + 96.0f * u, top.position.y - 34.0f * u, 30.0f * u, hud::kPink, m_photo > 0.0f ? "HOLD STILL..." : "TO THE TOP!");
                continue;
            }
            if (g.state != 0)
                continue;
            // The gate: a broken ring where that gondola has to stop
            const hud::ScreenPoint gate = c.project(out(stage, m_hub + onRing(kRim, gateOf(g.top)) + glm::vec3(0.0f, kSeat, 0.0f)));
            const bool near = std::abs(wayTo(g.color, g.top)) < 0.5f * kStep;
            for (int pass = 0; pass < 2; ++pass)
                for (int k = 0; k < 8; ++k) {
                    const float a = kTurn * static_cast<float>(k) / 8.0f + 0.9f * m_age;
                    c.list->PathArcTo(gate.position, (near ? 58.0f : 64.0f + 4.0f * std::sin(7.0f * m_age)) * u, a - (pass ? 0.0f : 0.03f), a + (near ? 0.8f : pass ? 0.5f : 0.53f), 8);
                    c.list->PathStroke(pass == 0 ? hud::kInk : near ? hud::kGreen : faded ? hud::kPaper : kInks[static_cast<size_t>(g.color)], 0, (pass ? 6.0f : 12.0f) * u);
                }
            // The wish: a balloon with the sign, and a ring that runs out
            const hud::ScreenPoint p = c.project(out(stage, standOf(g) + glm::vec3(0.0f, 5.0f, 0.0f)));
            const bool late = g.left < 0.4f * g.patience;
            const float shake = late ? 4.0f * std::sin(44.0f * m_age) * u : 0.0f;
            const float r = 44.0f * hud::easeOutBack(std::min(g.age / 0.3f, 1.0f)) * u;
            const ImVec2 q(p.position.x + 74.0f * u + shake, p.position.y - (g.top ? 6.0f : 58.0f) * u);
            const ImVec2 tip(p.position.x + 14.0f * u, p.position.y + (g.top ? 12.0f : -4.0f) * u);
            c.list->AddTriangleFilled(ImVec2(q.x - 0.75f * r, q.y - 0.3f * r), ImVec2(q.x + 0.1f * r, q.y + 0.95f * r), ImVec2(tip.x - 6.0f * u, tip.y + 5.0f * u), hud::kInk);
            c.list->AddCircleFilled(q, r + 5.0f * u, hud::kInk, 44);
            c.list->AddTriangleFilled(ImVec2(q.x - 0.68f * r, q.y - 0.18f * r), ImVec2(q.x, q.y + 0.8f * r), tip, hud::kPaper);
            c.list->AddCircleFilled(q, r, hud::kPaper, 44);
            drawSign(c, q, 0.62f * r, g.color, faded ? IM_COL32(120, 112, 118, 255) : kInks[static_cast<size_t>(g.color)]);
            c.timeRing(q, r + 13.0f * u, g.left / g.patience, late ? hud::kRed : hud::kGreen);

            // The way to go, for the first ones
            if ((m_wave <= 2 || stage.difficulty == Difficulty::Easy) && &g == &m_guests.front() && std::abs(m_spin) < 0.9f) {
                const float way = wayTo(g.color, g.top);
                const hud::ScreenPoint hub = c.project(out(stage, m_hub));
                const float from = 0.5f * kPi, swing = 0.25f * std::sin(5.0f * m_age);
                if (std::abs(way) > 0.25f)
                    curl(c, hub.position, 118.0f * u, from + (way > 0.0f ? -swing : swing) * 0.4f, from - glm::sign(way) * 1.3f, 11.0f, hud::kGold);
            }
        }
        if (m_finale == 1 && !m_done) {
            sign(c, 600.0f, 34.0f, hud::kPink, "EVERYBODY IS ABOARD!  HOLD  [D]  TO SPIN", m_finaleAge);
            c.bar(0.5f * c.width - 210.0f * u, 660.0f * u, 420.0f * u, 28.0f * u, m_charge, hud::kGold, 3);
            return;
        }
        const auto wants = std::find_if(m_guests.begin(), m_guests.end(), [](const Guest& g) { return g.state == 0 || g.state == 5; });
        if (wants == m_guests.end())
            return;
        // Which key it takes from here; the wheel rolls on a little by itself
        const bool ride = wants->state == 5;
        const float way = (ride ? wrapped(0.5f * kPi - m_angle - kStep * static_cast<float>(wants->gondola)) : wayTo(wants->color, wants->top)) - m_spin / 2.6f;
        const char* keys = std::abs(way) < 0.16f ? "LET GO!" : way > 0.0f ? "HOLD  [A]" : "HOLD  [D]";
        const char* kind = kSigns[static_cast<size_t>(wants->color)];
        const bool two = kWishes[static_cast<size_t>(std::clamp(m_wave, 0, static_cast<int>(kWishes.size()) - 1))].kind == 1;
        char line[96];
        ImU32 color = kInks[static_cast<size_t>(wants->color)];
        if (ride) {
            std::snprintf(line, sizeof(line), "NOW THE QUEEN WANTS TO THE TOP!  %s", keys);
            color = hud::kPink;
        } else if (m_wave >= kFaded) {
            std::snprintf(line, sizeof(line), "NO COLOURS!  FIND THE %s  [A]  [D]", kind);
            color = hud::kViolet;
        } else if (two && m_guests.size() > 1) {
            std::snprintf(line, sizeof(line), "TWO GUESTS!  FIRST THE %s TO THE %s  [A]  [D]", kind, wants->top ? "TOP" : "BOTTOM");
        } else if (m_wave > 2 && stage.difficulty != Difficulty::Easy) { // by now it is clear how
            std::snprintf(line, sizeof(line), "%s THE %s TO THE %s  [A]  [D]", m_wave == 4 ? "RUSH HOUR!" : "BRING", kind, wants->top ? "TOP" : "BOTTOM");
        } else {
            std::snprintf(line, sizeof(line), "THE %s MUST GO TO THE %s RING:  %s", kind, wants->top ? "TOP" : "BOTTOM", keys);
        }
        sign(c, 687.0f, 27.0f, color, line, m_age); // low and flat: the ring at the pier is right above it
    }

    Input playOrder()
    {
        Input input;
        if (m_finale == 1) {
            if (m_finaleAge > 0.4f)
                input.right = true;
            return input;
        }
        const Guest* wanted = nullptr;
        for (const Guest& g : m_guests) {
            if ((g.state == 0 && g.age > 0.75f) || (g.state == 5 && g.age > 0.4f)) {
                wanted = &g;
                break;
            }
        }
        if (!wanted)
            return input;
        const float way = wanted->state == 5 ? wrapped(0.5f * kPi - m_angle - kStep * static_cast<float>(wanted->gondola)) : wayTo(wanted->color, wanted->top);
        const float glide = m_spin / 2.6f; // so far it runs by itself
        if (std::abs(way - glide) > 0.16f) {
            input.left = way - glide > 0.0f;
            input.right = !input.left;
        }
        return input;
    }

    // ---- Round 3: the wheel runs away over the sea ----
    void enter(Seg seg)
    {
        m_seg = seg;
        m_segAge = 0.0f;
    }

    void updateRunaway(Stage& stage, const Input& input, float dt, float real)
    {
        Fx& fx = stage.fx;
        m_segAge += dt;
        m_hopFar = stage.pick(54.0f, 36.0f, 32.5f, 32.0f);
        const bool rolling = m_seg >= kSpinUp && m_seg <= kRun;
        const glm::vec3 foot(m_hub.x, 0.0f, m_hub.z);

        // Circles of the pointer turn the wheel, wherever they are drawn and whichever way round.
        m_trace.push_back({input.pointer, real});
        if (m_trace.size() > 40)
            m_trace.erase(m_trace.begin());
        const glm::vec2 step = input.pointer - m_circleFrom;
        if (glm::length(step) > 9.0f) {
            const float heading = std::atan2(step.y, step.x);
            const float bend = wrapped(heading - m_heading);
            if (glm::length(step) < 200.0f && std::abs(bend) < 1.5f) {
                m_turning = m_turning * 0.93f + bend;
                if (bend * m_turning > 0.0f && std::abs(m_turning) > 0.7f && rolling)
                    m_energy = std::min(m_energy + stage.pick(0.07f, 0.056f, 0.05f, 0.047f) * std::abs(bend), 1.0f);
            }
            m_heading = heading;
            m_circleFrom = input.pointer;
        }

        m_brakes = input.down;
        const bool braking = input.down && rolling && m_seg != kRun && !(m_seg == kFerry && m_ferry.gone); // or it would never end
        if (rolling) {
            m_energy = std::max(m_energy - (braking ? 0.08f : stage.pick(0.02f, 0.035f, 0.045f, 0.05f)) * dt, 0.0f);
            const float wanted = braking ? (m_seg == kFerry ? 2.5f : 9.0f) : 11.0f + 15.0f * m_energy; // it only stops for the ferry
            m_speed += (wanted - m_speed) * std::min((braking ? 3.2f : 1.8f) * dt, 1.0f);
            if (braking && m_speed > 7.0f && std::fmod(m_age, 0.05f) < dt)
                fx.sparks(out(stage, foot + glm::vec3(6.0f, 2.0f, 2.0f)), glm::vec3(0.0f, 0.6f, 0.0f), 5);
            if (m_energy > 0.85f)
                fx.speedLines(0.25f);
            for (int r = 0; r < 3; ++r) {
                float& ring = m_rings[static_cast<size_t>(r)];
                const float light = glm::clamp(3.4f * m_energy - static_cast<float>(r), 0.0f, 1.0f);
                if (light >= 0.95f && ring < 0.95f && m_seg == kSpinUp && !m_lit[static_cast<size_t>(r)]) {
                    m_lit[static_cast<size_t>(r)] = true;
                    fx.word(r == 0 ? "ONE!" : r == 1 ? "TWO!" : "THREE!", out(stage, m_hub + glm::vec3(21.0f, -4.0f, 5.0f)), hud::kGold, 0.9f + 0.2f * static_cast<float>(r));
                    fx.sound(Sound::WeakHit, 0.7f);
                    fx.hitStop(0.05f);
                    fx.shake(0.2f);
                    fx.score(100, out(stage, m_hub + glm::vec3(21.0f, 3.0f, 5.0f)));
                }
                ring = light;
            }
        }
        m_way += m_speed * dt;
        const float before = std::floor(m_angle / kStep);
        m_angle -= m_spin * dt;
        if (rolling)
            m_spin = 1.35f * m_speed / kRollY;
        for (Gondola& g : m_gondolas)
            g.push += 1.1f * m_spin * dt;
        if (rolling && m_hop < 1.0f && std::floor(m_angle / kStep) != before) { // each gondola slaps the water
            fx.splash(out(stage, foot + glm::vec3(3.0f, 0.0f, 0.0f)), 1.3f);
            fx.soundAt(Sound::Splash, out(stage, foot), 0.25f);
        }
        if (rolling && m_hop < 1.0f) {
            if (std::fmod(m_age, 0.045f) < dt)
                fx.puff(out(stage, foot + glm::vec3(-5.0f, 0.5f, stage.rng.range(-2.5f, 2.5f))), outWay(stage, {-0.8f * m_speed, 3.0f + 4.0f * m_energy, 0.0f}), 0.7f + 0.4f * m_energy);
        }

        // The ink tide comes after the wheel.
        m_safe -= dt;
        m_gapPush *= std::exp(-2.6f * dt);
        m_gap += m_gapPush * dt;
        if (rolling && m_seg != kRun) {
            const float calm = m_seg == kFerry ? 0.12f : m_seg == kWind ? 0.5f : 1.0f;
            m_gap = std::min(m_gap + calm * (m_speed - kTideSpeed * stage.pick(0.7f, 0.95f, 1.08f, 1.14f)) * dt, 54.0f);
            glm::vec3 bite(0.0f);
            if (m_gap < 34.0f && m_safe <= 0.0f && tideBites(stage, bite)) {
                m_safe = 1.6f;
                m_gapPush = 48.0f; // the wheel leaps out of its mouth
                m_energy = std::max(m_energy, 0.5f);
                m_speed += 6.0f;
                m_tiltSpeed += 0.7f;
                const glm::vec3 p = out(stage, bite);
                fx.miss();
                fx.hitStop(0.07f);
                fx.shake(0.5f);
                fx.word("CHOMP!", p + glm::vec3(0.0f, 2.0f, 4.0f), hud::kViolet, 1.2f);
                fx.shatter(p, 5.0f, 40, {0.35f, 0.05f, 0.7f}, 1.2f);
                hurt(stage, p, kChomp);
            }
        } else {
            m_gap += 18.0f * dt;
        }

        // Hops
        m_hopWish = input.action ? 0.22f : m_hopWish - real; // pressed just before it lands: goes on at once
        if (m_hopWish > 0.0f && rolling && m_seg != kSpinUp && m_seg != kRun && m_hop <= 0.0f) {
            m_hopWish = 0.0f;
            const float seconds = hopTime(m_speed, m_hopFar);
            m_hopPull = 8.0f * kHopHeight / (seconds * seconds);
            m_hopSpeed = 4.0f * kHopHeight / seconds;
            m_hop = 0.01f;
            fx.splash(out(stage, foot), 2.6f);
            fx.soundAt(Sound::FishLeap, out(stage, foot), 1.0f);
        }
        if (m_hop > 0.0f) {
            m_hopSpeed -= m_hopPull * dt;
            m_hop += m_hopSpeed * dt;
            m_squash = glm::clamp(-0.0022f * std::abs(m_hopSpeed), -0.09f, 0.0f);
            if (m_hop <= 0.0f) {
                m_hop = 0.0f;
                m_squash = 0.12f;
                fx.splash(out(stage, foot), 3.4f);
                fx.ripple(out(stage, foot), 7.0f, -4.0f);
                fx.shake(0.28f);
                fx.soundAt(Sound::Splash, out(stage, foot), 0.8f);
                for (Gondola& g : m_gondolas)
                    g.push += stage.rng.range(-3.0f, 3.0f);
            }
        } else {
            m_squash *= std::exp(-9.0f * dt);
        }
        if (m_seg != kWind) { // it rights itself
            m_tiltSpeed += (-14.0f * m_tilt - 4.0f * m_tiltSpeed) * dt;
            m_tilt += m_tiltSpeed * dt;
        }

        for (Floating& t : m_things)
            moveThing(stage, t, dt);
        m_things.erase(std::remove_if(m_things.begin(), m_things.end(), [](const Floating& t) { return t.p.x < -75.0f || t.p.y < -14.0f; }), m_things.end());

        switch (m_seg) {
        case kBreak: updateBreak(stage, dt); break;
        case kSpinUp:
            m_pier -= m_speed * dt;
            if (m_energy > 0.93f || m_segAge > 9.0f) {
                m_upright += m_energy > 0.93f ? 0.15f * glm::clamp(1.6f - 0.12f * m_segAge, 0.4f, 1.0f) : 0.0f;
                enter(kHops);
            }
            break;
        case kHops:
            m_pier -= m_speed * dt;
            for (const Floating& t : m_things)
                if (!t.judged && t.over <= 0.0f)
                    teach(stage, kHop, hopIn(t) < 0.06f && m_hop <= 0.0f, m_hop > 0.0f && hopIn(t) < 0.6f);
            while (m_nextThing < static_cast<int>(kSeaWay.size()) && kSeaWay[static_cast<size_t>(m_nextThing)].level > stage.pick(0, 1, 2))
                ++m_nextThing; // left out
            if (m_nextThing < static_cast<int>(kSeaWay.size()) && m_segAge > stage.pick(1.1f, 0.84f, 0.78f, 0.75f) * kSeaWay[static_cast<size_t>(m_nextThing)].at) {
                Floating t;
                t.kind = kSeaWay[static_cast<size_t>(m_nextThing++)].what;
                t.p.x = kLead * std::max(m_speed, 16.0f);
                t.turn = stage.rng.range(-0.3f, 0.3f);
                m_things.push_back(t);
            }
            if (m_nextThing == static_cast<int>(kSeaWay.size()) && std::all_of(m_things.begin(), m_things.end(), [](const Floating& t) { return t.judged; }) && m_hop <= 0.0f) {
                enter(kWind);
                m_recover = m_windAge = m_windRight = 0.0f;
                m_windStep = 0;
                m_tiltSpeed = 0.0f;
            }
            break;
        case kWind: updateWind(stage, input, dt, real); break;
        case kFerry:
            teach(stage, kBrake, m_ferry.x < 50.0f && !m_ferry.gone, input.down);
            updateFerry(stage, dt);
            break;
        case kRun: updateRun(stage, input, dt); break;
        case kFlight: updateFlight(stage, dt); break;
        case kHome: break;
        }
        m_quality[2] = std::min(m_upright + 0.3f * static_cast<float>(m_cleared) / seaWay(stage) + m_braked + m_finish, 1.0f);
    }

    // Seconds until the best moment to hop over it.
    float hopIn(const Floating& t) const { return t.p.x / std::max(m_speed, 1.0f) - 0.5f * hopTime(m_speed, m_hopFar); }

    // The balls of the ink tide: middle and radius.
    std::vector<glm::vec4> tide(const Stage& stage) const
    {
        std::vector<glm::vec4> balls;
        const float x = -m_gap;
        for (int i = 0; i < 11; ++i) {
            const float k = static_cast<float>(i), wave = std::sin(3.2f * stage.time + 1.9f * k);
            const float side = static_cast<float>(i % 6) - 2.5f;
            const bool back = i >= 6;
            balls.emplace_back(x - (back ? 5.0f : 0.0f) + 1.2f * wave, back ? 5.0f + 1.6f * wave : 1.6f + 1.2f * wave, kRollZ + 5.2f * side, back ? 5.4f : 4.2f);
        }
        balls.emplace_back(x - 3.0f, 10.0f + 1.5f * std::sin(3.0f * stage.time), kRollZ, 5.6f);
        return balls;
    }
    bool tideBites(const Stage& stage, glm::vec3& where) const
    {
        for (const glm::vec4& b : tide(stage)) {
            const glm::vec3 c(b);
            const float r = 0.9f * b.w;
            if (wheelTouches([&](const glm::vec3& p) { return glm::distance(p, c) < r; }, [&](const Solid& g) { return touch(g, c, r); }, where))
                return true;
        }
        return false;
    }
    // The way of the wheel out of its stand and, backwards, into it: straight up between the trestles, over the front one. 0..1
    static glm::vec3 leapPath(float t, float lowest)
    {
        constexpr float kMiddle = 0.52f;
        const float s = t < kMiddle ? 1.0f - t / kMiddle : (t - kMiddle) / (1.0f - kMiddle);
        const float aside = smooth((t - 0.34f) / 0.34f);
        return {0.0f, kLeapTop - (kLeapTop - (t < kMiddle ? kHubY : lowest)) * s * s, kRollZ * aside};
    }

    void updateBreak(Stage& stage, float dt)
    {
        Fx& fx = stage.fx;
        const float t = m_segAge;
        if (t < 1.3f) { // it tugs at its stand
            m_spin = 0.5f * t;
            m_hub = {0.0f, kHubY + 0.45f * std::max(std::sin(26.0f * t), 0.0f) * t, 0.0f};
            m_squash = 0.12f * smooth((t - 0.9f) / 0.4f); // ducks before the leap
            if (std::fmod(t, 0.2f) < dt) {
                fx.sparks(out(stage, m_hub + glm::vec3(0.0f, 0.0f, kTrestleZ + 1.0f)), glm::vec3(0.0f, 0.8f, 0.0f), 16);
                fx.shake(0.14f);
                fx.soundAt(Sound::TrackBreak, out(stage, m_hub), 0.5f);
            }
            if (t + dt >= 1.3f) {
                fx.word("CRACK!", out(stage, m_hub + glm::vec3(0.0f, -7.0f, 9.0f)), hud::kRed, 1.3f);
                fx.impact(0.1f);
                fx.hitStop(0.1f);
                fx.explosion(out(stage, m_hub + glm::vec3(0.0f, 0.0f, kTrestleZ + 1.0f)), 2.0f);
                m_segAge = 1.3f - dt;
                m_squash = 0.0f;
            }
            return;
        }
        const float s = std::min((t - 1.3f) / kLeapTime, 1.0f);
        m_speed = 13.0f * smooth(2.0f * s - 0.7f);
        m_spin = 1.35f * m_speed / kRollY;
        m_pier -= m_speed * dt;
        m_hub = leapPath(s, kRollY);
        m_squash = -0.07f * std::sin(kPi * s);
        if (s >= 1.0f) {
            const glm::vec3 p = out(stage, {0.0f, 0.0f, kRollZ});
            fx.splash(p, 5.0f);
            fx.ripple(p, 9.0f, -8.0f);
            fx.shake(0.8f);
            fx.soundAt(Sound::Splash, p, 1.0f);
            m_squash = 0.16f;
            m_hub = {0.0f, kRollY, kRollZ};
            m_gap = 54.0f;
            m_lit = {};
            enter(kSpinUp);
        }
    }

    // What there is to run into, as it is drawn.
    std::vector<Solid> solidsOf(const Floating& t) const
    {
        const glm::mat4 at = moved(t.p);
        if (t.kind == kDinghy)
            return {{at * moved({0.0f, 0.3f, 0.0f}), {2.6f, 1.2f, 4.3f}}, {at * moved({0.0f, 1.4f, 0.0f}), {0.8f, 1.1f, 2.2f}}};
        if (t.kind == kBuoy)
            return {{at, {1.4f, 0.9f, 1.4f}}, {at * moved({0.0f, 2.1f, 0.0f}), {0.6f, 1.3f, 0.6f}}};
        const float y = whaleHeight(t);
        return {{at * moved({0.0f, y, 0.0f}), {4.2f, 2.9f, 2.6f}}, {at * moved({-0.4f, y, 0.0f}), {5.9f, 1.5f, 1.9f}}, {at * moved({9.8f, y + 2.6f, 0.0f}), {1.2f, 0.7f, 2.4f}}};
    }
    float whaleHeight(const Floating& t) const
    {
        const float up = t.spouted ? smooth(2.0f * (0.62f * kLead - t.p.x / std::max(m_speed, 8.0f))) : 0.0f;
        return -6.2f + 4.8f * up;
    }

    void moveThing(Stage& stage, Floating& t, float dt)
    {
        Fx& fx = stage.fx;
        t.age += dt;
        t.p.x -= m_speed * dt;
        if (t.afloat)
            return;
        if (t.hit) { // thrown away, or dives
            t.p += t.v * dt;
            t.v.y -= (t.kind == kWhale ? 14.0f : 34.0f) * dt;
            t.turn += (t.kind == kWhale ? 0.0f : 6.0f) * dt;
            if (t.kind != kWhale && t.p.y < -0.5f && t.v.y < -8.0f) { // comes down
                fx.splash(out(stage, {t.p.x, 0.0f, t.p.z}), 2.0f);
                t.p.y = 0.0f;
                t.turn = 0.0f;
                t.afloat = true;
            }
            return;
        }
        const glm::vec3 p = t.p;
        if (t.kind == kWhale && !t.spouted && p.x < 0.62f * kLead * m_speed) { // it blows before it is there
            t.spouted = true;
            fx.splash(out(stage, p), 3.4f);
            fx.soundAt(Sound::Splash, out(stage, p), 0.8f);
        }
        if (t.judged) { // out of the way of the tide: the wake pushes it aside, the whale dives
            if (t.kind == kWhale)
                t.p.y -= 9.0f * dt;
            else
                t.p.z -= 30.0f * smooth((-t.p.x - 8.0f) / 8.0f) * dt;
            return;
        }
        glm::vec3 where(0.0f);
        if (p.x < 32.0f && wheelTouches(solidsOf(t), where)) {
            t.judged = t.hit = true;
            t.age = 0.0f;
            m_energy *= 0.7f;
            m_tiltSpeed += 1.8f;
            fx.miss();
            fx.hitStop(0.08f);
            fx.shake(0.5f);
            if (t.kind == kWhale) { // rubber: both give way
                t.v = {0.0f, -12.0f, 0.0f};
                m_hop = std::max(m_hop, 0.01f);
                m_hopSpeed = 36.0f;
            } else {
                t.v = {m_speed + 16.0f, 22.0f, 14.0f};
                m_speed *= 0.6f;
            }
            const glm::vec3 q = out(stage, where);
            fx.splash(out(stage, {where.x, 0.0f, where.z}), 3.0f);
            fx.shatter(q, 2.5f, 26, t.kind == kWhale ? kPaints[2] : kPaints[0], 1.1f);
            fx.word(t.kind == kWhale ? "BOING!" : "CRUNCH!", q + glm::vec3(0.0f, 2.0f, 5.0f), hud::kRed, 1.1f);
            fx.soundAt(Sound::WeakHit, q, 1.0f);
            hurt(stage, q, kCrash);
            return;
        }
        if (p.x < 1.4f && t.over <= 0.0f) { // right above it
            t.over = std::max(m_hop, 0.01f);
            if (t.kind == kWhale && m_hop > 4.0f) { // its fountain throws the wheel up once more
                m_hopSpeed = std::max(m_hopSpeed, 0.0f) + 26.0f;
                fx.splash(out(stage, p + glm::vec3(-1.0f, 4.0f, 0.0f)), 4.0f);
                fx.word("WHEEE!", out(stage, p + glm::vec3(0.0f, 9.0f, 9.0f)), hud::kBlue, 1.1f);
                slow(stage, 0.32f, 0.6f);
                fx.sound(Sound::PowerUp, 0.7f);
            }
        }
        if (p.x > (t.kind == kWhale ? -17.0f : -9.0f)) // until its end is behind the wheel
            return;
        t.judged = true;
        const bool perfect = t.over > 0.86f * kHopHeight;
        ++m_cleared;
        m_upright += perfect ? 0.12f / seaWay(stage) : 0.0f;
        const glm::vec3 q = out(stage, {0.0f, 6.0f, kRollZ + 8.0f});
        if (perfect && t.kind != kWhale)
            fx.word("PERFECT!", q, hud::kGreen, 0.9f);
        fx.score(t.kind == kWhale ? 200 : perfect ? 150 : 100, q);
        fx.soundAt(Sound::Pickup, q, 0.8f);
    }

    // Gusts from both sides; each one is shown before it comes.
    float gustAt(float t) const
    {
        if (m_windStep < 2 || t < 0.0f || m_recover > 0.0f)
            return 0.0f;
        const float k = std::floor(t / 1.9f), part = t / 1.9f - k;
        const float side = static_cast<int>(k) % 2 ? -1.0f : 1.0f;
        return part > 0.4f ? m_windy * side * (0.85f + 0.12f * k) : 0.0f;
    }

    // The side to which the wheel falls or is about to; 0 while it stands well.
    float windSide() const
    {
        if (m_windStep < 2)
            return m_windStep == 0 ? 1.0f : -1.0f;
        const float ahead = m_tilt + 0.4f * m_tiltSpeed;
        return std::abs(ahead) > 0.12f ? glm::sign(ahead) : 0.0f;
    }

    void updateWind(Stage& stage, const Input& input, float dt, float real)
    {
        Fx& fx = stage.fx;
        m_pier -= m_speed * dt;
        m_windy = stage.pick(0.7f, 1.05f, 1.25f, 1.7f);
        const float lean = (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
        if (m_windStep < 2) { // the wheel leans to one side, then to the other, until the right key is held; it cannot fall
            const float to = m_windStep == 0 ? 1.0f : -1.0f;
            m_windAge += real;
            if (m_windAge > 0.8f) // the view goes round first
                m_windRight += lean == -to ? real : 0.0f; // short taps count as well
            const float wanted = lean == -to ? 0.0f : 0.45f * to;
            m_tiltSpeed += (14.0f * (wanted - m_tilt) - 6.0f * m_tiltSpeed) * dt;
            m_tilt += m_tiltSpeed * dt;
            if ((m_windRight > 0.35f && std::abs(m_tilt) < 0.2f) || m_windAge > kWindPatience) {
                if (m_windRight > 0.0f) {
                    fx.word(m_windStep == 0 ? "GOOD!" : "THAT IS IT!", out(stage, m_hub + glm::vec3(0.0f, 0.0f, 6.0f)), hud::kGreen, 0.9f);
                    fx.sound(Sound::Pickup, 0.8f);
                }
                ++m_windStep;
                m_windAge = m_windStep < 2 ? 0.5f : 0.0f;
                m_windRight = 0.0f;
            }
            return;
        }
        m_windAge += dt;
        const float gust = gustAt(m_windAge);
        m_recover = std::max(m_recover - dt, 0.0f);
        if (m_recover > 0.0f) // nothing can go wrong now
            m_tiltSpeed += (-9.0f * m_tilt - 3.0f * m_tiltSpeed) * dt;
        const float side = windSide(); // to which it falls
        if (side != 0.0f && std::abs(m_tilt) > 0.3f && lean != -side)
            slow(stage, stage.pick(0.25f, 0.3f, 0.45f, 0.55f), 0.1f); // time to find the key
        m_tiltSpeed += (1.1f * m_tilt + 5.0f * glm::sign(m_tilt) * std::max(std::abs(m_tilt) - kUnsteady, 0.0f) + gust + 3.1f * lean - 1.1f * m_tiltSpeed) * dt;
        m_tilt += m_tiltSpeed * dt;
        if (gust != 0.0f && stage.rng.uniform() < 34.0f * dt) {
            const float blows = glm::sign(gust);
            const glm::vec3 from(stage.rng.range(-12.0f, 26.0f), stage.rng.range(6.0f, 42.0f), kRollZ - blows * 26.0f);
            fx.streak(out(stage, from), out(stage, from + glm::vec3(-6.0f, 0.0f, blows * 44.0f)), 0.45f);
        }
        if (std::abs(m_tilt) < 0.3f)
            m_upright += 0.15f * dt / kWindTime;
        if (std::abs(m_tilt) > kFallOver) {
            const glm::vec3 p = out(stage, {0.0f, 0.0f, kRollZ + side * (kRollY * std::sin(kFallOver) + kFaceZ * std::cos(kFallOver))});
            m_tilt = kFallOver * side;
            m_tiltSpeed = -1.5f * side; // the water gives it a push, then it rights itself
            m_recover = kRecover;
            m_squash = 0.1f;
            fx.hitStop(0.08f);
            fx.shake(0.6f);
            fx.miss();
            fx.splash(p, 5.0f);
            const bool warning = hurt(stage, p, kTopple); // the first one is free
            fx.word(warning ? "WHOA!" : "SLAP!", p + glm::vec3(0.0f, 5.0f, 0.0f), warning ? hud::kOrange : hud::kRed, 1.2f);
        }
        if (m_windAge > kWindTime && std::abs(m_tilt) < 0.6f) {
            if (std::abs(m_tilt) < 0.4f)
                fx.score(200, out(stage, m_hub));
            enter(kFerry);
            m_ferry = {};
            m_ferry.here = true;
            m_ferry.x = 24.0f + stage.pick(3.6f, 2.0f, 1.5f, 1.35f) * std::max(m_speed, 14.0f);
            m_ferry.z = 40.0f;
            fx.sound(Sound::Whistle, 1.0f);
        }
    }

    bool ferryInTheWay() const { return m_ferry.here && !m_ferry.gone && m_ferry.z > kRollZ - 22.0f; }

    void updateFerry(Stage& stage, float dt)
    {
        Fx& fx = stage.fx;
        m_ferry.x -= m_speed * dt;
        m_pier -= m_speed * dt;
        m_ferry.z -= 14.0f * dt;
        if (std::fmod(m_age, 0.12f) < dt)
            fx.puff(out(stage, {m_ferry.x, 16.0f, m_ferry.z}), glm::vec3(0.0f, 4.0f, 0.0f), 1.4f);
        if (std::fmod(m_age, 0.08f) < dt)
            fx.foam(out(stage, {m_ferry.x, 0.4f, m_ferry.z - 13.0f}), 2.0f);
        m_ferry.rock *= std::exp(-1.5f * dt);
        if (ferryInTheWay()) {
            const glm::mat4 at = moved({m_ferry.x, 0.0f, m_ferry.z});
            const std::vector<Solid> ferry{{at * moved({0.0f, 1.6f, -1.0f}), {4.4f, 2.4f, 11.5f}},
                                           {at * moved({0.0f, 6.0f, 1.2f}), {3.8f, 1.6f, 8.2f}},
                                           {at * moved({0.0f, 9.0f, 0.2f}), {2.9f, 1.4f, 5.0f}},
                                           {at * moved({0.0f, 12.5f, 0.6f}), {0.9f, 2.3f, 2.6f}}};
            if (m_ferry.z < kRollZ + 26.0f)
                m_ferry.nearest = std::min(m_ferry.nearest, m_ferry.x);
            glm::vec3 where(0.0f);
            if (!m_ferry.crashed && m_ferry.x < 40.0f && wheelTouches(ferry, where)) {
                m_ferry.crashed = true;
                m_ferry.rock = 0.22f;
                m_speed = -13.0f; // bounces off
                m_squash = 0.15f;
                m_energy *= 0.5f;
                const glm::vec3 p = out(stage, where);
                fx.miss();
                fx.hitStop(0.1f);
                fx.shake(0.6f);
                fx.explosion(p, 1.6f);
                fx.word("BONK!", p + glm::vec3(0.0f, 3.0f, 5.0f), hud::kRed, 1.4f);
                fx.soundAt(Sound::WeakHit, p, 1.0f);
                hurt(stage, p, kFerryHit);
            } else if (m_ferry.crashed && m_ferry.x < 40.0f) { // one bump is enough, now it waits
                m_speed = std::min(m_speed, m_ferry.x - 32.0f);
            }
        }
        if (!ferryInTheWay() && !m_ferry.gone) {
            m_ferry.gone = true;
            if (!m_ferry.crashed) {
                const bool close = m_ferry.nearest < 31.0f;
                m_braked = close ? 0.15f : 0.09f;
                fx.word(close ? "THAT WAS CLOSE!" : "SAFE!", out(stage, {12.0f, 16.0f, kRollZ + 6.0f}), hud::kTeal, 1.0f);
                fx.score(close ? 250 : 150, out(stage, m_hub));
            }
            fx.sound(Sound::Whistle, 0.8f);
        }
        if (m_ferry.gone && m_ferry.x < 5.0f) {
            m_ferry.here = false;
            enter(kRun);
            m_pier = 125.0f;
        }
    }

    // Back home: with a run-up and a jump from the ramp the wheel lands on its axle.
    void updateRun(Stage& stage, const Input& input, float dt)
    {
        Fx& fx = stage.fx;
        m_pier -= m_speed * dt;
        const float left = m_pier - kRampEnd; // to the end of the ramp
        if (m_ferry.here && (m_ferry.x -= m_speed * dt, m_ferry.z -= 14.0f * dt, m_ferry.x < -90.0f))
            m_ferry.here = false;
        if (m_fell) { // over the end without a jump: flat on the water, which throws it up again
            m_drop -= 60.0f * dt;
            m_hub.y += m_drop * dt;
            if (m_hub.y > kRollY - 3.0f)
                return;
            const glm::vec3 p = out(stage, {0.0f, 0.0f, kRollZ});
            fx.miss();
            fx.splash(p, 5.0f);
            fx.ripple(p, 9.0f, -8.0f);
            fx.hitStop(0.1f);
            fx.shake(0.8f);
            fx.word("SPLAT!", p + glm::vec3(0.0f, 6.0f, 0.0f) + outWay(stage, {0.0f, 0.0f, 8.0f}), hud::kRed, 1.3f);
            fx.soundAt(Sound::Splash, p, 1.0f);
            hurt(stage, p, kSplat);
            m_goodJump = false;
        } else {
            float hub = kRollY; // the rims roll up the rails
            for (int i = -8; i <= 8; ++i) {
                const float x = static_cast<float>(i) - left;
                if (x > -kRailLength && x <= 0.0f)
                    hub = std::max(hub, railTop(x) + std::sqrt(18.6f * 18.6f - static_cast<float>(i * i)));
            }
            m_hub.y = hub;
            if (left < kRailLength && std::fmod(m_age, 0.05f) < dt)
                fx.sparks(out(stage, {0.0f, hub - 18.6f, kRollZ + kRimZ}), glm::vec3(0.0f, 0.7f, 0.0f), 4);
            teach(stage, kRamp, left < 6.0f, input.action && left < kJumpEarly);
            const bool jump = input.action && left < kJumpEarly;
            if (!jump && left > -1.0f)
                return;
            if (!jump) {
                m_fell = true;
                m_drop = 4.0f;
                fx.word("TOO LATE!", out(stage, {8.0f, 12.0f, kRollZ + 8.0f}), hud::kRed, 1.0f);
                return;
            }
            m_goodJump = true; // a little too early only costs points
            const float share = left < kRampBest ? 1.0f : 1.0f - (left - kRampBest) / (kJumpEarly - kRampBest);
            m_finish = 0.04f + 0.08f * share + 0.03f * m_energy;
            fx.word(share >= 1.0f ? "PERFECT!" : "HUP!", out(stage, {0.0f, 9.0f, kRollZ + 8.0f}), hud::kGreen, 1.2f);
            fx.sound(Sound::FishLeap, 1.0f);
            fx.splash(out(stage, {0.0f, 0.0f, kRollZ}), 4.0f);
            fx.shake(0.4f);
        }
        m_from = m_pier;
        m_fromY = m_hub.y;
        slow(stage, 0.5f, 1.3f);
        m_hop = 0.0f;
        enter(kFlight);
    }

    void updateFlight(Stage& stage, float dt)
    {
        Fx& fx = stage.fx;
        constexpr float kFlightTime = 1.9f;
        const float t = std::min(m_segAge / kFlightTime, 1.0f);
        const float before = m_pier;
        m_pier = m_from * (1.0f - smooth(t / 0.8f)); // over the stand before it comes down between the trestles
        m_speed = (before - m_pier) / std::max(dt, 0.001f);
        m_spin = 5.0f - 2.6f * t;
        m_hub = leapPath(1.0f - t, m_fromY);
        m_squash = -0.07f * std::sin(kPi * t);
        m_rings = {1.0f, 1.0f, 1.0f};
        fx.speedLines(0.9f * (1.0f - t));
        if (std::fmod(m_segAge, 0.05f) < dt)
            fx.shatter(out(stage, m_hub + onRing(kRim, 7.0f * m_segAge)), 1.0f, 4, kPaints[static_cast<size_t>(stage.rng.next() % 4u)], 1.0f);
        if (t > 0.74f && t - dt / kFlightTime <= 0.74f)
            slow(stage, 0.3f, 0.6f); // the axle comes nearer
        if (t < 1.0f)
            return;
        m_tilt = m_tiltSpeed = 0.0f;
        m_squash = 0.12f;
        m_pier = 0.0f;
        m_speed = 0.0f;
        m_spin = 2.4f;
        m_hub = {0.0f, kHubY, 0.0f};
        const glm::vec3 axle = out(stage, m_hub + glm::vec3(0.0f, 0.0f, kTrestleZ + 1.0f));
        fx.impact(0.16f);
        fx.hitStop(0.12f);
        fx.shake(1.0f);
        fx.explosion(axle, 2.4f);
        fx.sparks(axle, glm::vec3(0.0f, 1.0f, 0.0f), 60);
        fx.word("CLANG!", axle + glm::vec3(0.0f, -8.0f, 2.0f), hud::kGold, 1.8f);
        fx.sound(Sound::TrackRepair, 1.0f);
        fx.score(m_goodJump ? 600 : 200, out(stage, m_hub + glm::vec3(0.0f, 14.0f, 0.0f)));
        for (const float x : {-1.0f, 1.0f})
            fx.splash(out(stage, {19.0f * x, 0.0f, 0.0f}), 3.0f);
        for (Gondola& g : m_gondolas)
            g.push += stage.rng.range(-4.0f, 4.0f);
        fireworks(12, 0.2f, 0.25f);
        enter(kHome);
        finish(3.2f);
    }

    void runawayShot(Shot& shot, glm::vec3& eye, glm::vec3& target) const
    {
        shot.follow = 2.6f;
        shot.fov = 1.12f;
        switch (m_seg) {
        case kBreak: { // it leaps over our heads
            const float s = smooth((m_segAge - 1.3f) / kLeapTime);
            eye = glm::mix(glm::vec3(8.0f, 10.0f, 28.0f), glm::vec3(15.0f, 20.0f, 21.0f), s);
            target = {0.0f, glm::mix(23.0f, 0.75f * m_hub.y + 5.0f, std::min(2.0f * s, 1.0f)), m_hub.z - 3.0f};
            shot.fov = 1.3f;
            shot.follow = 5.0f;
            shot.cut = m_age <= 0.0f;
            break;
        }
        case kSpinUp:
            eye = {12.0f, 18.0f, 17.0f};
            target = {-1.0f, 21.0f, kRollZ};
            shot.fov = 1.18f;
            break;
        case kHops:
            eye = {-20.0f, 18.0f, 18.0f};
            target = {10.0f, 14.0f + 0.45f * m_hop, kRollZ - 2.0f};
            shot.fov = 1.3f;
            break;
        case kWind: // from behind, where one sees it lean
            eye = {-41.0f, 27.0f, 2.0f};
            target = {2.0f, 17.0f, kRollZ + 1.0f};
            shot.roll = 0.25f * m_tilt;
            break;
        case kFerry:
            eye = {-20.0f, 29.0f, 17.0f};
            target = {15.0f, 13.0f, kRollZ};
            shot.fov = 1.2f;
            break;
        case kRun:
            eye = {-20.0f, 21.0f, 16.0f};
            target = {13.0f, 17.0f, kRollZ + 3.0f};
            shot.fov = 1.24f;
            break;
        case kFlight:
            eye = {-17.0f, 15.0f, 29.0f};
            target = {2.0f, 0.75f * m_hub.y + 4.0f, 0.5f * m_hub.z};
            shot.fov = 1.35f;
            shot.follow = 5.0f;
            break;
        case kHome:
            eye = {15.0f, 17.0f, 31.0f};
            target = {0.0f, 26.0f, 0.0f};
            shot.fov = 1.3f;
            shot.follow = 1.6f;
            break;
        }
    }

    void addRunaway(World& world, const Stage& stage, const glm::mat4& base) const
    {
        const auto swell = [&](const glm::vec3& p) {
            const glm::vec3 q = out(stage, p);
            return stage.waterHeight({q.x, q.z});
        };
        if (m_speed > 1.0f && m_seg != kHome) { // the sea rushes by
            const float off = m_way - 60.0f * std::floor(m_way / 60.0f);
            for (int i = -1; i <= 1; ++i)
                world.props.push_back(meshProp(foamLinesMesh(), base * moved({60.0f * static_cast<float>(i) - off, 0.75f, 0.0f}), glm::vec4(0.95f, 0.9f, 0.85f, 0.0f), true));
        }
        for (const Floating& t : m_things) {
            glm::mat4 at = base * moved(t.p + glm::vec3(0.0f, t.p.y > 1.0f ? 0.0f : swell(t.p), 0.0f));
            if (t.hit && t.kind != kWhale) // thrown into the air
                at = at * turned(t.turn, glm::normalize(glm::vec3(1.0f, 0.3f, 0.6f)));
            if (t.kind == kDinghy) {
                world.props.push_back(meshProp(dinghyMesh(), at * turned(0.12f * std::sin(5.0f * stage.time), glm::vec3(1.0f, 0.0f, 0.0f))));
            } else if (t.kind == kBuoy) {
                static const MeshPtr buoy = share(models::buoy()), lamp = share(models::buoyLamp());
                const glm::mat4 rock = at * turned(0.16f * std::sin(4.0f * stage.time), kAxis) * sized(kPatrol);
                world.props.push_back(meshProp(buoy, rock));
                world.props.push_back(meshProp(lamp, rock, glm::vec4(1.6f, 0.4f, 0.2f, 1.0f), std::fmod(stage.time, 0.5f) < 0.3f));
            } else {
                const float dent = t.hit ? 0.35f * std::exp(-5.0f * t.age) : 0.0f; // squeezed for a moment
                world.props.push_back(meshProp(whaleMesh(), at * moved({0.0f, whaleHeight(t), 0.0f}) * turned(0.1f * std::sin(3.0f * stage.time) + (t.hit ? 0.3f * std::min(2.0f * t.age, 1.0f) : 0.0f), kAxis) * sized({1.0f + 0.4f * dent, 1.0f - dent, 1.0f + 0.4f * dent})));
            }
        }
        if (m_ferry.here)
            world.props.push_back(meshProp(ferryMesh(), base * moved({m_ferry.x, 0.4f * std::sin(2.0f * stage.time), m_ferry.z}) * turned(-m_ferry.rock * std::cos(6.0f * m_segAge), kAxis)));
        if (m_seg == kRun || m_seg == kFlight)
            world.props.push_back(meshProp(rampMesh(), base * moved({m_pier - kRampEnd, 0.0f, kRollZ})));
        if (m_seg >= kSpinUp && m_seg <= kRun && m_gap < 60.0f) { // the ink tide with its eyes
            for (const glm::vec4& b : tide(stage))
                world.ink.push_back({out(stage, glm::vec3(b)), b.w});
            world.props.push_back(meshProp(tideEyesMesh(), base * moved({2.2f - m_gap, 11.5f + 1.5f * std::sin(3.0f * stage.time), kRollZ}), glm::vec4(1.0f), false));
        }
    }

    void drawRunaway(const Canvas& c, const Stage& stage) const
    {
        const float u = c.u;
        const hud::ScreenPoint hub = c.project(out(stage, m_hub));
        const bool rolling = m_seg >= kSpinUp && m_seg <= kRun;
        constexpr float kTop = 134.0f; // the board with what to do now
        if (m_seg == kBreak)
            headline(c, m_segAge - 1.8f, 0.8f, hud::kRed, "IT GOT AWAY!", 52.0f, 660.0f);
        if (m_seg == kSpinUp || (rolling && m_energy < 0.32f && !(m_seg == kFerry && !m_ferry.gone))) { // draw circles!
            const float a = 6.0f * m_age;
            curl(c, hub.position, 150.0f * u, a, a + 4.4f, 13.0f, hud::kGold);
            if (m_seg == kSpinUp)
                sign(c, kTop, 34.0f, hud::kOrange, "DRAW CIRCLES WITH THE MOUSE TO GET FASTER!", m_segAge);
        }
        if (rolling) {
            c.text(0.5f * c.width - 226.0f * u, 660.0f * u, 27.0f * u, hud::kPaper, "SPEED", Canvas::Align::Right);
            c.bar(0.5f * c.width - 210.0f * u, 662.0f * u, 420.0f * u, 26.0f * u, m_energy, m_energy < 0.35f ? hud::kRed : hud::kGold, 3);
            if (m_gap < 42.0f && m_seg != kFerry && m_seg != kRun) {
                const float beat = 1.0f + 0.12f * std::sin(18.0f * m_age);
                c.text(190.0f * u, 330.0f * u, 36.0f * beat * u, hud::kViolet, "THE INK!", Canvas::Align::Center);
                c.text(190.0f * u, 368.0f * u, 24.0f * u, hud::kPaper, "draw circles: faster!", Canvas::Align::Center);
            }
        }
        if (m_seg == kHops) {
            bool now = false;
            const char* what = "A BOAT!";
            for (const Floating& t : m_things) {
                if (t.judged)
                    continue;
                const float left = hopIn(t);
                now = now || (left < 0.25f && m_hop <= 0.0f && t.over <= 0.0f);
                what = t.kind == kWhale ? "A WHALE!" : t.kind == kBuoy ? "A BUOY!" : "A BOAT!";
                const hud::ScreenPoint p = c.project(out(stage, {t.p.x, 4.0f, kRollZ}));
                if (left < 1.5f && m_hop <= 0.0f)
                    beatRing(c, p.position, std::max(left, 0.0f), 1.5f, left < 0.22f);
            }
            char line[64];
            std::snprintf(line, sizeof(line), now ? "HOP NOW!  [SPACE]" : "%s  HOP WHEN THE RINGS MEET  [SPACE]", what);
            sign(c, kTop, now ? 44.0f : 32.0f, now ? hud::kGreen : hud::kOrange, line, m_segAge);
        } else if (m_seg == kWind) {
            const bool lesson = m_windStep < 2;
            sign(c, kTop, 34.0f, lesson ? hud::kOrange : hud::kTeal, m_windStep == 0 ? "THE WHEEL FALLS TO THE RIGHT!  HOLD  [A]" : m_windStep == 1 ? "NOW IT FALLS TO THE LEFT!  HOLD  [D]" : "WIND!  ALWAYS HOLD THE BIG KEY", m_age);
            const ImVec2 p(0.5f * c.width, 560.0f * u);
            const float reach = 170.0f * u;
            const auto at = [&](float tilt) { return ImVec2(p.x + reach * std::sin(1.5f * tilt), p.y + 120.0f * u - reach * std::cos(1.5f * tilt)); };
            for (int pass = 0; pass < 2; ++pass) { // a dial that shows how far it leans
                const float w = (pass ? 12.0f : 20.0f) * u;
                const auto arc = [&](float from, float to, ImU32 color) {
                    for (int i = 0; i < 12; ++i) {
                        const float f = static_cast<float>(i) / 12.0f, g = static_cast<float>(i + 1) / 12.0f;
                        c.list->AddLine(at(glm::mix(from, to, f)), at(glm::mix(from, to, g)), pass ? color : hud::kInk, w);
                    }
                };
                arc(-0.75f, -0.3f, hud::kRed);
                arc(-0.3f, 0.3f, hud::kGreen);
                arc(0.3f, 0.75f, hud::kRed);
            }
            const ImVec2 q = at(glm::clamp(m_tilt, -0.75f, 0.75f));
            c.list->AddCircleFilled(q, 19.0f * u, hud::kInk, 30);
            c.list->AddCircleFilled(q, 14.0f * u, hud::kPaper, 30);
            const float next = gustAt(m_windAge + 0.7f);
            if (next != 0.0f) {
                const float side = glm::sign(next), push = std::fmod(2.0f * m_age, 1.0f);
                for (int i = 0; i < 3; ++i)
                    c.arrow(ImVec2(0.5f * c.width - side * (430.0f - 60.0f * (static_cast<float>(i) + push)) * u, 400.0f * u), {side, 0.0f}, 30.0f * u, hud::kTeal);
            }
            // Both keys stand at the ends of the dial. The one that helps now is big and says so.
            const float falls = windSide();
            for (const float end : {-1.0f, 1.0f}) {
                const bool now = falls == -end;
                const float size = (now ? 74.0f + 6.0f * std::sin(14.0f * m_age) : 40.0f) * u;
                const char* key = end < 0.0f ? "[A]" : "[D]";
                const float x = 0.5f * c.width + end * 270.0f * u;
                c.keyLine(x - 0.5f * c.keyLineWidth(key, size), 575.0f * u - 0.5f * size, size, hud::kPaper, key, now ? m_age : 0.0f);
                if (now) {
                    for (int i = 0; i < 2; ++i)
                        c.arrow(ImVec2(x + end * (100.0f + 38.0f * static_cast<float>(i)) * u, 575.0f * u), {end, 0.0f}, 26.0f * u, hud::kGold);
                    c.text(x, 625.0f * u, 27.0f * u, hud::kGold, end < 0.0f ? "PUSH LEFT" : "PUSH RIGHT", Canvas::Align::Center);
                }
            }
        } else if (m_seg == kFerry) {
            if (!m_ferry.gone) {
                sign(c, kTop, m_brakes ? 34.0f : 42.0f, m_brakes ? hud::kTeal : hud::kRed, m_brakes ? "GOOD!  KEEP HOLDING  [S]  UNTIL IT IS PAST" : "A FERRY!  HOLD  [S]  TO BRAKE", m_segAge);
            } else {
                sign(c, kTop, 34.0f, hud::kGreen, m_brakes ? "GO!  LET GO OF  [S]" : "GO!  DRAW CIRCLES WITH THE MOUSE", m_segAge);
            }
        } else if (m_seg == kRun) {
            const bool now = m_pier - kRampEnd < kRampBest;
            if (!m_fell)
                sign(c, kTop, now ? 44.0f : 32.0f, now ? hud::kGreen : hud::kPink, now ? "JUMP NOW!  [SPACE]" : "HOME!  JUMP AT THE END OF THE RAMP  [SPACE]", m_segAge);
            const hud::ScreenPoint p = c.project(out(stage, {m_pier - kRampEnd - 3.0f, 8.0f, kRollZ}));
            const float left = (m_pier - kRampEnd - 0.6f * kRampBest) / std::max(m_speed, 1.0f);
            if (left < 1.7f && !m_fell)
                beatRing(c, p.position, std::max(left, 0.0f), 1.7f, m_pier - kRampEnd < kRampBest);
        }
    }

    Input playRunaway(const glm::vec2& size)
    {
        Input input;
        const bool slack = m_energy < 0.62f || m_seg == kSpinUp || (m_seg == kRun && m_energy < 0.97f);
        if (slack)
            m_bot.step = 1;
        else if (m_energy > 0.95f)
            m_bot.step = 0;
        const bool brakes = m_seg == kFerry && !m_ferry.gone && m_segAge > 0.45f && m_ferry.x < 52.0f;
        if (m_bot.step == 1 && !brakes && m_seg >= kSpinUp)
            m_bot.wait += 9.5f * m_real;
        const glm::vec2 to = 0.5f * size + glm::vec2(130.0f * std::cos(m_bot.wait), 118.0f * std::sin(m_bot.wait));
        m_bot.p += (to - m_bot.p) * std::min(16.0f * m_real, 1.0f);
        input.held = m_bot.step == 1;
        input.down = brakes;
        if (m_seg == kHops && m_hop <= 0.0f) {
            for (const Floating& t : m_things)
                if (!t.judged && t.over <= 0.0f && t.p.x / std::max(m_speed, 1.0f) < 0.5f * hopTime(m_speed, m_hopFar) + 0.04f)
                    input.action = true;
        }
        if (m_seg == kWind) {
            const float ahead = m_tilt + 0.45f * m_tiltSpeed + 0.12f * gustAt(m_windAge - 0.12f);
            input.left = ahead > 0.07f;
            input.right = ahead < -0.07f;
        }
        if (m_seg == kRun)
            input.action = m_pier - kRampEnd < 0.75f * kRampBest;
        return input;
    }

    // ---- State ----
    int m_round = 0;
    bool m_playing = false;
    bool m_over = false;
    bool m_home = false; // won: it stands again
    bool m_done = false; // the last effects run
    float m_age = 0.0f, m_doneAge = 0.0f, m_doneFor = 1.0f, m_real = 1.0f / 60.0f;
    std::array<float, 3> m_quality{};
    int m_hurts = 0;
    std::array<bool, kRules> m_mistaken{};
    std::array<bool, kLessons> m_known{};
    std::array<float, kLessons> m_waited{};
    float m_spared = 0.0f; // seconds that the picture says so
    bool m_teaches = false;
    Clock m_clock;
    std::vector<Pop> m_pops;
    struct Sample { glm::vec2 p; float seconds; };
    std::vector<Sample> m_trace; // of the pointer
    Bot m_bot;

    // The wheel
    std::array<Gondola, kGondolas> m_gondolas;
    glm::vec3 m_hub{0.0f, kHubY, 0.0f};
    float m_angle = 0.0f, m_spin = 0.0f, m_tilt = 0.0f, m_tiltSpeed = 0.0f;
    float m_hop = 0.0f, m_hopSpeed = 0.0f, m_squash = 0.0f;
    std::array<float, 3> m_rings{};
    int m_finale = 0;
    float m_finaleAge = 0.0f;

    // Round 1
    std::vector<Faller> m_fallers;
    glm::vec3 m_eye{0.0f, 27.0f, 62.0f}, m_hand{0.0f}, m_wreck{0.0f}, m_wreckSpeed{0.0f};
    int m_nextDrop = 0, m_saved = 0, m_fumbles = 0, m_lastSaved = 0, m_treats = 0, m_buoys = 0, m_onPier = 0, m_lastShaky = 0, m_wreckIndex = 0;
    float m_grip = 0.0f, m_lastSlow = -10.0f, m_style = 0.0f;
    bool m_tired = false, m_spilled = false;
    float m_rainAge = 0.0f; // of the script: stands still in a lesson
    bool m_alone = false, m_bombSeen = false;
    int m_lastLost = 0;
    std::vector<Landing> m_landing;
    std::array<int, kPlaces> m_pierWho{};
    float m_dip = 0.0f, m_look = 26.0f, m_side = -1.0f, m_pace = 1.0f, m_reach = 4.0f, m_wreckFrom = 0.0f;

    // Round 2
    std::vector<Guest> m_guests;
    int m_wave = 0, m_aboard = 0, m_fallen = 0, m_lastColor = kAny;
    float m_waveAge = 0.0f, m_pause = 0.0f, m_joy = 0.0f, m_charge = 0.0f, m_fade = 0.0f, m_photo = 0.0f, m_dragAngle = 0.0f, m_lastBoard = -10.0f;

    // Round 3
    Seg m_seg = kBreak;
    float m_segAge = 0.0f;
    float m_energy = 0.0f, m_speed = 0.0f, m_way = 0.0f, m_gap = 0.0f;
    float m_pier = 0.0f; // where the pier is, ahead of the wheel
    glm::vec2 m_circleFrom{0.0f};
    float m_heading = 0.0f, m_turning = 0.0f;
    std::vector<Floating> m_things;
    int m_nextThing = 0, m_cleared = 0;
    float m_upright = 0.0f, m_braked = 0.0f, m_finish = 0.0f, m_from = 0.0f, m_hopWish = 0.0f;
    std::array<bool, 3> m_lit{};
    FerryBoat m_ferry;
    bool m_goodJump = false, m_fell = false;
    float m_gapPush = 0.0f, m_safe = 0.0f, m_drop = 0.0f, m_fromY = kRollY, m_hopPull = 69.0f, m_hopFar = 36.0f, m_windy = 1.0f, m_recover = 0.0f;
    bool m_brakes = false;
    int m_windStep = 0; // two lessons, then the gusts
    float m_windAge = 0.0f, m_windRight = 0.0f; // of the step; seconds that the right key is held
};

} // namespace

std::unique_ptr<Attraction> makeFerrisWheel() { return std::make_unique<FerrisWheel>(); }

} // namespace park
