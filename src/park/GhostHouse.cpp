#include "park/Attraction.h"
#include "park/Solid.h"

#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/matrix_transform.hpp>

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
using hud::Canvas;

constexpr float kPi = 3.14159265f;
constexpr float kDeck = 4.0f;    // top of the planks above the sea
constexpr float kWall = -5.0f;   // z of the front of the house
constexpr float kReach = 4.1f;   // a doll that is so close to the eye leaps
constexpr float kTouch = 2.9f;   // and here its hands have got the visitor
constexpr float kLeap = 0.42f;   // seconds between the two
constexpr float kDollRoom = 3.45f; // between the middles of two dolls
constexpr int kSpots = 11;       // where ghosts hide
constexpr int kParade = 9;
constexpr float kParadeGap = 0.6f;
constexpr std::array<int, kParade> kParadeSpots{1, 0, 5, 3, 6, 4, 2, 0, 2}; // where they come out, so that nobody can lie in wait
constexpr int kLanterns = 4;
constexpr float kRound2Cap = 75.0f;
constexpr float kLesson = 3.6f; // seconds of the player: so long a new rule is explained, and nothing can go wrong

const glm::vec3 kCream = srgb(0xFFF2D2), kInkColor = srgb(0x170D22), kTrim = srgb(0xFFA62B), kGlow = srgb(0xFFD65A);

float ease(float t) { return glm::smoothstep(0.0f, 1.0f, t); }
float approach(float value, float goal, float speed, float dt) { return goal + (value - goal) * std::exp(-speed * dt); }
glm::vec3 approach(const glm::vec3& value, const glm::vec3& goal, float speed, float dt) { return goal + (value - goal) * std::exp(-speed * dt); }
glm::mat4 moved(const glm::vec3& p) { return glm::translate(glm::mat4(1.0f), p); }
glm::mat4 turned(const glm::mat4& m, float angle, const glm::vec3& axis) { return glm::rotate(m, angle, axis); }
glm::mat4 sized(const glm::mat4& m, const glm::vec3& s) { return glm::scale(m, s); }
constexpr glm::vec3 kX{1.0f, 0.0f, 0.0f}, kY{0.0f, 1.0f, 0.0f}, kZ{0.0f, 0.0f, 1.0f};

template <typename MakeFn>
MeshPtr made(const MakeFn& make)
{
    return std::make_shared<const MeshData>(make());
}

// ---------------------------------------------------------------- models

using Ring = std::vector<glm::vec3>; // counter-clockwise from above

// A closed skin over rings that lie above each other.
MeshData loft(const std::vector<Ring>& rings, const std::vector<glm::vec3>& colors, float crease = 40.0f)
{
    MeshData mesh;
    const size_t n = rings.front().size();
    for (size_t r = 0; r + 1 < rings.size(); ++r) {
        const Ring &a = rings[r], &b = rings[r + 1];
        for (size_t i = 0; i < n; ++i) {
            const size_t k = (i + 1) % n;
            addPolygon(mesh, {a[i], a[k], b[k]}, colors[r % colors.size()]);
            addPolygon(mesh, {a[i], b[k], b[i]}, colors[r % colors.size()]);
        }
    }
    Ring bottom(rings.front().rbegin(), rings.front().rend());
    addPolygon(mesh, bottom, colors.front());
    addPolygon(mesh, rings.back(), colors.back());
    creaseNormals(mesh, crease);
    return mesh;
}

Ring roundRing(const glm::vec3& middle, float radius, int corners, float turn = 0.0f)
{
    Ring ring;
    for (int i = 0; i < corners; ++i) {
        const float a = turn + 2.0f * kPi * static_cast<float>(i) / static_cast<float>(corners);
        ring.push_back(middle + radius * glm::vec3(std::sin(a), 0.0f, std::cos(a)));
    }
    return ring;
}

Ring boxRing(const glm::vec3& middle, float hx, float hz, float slope = 0.0f)
{
    return {middle + glm::vec3(-hx, -slope * hx, hz), middle + glm::vec3(hx, slope * hx, hz), middle + glm::vec3(hx, slope * hx, -hz), middle + glm::vec3(-hx, -slope * hx, -hz)};
}

// The hat of a witch: rows of shingles that get steeper, with a tip that is bent over. at(t) gives the ring for 0..1.
template <typename RingFn>
void addShingles(MeshData& mesh, int rows, const RingFn& at, const glm::vec3& light, const glm::vec3& dark)
{
    for (int i = 0; i < rows; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(rows), b = static_cast<float>(i + 1) / static_cast<float>(rows);
        Ring low = at(a, 1.09f), high = at(b, 1.0f);
        for (glm::vec3& p : low)
            p.y -= 0.22f;
        mesh.append(loft({low, high}, {i % 2 ? dark : light}));
    }
}

MeshData witchRoof(float radius, float height, const glm::vec2& bend, int corners, const glm::vec3& light, const glm::vec3& dark)
{
    MeshData mesh;
    addShingles(mesh, 8, [&](float t, float grow) {
        const float r = radius * std::max(std::pow(1.0f - t, 1.45f), 0.03f) * grow;
        const float b = t * t * t;
        return roundRing({bend.x * b, height * t * (1.0f - 0.12f * b), bend.y * b}, r, corners, kPi / static_cast<float>(corners));
    }, light, dark);
    mesh.append(ellipsoid(glm::vec3(0.42f), 8, kTrim), place({bend.x, 0.89f * height, bend.y}));
    return mesh;
}

std::vector<glm::vec2> archOutline(float w, float h)
{
    std::vector<glm::vec2> outline{{-w, -h}, {w, -h}};
    for (int i = 0; i <= 8; ++i) {
        const float a = kPi * static_cast<float>(i) / 8.0f;
        outline.emplace_back(w * std::cos(a), h - w + w * std::sin(a));
    }
    return outline;
}

struct Window {
    glm::vec3 at; // on the wall
    float w, h, lean;
};
const std::array<Window, 6> kWindows{{{{-3.9f, 12.3f, kWall}, 1.45f, 2.1f, -7.0f}, {{3.9f, 12.3f, kWall}, 1.45f, 2.1f, 7.0f}, {{0.0f, 7.2f, kWall}, 2.35f, 3.2f, 0.0f},
                                      {{-10.2f, 15.2f, -5.3f}, 1.1f, 1.8f, 4.0f}, {{-10.2f, 8.4f, -5.0f}, 1.2f, 1.7f, -4.0f}, {{10.4f, 10.6f, -4.9f}, 1.15f, 1.8f, -5.0f}}};
glm::mat4 windowPose(const Window& w) { return place(w.at, {0.0f, 0.0f, w.lean}); }
constexpr glm::vec3 kClock{0.0f, 17.9f, -3.3f};
constexpr std::array<glm::vec3, 4> kStones{{{-15.4f, kDeck, 2.0f}, {-9.2f, kDeck, 6.6f}, {9.2f, kDeck, 6.2f}, {15.6f, kDeck, 1.4f}}};

MeshData deckModel()
{
    MeshData mesh;
    Rng rng(7);
    const std::array<glm::vec3, 4> woods{srgb(0x9C6A4E), srgb(0x84543F), srgb(0xAD7A58), srgb(0x8F6048)};
    for (int i = 0; i < 25; ++i) {
        const float z = -20.0f + 1.55f * static_cast<float>(i);
        const float half = std::sqrt(std::max(20.4f * 20.4f - (z + 1.0f) * (z + 1.0f), 9.0f)) + rng.range(-0.5f, 0.4f);
        mesh.append(bevelBox({half, 0.32f, 0.71f}, 0.09f, woods[rng.next() % 4]), place({rng.range(-0.3f, 0.3f), kDeck - 0.32f, z}, {0.0f, rng.range(-0.5f, 0.5f), rng.range(-0.25f, 0.25f)}));
    }
    const glm::vec3 pole = srgb(0x5A3B46);
    for (int i = 0; i < 12; ++i) { // stilts that have seen better days
        const float a = 2.0f * kPi * (static_cast<float>(i) + 0.5f) / 12.0f;
        const glm::vec3 top(17.6f * std::sin(a), kDeck - 0.5f, 17.6f * std::cos(a) - 1.0f);
        const glm::vec3 knee = top + glm::vec3(rng.range(-0.9f, 0.9f), -3.0f, rng.range(-0.9f, 0.9f));
        mesh.append(tube({top, knee, knee + glm::vec3(rng.range(-0.8f, 0.8f), -6.0f, rng.range(-0.8f, 0.8f))}, {0.62f, 0.7f, 0.85f}, 7, pole));
        const float b = a + 2.0f * kPi / 12.0f;
        mesh.append(tube({top + glm::vec3(0.0f, -0.3f, 0.0f), glm::vec3(17.8f * std::sin(b), 0.4f, 17.8f * std::cos(b) - 1.0f)}, {0.26f, 0.26f}, 5, pole));
    }
    const glm::vec3 iron = srgb(0x4B3F73);
    Ring rail;
    for (int i = 0; i < 27; ++i) { // a fence of spears, open to the front
        const float a = glm::radians(62.0f + 236.0f * static_cast<float>(i) / 26.0f);
        const glm::vec3 foot(19.5f * std::sin(a), kDeck, 19.5f * std::cos(a) - 1.0f);
        const float h = rng.range(2.6f, 3.3f) + (i % 5 == 0 ? 0.9f : 0.0f);
        const glm::vec3 tip = foot + glm::vec3(rng.range(-0.25f, 0.25f), h, rng.range(-0.25f, 0.25f));
        mesh.append(tube({foot, tip}, {0.17f, 0.17f}, 5, iron));
        mesh.append(lathe({{0.0f, -0.1f}, {0.36f, 0.05f}, {0.0f, 0.95f}}, 5, i % 5 == 0 ? kTrim : iron), place(tip));
        rail.push_back(foot + glm::vec3(0.0f, 1.9f + rng.range(-0.15f, 0.15f), 0.0f));
    }
    mesh.append(tube(rail, std::vector<float>(rail.size(), 0.13f), 5, iron));

    for (size_t i = 0; i < kStones.size(); ++i) { // gravestones on mounds
        const glm::mat4 m = place(kStones[i], {i % 2 ? -5.0f : 4.0f, i % 2 ? -8.0f : 8.0f, i % 2 ? 5.0f : -6.0f});
        const glm::vec3 stone = srgb(i % 2 ? 0x8E93B5 : 0x9DA0AE), carved = srgb(0x4A4C68);
        mesh.append(ellipsoid({2.5f, 0.8f, 1.5f}, 10, srgb(0x4E8C4A)), place(kStones[i]));
        if (i == 1) { // a cross
            mesh.append(bevelBox({0.55f, 2.0f, 0.42f}, 0.14f, stone), m * place({0.0f, 2.2f, 0.0f}));
            mesh.append(bevelBox({1.55f, 0.52f, 0.42f}, 0.14f, stone), m * place({0.0f, 2.9f, 0.0f}));
        } else {
            mesh.append(prism(archOutline(1.5f, 1.75f), 0.9f, stone), m * place({0.0f, 1.8f, 0.0f}));
            mesh.append(bevelBox({1.9f, 0.35f, 0.75f}, 0.1f, stone), m * place({0.0f, 0.5f, 0.0f}));
            mesh.append(bevelBox({0.16f, 0.62f, 0.1f}, 0.04f, carved), m * place({0.0f, 2.3f, 0.45f}));
            mesh.append(bevelBox({0.45f, 0.15f, 0.1f}, 0.04f, carved), m * place({0.0f, 2.5f, 0.45f}));
        }
    }
    const glm::vec3 bark = srgb(0x4C3350); // a dead tree that reaches for the visitors
    const glm::vec3 root(-17.0f, kDeck - 0.2f, -5.5f);
    const auto branch = [&](std::vector<glm::vec3> points, float thick) {
        std::vector<float> radii;
        for (size_t i = 0; i < points.size(); ++i) {
            points[i] += root;
            radii.push_back(thick * (1.0f - static_cast<float>(i) / static_cast<float>(points.size() - 1)));
        }
        mesh.append(tube(points, radii, 6, bark));
    };
    branch({{0.0f, 0.0f, 0.0f}, {0.5f, 3.0f, 0.3f}, {-0.6f, 6.0f, 0.5f}, {0.4f, 9.0f, 0.9f}, {-0.9f, 11.6f, 1.2f}, {0.1f, 13.6f, 1.4f}}, 0.95f);
    branch({{0.0f, 4.6f, 0.4f}, {-1.9f, 6.6f, 1.2f}, {-2.1f, 8.4f, 1.7f}, {-3.4f, 9.6f, 2.0f}}, 0.45f);
    branch({{-0.3f, 6.8f, 0.6f}, {1.9f, 8.6f, 2.0f}, {2.0f, 10.3f, 2.5f}, {3.4f, 11.2f, 3.0f}}, 0.4f);
    branch({{-2.0f, 7.4f, 1.4f}, {-1.0f, 8.8f, 2.6f}, {-1.4f, 10.2f, 3.0f}}, 0.25f);
    return mesh;
}

// Clapboards that hang a little over the ones below.
void addBoards(MeshData& mesh, const std::vector<Ring>& rings, const glm::vec3& light, const glm::vec3& dark)
{
    for (size_t i = 0; i + 1 < rings.size(); ++i) {
        Ring low = rings[i], high = rings[i + 1];
        glm::vec3 middle(0.0f);
        for (const glm::vec3& p : low)
            middle += p / static_cast<float>(low.size());
        for (glm::vec3& p : low)
            p = middle + 1.035f * (p - middle);
        mesh.append(loft({low, high}, {i % 2 ? dark : light}));
    }
}

const glm::vec3 kWallLight = srgb(0x8B63CF), kWallDark = srgb(0x7450B5), kRoofLight = srgb(0x2BA39B), kRoofDark = srgb(0x1C7F82);

MeshData houseModel()
{
    MeshData mesh;
    std::vector<Ring> rings; // wider at the top than at the bottom, and not one level line
    for (int i = 0; i <= 11; ++i) {
        const float t = static_cast<float>(i) / 11.0f;
        rings.push_back(boxRing({0.35f * std::sin(5.0f * t), kDeck - 0.2f + 11.8f * t, -10.0f}, 6.1f + 1.7f * t * t, 5.0f + 0.12f * t, 0.018f * std::sin(9.0f * t)));
    }
    addBoards(mesh, rings, kWallLight, kWallDark);
    const auto tower = [&](const glm::vec3& foot, float r, float height, float lean, const glm::vec3& light, const glm::vec3& dark) {
        std::vector<Ring> around;
        const int rows = static_cast<int>(height);
        for (int i = 0; i <= rows; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(rows);
            around.push_back(roundRing(foot + glm::vec3(lean * std::sin(kPi * t), height * t, 0.0f), r * (0.92f + 0.24f * t * t), 8, kPi / 8.0f));
        }
        addBoards(mesh, around, light, dark);
    };
    tower({-10.2f, kDeck - 0.2f, -8.4f}, 3.3f, 14.6f, -0.35f, srgb(0xE0567C), srgb(0xBF3F68));
    tower({10.4f, kDeck - 0.2f, -7.9f}, 3.1f, 10.4f, 0.4f, srgb(0x4F7FD8), srgb(0x3D67BC));

    // The gable with the clock
    mesh.append(prism({{-3.5f, 14.6f}, {3.5f, 14.6f}, {3.3f, 17.6f}, {0.2f, 22.0f}, {-3.3f, 17.6f}}, 4.4f, kWallLight), place({0.0f, 0.0f, -5.9f}));
    for (const float side : {-1.0f, 1.0f})
        mesh.append(bevelBox({0.42f, 3.4f, 2.7f}, 0.16f, kRoofLight), place({side * 2.0f, 19.7f, -5.8f}, {0.0f, 0.0f, side * 37.0f}));
    mesh.append(lathe({{2.35f, -0.3f}, {2.35f, 0.25f}, {1.95f, 0.45f}, {1.9f, 0.3f}, {0.0f, 0.3f}}, 24, kTrim), place(kClock) * alongZ());
    mesh.append(lathe({{1.92f, 0.0f}, {1.92f, 0.34f}, {0.0f, 0.34f}}, 24, kCream), place(kClock) * alongZ());
    for (int i = 0; i < 12; ++i) {
        const float a = glm::radians(30.0f * static_cast<float>(i));
        mesh.append(bevelBox({0.09f, i % 3 ? 0.14f : 0.28f, 0.05f}, 0.02f, kInkColor), place(kClock + glm::vec3(1.52f * std::sin(a), 1.52f * std::cos(a), 0.38f), {0.0f, 0.0f, -30.0f * static_cast<float>(i)}));
    }

    for (size_t i = 0; i < kWindows.size(); ++i) {
        const Window& w = kWindows[i];
        const glm::mat4 m = windowPose(w);
        const bool door = i == 2;
        mesh.append(prism(archOutline(w.w + (door ? 0.75f : 0.38f), w.h + (door ? 0.55f : 0.38f)), 0.8f, door ? srgb(0xE8364B) : kTrim), m * place({0.0f, door ? 0.2f : 0.0f, 0.0f}));
        if (door) { // it is the mouth of the house
            for (int k = 0; k < 6; ++k) {
                const float x = 0.72f * (static_cast<float>(k) - 2.5f);
                const float top = w.h - w.w + std::sqrt(std::max(w.w * w.w - x * x, 0.0f)) + 0.15f;
                mesh.append(prism({{-0.36f, 0.0f}, {0.0f, k % 2 ? -1.35f : -0.95f}, {0.36f, 0.0f}}, 0.35f, kCream), m * place({x, top, 0.62f}));
            }
        } else {
            mesh.append(bevelBox({w.w + 0.65f, 0.22f, 0.6f}, 0.08f, kCream), m * place({0.0f, -w.h - 0.25f, 0.35f}));
        }
    }
    for (const float side : {-1.0f, 1.0f}) // brows over the eyes
        mesh.append(bevelBox({2.2f, 0.42f, 0.95f}, 0.16f, kRoofLight), place({side * 3.75f, 15.05f, -4.6f}, {14.0f, 0.0f, side * 19.0f}));
    for (int i = 0; i < 3; ++i) // the steps are its tongue
        mesh.append(bevelBox({2.2f + 0.35f * static_cast<float>(i), 0.3f, 1.0f + 0.7f * static_cast<float>(i)}, 0.12f, i % 2 ? srgb(0xFF7C8E) : srgb(0xE8506A)),
                    place({0.0f, kDeck + 0.75f - 0.3f * static_cast<float>(i), kWall + 0.6f}));
    for (const float side : {-1.0f, 1.0f})
        mesh.append(bevelBox({0.32f, 5.9f, 0.32f}, 0.1f, kCream), place({side * 6.95f, 9.6f, kWall + 0.05f}, {0.0f, 0.0f, side * -7.5f}));

    addShingles(mesh, 9, [](float t, float grow) { // the main roof
        const float shrink = std::max(std::pow(1.0f - t, 1.35f), 0.035f);
        const float b = t * t * t;
        return boxRing({3.6f * b, 15.4f + 11.2f * t * (1.0f - 0.08f * b), -10.0f}, 9.0f * shrink * grow, 6.3f * shrink * grow, 0.03f * std::sin(8.0f * t));
    }, kRoofLight, kRoofDark);
    mesh.append(witchRoof(4.6f, 8.6f, {1.7f, 0.0f}, 8, kRoofLight, kRoofDark), place({10.4f, 14.0f, -7.9f}, {0.0f, 0.0f, -5.0f}));
    mesh.append(bevelBox({0.85f, 2.2f, 0.85f}, 0.14f, srgb(0xB65A48)), place({-5.6f, 19.2f, -12.0f}, {0.0f, 0.0f, 9.0f}));
    mesh.append(bevelBox({1.15f, 0.35f, 1.15f}, 0.12f, srgb(0x7E3A34)), place({-5.95f, 21.4f, -12.0f}, {0.0f, 0.0f, 9.0f}));
    return mesh;
}

MeshData panesModel(bool bars)
{
    MeshData mesh;
    for (size_t i = 0; i < kWindows.size(); ++i) {
        const Window& w = kWindows[i];
        const glm::mat4 m = windowPose(w);
        if (!bars) {
            mesh.append(prism(archOutline(w.w, w.h), 0.9f, glm::vec3(1.0f)), m);
        } else if (i != 2) {
            mesh.append(bevelBox({0.11f, w.h, 0.08f}, 0.03f, kTrim), m * place({0.0f, 0.0f, 0.5f}));
            mesh.append(bevelBox({w.w, 0.11f, 0.08f}, 0.03f, kTrim), m * place({0.0f, 0.15f, 0.5f}));
        }
    }
    return mesh;
}

// Hangs on its left edge, one unit wide and two high.
MeshData shutterModel()
{
    const glm::vec3 green = srgb(0x3F9E57), dark = srgb(0x2A7440);
    MeshData mesh = bevelBox({0.5f, 1.0f, 0.07f}, 0.03f, dark);
    for (int i = 0; i < 6; ++i)
        mesh.append(bevelBox({0.38f, 0.11f, 0.07f}, 0.03f, green), place({0.0f, -0.78f + 0.31f * static_cast<float>(i), 0.07f}, {18.0f, 0.0f, 0.0f}));
    MeshData hung;
    hung.append(mesh, place({0.5f, 0.0f, 0.0f}));
    return hung;
}

MeshData moonModel()
{
    std::vector<glm::vec2> outline;
    for (int i = 0; i <= 18; ++i) {
        const float a = glm::radians(52.0f + 256.0f * static_cast<float>(i) / 18.0f);
        outline.push_back(3.0f * glm::vec2(std::cos(a), std::sin(a)));
    }
    for (int i = 1; i < 14; ++i) {
        const float a = glm::radians(290.0f - 220.0f * static_cast<float>(i) / 14.0f);
        outline.push_back(glm::vec2(1.12f, 0.0f) + 2.45f * glm::vec2(std::cos(a), std::sin(a)));
    }
    MeshData mesh = prism(outline, 1.0f, kGlow);
    mesh.append(ellipsoid({0.22f, 0.32f, 0.62f}, 8, kInkColor), place({-1.95f, 0.7f, 0.0f})); // it sleeps with one eye open
    mesh.append(tube({{-1.6f, -0.9f, 0.52f}, {-1.95f, -1.1f, 0.55f}, {-2.3f, -0.85f, 0.52f}}, {0.09f, 0.11f, 0.09f}, 5, kInkColor));
    return mesh;
}

MeshData bulbsModel(int which)
{
    MeshData mesh;
    int i = 0;
    const auto bulb = [&](const glm::vec3& p) {
        if (i++ % 2 == which)
            mesh.append(ellipsoid(glm::vec3(0.36f), 6, i % 4 < 2 ? srgb(0xFFE07A) : srgb(0xFF8FD0)), place(p));
    };
    for (int k = 0; k <= 16; ++k) // eaves
        bulb({-8.8f + 1.1f * static_cast<float>(k), 15.0f - 0.7f * std::sin(kPi * static_cast<float>(k % 8) / 8.0f), -3.35f});
    for (int k = 0; k <= 12; ++k) { // around the mouth
        const float a = kPi * static_cast<float>(k) / 12.0f;
        bulb({2.75f * std::cos(a), 8.55f + 2.75f * std::sin(a), kWall + 0.65f});
    }
    for (int k = 0; k < 9; ++k)
        bulb({10.4f + 3.9f * std::sin(-1.4f + 0.35f * static_cast<float>(k)), 13.8f, -7.9f + 3.9f * std::cos(-1.4f + 0.35f * static_cast<float>(k))});
    for (int k = 0; k <= 26; ++k) {
        const float a = glm::radians(62.0f + 236.0f * static_cast<float>(k) / 26.0f);
        bulb({19.2f * std::sin(a), kDeck + 2.5f, 19.2f * std::cos(a) - 1.0f});
    }
    return mesh;
}

// The board at the entrance: a ghost that waves.
MeshData signModel()
{
    MeshData mesh = tube({{0.0f, 0.0f, 0.0f}, {0.25f, 3.0f, 0.0f}, {-0.1f, 6.4f, 0.0f}}, {0.32f, 0.27f, 0.22f}, 6, srgb(0x5A3B46));
    mesh.append(bevelBox({2.1f, 2.0f, 0.24f}, 0.12f, srgb(0x3B2A6B)), place({0.0f, 7.4f, 0.0f}, {0.0f, 0.0f, -6.0f}));
    mesh.append(bevelBox({2.35f, 0.24f, 0.32f}, 0.1f, kTrim), place({0.2f, 9.4f, 0.0f}, {0.0f, 0.0f, -6.0f}));
    mesh.append(bevelBox({2.35f, 0.24f, 0.32f}, 0.1f, kTrim), place({-0.2f, 5.4f, 0.0f}, {0.0f, 0.0f, -6.0f}));
    std::vector<glm::vec2> outline{{-1.0f, -1.3f}, {-0.5f, -0.9f}, {0.0f, -1.35f}, {0.5f, -0.9f}, {1.0f, -1.3f}, {0.95f, 0.1f}, {1.65f, 0.7f}, {1.4f, 1.0f}, {0.8f, 0.75f}, {0.5f, 1.3f}, {0.0f, 1.5f}, {-0.5f, 1.3f}, {-0.85f, 0.7f}, {-0.95f, 0.0f}};
    mesh.append(prism(outline, 0.3f, kCream), place({0.0f, 7.35f, 0.25f}, {0.0f, 0.0f, -6.0f}));
    for (const float x : {-0.33f, 0.33f})
        mesh.append(ellipsoid({0.17f, 0.26f, 0.1f}, 8, kInkColor), place({x, 7.95f, 0.42f}));
    mesh.append(ellipsoid({0.22f, 0.3f, 0.1f}, 8, kInkColor), place({0.0f, 7.25f, 0.42f}));
    return mesh;
}

MeshData batModel()
{
    const glm::vec3 skin = srgb(0x5B2F86), wing = srgb(0x3A1F5E);
    MeshData mesh = ellipsoid({0.42f, 0.5f, 0.42f}, 8, skin);
    for (const float s : {-1.0f, 1.0f}) {
        mesh.append(lathe({{0.2f, 0.0f}, {0.0f, 0.55f}}, 5, skin), place({s * 0.24f, 0.35f, 0.0f}, {0.0f, 0.0f, -14.0f * s}));
        mesh.append(ellipsoid(glm::vec3(0.1f), 6, kGlow), place({s * 0.16f, 0.1f, 0.38f}));
        std::vector<glm::vec2> outline{{0.25f, -0.2f}, {0.75f, -0.05f}, {1.05f, -0.5f}, {1.4f, -0.05f}, {1.8f, -0.45f}, {2.1f, 0.2f}, {1.35f, 0.75f}, {0.3f, 0.3f}};
        if (s < 0.0f) {
            for (glm::vec2& p : outline)
                p.x = -p.x;
            std::reverse(outline.begin(), outline.end());
        }
        mesh.append(prism(outline, 0.12f, wing));
    }
    return mesh;
}

// A sheet with somebody in it. The origin is the middle of the head, whose radius is 1. phase moves the hem.
MeshData ghostModel(float phase, bool face)
{
    constexpr int kAround = 28;
    constexpr std::array<glm::vec2, 12> kProfile{{{1.32f, -2.15f}, {1.24f, -1.75f}, {1.1f, -1.3f}, {1.0f, -0.85f}, {0.96f, -0.4f}, {1.0f, 0.0f}, {0.98f, 0.3f}, {0.88f, 0.55f},
                                                  {0.7f, 0.78f}, {0.45f, 0.93f}, {0.2f, 0.99f}, {0.05f, 1.0f}}};
    std::vector<Ring> rings;
    std::vector<glm::vec3> colors;
    for (size_t r = 0; r < kProfile.size(); ++r) {
        const float low = glm::clamp((-0.6f - kProfile[r].y) / 1.5f, 0.0f, 1.0f);
        Ring ring;
        for (int i = 0; i < kAround; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / kAround;
            const float wave = std::sin(6.0f * a + phase);
            const float radius = kProfile[r].x * (1.0f + 0.13f * low * wave);
            ring.emplace_back(radius * std::sin(a) + 0.14f * low * std::sin(phase), kProfile[r].y + 0.24f * low * std::cos(6.0f * a + phase), radius * std::cos(a));
        }
        rings.push_back(ring);
        colors.push_back(glm::mix(srgb(0xFFFFFF), srgb(0x9FD8F2), low));
    }
    MeshData mesh = loft(rings, colors, 60.0f);
    for (const float s : {-1.0f, 1.0f}) // stubby arms: boo!
        mesh.append(tube({{s * 0.8f, -0.55f, 0.25f}, {s * 1.3f, -0.4f, 0.75f}, {s * 1.45f, -0.05f + 0.1f * std::sin(phase), 1.0f}, {s * 1.45f, 0.18f + 0.1f * std::sin(phase), 1.05f}}, {0.34f, 0.3f, 0.25f, 0.0f}, 8, srgb(0xF4FBFF)));
    if (!face)
        return mesh;
    for (const float s : {-1.0f, 1.0f}) {
        mesh.append(ellipsoid({0.2f, 0.31f, 0.13f}, 10, kInkColor), place({s * 0.37f, 0.2f, 0.9f}, {-8.0f, s * 20.0f, 0.0f}));
        mesh.append(ellipsoid(glm::vec3(0.07f), 6, glm::vec3(1.0f)), place({s * 0.37f - 0.05f, 0.33f, 1.02f}));
    }
    mesh.append(ellipsoid({0.27f, 0.32f, 0.12f}, 10, srgb(0x5E1030)), place({0.0f, -0.42f, 0.93f}));
    mesh.append(ellipsoid({0.17f, 0.12f, 0.1f}, 8, srgb(0xFF5E7E)), place({0.0f, -0.58f, 0.98f}));
    return mesh;
}

// Porcelain, five units high, stands on y = 0.
MeshData dollModel(bool jester)
{
    const glm::vec3 cloth = jester ? srgb(0xE02338) : srgb(0x2F9FC4), second = jester ? srgb(0x2A1640) : srgb(0xFFF2D2), skin = srgb(0xFFF6EC);
    MeshData mesh;
    std::vector<Ring> rings;
    std::vector<glm::vec3> colors;
    constexpr std::array<glm::vec2, 8> kDress{{{1.55f, 0.0f}, {1.6f, 0.35f}, {1.35f, 0.5f}, {1.3f, 1.0f}, {1.05f, 1.15f}, {0.95f, 1.7f}, {0.55f, 2.3f}, {0.62f, 2.95f}}};
    for (size_t r = 0; r < kDress.size(); ++r) {
        Ring ring;
        for (int i = 0; i < 24; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / 24.0f;
            const float radius = kDress[r].x * (r < 6 ? 1.0f + 0.07f * (i % 2 ? 1.0f : -1.0f) : 1.0f);
            ring.emplace_back(radius * std::sin(a), kDress[r].y, radius * std::cos(a));
        }
        rings.push_back(ring);
        colors.push_back(r == 0 || r == 3 ? second : cloth);
    }
    mesh.append(loft(rings, colors, 30.0f));
    mesh.append(lathe({{0.4f, 2.8f}, {0.95f, 2.95f}, {0.4f, 3.1f}}, 14, second)); // collar
    mesh.append(ellipsoid({1.08f, 1.02f, 0.98f}, 16, skin), place({0.0f, 3.95f, 0.0f}));
    for (const float s : {-1.0f, 1.0f}) {
        mesh.append(tube({{s * 0.55f, 2.6f, 0.0f}, {s * 1.15f, 2.35f, 0.55f}, {s * 0.95f, 2.75f, 1.45f}}, {0.3f, 0.25f, 0.2f}, 8, cloth));
        mesh.append(ellipsoid(glm::vec3(0.27f), 8, skin), place({s * 0.93f, 2.85f, 1.6f}));
        mesh.append(ellipsoid({0.27f, 0.33f, 0.12f}, 10, kInkColor), place({s * 0.42f, 4.05f, 0.87f}, {0.0f, s * 22.0f, 0.0f}));
        mesh.append(ellipsoid(glm::vec3(0.1f), 6, jester ? kGlow : srgb(0xFF3348)), place({s * 0.42f, 4.05f, 0.97f}));
        mesh.append(ellipsoid({0.2f, 0.13f, 0.08f}, 8, srgb(0xFF8FA6)), place({s * 0.68f, 3.62f, 0.7f}, {0.0f, s * 38.0f, 0.0f}));
    }
    mesh.append(tube({{-0.42f, 3.5f, 0.86f}, {-0.2f, 3.34f, 0.93f}, {0.2f, 3.34f, 0.93f}, {0.42f, 3.5f, 0.86f}}, {0.06f, 0.09f, 0.09f, 0.06f}, 5, srgb(0xB01030)));
    if (jester) {
        for (const float s : {-1.0f, 1.0f}) {
            mesh.append(tube({{s * 0.2f, 4.5f, -0.1f}, {s * 0.95f, 5.4f, -0.1f}, {s * 1.75f, 5.35f, 0.0f}, {s * 2.05f, 4.75f, 0.1f}}, {0.85f, 0.62f, 0.34f, 0.12f}, 9, s < 0.0f ? cloth : second));
            mesh.append(ellipsoid(glm::vec3(0.27f), 8, kGlow), place({s * 2.08f, 4.6f, 0.1f}));
        }
    } else {
        const glm::vec3 hair = srgb(0xF2B33D);
        mesh.append(ellipsoid({1.18f, 0.85f, 1.08f}, 14, hair), place({0.0f, 4.45f, -0.25f}));
        for (const float s : {-1.0f, 1.0f})
            mesh.append(ellipsoid({0.42f, 0.95f, 0.42f}, 10, hair), place({s * 1.2f, 3.75f, -0.2f}, {0.0f, 0.0f, s * 10.0f}));
        mesh.append(ellipsoid({0.5f, 0.32f, 0.2f}, 8, srgb(0xFF4F9A)), place({-0.45f, 5.15f, 0.35f}, {0.0f, 0.0f, 24.0f}));
        mesh.append(ellipsoid({0.5f, 0.32f, 0.2f}, 8, srgb(0xFF4F9A)), place({0.45f, 5.15f, 0.35f}, {0.0f, 0.0f, -24.0f}));
        mesh.append(tube({{0.5f, 4.75f, 0.75f}, {0.28f, 4.45f, 0.92f}, {0.42f, 4.3f, 0.93f}, {0.2f, 3.95f, 0.99f}}, {0.035f, 0.05f, 0.05f, 0.02f}, 4, kInkColor)); // a crack
    }
    return mesh;
}

// The glass is a model of its own. Both face +Z and stand on y = 0, seven units high.
MeshData mirrorModel()
{
    const glm::vec3 gold = srgb(0xF2A93B), dark = srgb(0xB26F22);
    MeshData mesh = prism(archOutline(2.0f, 3.2f), 0.55f, gold);
    mesh.append(prism(archOutline(2.25f, 3.45f), 0.3f, dark), place({0.0f, 0.0f, -0.25f}));
    for (int i = 0; i < 9; ++i) {
        const float a = kPi * static_cast<float>(i) / 8.0f;
        mesh.append(ellipsoid(glm::vec3(i == 4 ? 0.62f : 0.32f), 7, i == 4 ? srgb(0xE8364B) : gold), place({2.1f * std::cos(a), 1.2f + 2.1f * std::sin(a), 0.1f}));
    }
    for (const float s : {-1.0f, 1.0f})
        mesh.append(tube({{s * 1.5f, -3.0f, 0.0f}, {s * 2.2f, -3.3f, 0.5f}, {s * 2.3f, -3.6f, 1.2f}}, {0.35f, 0.32f, 0.2f}, 6, dark));
    MeshData up;
    up.append(mesh, place({0.0f, 3.6f, 0.0f}));
    return up;
}

MeshData glassModel()
{
    MeshData mesh;
    mesh.append(prism(archOutline(1.65f, 2.85f), 0.2f, glm::vec3(1.0f)), place({0.0f, 3.6f, 0.27f}));
    for (const float x : {-0.55f, 0.25f})
        mesh.append(bevelBox({0.13f, 1.5f, 0.03f}, 0.01f, glm::vec3(2.2f)), place({x, 4.0f, 0.38f}, {0.0f, 0.0f, -28.0f}));
    return mesh;
}

MeshData lanternModel()
{
    const glm::vec3 iron = srgb(0x453A78);
    MeshData mesh = lathe({{0.62f, 0.0f}, {0.56f, 0.35f}, {0.28f, 0.6f}, {0.2f, 3.6f}, {0.5f, 3.8f}, {0.8f, 4.1f}, {0.0f, 4.1f}}, 8, iron);
    for (int i = 0; i < 4; ++i) {
        const float a = kPi * (0.25f + 0.5f * static_cast<float>(i));
        mesh.append(tube({{0.68f * std::sin(a), 4.0f, 0.68f * std::cos(a)}, {0.85f * std::sin(a), 5.6f, 0.85f * std::cos(a)}}, {0.09f, 0.09f}, 5, iron));
    }
    mesh.append(lathe({{1.15f, 5.5f}, {0.95f, 5.75f}, {0.35f, 6.4f}, {0.12f, 6.6f}, {0.26f, 6.85f}, {0.0f, 7.1f}}, 8, iron));
    return mesh;
}

MeshData pumpkinModel()
{
    const glm::vec3 orange = srgb(0xFF7A1A);
    MeshData mesh;
    for (int i = 0; i < 9; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / 9.0f;
        mesh.append(ellipsoid({0.72f, 1.15f, 0.72f}, 9, i % 2 ? orange : srgb(0xF0640F)), place({0.85f * std::sin(a), 1.1f, 0.85f * std::cos(a)}));
    }
    mesh.append(lathe({{0.75f, 1.8f}, {0.85f, 2.25f}, {0.55f, 2.25f}, {0.5f, 1.95f}, {0.0f, 1.95f}}, 9, srgb(0x5C8F2C)));
    for (const float s : {-1.0f, 1.0f})
        mesh.append(prism({{-0.3f, -0.2f}, {0.3f, -0.2f}, {0.0f, 0.32f}}, 0.35f, kGlow), place({s * 0.55f, 1.4f, 1.42f}, {0.0f, s * 18.0f, 0.0f}));
    mesh.append(prism({{-0.8f, 0.2f}, {-0.45f, -0.15f}, {-0.2f, 0.0f}, {0.0f, -0.25f}, {0.2f, 0.0f}, {0.45f, -0.15f}, {0.8f, 0.2f}, {0.0f, -0.55f}}, 0.35f, kGlow), place({0.0f, 0.85f, 1.45f}));
    return mesh;
}

MeshData hatModel()
{
    const glm::vec3 black = srgb(0x2C1B4A);
    MeshData mesh = lathe({{1.35f, 0.0f}, {1.4f, 0.12f}, {0.8f, 0.2f}, {0.72f, 0.7f}, {0.95f, 1.5f}, {0.95f, 1.6f}, {0.0f, 1.55f}}, 20, black);
    mesh.append(lathe({{0.8f, 0.18f}, {0.84f, 0.2f}, {0.79f, 0.55f}, {0.7f, 0.55f}}, 20, srgb(0xF5304A)));
    mesh.append(ellipsoid({0.2f, 0.2f, 0.12f}, 8, kGlow), place({0.35f, 0.38f, 0.76f}));
    return mesh;
}

MeshData bowTieModel()
{
    MeshData mesh = ellipsoid({0.17f, 0.17f, 0.17f}, 8, srgb(0xFFC52E));
    for (const float s : {-1.0f, 1.0f})
        mesh.append(bevelBox({0.3f, 0.25f, 0.1f}, 0.07f, srgb(0xF5304A)), place({s * 0.38f, 0.0f, 0.0f}, {0.0f, 0.0f, s * 14.0f}));
    return mesh;
}

// Points along +Z.
MeshData searchlightModel()
{
    const glm::vec3 metal = srgb(0x3D7CD0);
    MeshData mesh;
    mesh.append(lathe({{0.7f, -1.4f}, {1.2f, -1.1f}, {1.35f, 0.6f}, {1.6f, 1.0f}, {1.6f, 1.3f}, {1.3f, 1.3f}, {1.2f, 0.9f}, {0.0f, 0.9f}}, 16, metal), alongZ());
    mesh.append(lathe({{1.25f, 0.95f}, {1.1f, 1.15f}, {0.0f, 1.25f}}, 16, kGlow), alongZ());
    mesh.append(lathe({{1.3f, -3.2f}, {1.1f, -2.8f}, {0.35f, -2.4f}, {0.35f, -0.9f}}, 10, srgb(0x453A78)));
    return mesh;
}

MeshData dyed(MeshData mesh, const glm::vec3& tint)
{
    for (Vertex& v : mesh.vertices)
        v.color *= tint;
    return mesh;
}

MeshData eyeModel()
{
    MeshData mesh = ellipsoid({0.26f, 0.36f, 0.16f}, 12, kInkColor);
    mesh.append(ellipsoid({0.15f, 0.2f, 0.12f}, 10, srgb(0xFF4A2E)), place({0.0f, 0.0f, 0.1f}));
    mesh.append(ellipsoid(glm::vec3(0.06f), 6, kCream), place({-0.05f, 0.09f, 0.21f}));
    return mesh;
}

MeshData mouthModel()
{
    MeshData mesh = ellipsoid({0.5f, 0.3f, 0.14f}, 14, srgb(0x4C0A2A));
    for (int i = 0; i < 5; ++i)
        mesh.append(prism({{-0.09f, 0.0f}, {0.0f, -0.2f}, {0.09f, 0.0f}}, 0.08f, kCream), place({0.17f * static_cast<float>(i - 2), 0.23f - 0.02f * static_cast<float>((i - 2) * (i - 2)), 0.12f}));
    mesh.append(ellipsoid({0.24f, 0.12f, 0.1f}, 8, srgb(0xFF5E7E)), place({0.05f, -0.16f, 0.09f}));
    return mesh;
}

// The host in one piece, for where only his size and place change.
MeshData hostModel()
{
    MeshData mesh = dyed(ghostModel(0.6f, false), {0.72f, 0.55f, 1.0f});
    for (const float s : {-1.0f, 1.0f})
        mesh.append(eyeModel(), sized(turned(moved({s * 0.42f, 0.2f, 0.88f}), s * 0.32f, kY), glm::vec3(1.15f)));
    mesh.append(mouthModel(), moved({0.0f, -0.52f, 0.92f}));
    mesh.append(hatModel(), turned(moved({0.12f, 0.82f, 0.0f}), -0.2f, kZ));
    mesh.append(bowTieModel(), moved({0.0f, -1.12f, 1.12f}));
    return mesh;
}

struct Parts {
    MeshPtr deck = made(deckModel), house = made(houseModel), panes = made([] { return panesModel(false); }), bars = made([] { return panesModel(true); });
    MeshPtr leftRoof = made([] { return witchRoof(5.0f, 10.5f, {-2.2f, 0.0f}, 8, kRoofLight, kRoofDark); });
    MeshPtr shutter = made(shutterModel), moon = made(moonModel), sign = made(signModel), bat = made(batModel);
    std::array<MeshPtr, 2> bulbs{made([] { return bulbsModel(0); }), made([] { return bulbsModel(1); })};
    MeshPtr hand = made([] { MeshData m; m.append(bevelBox({0.1f, 0.5f, 0.05f}, 0.03f, kInkColor), place({0.0f, 0.42f, 0.0f})); m.append(prism({{-0.26f, 0.8f}, {0.26f, 0.8f}, {0.0f, 1.25f}}, 0.1f, kInkColor)); return m; });
    std::array<MeshPtr, 6> ghost{}, sheet{};
    MeshPtr doll = made([] { return dollModel(false); }), jester = made([] { return dollModel(true); });
    MeshPtr mirror = made(mirrorModel), glass = made(glassModel), lantern = made(lanternModel), pumpkin = made(pumpkinModel), hat = made(hatModel), tie = made(bowTieModel), lamp = made(searchlightModel);
    MeshPtr flame = made([] { return lathe({{0.0f, -0.5f}, {0.42f, -0.2f}, {0.46f, 0.1f}, {0.25f, 0.55f}, {0.0f, 1.1f}}, 9, glm::vec3(1.0f)); });
    MeshPtr eye = made(eyeModel), mouth = made(mouthModel), wholeHost = made(hostModel);
    MeshPtr ray = made([] { MeshData m; m.append(lathe({{1.0f, 0.0f}, {1.0f, 1.0f}}, 8, glm::vec3(1.0f)), alongZ()); return m; });

    Parts()
    {
        for (size_t i = 0; i < ghost.size(); ++i) {
            const float phase = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(ghost.size());
            ghost[i] = made([phase] { return ghostModel(phase, true); });
            sheet[i] = made([phase] { return ghostModel(phase, false); });
        }
    }
};
const Parts& parts()
{
    static const Parts all;
    return all;
}
const MeshPtr& waving(const std::array<MeshPtr, 6>& frames, float time) { return frames[static_cast<size_t>(std::fmod(std::abs(time) * 8.0f, 6.0f)) % 6]; }

// ---------------------------------------------------------------- the ride

enum class Kind { Peeker, Runner, Splitter, Small, Shy, Parade };
enum class Mood { Waiting, Rising, Out, Hiding, Flying, Lunging, Booing, Bursting, Gone };

struct Ghost {
    Kind kind = Kind::Peeker;
    Mood mood = Mood::Waiting;
    int spot = 0;
    float delay = 0.0f, t = 0.0f, burn = 0.0f, size = 1.5f, phase = 0.0f, span = 1.0f;
    glm::vec3 p{0.0f}, from{0.0f}, to{0.0f}; // local to the pad
    glm::vec3 color{1.0f};
    int flights = 0;
    float calm = 0.0f; // of its time outside: does not count, the player was still reading
    float grow = 1.0f; // small while it squeezes through a window
    float age = 0.0f;  // since it can be seen
    bool lit = false, slowed = false;
    bool dead() const { return mood == Mood::Booing || mood == Mood::Bursting || mood == Mood::Gone; }
    bool seen() const { return mood == Mood::Rising || mood == Mood::Out || mood == Mood::Flying || mood == Mood::Lunging; }
};

struct Doll {
    int route = 0;
    float d = 16.0f; // kReach and what is left of its way
    float crack = 0.0f, step = 0.0f, wait = 0.0f, gone = 0.0f, home = 0.0f;
    float leap = -1.0f; // seconds since it has jumped at the visitor
    bool jester = false, lit = false, alive = true;
};

struct Lantern {
    float angle, d;
    bool lit = false;
    float glow = 0.0f;
};

struct Mirror {
    glm::vec3 p{0.0f};
    float turn = 0.0f; // of its normal, 0 = +Z, towards +X
    float shown = 0.0f;
    bool broken = false; // only the frame is left
    bool gone = false;
    float seen = 0.0f; // the torch shows who is inside, 0..1
};

struct Swap {
    int a = 0, b = 1;
    glm::vec3 fromA{0.0f}, fromB{0.0f};
};

// What the player has to learn. The first mistake with each of them costs no heart, but on Hard.
enum class Rule { Peeker, Runner, Splitter, Shy, Doll, Jester, Mirror, Face, Rays };

enum class Act { Intro, Enter, Shuffle, Choose, Reveal, Face, Scare, Stagger, Rays, Blast, Dawn };

glm::vec3 spotInside(int i)
{
    if (i < 6)
        return kWindows[static_cast<size_t>(i)].at + glm::vec3(0.0f, 0.0f, -1.6f);
    if (i == 6)
        return kClock + glm::vec3(0.0f, 0.0f, -2.2f);
    return kStones[static_cast<size_t>(i - 7)] + glm::vec3(0.0f, 1.1f, -2.4f); // small, behind the stone
}
// Far enough out that the sheet hangs free of shutters, stones, steps and planks.
glm::vec3 spotOutside(int i, float size)
{
    if (i == 6)
        return kClock + glm::vec3(0.0f, 0.8f, 0.6f + 1.7f * size);
    if (i > 6)
        return kStones[static_cast<size_t>(i - 7)] + glm::vec3(0.0f, std::max(4.8f, 0.4f + 2.95f * size), -0.9f - 1.8f * size);
    glm::vec3 p = kWindows[static_cast<size_t>(i)].at + glm::vec3(0.0f, 0.5f, (i == 3 ? 1.9f : 1.0f) + 1.7f * size);
    p.y = std::max(p.y, kDeck + (i == 2 ? 1.4f : 0.4f) + 2.8f * size);
    return p;
}

const glm::vec3 kGhostWhite(0.95f, 1.0f, 1.0f), kGhostGold(1.0f, 0.78f, 0.22f), kGhostGreen(0.45f, 1.0f, 0.5f), kGhostPink(1.0f, 0.5f, 0.78f);
glm::vec3 partyColor(int i)
{
    constexpr std::array<glm::vec3, 5> kColors{{{1.0f, 0.42f, 0.4f}, {1.0f, 0.8f, 0.25f}, {0.45f, 1.0f, 0.55f}, {0.4f, 0.8f, 1.0f}, {0.9f, 0.5f, 1.0f}}};
    return kColors[static_cast<size_t>(i) % kColors.size()];
}
ImU32 paint(const glm::vec3& c, float alpha = 1.0f)
{
    const auto b = [](float x) { return static_cast<int>(255.0f * std::pow(glm::clamp(x, 0.0f, 1.0f), 0.4545f)); };
    return IM_COL32(b(c.x), b(c.y), b(c.z), static_cast<int>(255.0f * glm::clamp(alpha, 0.0f, 1.0f)));
}

constexpr glm::vec3 kEye2{0.0f, 8.7f, 15.0f};
constexpr glm::vec3 kPumpkin{0.0f, kDeck, 7.6f};
constexpr float kPumpkinFlame = 2.9f;
constexpr float kBeat = 0.55f; // seconds between two shakes of the torch
glm::vec3 around2(float angle, float d, float y = kDeck) { return {kEye2.x + d * std::sin(angle), y, kEye2.z - d * std::cos(angle)}; }

// The ways of the dolls, clear of stones, lamps and the pumpkin. The right half; the others are its mirror image.
const std::array<std::vector<glm::vec2>, 3> kWays{{{{14.6f, 6.0f}, {12.9f, 10.4f}, {8.6f, 12.8f}, {3.25f, 12.5f}},
                                                   {{7.2f, -0.6f}, {7.0f, 1.8f}, {4.3f, 6.0f}, {4.1f, 8.3f}, {2.35f, 11.64f}},
                                                   {{0.7f, 0.3f}, {1.2f, 3.6f}, {4.0f, 6.8f}, {4.1f, 8.3f}, {2.35f, 11.64f}}}};
constexpr int kRoutes = 6; // 0 from the far left, 1 from the house on the left, 2 and 3 from the door, 4, 5
const std::vector<glm::vec2>& wayOf(int route) { return kWays[static_cast<size_t>(route < 3 ? route : 5 - route)]; }
float routeLength(int route)
{
    const std::vector<glm::vec2>& way = wayOf(route);
    float sum = 0.0f;
    for (size_t i = 1; i < way.size(); ++i)
        sum += glm::distance(way[i - 1], way[i]);
    return sum;
}
// Where somebody stands who still has that far to go.
glm::vec3 routePlace(int route, float left)
{
    const std::vector<glm::vec2>& way = wayOf(route);
    glm::vec2 p = way.front();
    for (size_t i = way.size() - 1; i > 0; --i) {
        const float part = glm::distance(way[i], way[i - 1]);
        if (left <= part) {
            p = glm::mix(way[i], way[i - 1], std::max(left, 0.0f) / part);
            break;
        }
        left -= part;
    }
    return {route < 3 ? -p.x : p.x, kDeck, p.y};
}
float eyeAngle(const glm::vec3& p) { return std::atan2(p.x - kEye2.x, kEye2.z - p.z); }

constexpr glm::vec3 kEye3{0.0f, 12.5f, 23.4f};
constexpr glm::vec3 kStageMiddle{0.0f, 12.3f, 10.0f}; // of the host when he shows his face: before mirrors and stones
constexpr glm::vec3 kLamp{-16.0f, 7.4f, -2.2f};
constexpr std::array<glm::vec3, 3> kRayMirrors{{{-8.5f, kDeck + 0.25f, 2.2f}, {1.0f, kDeck + 0.25f, -0.4f}, {13.4f, kDeck + 0.25f, 7.0f}}};
constexpr float kMirrorMiddle = 3.6f;

float headingOf(const glm::vec3& d) { return std::atan2(d.x, d.z); }
float wrappedAngle(float a) { return a - 2.0f * kPi * std::floor((a + kPi) / (2.0f * kPi)); }

// Looks towards a point.
glm::mat4 ghostPose(const glm::vec3& p, float size, const glm::vec3& towards)
{
    const glm::vec3 d = towards - p;
    return sized(turned(turned(moved(p), headingOf(d), kY), glm::clamp(-0.6f * std::atan2(d.y, std::max(std::hypot(d.x, d.z), 0.1f)), -0.4f, 0.4f), kX), glm::vec3(size));
}

class GhostHouse final : public Attraction {
public:
    RideId id() const override { return RideId::GhostHouse; }
    const char* name() const override { return "GHOST HOUSE"; }
    const char* verb() const override { return "HUNT WITH A LIGHT"; }
    ImU32 color() const override { return hud::kViolet; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"LIGHTS OUT", "Light a ghost until it bursts   [MOUSE] hold: strong beam"},
                 {"DON'T BLINK", "Your light stops the dolls   [DRAG] carry fire to 4 lamps"},
                 {"THE HOST", "Remember in which mirror he hides   [MOUSE] smash it"}}};
    }

    void begin(Stage& stage, int round) override;
    void update(Stage& stage, const Input& input, float dt) override;
    bool over() const override { return m_over; }
    float quality() const override
    {
        float sum = 0.0f;
        for (int i = 0; i <= m_round; ++i)
            sum += glm::clamp(m_share[static_cast<size_t>(i)], 0.0f, 1.0f);
        return sum / static_cast<float>(m_round + 1);
    }
    void end(Stage&) override
    {
        m_ghosts.clear();
        m_dolls.clear();
        m_mirrors.clear();
        m_prank = -1.0f;
        m_playing = false;
        m_open.fill(0.3f);
    }
    Shot shot(const Stage& stage) const override;
    void addBuilding(World& world, const Stage& stage, float restored) const override;
    void addActors(World& world, const Stage& stage) const override;
    void drawHud(const Canvas& c, const Stage& stage) const override;
    bool hidesPointer() const override { return true; }
    Input autoplay(const Stage& stage, const PassView& view) override;

private:
    // Shared
    float focal() const { return 360.0f / std::tan(0.5f * m_fov); }
    // In the picture, canvas units: from the point to the pointer. Far away for what lies behind the eye.
    glm::vec2 spotGap(const Stage& stage, const Input& input, const glm::vec3& local) const;
    float spotDistance(const Stage& stage, const Input& input, const glm::vec3& local) const { return glm::length(spotGap(stage, input, local)); }
    // The pointer from the line between two points, for things that are taller than wide.
    float spotDistance(const Stage& stage, const Input& input, const glm::vec3& a, const glm::vec3& b) const
    {
        return park::distance(glm::vec3(spotGap(stage, input, a), 0.0f), glm::vec3(spotGap(stage, input, b), 0.0f), glm::vec3(0.0f));
    }
    glm::vec3 eye1() const { return {0.7f * std::sin(0.35f * m_age), 12.0f, 23.6f}; }
    void slow(Stage& stage, float scale, float seconds);
    void hint(const char* text, float seconds) // small, at the bottom; never beside a lesson
    {
        if (m_lessonFor > 0.0f)
            return;
        m_hint = text;
        m_hintFor = m_hintSpan = seconds;
    }
    // Big: what happens, and which key helps. Until it is gone nobody comes closer and no clock runs.
    void teach(const char* what, const char* how, ImU32 color = hud::kGold)
    {
        m_what = what;
        m_how = how;
        m_whatColor = color;
        m_lessonFor = kLesson;
        m_hintFor = 0.0f;
        m_actGrace = m_actReal + kLesson;
        m_low = m_round == 0 ? m_wave == 4 : m_round == 1 ? m_batLamp >= 0 : m_round == 2 && (m_act == Act::Face || (m_act == Act::Rays && m_active == 2)); // not over what it is about
    }
    bool safe() const { return m_lessonFor > 0.0f || m_breath > 0.0f; }
    bool harm(Stage& stage, const glm::vec3& where, Rule rule); // false if that one was free
    float spent() const { return std::max(m_actReal - m_actGrace, 0.0f); } // of the time for an act
    void thunder(Stage& stage, float strength = 1.0f);
    void burstAt(Stage& stage, const glm::vec3& local, const glm::vec3& color, float size);
    // Round 1
    void update1(Stage& stage, const Input& input, float dt);
    void spawnWave(Stage& stage, int wave);
    void addGhost(Kind kind, int spot, float delay);
    void popGhost(Stage& stage, size_t index);
    int freeSpot(Stage& stage, int not_, bool high) const;
    glm::vec3 paradePlace(float s, int k) const;
    // Round 2
    void update2(Stage& stage, const Input& input, float dt);
    void setDolls(Stage& stage);
    void addDoll(Stage& stage, int route, float d, float wait, bool jester);
    void lightLantern(Stage& stage, int index);
    glm::vec3 dollPlace(const Doll& d) const;
    float dollAngle(const Doll& d) const { return eyeAngle(dollPlace(d)); }
    bool dollFits(const Doll& d, const glm::vec3& place) const;
    glm::mat4 dollPose(const Doll& d) const;
    void updateBat(Stage& stage, const Input& input, float dt);
    glm::vec3 batPlace() const;
    void driveBack(Doll& d, float way) const;
    float batReach() const { return 26.0f + 0.62f * focal() / m_lanterns[static_cast<size_t>(std::max(m_batLamp, 0))].d; } // its body and the flame
    int freeRoute(Stage& stage) const;
    glm::vec3 dollChest(const Doll& d) const { return dollPlace(d) + glm::vec3(0.0f, 3.1f, 0.0f); }
    glm::vec3 lanternHead(const Lantern& l) const { return around2(l.angle, l.d, kDeck + 4.9f); }
    // Round 3
    void update3(Stage& stage, const Input& input, float dt);
    void go(Act act)
    {
        m_act = act;
        m_actTime = m_actReal = 0.0f;
        m_actGrace = std::max(m_lessonFor, 0.0f);
    }
    void setMirrors(int count);
    glm::vec3 slotPlace(int slot) const;
    void startSwap(Stage& stage);
    glm::mat4 hostPose(float swell) const;
    glm::vec3 facePoint(int which) const;
    void scare(Act next, Rule rule) { m_scareRule = rule; m_afterScare = next; m_scared = false; m_hintFor = 0.0f; go(Act::Scare); }
    void updatePrank(Stage& stage);
    glm::vec3 prankPlace() const;
    void startRays(Stage& stage);
    bool rayHits() const;
    float wishedTurn(int mirror) const; // of a mirror that passes the ray on
    glm::vec3 rayOut(int mirror) const;
    glm::vec3 rayEnd() const; // of the last one

    int m_round = 0;
    bool m_over = false, m_playing = false;
    std::array<float, 3> m_share{};
    float m_age = 0.0f, m_real = 1.0f / 60.0f, m_realAge = 0.0f;
    float m_slow = 1.0f, m_slowFor = 0.0f;
    float m_fov = 1.0f;
    float m_night = 0.0f, m_lightning = 0.0f;
    glm::vec2 m_pointer{640.0f, 360.0f};
    float m_radius = 100.0f;
    bool m_beam = false;
    const char* m_hint = "";
    float m_hintFor = 0.0f, m_hintSpan = 1.0f;
    const char *m_what = "", *m_how = "";
    ImU32 m_whatColor = hud::kGold;
    bool m_low = false;
    float m_lessonFor = 0.0f, m_breath = 0.0f; // m_breath: a rest after a hurt
    unsigned m_known = 0;                      // rules whose free mistake is gone
    std::array<float, kSpots> m_open{}; // of shutters and doors
    float m_clockSpin = 0.0f;

    std::vector<Ghost> m_ghosts;
    int m_wave = 0, m_popped = 0, m_total = 0;
    float m_good = 0.0f; // like m_popped, but a late one counts for less
    float m_waveTime = 0.0f, m_battery = 1.0f, m_empty = 0.0f;
    float m_paradeTime = -1.0f, m_finish = -1.0f;
    int m_chain = 0;

    std::vector<Doll> m_dolls;
    std::array<Lantern, kLanterns> m_lanterns{{{-1.0f, 10.4f}, {-0.285f, 14.0f}, {0.285f, 14.0f}, {1.0f, 10.4f}}};
    float m_yaw = 0.0f, m_flame = 1.0f, m_shakeUp = 0.0f, m_beat = 0.0f, m_nextFail = 0.0f;
    float m_ember = 1.0f; // of the pumpkin; without a full fire there is nothing to carry
    float m_catch = 0.0f; // of the lantern that is being lit
    bool m_carrying = false, m_failed = false;
    int m_lit = 0, m_hurts = 0;
    float m_goodBeat = 0.0f;
    int m_blown = 0;
    glm::vec2 m_lastPointer{0.0f};
    float m_carrySpeed = 0.0f;
    bool m_batTold = false, m_lookTold = false, m_dollBroken = false;
    int m_batLamp = -1; // the lamp that a bat defends
    float m_batTime = 0.0f;
    bool m_batHit = false;
    glm::vec2 m_batGap{1e4f};

    Act m_act = Act::Intro;
    float m_actTime = 0.0f, m_actReal = 0.0f;
    std::vector<Mirror> m_mirrors;
    int m_cycle = 0, m_hostMirror = 0, m_swapsLeft = 0, m_wrong = 0;
    std::vector<Swap> m_swaps; // two at once in the second game
    bool m_pressKept = false;  // a click just before the mirrors stand still
    float m_swapTime = 0.0f, m_swapSpan = 1.0f;
    glm::vec3 m_host{0.0f, 20.0f, -18.0f};
    float m_hostSize = 6.0f, m_hostSwell = 0.0f, m_hostPain = 0.0f;
    std::vector<int> m_order;
    size_t m_next = 0;
    float m_hold = 0.0f, m_wrongHold = 0.0f;
    int m_active = 0;       // mirror that is being turned
    float m_charge = 0.0f, m_veil = 0.0f; // a ghost that covers the glass, 0..1
    std::array<float, 3> m_sign{};
    int m_rayTries = 0, m_missed = 0;
    Act m_afterScare = Act::Reveal;
    Rule m_scareRule = Rule::Mirror;
    float m_actGrace = 0.0f;
    bool m_scared = false;
    float m_chooseSpan = 6.0f, m_faceSpan = 7.0f, m_faceHold = 0.3f, m_raySpan = 14.0f;
    int m_over3 = -1;       // the mirror under the pointer
    float m_prank = -1.0f;  // a ghost from a wrong mirror flies at the visitor, 0..
    glm::vec3 m_prankFrom{0.0f};
    bool m_prankHurts = false;

    // The good player
    glm::vec2 m_hand{640.0f, 420.0f};
    int m_aimKey = -1, m_seenKey = -1;
    float m_seenFor = 0.0f, m_pressWait = 0.0f;
    bool m_handHeld = false;
};

glm::vec2 GhostHouse::spotGap(const Stage& stage, const Input& input, const glm::vec3& local) const
{
    // Both rays meet a plane at the distance of the focal length, as in the picture.
    const Shot s = shot(stage);
    const glm::vec3 f = glm::normalize(s.target - s.eye);
    const glm::vec3 d = stage.at(local) - input.aim.origin;
    const float depth = glm::dot(d, f), along = glm::dot(input.aim.direction, f);
    if (depth < 0.5f || along < 0.05f)
        return glm::vec2(1e4f);
    const glm::vec3 gap = input.aim.direction / along - d / depth, right = glm::normalize(glm::cross(f, kY));
    return focal() * glm::vec2(glm::dot(gap, right), glm::dot(gap, glm::cross(right, f)));
}

// Hit stops would let the night go out, so instants are very slow motion here.
void GhostHouse::slow(Stage& stage, float scale, float seconds)
{
    if (m_slowFor > seconds && m_slow < scale)
        return;
    stage.fx.slowMotion(scale, seconds);
    m_slow = scale;
    m_slowFor = seconds;
}

void GhostHouse::thunder(Stage& stage, float strength)
{
    m_lightning = strength;
    stage.fx.sound(Sound::Thunder, 0.8f * strength);
    stage.fx.shake(0.25f * strength);
}

void GhostHouse::burstAt(Stage& stage, const glm::vec3& local, const glm::vec3& color, float size)
{
    if (m_round == 1) // close to the eye the pieces would hide everything
        size *= glm::clamp(glm::distance(local, kEye2) / 12.0f, 0.3f, 1.0f);
    const glm::vec3 p = stage.at(local);
    stage.fx.shatter(p, 0.9f * size, static_cast<int>(16.0f + 9.0f * size), color, m_round == 1 ? 0.5f * size : 0.8f + 0.15f * size);
    stage.fx.sparks(p, stage.along({0.0f, 0.6f, 1.0f}), 14);
    stage.fx.explosion(p, 0.35f * size);
}

bool GhostHouse::harm(Stage& stage, const glm::vec3& where, Rule rule)
{
    constexpr std::array<const char*, 9> kHow{"Light each ghost quickly   hold [MOUSE]: strong beam", "Hold [MOUSE] on the gold ones: then they cannot run", "Hold [MOUSE] on both halves, one after the other",
                                              "Look away from pink ones, then hold [MOUSE] on them", "Keep your light on the blue doll until it breaks", "Turn your light AWAY from the red doll",
                                              "Follow his mirror with your eyes   [MOUSE] click it", "Hold your light on the gold number, then the next", "Hold [A] or [D] until the light is in the red ring"};
    const size_t i = static_cast<size_t>(rule);
    const bool free = stage.difficulty < Difficulty::Hard && !(m_known >> i & 1u);
    m_known |= 1u << i;
    m_breath = stage.pick(2.5f, 2.0f, 1.5f);
    if (free) {
        stage.fx.flash({0.5f, 0.9f, 0.9f}, 0.2f);
        teach("THIS ONE WAS FREE!", kHow[i], hud::kTeal);
        return false;
    }
    stage.fx.hurt(where);
    ++m_hurts;
    hint(kHow[i], 3.5f);
    return true;
}

void GhostHouse::begin(Stage& stage, int round)
{
    if (round == 0) {
        m_share.fill(0.0f);
        m_known = 0;
    }
    m_lessonFor = m_breath = m_actGrace = m_actReal = 0.0f;
    m_round = round;
    m_share[static_cast<size_t>(round)] = 0.0f;
    m_over = false;
    m_playing = true;
    m_age = m_realAge = 0.0f;
    m_slow = 1.0f;
    m_slowFor = m_lightning = m_night = 0.0f;
    m_hintFor = 0.0f;
    m_beam = false;
    m_ghosts.clear();
    m_dolls.clear();
    m_mirrors.clear();
    m_open.fill(0.0f);
    m_clockSpin = 0.0f;
    m_hurts = 0;
    m_aimKey = m_seenKey = -1;
    m_seenFor = m_pressWait = 0.0f;
    m_handHeld = false;
    m_finish = m_paradeTime = -1.0f;
    m_chain = 0;
    m_radius = 100.0f;
    m_fov = round == 1 ? 1.05f : 1.0f;
    if (round == 0) {
        m_wave = -1;
        m_popped = m_total = 0;
        m_good = 0.0f;
        m_battery = 1.0f;
        m_empty = 0.0f;
        m_waveTime = 0.0f;
    } else if (round == 1) {
        for (Lantern& l : m_lanterns) {
            l.lit = false;
            l.glow = 0.0f;
        }
        m_lit = 0;
        m_yaw = 0.0f;
        m_carrying = m_failed = false;
        m_flame = 1.0f;
        m_ember = 0.0f;
        m_catch = 0.0f;
        m_nextFail = 0.0f;
        m_blown = 0;
        m_carrySpeed = 0.0f;
        m_batTold = m_lookTold = m_dollBroken = false;
        m_batLamp = -1;
        setDolls(stage);
        teach("DOLLS WALK IN THE DARK!", "Keep your light on the doll until it breaks");
    } else {
        m_cycle = 0;
        m_wrong = 0;
        m_rayTries = m_missed = 0;
        m_pressKept = false;
        m_order.clear();
        m_next = 0;
        m_prank = -1.0f;
        m_over3 = -1;
        m_hostPain = m_hostSwell = 0.0f;
        m_host = {0.0f, 36.0f, 4.0f};
        m_hostSize = 3.2f;
        setMirrors(3);
        go(Act::Intro);
    }
}

void GhostHouse::update(Stage& stage, const Input& input, float dt)
{
    m_real = std::min(dt / m_slow, 0.1f);
    m_age += dt;
    m_realAge += m_real;
    m_pointer = input.pointer;
    m_hintFor -= m_real;
    m_lessonFor -= m_real;
    m_breath -= m_real;
    m_lightning = std::max(m_lightning - 1.9f * m_real, 0.0f);
    m_hostPain = std::max(m_hostPain - 1.4f * dt, 0.0f);

    if (m_round == 0)
        update1(stage, input, dt);
    else if (m_round == 1)
        update2(stage, input, dt);
    else
        update3(stage, input, dt);

    const float flicker = m_lightning > 0.0f ? m_lightning * (0.65f + 0.35f * std::sin(55.0f * m_lightning)) : 0.0f;
    stage.fx.dark(m_night * (1.0f - 0.85f * flicker), input.pointer, m_radius);

    // The same easing as in the mode, so that m_real is what the player lives through.
    m_slowFor -= m_real;
    if (m_slowFor <= 0.0f)
        m_slow = std::min(m_slow + 3.5f * m_real, 1.0f);
}

Shot GhostHouse::shot(const Stage& stage) const
{
    Shot s;
    s.fov = m_fov;
    if (m_round == 0) {
        const float push = m_finish >= 0.0f ? ease(m_finish / 1.2f) : 0.0f;
        s.eye = stage.at(eye1() + push * glm::vec3(0.0f, 1.5f, -3.0f));
        s.target = stage.at({0.0f, 12.2f + 3.0f * push, -5.0f});
        s.roll = 0.02f * std::sin(0.5f * m_age);
    } else if (m_round == 1) {
        s.eye = stage.at(kEye2);
        s.target = stage.at(kEye2 + 20.0f * glm::vec3(std::sin(m_yaw), -0.13f, -std::cos(m_yaw)));
        s.follow = 14.0f;
    } else if (m_act == Act::Rays) {
        s.eye = stage.at({0.0f, 22.0f, 22.5f});
        s.target = stage.at({0.0f, 10.4f, -2.0f});
        s.follow = 3.5f;
    } else if (m_act == Act::Blast || m_act == Act::Dawn) {
        const float back = m_act == Act::Dawn ? ease(m_actTime / 2.0f) : 0.0f;
        s.eye = stage.at({-5.0f + 5.0f * back, 11.0f + 5.0f * back, 21.0f + 2.0f * back});
        s.target = stage.at({0.0f, 13.5f + 1.0f * back, -4.0f});
        s.follow = 5.0f;
    } else {
        const float in = m_act == Act::Face ? 1.0f : 0.0f;
        s.eye = stage.at(kEye3);
        s.target = stage.at({0.35f * m_host.x * in, 11.3f + 1.9f * in, -5.0f});
        s.roll = 0.05f * in * std::sin(1.6f * m_actReal);
        s.follow = 5.0f;
    }
    return s;
}

// ---------------------------------------------------------------- round 1: LIGHTS OUT

void GhostHouse::addGhost(Kind kind, int spot, float delay)
{
    Ghost g;
    g.kind = kind;
    g.spot = spot;
    g.delay = delay;
    g.phase = 1.7f * static_cast<float>(m_ghosts.size());
    g.p = spotInside(spot);
    g.grow = 0.0f;
    switch (kind) {
    case Kind::Peeker: g.color = kGhostWhite; break;
    case Kind::Runner: g.color = kGhostGold; g.size = 1.35f; break;
    case Kind::Splitter: g.color = kGhostGreen; g.size = 2.1f; break;
    case Kind::Small: g.color = kGhostGreen; g.size = 1.1f; break;
    case Kind::Shy: g.color = kGhostPink; g.size = 1.45f; break;
    case Kind::Parade: g.size = 1.3f; break;
    }
    ++m_total;
    m_ghosts.push_back(g);
}

int GhostHouse::freeSpot(Stage& stage, int not_, bool high) const
{
    const int first = high ? 0 : 7, count = high ? 7 : 4;
    const int start = static_cast<int>(stage.rng.uniform() * static_cast<float>(count));
    for (int k = 0; k < 11; ++k) { // if these are full, the others
        const int spot = k < count ? first + (start + k) % count : (first + k) % 11;
        const bool taken = std::any_of(m_ghosts.begin(), m_ghosts.end(), [&](const Ghost& g) {
            return !g.dead() && glm::distance(spotOutside(g.spot, g.size), spotOutside(spot, 1.5f)) < std::max(5.6f, 3.2f + 1.6f * g.size); });
        if (!taken && spot != not_)
            return spot;
    }
    return first;
}

void GhostHouse::spawnWave(Stage& stage, int wave)
{
    m_wave = wave;
    m_waveTime = 0.0f;
    m_ghosts.erase(std::remove_if(m_ghosts.begin(), m_ghosts.end(), [](const Ghost& g) { return g.mood == Mood::Gone; }), m_ghosts.end());
    const float haste = stage.pick(1.25f, 0.95f, 0.75f, 0.45f);
    const auto add = [&](Kind kind, bool high, float delay) { addGhost(kind, freeSpot(stage, -1, high), delay * haste); };
    switch (wave) {
    case 0:
        teach("LIGHT THE GHOSTS!", "Move the mouse: keep your light on a ghost until it bursts");
        add(Kind::Peeker, true, 0.3f);
        add(Kind::Peeker, false, 3.6f);
        add(Kind::Peeker, true, 5.2f);
        break;
    case 1:
        teach("GOLD GHOSTS RUN AWAY!", "Hold [MOUSE] on them: the strong beam pins them down");
        add(Kind::Runner, true, 0.4f);
        add(Kind::Runner, true, 3.8f);
        add(Kind::Peeker, false, 5.4f);
        break;
    case 2:
        teach("GREEN GHOSTS SPLIT IN TWO!", "Then hold [MOUSE] on both halves", hud::kGreen);
        add(Kind::Splitter, true, 0.4f);
        add(Kind::Splitter, true, 5.6f);
        break;
    case 3:
        teach("PINK GHOSTS HIDE FROM LIGHT!", "Look away until one is out, then hold [MOUSE] on it", hud::kPink);
        add(Kind::Shy, false, 0.3f);
        add(Kind::Runner, true, 4.2f);
        add(Kind::Shy, false, 5.6f);
        break;
    default:
        teach("MIDNIGHT PARADE!", "Light all of them. They cannot hurt you");
        m_paradeTime = 0.0f;
        m_battery = 1.0f;
        for (int i = 0; i < kParade; ++i) {
            addGhost(Kind::Parade, kParadeSpots[static_cast<size_t>(i)], 0.0f);
            m_ghosts.back().color = partyColor(i);
            m_ghosts.back().mood = Mood::Flying;
            m_ghosts.back().p = paradePlace(-1.0f, i);
            m_ghosts.back().grow = 0.0f;
            m_ghosts.back().t = -kParadeGap * static_cast<float>(i);
        }
        stage.fx.word("DONG!", stage.at(kClock + glm::vec3(0.0f, 1.0f, 2.0f)), hud::kGold, 1.1f);
        break;
    }
    // Once the lesson is read, some more come nearly together: the light has to choose.
    constexpr std::array<int, 5> kMore{2, 3, 5, 5, 0};
    const int more = kMore[static_cast<size_t>(wave)] * stage.pick(0, 1, 2) / 2;
    for (int i = 0; i < more; ++i)
        addGhost(Kind::Peeker, freeSpot(stage, -1, i % 2 == 0), kLesson + 0.3f * static_cast<float>(i));
    if (wave > 0)
        thunder(stage);
}

// Out of the windows and into a figure of eight, in turns to the right and to the left; s in seconds. Four lanes, one behind
// the other, and the gap between two ghosts keep them from running into each other.
glm::vec3 GhostHouse::paradePlace(float s, int k) const
{
    const int spot = kParadeSpots[static_cast<size_t>(k)];
    if (s <= 0.0f)
        return spotInside(spot);
    constexpr std::array<float, 4> kLanes{9.9f, 3.2f, 6.8f, -0.4f};
    const glm::vec3 dance((k % 2 ? -11.6f : 11.6f) * std::sin(1.05f * s), (k % 4 ? 15.6f : 14.4f) - 3.6f * std::sin(2.1f * s), kLanes[static_cast<size_t>(k % 4)]);
    return glm::mix(spotInside(spot), glm::mix(spotOutside(spot, 1.3f), dance, ease((s - 0.3f) / 1.5f)), ease(s / 0.5f));
}

void GhostHouse::popGhost(Stage& stage, size_t index)
{
    Ghost& g = m_ghosts[index];
    const bool late = g.mood == Mood::Lunging;
    g.mood = Mood::Bursting;
    g.t = 0.0f;
    ++m_popped;
    m_good += g.kind == Kind::Parade ? 1.0f : (late ? 0.7f : 1.0f) - 0.6f * glm::clamp((g.age - 0.8f) / 2.0f, 0.0f, 1.0f);
    const glm::vec3 where = stage.at(g.p);
    burstAt(stage, g.p, g.color, g.size);
    stage.fx.shake(g.kind == Kind::Parade ? 0.12f : 0.22f);
    stage.fx.soundAt(Sound::MonsterDown, where, 0.6f);
    stage.fx.soundAt(Sound::WeakHit, where, 0.5f);
    m_battery = std::min(m_battery + 0.12f, 1.0f);
    const bool close = g.mood == Mood::Bursting && g.slowed;
    switch (g.kind) {
    case Kind::Splitter: {
        stage.fx.score(150, where);
        stage.fx.word("SPLIT!", where, hud::kGreen, 0.9f);
        stage.fx.flash({0.5f, 1.0f, 0.6f}, 0.18f);
        slow(stage, 0.3f, 0.7f);
        const glm::vec3 p = g.p;
        for (const float side : {-1.0f, 1.0f}) {
            addGhost(Kind::Small, m_ghosts[index].spot, 0.0f);
            Ghost& half = m_ghosts.back();
            half.mood = Mood::Flying;
            half.grow = 0.35f;
            half.p = half.from = p + glm::vec3(0.6f * side, 0.0f, 0.0f);
            half.to = glm::vec3(glm::clamp(p.x + side * 7.0f, -12.0f, 12.0f), glm::clamp(p.y + 1.0f + side, 9.0f, 17.5f), std::max(p.z, 0.0f) + 2.0f);
            half.span = 0.8f;
            half.flights = 9; // from here they only attack
        }
        break;
    }
    case Kind::Parade:
        stage.fx.score(60, where);
        slow(stage, 0.45f, 0.05f);
        break;
    default:
        stage.fx.score(close ? 200 : 100, where);
        if (close)
            stage.fx.word("JUST IN TIME!", where, hud::kGold, 0.75f);
        else if (m_popped % 3 == 1)
            stage.fx.word("POOF!", where, hud::kViolet, 0.75f);
        slow(stage, 0.12f, 0.06f);
    }
}

void GhostHouse::update1(Stage& stage, const Input& input, float dt)
{
    m_night = approach(m_night, m_finish >= 0.0f ? 0.25f : 1.0f, 3.0f, m_real);
    // The torch
    m_empty -= m_real;
    m_beam = input.held && m_battery > 0.0f && m_empty <= 0.0f && m_finish < 0.0f;
    if (m_paradeTime < 0.0f)
        m_battery = glm::clamp(m_battery + (m_beam ? -stage.pick(0.2f, 0.3f, 0.36f, 0.42f) : stage.pick(0.35f, 0.24f, 0.18f, 0.16f)) * m_real, 0.0f, 1.0f);
    if (m_battery <= 0.0f && m_empty <= 0.0f) {
        m_empty = stage.pick(0.8f, 1.15f, 1.4f, 1.6f);
        stage.fx.miss();
        hint("The beam is empty! Let go of [MOUSE] for a moment", 3.2f);
    }
    const float wished = m_empty > 0.0f ? 58.0f + 14.0f * std::sin(40.0f * m_realAge) : m_beam ? 74.0f : 112.0f;
    m_radius = approach(m_radius, wished, 16.0f, m_real);
    if (m_finish >= 0.0f)
        m_radius = approach(m_radius, 0.0f, 6.0f, m_real);

    m_fov = approach(m_fov, m_paradeTime >= 0.0f && m_finish < 0.0f ? 1.13f : 1.0f, 2.5f, m_real); // room for the parade
    m_waveTime += dt;
    const bool cleared = std::all_of(m_ghosts.begin(), m_ghosts.end(), [](const Ghost& g) { return g.dead(); });
    if (m_wave < 0 ? m_waveTime > 0.5f : m_wave < 4 && cleared && m_waveTime > 1.0f && m_lessonFor <= 0.0f) {
        spawnWave(stage, m_wave + 1);
    } else if (m_wave < 4 && m_realAge > 56.0f) { // it takes too long: straight to the end
        m_ghosts.clear();
        spawnWave(stage, 4);
    }

    const auto coming = [&] { return static_cast<int>(std::count_if(m_ghosts.begin(), m_ghosts.end(), [](const Ghost& g) { return g.mood == Mood::Lunging; })); };
    // One after the other: whoever is farther away waits, nobody flies through somebody else.
    const auto inTheWay = [&](const Ghost& g, const glm::vec3& was) {
        const float left = glm::distance(g.p, eye1());
        return std::any_of(m_ghosts.begin(), m_ghosts.end(), [&](const Ghost& o) {
            const float gap = glm::distance(o.p, g.p);
            return &o != &g && o.seen() && (o.mood == Mood::Rising || glm::distance(o.p, eye1()) < left) && gap < 1.75f * (o.size + g.size) && gap < glm::distance(o.p, was); });
    };
    for (size_t i = 0; i < m_ghosts.size(); ++i) {
        Ghost& g = m_ghosts[i];
        // Any part of the body will do, from the face to the hem.
        const float away = spotDistance(stage, input, g.p, g.p - glm::vec3(0.0f, 1.2f * g.size, 0.0f));
        g.t += dt;
        if (g.seen())
            g.age += dt;
        if (g.kind == Kind::Parade && g.mood == Mood::Flying)
            g.grow = g.t > 0.0f ? std::max(ease(1.6f * g.t), 0.12f) : 0.0f;
        else if (g.mood == Mood::Flying)
            g.grow = std::min(g.grow + 3.0f * dt, 1.0f);
        g.lit = g.seen() && g.grow > 0.35f && m_finish < 0.0f && away < m_radius + 10.0f;
        if (g.lit) {
            const float health = g.kind == Kind::Splitter ? 1.5f : g.kind == Kind::Parade ? stage.pick(0.35f, 0.4f, 0.5f, 0.6f) : g.kind == Kind::Small ? 0.6f : 1.0f;
            g.burn += m_real / health * (m_beam ? 1.0f / stage.pick(0.32f, 0.44f, 0.5f, 0.54f) : 1.0f / stage.pick(0.8f, 1.2f, 1.4f, 1.5f));
            if (stage.rng.uniform() < 12.0f * m_real)
                stage.fx.sparks(stage.at(g.p + glm::vec3(0.0f, 0.0f, g.size)), stage.along(kY), 2);
            if (g.burn >= 1.0f) {
                popGhost(stage, i);
                continue;
            }
        } else if (g.mood != Mood::Lunging) {
            g.burn = std::max(g.burn - 0.25f * dt, 0.0f);
        }
        switch (g.mood) {
        case Mood::Waiting:
            if (g.t < g.delay)
                break;
            if (g.kind == Kind::Shy && spotDistance(stage, input, spotOutside(g.spot, g.size)) < 200.0f && g.t < g.delay + 5.0f)
                break; // only when nobody looks
            if (std::any_of(m_ghosts.begin(), m_ghosts.end(), [&](const Ghost& o) {
                    const glm::vec3 p = o.mood == Mood::Rising ? spotOutside(o.spot, o.size) : o.mood == Mood::Flying && o.kind != Kind::Parade ? o.to : o.p;
                    return (o.seen() || o.mood == Mood::Bursting) && glm::distance(p, spotOutside(g.spot, g.size)) < 1.85f * (o.size + g.size); }))
                break; // no room yet
            g.mood = Mood::Rising;
            g.t = 0.0f;
            stage.fx.soundAt(Sound::FishLeap, stage.at(g.p), 0.5f);
            break;
        case Mood::Rising: {
            const float s = std::min(g.t / 0.5f, 1.0f);
            g.grow = std::max(ease(1.15f * s), 0.12f);
            g.p = glm::mix(spotInside(g.spot), spotOutside(g.spot, g.size), hud::easeOutBack(s));
            if (s >= 1.0f) {
                g.mood = Mood::Out;
                g.t = g.calm = 0.0f;
            }
            break;
        }
        case Mood::Out: {
            g.p = spotOutside(g.spot, g.size) + glm::vec3(0.35f * std::sin(2.1f * g.t), 0.3f * std::sin(3.0f * g.t), 0.0f);
            if (g.kind == Kind::Runner && g.lit && !m_beam && g.burn > 0.28f + 0.22f * static_cast<float>(g.flights) && g.flights < 2) {
                const int next = freeSpot(stage, g.spot, stage.rng.uniform() < 0.7f);
                ++g.flights;
                g.spot = next;
                g.from = g.p;
                g.to = spotOutside(next, g.size);
                g.span = glm::clamp(glm::distance(g.from, g.to) / 12.0f, 0.7f, 1.5f);
                g.mood = Mood::Flying;
                g.t = 0.0f;
                stage.fx.puff(stage.at(g.p), stage.along({0.0f, 1.0f, 0.0f}), 0.8f);
                stage.fx.soundAt(Sound::FishLeap, stage.at(g.p), 0.6f);
                break;
            }
            if (g.kind == Kind::Shy && !m_beam && away < stage.pick(115.0f, 140.0f, 155.0f, 165.0f) && g.flights < 2 && g.t > 0.4f) { // after that it has had enough of hiding
                ++g.flights;
                g.mood = Mood::Hiding;
                g.t = 0.0f;
                break;
            }
            const float patience = (g.kind == Kind::Splitter ? 3.4f : g.kind == Kind::Shy ? 3.6f : 2.4f) * stage.pick(2.2f, 0.54f, 0.5f, 0.47f);
            if (safe())
                g.calm += dt;
            if (g.t - g.calm > patience && !(g.lit && m_beam) && coming() < stage.pick(1, 4, 4, 5)) {
                g.mood = Mood::Lunging;
                g.from = g.p;
                g.t = 0.0f;
                g.slowed = false;
                stage.fx.soundAt(Sound::BossRoar, stage.at(g.p), 0.35f);
            }
            break;
        }
        case Mood::Hiding:
            g.p = glm::mix(g.p, spotInside(g.spot), 1.0f - std::exp(-14.0f * dt));
            g.grow = approach(g.grow, 0.1f, 20.0f, dt);
            if (g.t > 0.35f) {
                g.mood = Mood::Waiting;
                g.delay = 0.35f;
                g.t = 0.0f;
            }
            break;
        case Mood::Flying:
            if (g.kind == Kind::Parade)
                break;
            {
                const glm::vec3 was = g.p;
                const float s = std::min(g.t / g.span, 1.0f);
                g.p = glm::mix(g.from, g.to, ease(s)) + glm::vec3(0.0f, 3.8f, std::max(g.from.z, g.to.z) > 2.0f ? 0.0f : 3.8f) * std::sin(kPi * s); // not over the stones in front
                if (inTheWay(g, was)) {
                    g.t -= dt;
                    g.p = was;
                    break;
                }
                if (s >= 1.0f) {
                    g.t = g.calm = 0.0f;
                    if (g.flights == 9) {
                        g.mood = Mood::Lunging;
                        g.from = g.p;
                        g.delay = g.to.x > g.from.x ? 0.0f : 0.5f;
                    } else {
                        g.mood = Mood::Out;
                    }
                }
            }
            break;
        case Mood::Lunging: {
            const float before = g.t - dt;
            const glm::vec3 was = g.p;
            if (g.lit || safe())
                g.t -= (safe() ? 0.8f : 0.6f) * dt; // the light holds it back
            const float s = std::max(g.t - 0.45f, 0.0f) / ((g.kind == Kind::Small ? 2.3f : 1.8f) * stage.pick(1.8f, 0.78f, 0.7f, 0.66f));
            // Rears up, over the stone if it is behind one, and comes for the face of the visitor.
            const glm::vec3 reared = g.from + glm::vec3(0.0f, g.kind != Kind::Small && g.spot > 6 ? 4.0f : 0.7f, 0.0f);
            const glm::vec3 end = eye1() - glm::vec3(0.0f, 0.3f, g.size + 1.4f);
            if (g.t < 0.45f)
                g.p = glm::mix(g.from, reared, hud::easeOutBack(g.t / 0.45f));
            else
                g.p = glm::mix(reared, end, s * s) + std::min(3.0f * s, 1.0f) * std::max(1.0f - s, 0.0f) * glm::vec3(1.4f * std::sin(5.0f * g.t + g.phase), 1.6f * std::sin(kPi * s), 0.0f);
            if (inTheWay(g, was)) {
                g.t = before;
                g.p = was;
                break;
            }
            if (s > 0.66f && !g.slowed) {
                g.slowed = true;
                slow(stage, 0.28f, 0.65f);
                stage.fx.sound(Sound::Whirlpool, 0.5f);
            }
            if (s > 0.55f)
                stage.fx.speedLines(0.5f);
            if (glm::distance(g.p, eye1()) < g.size + 1.6f) { // nose to nose
                harm(stage, stage.at(g.p), g.kind == Kind::Runner ? Rule::Runner : g.kind == Kind::Splitter || g.kind == Kind::Small ? Rule::Splitter : g.kind == Kind::Shy ? Rule::Shy : Rule::Peeker);
                stage.fx.word("BOO!", stage.at(g.p + glm::vec3(0.0f, 1.3f, -2.5f)), hud::kRed, 1.7f);
                stage.fx.miss();
                stage.fx.shake(0.7f);
                g.mood = Mood::Booing;
                g.from = g.p;
                g.t = 0.0f;
            }
            break;
        }
        case Mood::Booing: { // laughs, then is off over the head of the visitor
            const float up = std::max(g.t - 0.3f, 0.0f);
            g.p = g.from + glm::vec3(0.12f * std::sin(45.0f * g.t), 40.0f * up * up, -1.5f * ease(g.t / 0.3f));
            if (g.t > 0.85f)
                g.mood = Mood::Gone;
            break;
        }
        case Mood::Bursting:
            if (g.t > 0.55f)
                g.mood = Mood::Gone;
            break;
        case Mood::Gone: break;
        }
    }

    if (m_paradeTime >= 0.0f && m_finish < 0.0f) {
        m_paradeTime += dt;
        m_clockSpin += 7.0f * dt;
        int k = 0;
        for (Ghost& g : m_ghosts) {
            if (g.kind != Kind::Parade)
                continue;
            if (!g.dead())
                g.p = paradePlace(m_paradeTime - kParadeGap * static_cast<float>(k), k);
            ++k;
        }
        const bool all = std::all_of(m_ghosts.begin(), m_ghosts.end(), [](const Ghost& g) { return g.dead(); });
        if ((all && m_paradeTime > 1.0f) || m_paradeTime > stage.pick(16.0f, 14.0f, 13.0f, 11.0f)) {
            m_finish = 0.0f;
            m_hintFor = 0.0f;
            m_chain = 0;
            stage.fx.impact(0.12f);
            slow(stage, 0.25f, 0.45f);
            stage.fx.shake(0.8f);
            stage.fx.flash({1.0f, 0.95f, 0.7f}, 0.35f);
            stage.fx.firework(stage.at(kClock + glm::vec3(0.0f, 0.0f, 2.0f)), kGlow);
            stage.fx.word(all ? "LIGHTS OUT!" : "MIDNIGHT!", stage.at(kClock + glm::vec3(0.0f, 1.0f, 3.0f)), hud::kGold, 1.5f);
            stage.fx.sound(Sound::PowerUp, 0.9f);
            if (all)
                stage.fx.score(500, stage.at(kClock));
        }
    }
    if (m_finish >= 0.0f) { // every window goes off
        m_finish += dt;
        m_clockSpin += 22.0f * dt;
        while (m_chain < kSpots && m_finish > 0.3f + 0.13f * static_cast<float>(m_chain)) {
            const int spot = (m_chain * 4) % kSpots;
            m_open[static_cast<size_t>(spot)] = 1.0f;
            const glm::vec3 p = spotOutside(spot, 1.5f);
            burstAt(stage, p, partyColor(m_chain), 2.4f);
            stage.fx.shake(0.25f);
            stage.fx.soundAt(Sound::Explosion, stage.at(p), 0.5f);
            if (m_chain % 4 == 3)
                stage.fx.firework(stage.at(p + glm::vec3(0.0f, 7.0f, 0.0f)), partyColor(m_chain));
            ++m_chain;
        }
        m_over = m_finish > 2.7f;
    }
    for (int i = 0; i < kSpots; ++i) {
        const bool wanted = std::any_of(m_ghosts.begin(), m_ghosts.end(), [&](const Ghost& g) {
            return g.spot == i && (g.kind != Kind::Parade || (g.t > -0.3f && g.t < 1.2f)) && (g.seen() || g.mood == Mood::Hiding || (g.mood == Mood::Waiting && g.t > g.delay - 0.35f)); });
        float& open = m_open[static_cast<size_t>(i)];
        open = approach(open, wanted || m_finish >= 0.0f ? 1.0f : 0.0f, 9.0f, dt);
    }
    const float all = static_cast<float>(std::max(m_total, 14 + kParade));
    m_share[0] = std::max(m_good / all - 0.1f * static_cast<float>(m_hurts), 0.0f);
}

// ---------------------------------------------------------------- round 2: DON'T BLINK

glm::vec3 GhostHouse::dollPlace(const Doll& d) const
{
    const glm::vec3 p = routePlace(d.route, std::max(d.d, kReach) - kReach);
    if (d.leap < 0.0f)
        return p;
    const glm::vec3 eye(kEye2.x, kDeck, kEye2.z);
    return eye + glm::mix(kReach, kTouch, ease(d.leap / kLeap)) * glm::normalize(p - eye);
}

// Nobody walks into somebody else; whoever is farther away waits.
bool GhostHouse::dollFits(const Doll& d, const glm::vec3& place) const
{
    const glm::vec3 now = dollPlace(d);
    return std::none_of(m_dolls.begin(), m_dolls.end(), [&](const Doll& other) {
        if (&other == &d || !other.alive)
            return false;
        const glm::vec3 p = dollPlace(other);
        const float then = glm::distance(p, place);
        return then < kDollRoom && then <= glm::distance(p, now);
    });
}

void GhostHouse::addDoll(Stage& stage, int route, float d, float wait, bool jester)
{
    Doll doll;
    doll.route = route;
    doll.d = doll.home = d;
    doll.wait = wait;
    doll.jester = jester;
    stage.fx.puff(stage.at(dollPlace(doll)), stage.along(kY), 0.8f);
    m_dolls.push_back(doll);
}

// Who comes next, from the sides that have no light yet.
void GhostHouse::setDolls(Stage& stage)
{
    std::vector<int> dark;
    for (int i = 0; i < kLanterns; ++i) {
        if (!m_lanterns[static_cast<size_t>(i)].lit)
            dark.push_back(i);
    }
    if (dark.empty())
        return;
    m_dolls.erase(std::remove_if(m_dolls.begin(), m_dolls.end(), [](const Doll& d) { return !d.alive; }), m_dolls.end());
    const bool red = std::any_of(m_dolls.begin(), m_dolls.end(), [](const Doll& d) { return d.jester; });
    if (m_lit == 2 && !red) {
        constexpr std::array<int, 4> kSides{0, 1, 4, 5};
        Doll probe;
        probe.jester = true;
        probe.route = kSides[static_cast<size_t>(m_lit == 2 ? dark.back() : dark.front())];
        const float most = kReach + routeLength(probe.route);
        // Where no bat gets in his way.
        for (probe.d = kReach + (probe.route % 5 ? 4.5f : 9.0f); probe.d < most; probe.d += 0.5f) {
            const glm::vec3 p = dollPlace(probe);
            if (std::none_of(m_dolls.begin(), m_dolls.end(), [&](const Doll& d) { return glm::distance(dollPlace(d), p) < kDollRoom + 0.2f; }))
                break;
        }
        addDoll(stage, probe.route, std::min(probe.d, most), 0.6f, true);
        teach("RED DOLLS WALK IN THE LIGHT!", "Turn your light AWAY from the red doll", hud::kRed);
    }
    const int have = static_cast<int>(std::count_if(m_dolls.begin(), m_dolls.end(), [](const Doll& d) { return !d.jester; }));
    const int wanted = m_lit == 0 ? 1 : m_lit == 1 ? stage.pick(1, 1, 2) : stage.pick(1, 2, 3); // three only for the last lamp or two, and only on Hard
    for (int i = have; i < wanted; ++i) {
        const int route = freeRoute(stage);
        const glm::vec3 start = routePlace(route, 99.0f);
        const bool taken = std::any_of(m_dolls.begin(), m_dolls.end(), [&](const Doll& d) { return d.alive && glm::distance(dollPlace(d), start) < kDollRoom + 0.2f; });
        addDoll(stage, route, kReach + routeLength(route), 0.8f + stage.pick(2.5f, 1.8f, 1.4f, 1.3f) * static_cast<float>(i - have), false);
        if (taken) { // comes later
            m_dolls.back().alive = false;
            m_dolls.back().gone = 1.5f;
        }
    }
}

void GhostHouse::driveBack(Doll& d, float way) const
{
    if (!d.alive || d.leap >= 0.0f)
        return;
    const float goal = std::max(d.d, std::min(d.d + way, d.home));
    while (d.d + 0.25f <= goal && dollFits(d, routePlace(d.route, d.d + 0.25f - kReach)))
        d.d += 0.25f;
}

// The door, or a side without light; the one where the others are farthest away.
int GhostHouse::freeRoute(Stage& stage) const
{
    constexpr std::array<int, kRoutes> kLampOf{0, 1, -1, -1, 2, 3};
    int best = 2;
    float room = -1.0f;
    for (int i = 0; i < kRoutes; ++i) {
        const int lamp = kLampOf[static_cast<size_t>(i)];
        if (lamp >= 0 && m_lanterns[static_cast<size_t>(lamp)].lit)
            continue;
        const glm::vec3 start = routePlace(i, 99.0f);
        float nearest = 12.0f;
        for (const Doll& d : m_dolls) {
            if (d.alive)
                nearest = std::min(nearest, glm::distance(dollPlace(d), start));
        }
        nearest += nearest > kDollRoom + 0.5f ? stage.rng.range(0.0f, 9.0f) : 0.0f;
        if (nearest > room) {
            room = nearest;
            best = i;
        }
    }
    return best;
}

void GhostHouse::lightLantern(Stage& stage, int index)
{
    Lantern& l = m_lanterns[static_cast<size_t>(index)];
    l.lit = true;
    ++m_lit;
    m_carrying = false;
    const glm::vec3 p = stage.at(lanternHead(l));
    stage.fx.score(300, p);
    stage.fx.explosion(p, 1.1f);
    stage.fx.sparks(p, stage.along(kY), 50);
    stage.fx.flash({1.0f, 0.75f, 0.35f}, 0.14f);
    stage.fx.shake(0.4f);
    stage.fx.sound(Sound::PowerUp, 0.8f);
    slow(stage, 0.2f, 0.3f);
    int broken = 0;
    for (Doll& d : m_dolls) { // whoever stands in the new light falls to pieces
        if (d.alive && m_lit < kLanterns && glm::distance(dollPlace(d), around2(l.angle, l.d)) < 6.8f) {
            d.alive = false;
            d.gone = 0.001f;
            ++broken;
            stage.fx.streak(p, stage.at(dollChest(d)), 0.3f);
            burstAt(stage, dollChest(d), d.jester ? srgb(0xE02338) : kCream, 2.0f);
            stage.fx.score(100, stage.at(dollChest(d)));
        }
    }
    if (broken)
        stage.fx.word("CRACK!", stage.at(lanternHead(l) + glm::vec3(0.0f, 1.5f, 0.0f)), hud::kOrange, 1.0f);
    if (m_lit == kLanterns) {
        m_finish = 0.0f;
        m_chain = 0;
        slow(stage, 0.2f, 0.7f);
        stage.fx.impact(0.12f);
        return;
    }
    m_nextFail = m_lit == 1 ? 1.0f : 0.0f;
    setDolls(stage);
}

// It hangs beside the wick, dives through it and needs a while to come back: that is when the lamp can be lit.
constexpr float kBatWarns = 0.25f, kBatDives = 0.95f, kBatGone = 1.5f, kBatAgain = 3.3f;

glm::vec3 GhostHouse::batPlace() const
{
    const Lantern& l = m_lanterns[static_cast<size_t>(std::max(m_batLamp, 0))];
    const glm::vec3 side(std::cos(l.angle), 0.0f, std::sin(l.angle)), towards(-std::sin(l.angle), 0.0f, std::cos(l.angle));
    const float way = l.angle > 0.0f ? -1.0f : 1.0f; // hangs on the side of the middle of the picture
    const float s = glm::clamp((m_batTime - kBatDives) / (kBatGone - kBatDives), 0.0f, 1.0f);
    const float coming = 1.0f - ease(std::min(m_batTime / kBatWarns, 1.0f)), leaving = std::max(m_batTime - kBatGone, 0.0f);
    const float x = way * (3.3f - 6.6f * s) - way * 7.0f * leaving;
    return lanternHead(l) + x * side + 1.7f * towards + glm::vec3(0.0f, 2.3f - 2.3f * std::sin(kPi * s) + 5.0f * coming + 7.0f * leaving + 0.15f * std::sin(9.0f * m_batTime), 0.0f);
}

void GhostHouse::updateBat(Stage& stage, const Input& input, float dt)
{
    if (m_lit < stage.pick(3, 3, 2))
        return;
    if (m_batLamp < 0) {
        for (int i = 0; i < kLanterns; ++i) {
            const Lantern& l = m_lanterns[static_cast<size_t>(i)];
            if (!l.lit && spotDistance(stage, input, lanternHead(l)) < 170.0f) {
                m_batLamp = i;
                m_batTime = 0.0f;
                m_batHit = false;
                m_batGap = glm::vec2(1e4f);
                if (!std::exchange(m_batTold, true))
                    teach("A BAT GUARDS THE LAMP!", "[DRAG] the fire back, let the bat fly past, then return", hud::kViolet);
                stage.fx.soundAt(Sound::FishLeap, stage.at(lanternHead(l)), 0.6f);
                return;
            }
        }
        return;
    }
    const float before = m_batTime;
    m_batTime = m_lessonFor > 0.0f ? std::min(m_batTime + dt, kBatWarns + 0.05f) : m_batTime + dt; // hangs there and waits
    if (before < kBatDives && m_batTime >= kBatDives) {
        slow(stage, 0.55f, 0.35f);
        stage.fx.soundAt(Sound::Whirlpool, stage.at(batPlace()), 0.5f);
    }
    const glm::vec2 gap = spotGap(stage, input, batPlace());
    const float passed = park::distance(glm::vec3(m_batGap, 0.0f), glm::vec3(gap, 0.0f), glm::vec3(0.0f)); // both move
    m_batGap = gap;
    if (m_batTime > kBatDives && m_batTime < kBatGone && !m_batHit && passed < batReach()) {
        m_batHit = true;
        m_flame -= stage.pick(0.2f, 0.38f, 0.52f, 0.56f);
        m_catch = 0.0f;
        stage.fx.miss();
        stage.fx.shake(0.3f);
        stage.fx.puff(stage.at(batPlace()), stage.along(kY), 0.8f);
        stage.fx.sound(Sound::Splash, 0.5f);
        stage.fx.word("FFFT!", stage.at(batPlace()), hud::kViolet, 0.8f);
    }
    if (before < kBatGone && m_batTime >= kBatGone && !m_batHit)
        stage.fx.score(80, stage.at(batPlace()));
    if (m_batTime > kBatAgain) {
        m_batTime = 0.0f;
        m_batHit = false;
    }
}

void GhostHouse::update2(Stage& stage, const Input& input, float dt)
{
    const bool finishing = m_finish >= 0.0f;
    m_night = approach(m_night, finishing ? 0.15f : 1.0f - 0.05f * static_cast<float>(m_lit), 3.0f, m_real);

    if (!finishing) { // look around with the pointer near the edges
        const Shot s = shot(stage);
        const glm::vec3 f = glm::normalize(s.target - s.eye);
        const glm::vec3 right = glm::normalize(glm::cross(f, kY));
        const float x = focal() * glm::dot(input.aim.direction, right) / std::max(glm::dot(input.aim.direction, f), 0.2f);
        const float push = glm::clamp((std::abs(x) - 210.0f) / 260.0f, 0.0f, 1.0f);
        const auto leaping = std::find_if(m_dolls.begin(), m_dolls.end(), [](const Doll& d) { return d.alive && d.leap >= 0.0f; });
        if (leaping != m_dolls.end()) // whoever is grabbed looks round
            m_yaw = approach(m_yaw, dollAngle(*leaping), 13.0f, m_real);
        else
            m_yaw = approach(glm::clamp(m_yaw, -0.75f, 0.75f), glm::clamp(m_yaw + std::copysign(1.9f * push, x) * m_real, -0.72f, 0.72f), 60.0f, m_real);
    } else {
        m_yaw = approach(m_yaw, 0.0f, 2.5f, m_real);
    }

    // The torch fails and has to be shaken in time.
    if (m_nextFail > 0.0f && !finishing && !m_carrying && m_lessonFor <= 0.0f) {
        m_nextFail -= dt;
        if (m_nextFail <= 0.0f) {
            m_failed = true;
            m_shakeUp = 0.0f;
            m_beat = -0.35f;
            stage.fx.sound(Sound::TrackBreak, 0.5f);
            teach("YOUR TORCH DIED!", "Shake it: press [SPACE] each time the rings meet");
        }
    }
    if (m_failed) {
        m_beat += m_real;
        if (input.action) {
            const float off = std::abs(m_beat / kBeat - std::round(m_beat / kBeat)) * kBeat;
            const bool good = off < stage.pick(0.22f, 0.2f, 0.18f);
            m_shakeUp += good ? 0.34f : 0.17f;
            m_goodBeat = good ? 1.0f : 0.0f;
            stage.fx.shake(good ? 0.2f : 0.08f);
            stage.fx.sound(good ? Sound::WeakHit : Sound::Gunshot, 0.5f);
        }
        if (m_shakeUp >= 1.0f) {
            m_failed = false;
            m_lightning = 0.9f;
            for (Doll& d : m_dolls) // the flash drives them back a little
                driveBack(d, 2.8f);
            m_hintFor = m_lessonFor = 0.0f;
            m_breath = stage.pick(2.0f, 1.5f, 1.0f);
            stage.fx.sound(Sound::PowerUp, 0.7f);
            stage.fx.flash({1.0f, 1.0f, 0.85f}, 0.15f);
            stage.fx.score(100, stage.at(around2(m_yaw, 9.0f, 9.0f)));
        }
    }
    m_goodBeat = std::max(m_goodBeat - 3.0f * m_real, 0.0f);

    // The fire
    const glm::vec3 source = kPumpkin + glm::vec3(0.0f, kPumpkinFlame, 0.0f);
    if (!m_lookTold && !finishing && !m_failed && m_lessonFor <= 0.0f && m_hintFor <= 0.0f && std::any_of(m_dolls.begin(), m_dolls.end(), [&](const Doll& d) { return d.alive && d.wait <= 0.0f && std::abs(dollAngle(d) - m_yaw) > 0.72f; })) {
        m_lookTold = true;
        hint("One comes from the side! Move the mouse to that edge to turn", 4.0f);
    }
    if (!m_carrying && !finishing && (m_lit > 0 || ((m_dollBroken || m_realAge > 9.0f) && m_lessonFor <= 0.0f) || m_ember >= 1.0f)) { // first she, then the fire
        const float before = m_ember;
        m_ember = std::min(m_ember + dt / (m_lit == 0 ? 0.8f : stage.pick(2.2f, 3.0f, 3.6f, 3.8f)), 1.0f);
        if (m_ember >= 1.0f && before < 1.0f) {
            stage.fx.sound(Sound::PowerUp, 0.5f);
            stage.fx.sparks(stage.at(source), stage.along(kY), 24);
            if (m_lit == 0)
                teach("LIGHT THE FOUR LAMPS!", "[DRAG] the fire from the pumpkin to a dark lamp", hud::kOrange);
            else
                hint("[DRAG] the next fire to a dark lamp", 3.2f);
        }
    }
    if (!finishing && !m_failed && m_ember >= 1.0f && input.held && !m_carrying && spotDistance(stage, input, source) < 95.0f) {
        m_carrying = true;
        m_flame = 1.0f;
        m_carrySpeed = 0.0f;
        stage.fx.sound(Sound::Pickup, 0.8f);
        stage.fx.sparks(stage.at(source), stage.along(kY), 18);
        if (m_lit == 0)
            hint("Keep holding [DRAG]   not too fast, or it goes out", 3.5f);
    }
    if (m_carrying) {
        // A mouse reports in bursts, so one step alone says little.
        m_carrySpeed = approach(m_carrySpeed, glm::distance(input.pointer, m_lastPointer) / std::max(m_real, 0.004f), 14.0f, m_real);
        const float speed = m_carrySpeed, calm = stage.pick(3600.0f, 2600.0f, 2000.0f, 1850.0f);
        m_flame = std::min(m_flame + (speed > calm ? -std::min((speed - calm) / 420.0f, 5.0f) : 1.3f) * m_real, 1.0f);
        if (!input.held) {
            m_carrying = false;
        } else if (m_flame <= 0.0f) {
            m_carrying = false;
            ++m_blown;
            stage.fx.miss();
            stage.fx.sound(Sound::Splash, 0.5f);
            hint("Too fast! [DRAG] new fire from the pumpkin", 3.2f);
        }
        const int litBefore = m_lit;
        updateBat(stage, input, dt);
        bool there = false;
        for (int i = 0; i < kLanterns && m_carrying; ++i) {
            if (m_lanterns[static_cast<size_t>(i)].lit || spotDistance(stage, input, lanternHead(m_lanterns[static_cast<size_t>(i)])) > stage.pick(40.0f, 36.0f, 30.0f) + focal() / m_lanterns[static_cast<size_t>(i)].d)
                continue;
            there = true;
            m_catch = m_batLamp == i && m_lessonFor > 0.0f ? 0.0f : m_catch + m_real / stage.pick(0.45f, 0.57f, 0.7f, 0.74f);
            if (stage.rng.uniform() < 25.0f * m_real)
                stage.fx.sparks(stage.at(lanternHead(m_lanterns[static_cast<size_t>(i)])), stage.along(kY), 3);
            if (m_catch >= 1.0f)
                lightLantern(stage, i);
        }
        if (!there)
            m_catch = 0.0f;
        if (!m_carrying)
            m_ember = m_lit > litBefore ? 0.0f : 0.6f; // what was lost is back sooner
    } else {
        m_batLamp = -1;
    }
    m_lastPointer = input.pointer;
    const float wished = finishing ? 0.0f : m_carrying ? 92.0f * (0.45f + 0.55f * m_flame) : m_failed ? (std::fmod(m_realAge, 0.9f) < 0.05f ? 60.0f : 4.0f) : 128.0f;
    m_radius = approach(m_radius, wished, m_failed ? 30.0f : 14.0f, m_real);
    for (Lantern& l : m_lanterns)
        l.glow = approach(l.glow, l.lit ? 1.0f : 0.0f, 5.0f, dt);

    // The dolls
    const float pace = safe() ? 0.0f : stage.pick(0.45f, 0.98f, 1.25f, 1.35f) * (1.35f + 0.19f * static_cast<float>(m_lit) + 0.006f * m_age) * (m_failed ? stage.pick(0.0f, 0.2f, 0.3f) : m_carrying ? 0.7f : 1.0f); // they respect the fire
    for (Doll& d : m_dolls) {
        if (!d.alive) {
            if (d.gone > 0.0f)
                d.gone += dt;
            if (!finishing && d.gone > 3.0f) { // the next one
                d = Doll();
                d.alive = false;
                d.route = freeRoute(stage);
                d.d = d.home = kReach + routeLength(d.route);
                d.wait = 0.8f;
                if (std::none_of(m_dolls.begin(), m_dolls.end(), [&](const Doll& o) { return o.alive && glm::distance(dollPlace(o), dollPlace(d)) < kDollRoom + 0.2f; }))
                    d.alive = true;
                else
                    d.gone = 2.5f;
            }
            continue;
        }
        if (finishing)
            continue;
        d.wait -= dt;
        // Any light on a blue one will do, from the hem to the face; a red one has to stand well inside of it.
        const glm::vec3 place = dollPlace(d);
        const float girth = focal() * 1.1f / std::max(glm::distance(dollChest(d), kEye2), 2.0f);
        const float away = d.jester ? spotDistance(stage, input, dollChest(d)) : spotDistance(stage, input, place + glm::vec3(0.0f, 0.8f, 0.0f), place + glm::vec3(0.0f, 4.0f, 0.0f));
        d.lit = away < m_radius + (d.jester ? 0.0f : 0.45f) * girth && m_radius > 30.0f;
        if (d.leap >= 0.0f) { // nothing stops it any more
            d.leap += dt;
            if (d.leap < kLeap)
                continue;
            const glm::vec3 p = stage.at(dollChest(d));
            harm(stage, p, d.jester ? Rule::Jester : Rule::Doll);
            stage.fx.miss();
            stage.fx.word("GOTCHA!", stage.at(dollChest(d) + glm::vec3(0.0f, 2.0f, 0.0f)), hud::kRed, 1.4f);
            stage.fx.sound(Sound::BossRoar, 0.5f);
            stage.fx.shake(0.6f);
            m_lightning = 1.0f;
            burstAt(stage, dollChest(d), d.jester ? srgb(0xE02338) : kCream, 2.0f);
            d.alive = false;
            d.gone = 0.001f;
            m_carrying = false;
            for (Doll& other : m_dolls) // a moment to breathe
                driveBack(other, stage.pick(14.0f, 12.0f, 10.0f, 9.0f));
            continue;
        }
        if (std::any_of(m_dolls.begin(), m_dolls.end(), [](const Doll& other) { return other.alive && other.leap >= 0.0f; }))
            continue; // one at a time
        const bool walks = d.wait <= 0.0f && d.lit == d.jester;
        if (walks) {
            const float before = d.step;
            const float way = (d.jester ? (safe() ? 0.0f : stage.pick(0.7f, 1.2f, 1.5f, 1.62f)) : pace) * dt * 2.0f * std::pow(std::abs(std::sin(kPi * d.step)), 2.0f); // in jerks
            d.step += dt * 2.3f;
            if (dollFits(d, routePlace(d.route, std::max(d.d - way - kReach, 0.0f))))
                d.d -= way;
            if (std::floor(before) != std::floor(d.step))
                stage.fx.soundAt(Sound::Gunshot, stage.at(dollChest(d)), 0.13f);
        }
        if (d.jester && !d.lit && d.d < d.home && dollFits(d, routePlace(d.route, d.d + 0.7f * dt - kReach)))
            d.d += 0.7f * dt; // sneaks back when nobody looks
        if (d.lit && !d.jester && !m_carrying) {
            d.crack += m_real / stage.pick(0.55f, 0.8f, 1.0f, 1.06f);
            if (stage.rng.uniform() < 9.0f * m_real)
                stage.fx.sparks(stage.at(dollChest(d)), stage.along(kY), 2);
            if (d.crack >= 1.0f) {
                m_dollBroken = true;
                burstAt(stage, dollChest(d), kCream, 1.8f);
                stage.fx.score(80, stage.at(dollChest(d)));
                stage.fx.soundAt(Sound::MonsterDown, stage.at(dollChest(d)), 0.7f);
                slow(stage, 0.12f, 0.06f);
                d.alive = false;
                d.gone = 0.001f;
                continue;
            }
        } else {
            d.crack = std::max(d.crack - 0.2f * dt, 0.0f);
        }
        if (d.d <= kReach + 0.02f) { // jumps
            d.leap = 0.0f;
            slow(stage, 0.5f, 0.35f);
            stage.fx.sound(Sound::Whirlpool, 0.5f);
        }
    }

    if (finishing) { // all of them burst from left to right
        m_finish += dt;
        while (m_chain < 9 && m_finish > 0.18f + 0.12f * static_cast<float>(m_chain)) {
            const float a = -0.7f + 0.175f * static_cast<float>(m_chain);
            Doll* next = nullptr;
            for (Doll& d : m_dolls) {
                if (d.alive && (!next || dollAngle(d) < dollAngle(*next)))
                    next = &d;
            }
            if (next) {
                next->alive = false;
                burstAt(stage, dollChest(*next), next->jester ? srgb(0xE02338) : kCream, 2.6f);
                stage.fx.soundAt(Sound::Explosion, stage.at(dollChest(*next)), 0.5f);
                stage.fx.shake(0.3f);
            }
            if (m_chain == 4) {
                stage.fx.word("WIDE AWAKE!", stage.at(around2(0.0f, 12.0f, 12.0f)), hud::kGold, 1.4f);
                stage.fx.flash({1.0f, 0.9f, 0.6f}, 0.35f);
                stage.fx.score(500, stage.at(around2(0.0f, 12.0f, 9.0f)));
            }
            if (m_chain % 4 == 0)
                stage.fx.firework(stage.at(around2(a, 20.0f, 16.0f)), partyColor(m_chain));
            ++m_chain;
        }
        m_over = m_finish > 2.6f;
    } else if (m_realAge > kRound2Cap) {
        m_over = true;
    }
    if (m_lit == kLanterns)
        m_share[1] = m_share[1] > 0.0f ? m_share[1] : std::max(1.0f - 0.2f * static_cast<float>(m_hurts) - 0.05f * static_cast<float>(m_blown) - 0.4f * glm::clamp((m_realAge - 26.0f) / 26.0f, 0.0f, 1.0f), 0.2f);
    else if (!finishing)
        m_share[1] = 0.0f;
    if (m_over && m_lit < kLanterns)
        m_share[1] = 0.12f * static_cast<float>(m_lit);
}

// ---------------------------------------------------------------- round 3: THE HOST

glm::vec3 GhostHouse::slotPlace(int slot) const
{
    const float n = static_cast<float>(m_mirrors.size());
    const float x = (static_cast<float>(slot) - 0.5f * (n - 1.0f)) * (n > 3.5f ? 5.5f : 8.0f);
    return {x, kDeck + 4.4f, 3.6f - 0.008f * x * x}; // they hover, clear of the gravestones
}

void GhostHouse::setMirrors(int count)
{
    m_mirrors.assign(static_cast<size_t>(count), Mirror());
    for (int i = 0; i < count; ++i)
        m_mirrors[static_cast<size_t>(i)].p = slotPlace(i);
}

void GhostHouse::startSwap(Stage& stage)
{
    const int n = static_cast<int>(m_mirrors.size());
    const auto pick = [&](int count) { return std::min(static_cast<int>(stage.rng.uniform() * static_cast<float>(count)), count - 1); };
    m_swaps.clear();
    const auto add = [&](int a, int b) {
        if (stage.rng.uniform() < 0.5f)
            std::swap(a, b);
        m_swaps.push_back({a, b, m_mirrors[static_cast<size_t>(a)].p, m_mirrors[static_cast<size_t>(b)].p});
    };
    if (n > 4 && m_swapsLeft % 2 == 0) { // two pairs at the same time, side by side so that nobody meets
        std::vector<int> row(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i)
            row[static_cast<size_t>(i)] = i;
        std::sort(row.begin(), row.end(), [&](int a, int b) { return m_mirrors[static_cast<size_t>(a)].p.x < m_mirrors[static_cast<size_t>(b)].p.x; });
        row.erase(row.begin() + pick(n));
        add(row[0], row[1]);
        add(row[2], row[3]);
    } else {
        const int first = m_swapsLeft == 1 || pick(3) == 0 ? m_hostMirror : pick(n);
        add(first, (first + 1 + pick(n - 1)) % n);
    }
    m_swapTime = 0.0f;
    m_swapSpan = ((m_cycle == 0 ? 0.92f : m_swaps.size() > 1 ? 1.0f : 0.8f) - 0.04f * std::min(m_actTime, 4.0f)) * stage.pick(1.6f, 1.2f, 1.0f, 0.8f);
    if (m_swapsLeft == 1) { // the one that counts
        slow(stage, 0.45f, 1.0f);
        stage.fx.sound(Sound::Whirlpool, 0.6f);
    }
    stage.fx.soundAt(Sound::FishLeap, stage.at(m_swaps[0].fromA), 0.5f);
}

glm::vec3 GhostHouse::facePoint(int which) const
{
    constexpr std::array<glm::vec3, 4> kPoints{{{-0.42f, 0.2f, 1.0f}, {0.42f, 0.2f, 1.0f}, {0.0f, -0.52f, 1.05f}, {0.25f, 1.5f, 0.85f}}};
    return glm::vec3(hostPose(1.0f) * glm::vec4(kPoints[static_cast<size_t>(which)], 1.0f));
}

glm::mat4 GhostHouse::hostPose(float swell) const
{
    return turned(ghostPose(m_host, m_hostSize * swell, m_act == Act::Rays ? glm::vec3(0.0f, 20.0f, 22.0f) : kEye3), 0.1f * std::sin(2.2f * m_age), kZ);
}

// Out of a wrong mirror and past the visitor, or right into his face.
glm::vec3 GhostHouse::prankPlace() const
{
    const float s = m_prank / 0.75f;
    const glm::vec3 end = kEye3 + (m_prankHurts ? glm::vec3(0.0f, -0.4f, -2.8f) : glm::vec3(m_prankFrom.x > 0.0f ? 5.0f : -5.0f, 9.0f, -4.0f));
    const float beyond = std::max(s - 1.3f, 0.0f);
    return glm::mix(m_prankFrom, end, ease(std::min(s, 1.0f))) + glm::vec3(0.0f, 2.0f * std::sin(kPi * std::min(s, 1.0f)) + 60.0f * beyond * beyond, 0.0f);
}

void GhostHouse::updatePrank(Stage& stage)
{
    if (m_prank < 0.0f)
        return;
    const bool before = m_prank < 0.75f;
    m_prank += m_real;
    if (before && m_prank >= 0.75f && m_prankHurts) { // there it is
        harm(stage, stage.at(prankPlace()), Rule::Mirror);
        stage.fx.word("BOO!", stage.at(prankPlace() + glm::vec3(0.0f, 1.2f, -2.0f)), hud::kRed, 1.4f);
        stage.fx.shake(0.6f);
    }
    if (m_prank > 1.6f)
        m_prank = -1.0f;
}

float GhostHouse::wishedTurn(int mirror) const
{
    const size_t i = static_cast<size_t>(mirror);
    const glm::vec3 here = kRayMirrors[i];
    const glm::vec3 from = mirror == 0 ? kLamp : kRayMirrors[i - 1];
    const glm::vec3 to = mirror == 2 ? m_host : kRayMirrors[i + 1];
    const auto level = [](glm::vec3 d) { d.y = 0.0f; return glm::normalize(d); };
    return headingOf(level(from - here) + level(to - here)); // the normal halves the angle
}

glm::vec3 GhostHouse::rayOut(int mirror) const
{
    const size_t i = static_cast<size_t>(mirror);
    glm::vec3 in = kRayMirrors[i] - (mirror == 0 ? kLamp : kRayMirrors[i - 1]);
    in.y = 0.0f;
    const float a = m_mirrors[i].turn;
    return glm::normalize(glm::reflect(glm::normalize(in), glm::vec3(std::sin(a), 0.0f, std::cos(a))));
}

// The ray goes through the glass of the next mirror, or through the body of the host.
bool GhostHouse::rayHits() const
{
    const glm::vec3 from = kRayMirrors[static_cast<size_t>(m_active)], to = m_active == 2 ? m_host : kRayMirrors[static_cast<size_t>(m_active) + 1];
    const glm::vec3 way = rayOut(m_active), there(to.x - from.x, 0.0f, to.z - from.z);
    return glm::dot(way, there) > 0.0f && std::abs(way.x * there.z - way.z * there.x) < (m_active == 2 ? 0.95f * m_hostSize : 1.3f);
}

glm::vec3 GhostHouse::rayEnd() const
{
    const glm::vec3 from = kRayMirrors[static_cast<size_t>(m_active)] + glm::vec3(0.0f, kMirrorMiddle, 0.0f);
    const glm::vec3 goal = m_active == 2 ? m_host : kRayMirrors[static_cast<size_t>(m_active) + 1] + glm::vec3(0.0f, kMirrorMiddle, 0.0f);
    if (m_act == Act::Blast)
        return goal;
    const float reach = std::hypot(goal.x - from.x, goal.z - from.z);
    const glm::vec3 way = rayOut(m_active);
    float far = rayHits() ? reach : 1.35f * reach;
    if (way.z < -0.01f) // the front of the house stops it
        far = std::min(far, (kWall + 1.4f - from.z) / way.z);
    glm::vec3 end = from + far * way;
    end.y += (goal.y - from.y) * far / reach; // the last one looks up to him
    return end;
}

void GhostHouse::startRays(Stage& stage)
{
    setMirrors(3);
    m_active = 0;
    m_charge = m_veil = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const size_t k = static_cast<size_t>(i);
        m_mirrors[k].p = kRayMirrors[k];
        const float away = (stage.rng.uniform() < 0.5f ? -1.0f : 1.0f) * stage.rng.range(0.42f, 0.62f);
        m_mirrors[k].turn = wishedTurn(i) + away;
        // [A] moves the end of the ray to the left in the picture.
        const glm::vec3 way = (i == 2 ? glm::vec3(0.0f, 0.0f, 1.0f) : kRayMirrors[k + 1]) - kRayMirrors[k];
        m_sign[k] = way.z < 0.0f ? 1.0f : -1.0f;
    }
    m_host = {0.0f, 34.0f, 1.0f};
    go(Act::Rays);
    if (m_rayTries == 0)
        teach("SEND THE LIGHT TO THE RED RING!", "[A] [D] hold to turn the mirror");
}

void GhostHouse::update3(Stage& stage, const Input& input, float dt)
{
    m_actTime += dt;
    m_actReal += m_real;
    const float t = m_actTime;
    m_chooseSpan = stage.pick(10.0f, 6.0f, 3.7f, 3.1f);
    m_faceSpan = (m_cycle == 0 ? 6.0f : 7.2f) * stage.pick(1.7f, 0.62f, 0.5f, 0.43f);
    m_faceHold = stage.pick(0.2f, 0.3f, 0.38f, 0.42f);
    m_raySpan = stage.pick(24.0f, 8.0f, 5.5f, 5.2f) * (m_rayTries > 0 ? stage.pick(0.7f, 1.1f, 1.4f, 1.3f) : 1.0f);
    float night = 0.95f, radius = 110.0f;
    glm::vec3 hostGoal = m_host;
    float sizeGoal = m_hostSize, hostSpeed = 4.0f;
    const size_t host = static_cast<size_t>(m_hostMirror);
    updatePrank(stage);
    for (Mirror& m : m_mirrors)
        m.shown = approach(m.shown, 1.0f, 5.0f, dt);
    const auto nextAct = [&] { // after his face has been dealt with
        if (m_cycle == 0 && m_missed < 2) { // whoever found nothing at all is not asked again
            m_cycle = 1;
            setMirrors(stage.pick(4, 4, 5));
            go(Act::Enter);
        } else {
            startRays(stage);
        }
    };

    switch (m_act) {
    case Act::Intro:
        night = 0.8f;
        hostGoal = {0.0f, 13.2f, 9.5f};
        sizeGoal = 2.2f;
        if (t > 0.5f && t - dt <= 0.5f) {
            thunder(stage);
            stage.fx.sound(Sound::BossRoar, 0.8f);
            stage.fx.word("WELCOME!", stage.at({-9.0f, 17.5f, 5.0f}), hud::kViolet, 1.3f);
        }
        if (t > 1.7f)
            go(Act::Enter);
        break;
    case Act::Enter: { // he shows into which one he goes
        night = 0.9f;
        if (t - dt <= 0.0f) {
            const int n = static_cast<int>(m_mirrors.size());
            m_hostMirror = std::min(static_cast<int>(stage.rng.uniform() * static_cast<float>(n)), n - 1);
            m_wrong = 0;
            if (m_cycle == 0)
                teach("WATCH WHERE HE HIDES!", "Remember that mirror and follow it with your eyes", hud::kViolet);
            else
                hint("Once more: watch where he hides!", 3.2f);
            if (m_cycle > 0)
                m_host = {0.0f, 32.0f, 9.0f}; // comes down before the house
        }
        hostGoal = t < 0.75f ? glm::vec3(0.0f, 14.0f, 9.0f) : m_mirrors[static_cast<size_t>(m_hostMirror)].p + glm::vec3(0.0f, 4.2f, 0.1f);
        sizeGoal = t < 0.5f ? 2.3f : 0.55f; // fits into the glass
        hostSpeed = 6.0f;
        if (t > 1.8f && m_lessonFor <= 0.5f) {
            stage.fx.shatter(stage.at(m_mirrors[static_cast<size_t>(m_hostMirror)].p + glm::vec3(0.0f, 4.0f, 1.0f)), 1.2f, 18, {0.8f, 0.5f, 1.0f});
            stage.fx.sound(Sound::Pickup, 0.7f);
            m_swapsLeft = m_cycle == 0 ? stage.pick(2, 4, 6, 7) : stage.pick(3, 5, 7, 8);
            go(Act::Shuffle);
            startSwap(stage);
        }
        break;
    }
    case Act::Shuffle: {
        night = 0.9f;
        radius = 150.0f;
        m_swapTime += dt;
        const float s = std::min(m_swapTime / m_swapSpan, 1.0f);
        const float a = kPi * ease(s);
        for (size_t k = 0; k < m_swaps.size(); ++k) {
            const Swap& swap = m_swaps[k];
            const glm::vec3 middle = 0.5f * (swap.fromA + swap.fromB), half = 0.5f * (swap.fromA - swap.fromB);
            const glm::vec3 bow(0.0f, 0.0f, 2.9f + 0.08f * glm::length(half));
            Mirror &A = m_mirrors[static_cast<size_t>(swap.a)], &B = m_mirrors[static_cast<size_t>(swap.b)];
            A.p = middle + std::cos(a) * half + std::sin(a) * bow;
            B.p = middle - std::cos(a) * half - std::sin(a) * bow;
            A.turn = 0.45f * std::sin(a) * std::copysign(1.0f, half.x);
            B.turn = -A.turn;
        }
        if (input.pressed && m_swapsLeft == 1 && s > 0.6f)
            m_pressKept = true;
        if (s >= 1.0f) {
            if (--m_swapsLeft > 0) {
                startSwap(stage);
            } else {
                go(Act::Choose);
                if (m_cycle == 0)
                    teach("WHERE IS HE?", "Point at his mirror and click [MOUSE]");
                else
                    teach("LOST HIM? LOOK FOR THE HAT!", "Your light shows who is inside   [MOUSE] click his mirror");
            }
        }
        break;
    }
    case Act::Choose: {
        night = 0.92f;
        int chosen = -1, over = -1;
        {
            float nearest = 82.0f; // half the width of a frame, and a bit
            for (size_t i = 0; i < m_mirrors.size(); ++i) {
                const float d = spotDistance(stage, input, m_mirrors[i].p + glm::vec3(0.0f, 1.8f, 0.0f), m_mirrors[i].p + glm::vec3(0.0f, 5.4f, 0.0f));
                if (!m_mirrors[i].broken && d < nearest) {
                    nearest = d;
                    over = static_cast<int>(i);
                }
            }
        }
        m_over3 = over;
        const bool kept = std::exchange(m_pressKept, false);
        if (input.pressed || kept)
            chosen = over;
        if (m_cycle == 1) { // whoever has lost him can search with the torch, one glass after another
            for (size_t i = 0; i < m_mirrors.size(); ++i)
                m_mirrors[i].seen = glm::clamp(m_mirrors[i].seen + (static_cast<int>(i) == over ? m_real / 0.45f : -m_real / 0.25f), 0.0f, 1.0f);
        }
        const bool late = spent() > m_chooseSpan;
        if (chosen >= 0 && chosen != m_hostMirror) {
            Mirror& m = m_mirrors[static_cast<size_t>(chosen)];
            m.broken = true;
            ++m_wrong;
            stage.fx.miss();
            burstAt(stage, m.p + glm::vec3(0.0f, 4.0f, 1.0f), {0.5f, 0.5f, 0.6f}, 1.6f);
            stage.fx.word(m_wrong > 1 ? "HA HA!" : "NOPE!", stage.at(m.p + glm::vec3(0.0f, 5.0f, 1.5f)), hud::kRed, 1.0f);
            m_prank = 0.0f; // somebody else has been in there
            m_prankFrom = m.p + glm::vec3(0.0f, 4.0f, 1.5f);
            m_prankHurts = m_wrong > stage.pick(3, 2, 1, 0);
        } else if (chosen == m_hostMirror || late) {
            Mirror& m = m_mirrors[host];
            m.broken = true;
            m_host = m.p + glm::vec3(0.0f, 4.0f, 1.0f);
            m_hostSize = 0.8f;
            const glm::vec3 p = stage.at(m_host);
            stage.fx.shatter(p, 2.0f, 46, {0.75f, 0.95f, 1.0f}, 1.3f);
            stage.fx.shatter(p, 2.0f, 16, srgb(0xF2A93B), 1.4f);
            if (late) {
                stage.fx.word("TOO LATE!", p, hud::kRed, 1.1f);
            } else {
                m_share[2] += (m_wrong == 0 ? 0.16f : 0.06f) * (1.0f - 0.45f * glm::clamp((m_actReal - 0.8f) / 2.4f, 0.0f, 1.0f));
                stage.fx.score(300, p);
                stage.fx.word("KRASH!", p, hud::kGold, 1.2f);
                stage.fx.flash({0.8f, 0.9f, 1.0f}, 0.12f);
                stage.fx.shake(0.6f);
                slow(stage, 0.2f, 0.35f);
            }
            stage.fx.sound(Sound::TrackBreak, 0.9f);
            m_missed += late ? 1 : 0;
            if (late)
                scare(Act::Reveal, Rule::Mirror);
            else
                go(Act::Reveal);
        }
        break;
    }
    case Act::Reveal:
        m_hintFor = 0.0f;
        hostGoal = kStageMiddle;
        sizeGoal = 2.7f;
        hostSpeed = 7.0f;
        for (size_t i = 0; i < m_mirrors.size(); ++i) { // the other mirrors burst one after another
            Mirror& m = m_mirrors[i];
            if (m.gone || t < 0.12f + 0.09f * static_cast<float>(i))
                continue;
            m.gone = true;
            stage.fx.shatter(stage.at(m.p + glm::vec3(0.0f, 4.0f, 0.4f)), 1.8f, 26, i % 2 ? srgb(0xF2A93B) : glm::vec3(0.6f, 0.85f, 0.95f), 1.2f);
            stage.fx.soundAt(Sound::WeakHit, stage.at(m.p), 0.4f);
        }
        if (t > 0.75f) {
            m_order = m_cycle == 0 ? std::vector<int>{0, 1, 2} : std::vector<int>{0, 1, 2, 3};
            for (size_t i = m_order.size() - 1; i > 0; --i)
                std::swap(m_order[i], m_order[stage.rng.next() % (i + 1)]);
            m_next = 0;
            m_hold = m_wrongHold = 0.0f;
            stage.fx.sound(Sound::BossRoar, 0.8f);
            go(Act::Face);
            if (m_cycle == 0)
                teach("HIT 1, THEN 2, THEN 3!", "Hold your light on the gold number until it bursts");
            else
                hint("Again: 1, 2, 3, 4! Light on the gold number", 3.5f);
        }
        break;
    case Act::Face: {
        slow(stage, 0.34f, 0.08f);
        radius = 84.0f;
        const float sway = m_cycle == 0 ? 1.8f : 2.7f, tempo = stage.pick(0.6f, 1.0f, 1.45f, 1.75f);
        hostGoal = kStageMiddle + glm::vec3(sway * std::sin((m_cycle == 0 ? 1.0f : 1.5f) * tempo * m_actReal), 0.8f * std::sin(2.1f * tempo * m_actReal), 0.0f);
        sizeGoal = 2.7f;
        hostSpeed = 20.0f;
        int over = -1;
        float nearest = stage.pick(84.0f, 71.0f, 64.0f, 58.0f);
        for (size_t i = m_next; i < m_order.size(); ++i) {
            const float d = spotDistance(stage, input, facePoint(m_order[i]));
            if (d < nearest) {
                nearest = d;
                over = static_cast<int>(i);
            }
        }
        m_hold = over == static_cast<int>(m_next) ? m_hold + m_real : std::max(m_hold - 2.0f * m_real, 0.0f);
        m_wrongHold = over > static_cast<int>(m_next) ? m_wrongHold + m_real : 0.0f;
        const float span = m_faceSpan;
        if (m_wrongHold > 0.75f && m_lessonFor <= 0.0f) {
            m_wrongHold = 0.0f;
            stage.fx.miss();
            stage.fx.word("WRONG ONE!", stage.at(facePoint(m_order[static_cast<size_t>(over)])), hud::kRed, 0.7f);
            m_share[2] -= 0.02f;
        }
        if (m_hold > m_faceHold) {
            const glm::vec3 p = facePoint(m_order[m_next]);
            m_hold = 0.0f;
            ++m_next;
            m_hostPain = 1.0f;
            burstAt(stage, p, {1.0f, 0.45f, 0.75f}, 1.7f);
            stage.fx.score(120, stage.at(p));
            stage.fx.shake(0.4f);
            stage.fx.sound(Sound::WeakHit, 1.0f);
            stage.fx.sound(Sound::MonsterHurt, 0.7f);
            if (m_next == m_order.size()) {
                m_share[2] += 0.18f * glm::clamp(1.25f - 0.8f * spent() / span, 0.35f, 1.0f);
                stage.fx.impact(0.1f);
                stage.fx.shake(0.7f);
                stage.fx.word(m_cycle == 0 ? "OUCH!" : "KA-POW!", stage.at(m_host + glm::vec3(0.0f, 2.0f, 4.0f)), hud::kGold, 1.6f);
                stage.fx.explosion(stage.at(m_host + glm::vec3(0.0f, 0.0f, 3.0f)), 2.5f);
                go(Act::Stagger);
            }
        } else if (spent() > span) {
            ++m_missed;
            stage.fx.miss();
            scare(Act::Stagger, Rule::Face);
        }
        break;
    }
    case Act::Scare: { // draws back, then right into the face
        radius = 100.0f;
        const float wind = 0.35f;
        hostGoal = m_scared && m_actReal > 0.45f ? kStageMiddle : m_scared ? kEye3 + glm::vec3(0.4f * std::sin(40.0f * m_actReal), -1.0f, -6.2f) : m_actTime < wind ? glm::vec3(0.6f * m_host.x, 14.0f, 9.0f) : kEye3 - glm::vec3(0.0f, 1.0f, 4.2f);
        sizeGoal = 2.5f;
        hostSpeed = m_actTime < wind ? 6.0f : 7.0f;
        if (!m_scared && glm::distance(m_host, kEye3) < m_hostSize + 2.8f) {
            m_scared = true;
            m_actReal = 0.0f;
            harm(stage, stage.at(m_host), m_scareRule);
            stage.fx.word("BOO!", stage.at(m_host + glm::vec3(0.0f, -1.6f, -1.0f)), hud::kRed, 1.7f);
            stage.fx.shake(0.8f);
            stage.fx.sound(Sound::BossRoar, 0.9f);
        }
        if (m_scared && m_actReal > 0.45f && m_lessonFor <= 0.0f)
            go(m_afterScare);
        break;
    }
    case Act::Stagger:
        m_hintFor = m_lessonFor = 0.0f;
        hostGoal = {7.0f * std::sin(6.0f * t), 24.0f + 14.0f * t, 9.0f}; // reels up and away
        sizeGoal = 2.7f;
        hostSpeed = 3.0f;
        if (t > 1.1f)
            nextAct();
        break;
    case Act::Rays: {
        night = 0.9f;
        radius = 90.0f;
        hostGoal = {m_active == 2 ? 6.0f * std::sin(stage.pick(0.35f, 0.75f, 1.05f, 1.3f) * m_actTime) : 2.0f * std::sin(m_actTime), 17.4f + 0.5f * std::sin(2.0f * m_actTime), 1.2f};
        sizeGoal = 2.3f;
        hostSpeed = 5.0f;
        const size_t i = static_cast<size_t>(m_active);
        Mirror& m = m_mirrors[i];
        const float turn = (input.left ? 1.0f : 0.0f) - (input.right ? 1.0f : 0.0f);
        m.turn += m_sign[i] * turn * 0.52f * m_real;
        if (m_active < 2 && turn == 0.0f && std::abs(wrappedAngle(m.turn - wishedTurn(m_active))) < stage.pick(0.2f, 0.16f, 0.12f, 0.08f)) // clicks into place
            m.turn -= wrappedAngle(m.turn - wishedTurn(m_active)) * (1.0f - std::exp(-7.0f * m_real));
        if (m_active == 1 && m_veil > 0.0f) { // one of his friends sits in front of the glass
            const float away = spotDistance(stage, input, m.p + glm::vec3(0.0f, 4.6f, 3.0f));
            if (away < radius + 15.0f) {
                m_veil -= m_real / (input.held ? 0.45f : 0.8f);
                if (stage.rng.uniform() < 20.0f * m_real)
                    stage.fx.sparks(stage.at(m.p + glm::vec3(0.0f, 5.0f, 4.2f)), stage.along(kY), 3);
                if (m_veil <= 0.0f) {
                    burstAt(stage, m.p + glm::vec3(0.0f, 4.6f, 3.0f), kGhostPink, 1.8f);
                    stage.fx.score(100, stage.at(m.p));
                    stage.fx.word("POOF!", stage.at(m.p + glm::vec3(0.0f, 6.0f, 1.0f)), hud::kPink, 0.8f);
                }
            }
        }
        const bool open = m_active != 1 || m_veil <= 0.0f;
        const bool hits = open && rayHits();
        m_charge = glm::clamp(m_charge + (hits ? m_real / (m_active == 2 ? stage.pick(0.7f, 1.15f, 1.6f, 1.9f) : 0.3f) : -0.6f * m_real), 0.0f, 1.0f);
        if (hits && m_active == 2) {
            m_hostPain = std::max(m_hostPain, 0.6f);
            m_hostSwell = m_charge;
            stage.fx.speedLines(0.4f * m_charge);
            if (stage.rng.uniform() < 25.0f * m_real)
                stage.fx.sparks(stage.at(rayEnd() + 0.9f * m_hostSize * glm::normalize(kRayMirrors[2] - m_host)), stage.along({0.4f, 0.5f, 1.0f}), 4);
        }
        if (m_charge >= 1.0f) {
            m_charge = 0.0f;
            if (m_active < 2)
                m.turn = wishedTurn(m_active);
            stage.fx.sound(Sound::WeakHit, 0.9f);
            if (m_active == 2) {
                m_share[2] += (m_rayTries == 0 ? 0.22f : 0.08f) * (1.0f - 0.4f * glm::clamp((m_actReal - 7.0f) / 12.0f, 0.0f, 1.0f));
                stage.fx.score(500, stage.at(m_host));
                stage.fx.sound(Sound::PowerUp, 1.0f);
                go(Act::Blast);
                break;
            }
            const glm::vec3 p = kRayMirrors[i + 1] + glm::vec3(0.0f, kMirrorMiddle, 0.5f);
            stage.fx.score(150, stage.at(p));
            stage.fx.sparks(stage.at(p), stage.along({0.0f, 0.5f, 1.0f}), 30);
            stage.fx.flash({1.0f, 0.95f, 0.7f}, 0.12f);
            stage.fx.shake(0.25f);
            ++m_active;
            if (m_active == 1) {
                m_veil = 1.0f;
                teach("A GHOST BLOCKS THE LIGHT!", "Point your light at the pink ghost until it bursts", hud::kPink);
            } else {
                teach("NOW HIT THE HOST!", "[A] [D] turn the light onto him and keep it there", hud::kViolet);
            }
        } else if (spent() > m_raySpan) {
            stage.fx.miss();
            scare(++m_rayTries == 2 ? Act::Dawn : Act::Rays, Rule::Rays);
        }
        break;
    }
    case Act::Blast: // he takes in more light than he can hold
        m_hintFor = m_lessonFor = 0.0f;
        slow(stage, 0.45f, 0.1f);
        night = 0.8f;
        radius = 0.0f;
        hostSpeed = 9.0f;
        hostGoal = {0.0f, 15.6f, 5.4f};
        m_hostSwell = 1.0f + 1.0f * t;
        m_hostPain = 1.0f;
        stage.fx.shake(0.05f);
        stage.fx.speedLines(0.7f);
        if (stage.rng.uniform() < 30.0f * m_real)
            stage.fx.streak(stage.at(m_host), stage.at(m_host + 15.0f * glm::vec3(stage.rng.range(-1.0f, 1.0f), stage.rng.range(-0.6f, 1.0f), stage.rng.range(0.0f, 0.7f))), 0.3f);
        if (t > 0.62f) {
            const glm::vec3 p = stage.at(m_host);
            m_share[2] += 0.1f;
            stage.fx.impact(0.16f);
            stage.fx.shake(1.0f);
            stage.fx.explosion(p, 2.6f);
            stage.fx.shatter(p, 5.0f, 110, {0.85f, 0.65f, 1.0f}, 2.0f);
            stage.fx.shatter(p, 4.0f, 50, kGlow, 1.6f);
            stage.fx.sound(Sound::MonsterDown, 1.0f);
            stage.fx.sound(Sound::Explosion, 1.0f);
            stage.fx.score(1000, p);
            slow(stage, 0.22f, 0.8f);
            m_chain = 0;
            m_night = 0.0f;
            go(Act::Dawn);
        }
        break;
    case Act::Dawn:
        night = 0.0f;
        radius = 0.0f;
        m_hintFor = 0.0f;
        hostGoal = {0.0f, 45.0f, 6.0f}; // only seen if he has won
        if (t - dt <= 0.0f && m_rayTries < 2)
            stage.fx.flash({1.0f, 0.86f, 0.5f}, 0.8f);
        if (t > 0.3f && t - dt <= 0.3f && m_rayTries < 2) // under the burst, not in front of it
            stage.fx.word("DAYBREAK!", stage.at({0.0f, 8.0f, 6.0f}), hud::kGold, 1.6f);
        while (m_chain < 7 && t > 0.35f + 0.24f * static_cast<float>(m_chain) && m_rayTries < 2) {
            const float a = 2.4f * static_cast<float>(m_chain);
            const glm::vec3 p(13.0f * std::sin(a), 17.0f + 5.0f * std::cos(1.7f * a), 2.0f * std::cos(a) - 6.0f);
            stage.fx.firework(stage.at(p), partyColor(m_chain));
            stage.fx.splash(stage.at({21.0f * std::sin(a), 0.0f, 21.0f * std::cos(a)}), 1.6f);
            ++m_chain;
        }
        for (float& open : m_open)
            open = approach(open, 1.0f, 6.0f, dt);
        if (t > 2.6f)
            m_over = true;
        break;
    }
    m_host = approach(m_host, hostGoal, hostSpeed, dt);
    m_hostSize = approach(m_hostSize, sizeGoal, hostSpeed, dt);
    m_night = approach(m_night, night, 4.0f, m_real);
    m_beam = input.held && m_act != Act::Dawn;
    m_radius = approach(m_radius, radius, 10.0f, m_real);
    if (m_over)
        m_share[2] = m_share[2] > 0.0f ? std::max(m_share[2] - 0.1f * static_cast<float>(m_hurts), 0.0f) : 0.0f;
}

// ---------------------------------------------------------------- drawing

void GhostHouse::addBuilding(World& world, const Stage& stage, float restored) const
{
    const Parts& a = parts();
    const float ruin = 1.0f - restored;
    const bool lit = restored > 0.45f;
    const float time = stage.time;
    const auto put = [&](const MeshPtr& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) {
        world.props.push_back(meshProp(mesh, stage.pad * m, tint, emissive));
    };
    put(a.deck, glm::mat4(1.0f));
    put(a.house, glm::mat4(1.0f));
    put(a.bars, glm::mat4(1.0f));
    const float candle = 0.85f + 0.15f * std::sin(9.0f * time) * std::sin(5.3f * time);
    put(a.panes, glm::mat4(1.0f), lit ? glm::vec4(glm::vec3(1.25f, 0.72f, 0.16f) * candle * restored, 1.0f) : glm::vec4(0.035f, 0.02f, 0.07f, 1.0f), lit);
    // The roof of the high tower has slipped.
    glm::mat4 roof = moved({-10.2f - 0.9f * ruin, 18.2f - 0.5f * ruin, -8.4f + 0.5f * ruin});
    roof = turned(roof, 0.05f + 0.26f * ruin + 0.03f * restored * std::sin(1.3f * time), kZ);
    put(a.leftRoof, roof);
    glm::mat4 moon = moved({4.6f + 1.4f * ruin, 27.6f - 1.8f * ruin, -10.0f});
    moon = turned(moon, -1.0f * ruin + 0.18f * restored * std::sin(1.1f * time), kZ);
    moon = turned(moon, restored * 0.6f * std::sin(0.7f * time), kY);
    put(a.moon, moon, glm::vec4(glm::vec3(glm::mix(0.75f, 1.15f, restored)), 1.0f), lit);
    put(a.sign, turned(moved({17.1f, kDeck, 4.6f}), -0.3f - 0.02f * std::sin(time), kY) * glm::rotate(glm::mat4(1.0f), 0.16f * ruin, kZ));

    const float clock = m_clockSpin + (restored > 0.0f ? 0.6f * time * restored : 0.0f);
    put(a.hand, sized(turned(moved(kClock + glm::vec3(0.0f, 0.0f, 0.46f)), -0.09f - clock, kZ), {1.0f, 1.2f, 1.0f}));
    put(a.hand, sized(turned(moved(kClock + glm::vec3(0.0f, 0.0f, 0.54f)), 0.12f - 0.083f * clock, kZ), {1.2f, 0.8f, 1.0f}));

    for (size_t i = 0; i < kWindows.size(); ++i) {
        if (i == 4)
            continue; // these shutters have been lost at sea
        const Window& w = kWindows[i];
        const float wind = 0.05f * std::sin(1.7f * time + static_cast<float>(i));
        const float play = m_playing ? 0.12f + 0.88f * m_open[i] : 0.45f + wind;
        const float open = glm::mix(play, 0.75f + 0.25f * std::sin(1.4f * time + 1.9f * static_cast<float>(i)), restored);
        const glm::vec4 tint = i == 2 ? glm::vec4(2.6f, 0.42f, 0.55f, 1.0f) : glm::vec4(1.0f);
        for (const float side : {-1.0f, 1.0f}) {
            glm::mat4 m = windowPose(w) * moved({side * w.w, side < 0.0f && i == 3 ? -0.4f * ruin : 0.0f, 0.55f});
            m = turned(m, side * 2.35f * open, kY);
            if (side < 0.0f && i == 3)
                m = turned(m, 0.35f * ruin, kZ);
            put(a.shutter, sized(m, {-side * w.w, i == 2 ? 0.82f * w.h : 0.92f * w.h, 1.0f}), tint);
        }
    }
    for (size_t i = 0; i < 2; ++i) {
        const bool on = lit && std::fmod(1.6f * time + 0.5f * static_cast<float>(i), 1.0f) < 0.6f;
        put(a.bulbs[i], glm::mat4(1.0f), on ? glm::vec4(1.5f, 1.4f, 1.2f, 1.0f) : glm::vec4(glm::vec3(0.4f + 0.2f * restored), 1.0f), on);
    }
    if (restored > 0.3f) { // the inhabitants are back
        for (int i = 0; i < 3; ++i) {
            const float t = 0.9f * time + 2.1f * static_cast<float>(i);
            glm::mat4 m = moved({(9.0f + 2.0f * static_cast<float>(i)) * std::sin(t), 25.0f + 2.5f * std::sin(2.0f * t) - 2.0f * static_cast<float>(i), -9.0f + 9.0f * std::cos(t)});
            m = turned(m, t + 0.5f * kPi, kY);
            put(a.bat, sized(m, restored * glm::vec3(1.1f * (0.55f + 0.45f * std::abs(std::sin(9.0f * time + static_cast<float>(i)))), 1.1f, 1.1f)));
        }
        // The host looks over his own roof and lifts his arms.
        glm::mat4 host = moved({-4.2f + 0.8f * std::sin(0.6f * time), 13.0f + 13.5f * restored + 0.9f * std::sin(1.3f * time), -14.8f});
        host = turned(turned(host, 0.45f * std::sin(0.5f * time), kY), 0.1f * std::sin(1.9f * time), kZ);
        put(a.wholeHost, sized(host, 4.3f * glm::vec3(1.0f + 0.03f * std::sin(2.6f * time), 1.0f - 0.03f * std::sin(2.6f * time), 1.0f)));
        for (int i = 0; i < 2; ++i) {
            const float t = 0.55f * time + kPi * static_cast<float>(i);
            const glm::mat4 m = turned(moved({15.5f * std::sin(t), 9.5f + 1.6f * std::sin(3.0f * t), -5.0f + 13.0f * std::cos(t)}), t + 0.5f * kPi, kY);
            put(waving(a.ghost, time), sized(m, glm::vec3(1.35f * restored)), glm::vec4(i ? kGhostPink : kGhostWhite, 1.0f));
        }
    }
}

void GhostHouse::addActors(World& world, const Stage& stage) const
{
    const Parts& a = parts();
    const auto put = [&](const MeshPtr& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) -> Prop& {
        world.props.push_back(meshProp(mesh, stage.pad * m, tint, emissive));
        return world.props.back();
    };
    const auto rayBetween = [&](const glm::vec3& from, const glm::vec3& to, float thick, const glm::vec3& color) {
        const glm::vec3 d = to - from;
        const float length = std::max(glm::length(d), 0.1f);
        glm::mat4 m = turned(moved(from), headingOf(d), kY);
        m = turned(m, -std::asin(d.y / length), kX);
        put(a.ray, sized(m, {thick, thick, length}), glm::vec4(color, 0.0f), true);
    };

    if (m_round == 0) {
        for (const Ghost& g : m_ghosts) {
            if (g.mood == Mood::Gone || g.mood == Mood::Waiting || g.grow <= 0.0f)
                continue;
            float size = g.size * g.grow;
            glm::vec3 p = g.p;
            float dissolve = 0.0f;
            if (g.mood == Mood::Bursting) {
                dissolve = std::min(g.t / 0.5f, 1.0f);
                size *= 1.0f + 0.7f * g.t;
            } else if (g.mood == Mood::Lunging && g.t < 0.45f) {
                size *= 1.0f + 0.25f * std::sin(kPi * g.t / 0.45f);
            } else if (g.lit) { // it trembles and swells
                size *= 1.0f + (g.kind == Kind::Parade ? 0.06f : 0.22f) * g.burn; // they cross each other closely
                p.x += 0.14f * std::sin(70.0f * m_realAge);
            }
            glm::mat4 m = ghostPose(p, size, {0.0f, 12.0f, 23.0f});
            m = sized(m, {1.0f - 0.06f * std::sin(6.0f * m_age + g.phase), 1.0f + 0.06f * std::sin(6.0f * m_age + g.phase), 1.0f});
            Prop& prop = put(waving(a.ghost, m_age + g.phase), m, glm::vec4(glm::mix(g.color, glm::vec3(1.6f, 0.9f, 0.45f), 0.7f * glm::clamp(g.burn, 0.0f, 1.0f)), 1.0f));
            prop.dissolve = dissolve;
            prop.creature = true;
        }
    } else if (m_round == 1) {
        put(a.pumpkin, sized(moved(kPumpkin), glm::vec3(1.15f)));
        put(a.flame, sized(moved(kPumpkin + glm::vec3(0.0f, kPumpkinFlame, 0.0f)), glm::vec3(1.1f, 1.3f + 0.2f * std::sin(17.0f * m_realAge), 1.1f) * (0.35f + 0.65f * m_ember)), {2.2f, 0.9f, 0.15f, 1.0f}, true);
        for (const Lantern& l : m_lanterns) {
            put(a.lantern, turned(moved(around2(l.angle, l.d)), -l.angle, kY));
            const float s = 0.25f + 0.85f * l.glow;
            if (l.glow > 0.02f)
                put(a.flame, sized(moved(lanternHead(l) + glm::vec3(0.0f, -0.1f, 0.0f)), glm::vec3(s, s * (1.0f + 0.15f * std::sin(19.0f * m_realAge + l.angle)), s)), {2.2f, 1.1f, 0.25f, 1.0f}, true);
        }
        if (m_batLamp >= 0 && m_batTime < kBatGone + 0.7f)
            put(a.bat, sized(turned(moved(batPlace()), -m_lanterns[static_cast<size_t>(m_batLamp)].angle, kY), 1.25f * glm::vec3(0.6f + 0.4f * std::abs(std::sin(16.0f * m_batTime)), 1.0f, 1.0f)), glm::vec4(2.6f, 2.0f, 2.6f, 1.0f));
        for (const Doll& d : m_dolls) {
            if (!d.alive)
                continue;
            Prop& prop = put(d.jester ? a.jester : a.doll, dollPose(d), glm::vec4(glm::mix(glm::vec3(1.0f), glm::vec3(1.5f, 0.85f, 0.5f), 0.6f * d.crack), 1.0f));
            prop.creature = true;
        }
    } else {
        const bool rays = m_act == Act::Rays || m_act == Act::Blast || (m_act == Act::Scare && m_afterScare != Act::Reveal && m_afterScare != Act::Stagger);
        for (size_t i = 0; i < m_mirrors.size(); ++i) {
            const Mirror& mirror = m_mirrors[i];
            if (mirror.gone || m_act == Act::Dawn || (!rays && m_act == Act::Intro))
                continue;
            // Spins into sight.
            glm::mat4 m = turned(moved(mirror.p + glm::vec3(0.0f, 3.6f * (1.0f - mirror.shown), 0.0f)), mirror.turn + 4.0f * (1.0f - mirror.shown), kY);
            m = sized(m, glm::vec3(std::max(mirror.shown, 0.02f)));
            if (!rays) // hovering
                m = moved({0.0f, 0.16f * std::sin(2.2f * m_age + 1.3f * static_cast<float>(i)), 0.0f}) * m;
            put(a.mirror, m);
            if (mirror.broken)
                continue;
            if (mirror.seen > 0.05f) { // flat, as behind the glass
                const float s = ease(mirror.seen);
                const bool he = static_cast<int>(i) == m_hostMirror;
                const glm::mat4 inside = m * sized(moved({0.0f, he ? 3.9f : 4.1f, 0.62f}), {0.95f * s, 0.95f * s, 0.3f * s});
                put(he ? a.wholeHost : waving(a.ghost, m_age), inside, glm::vec4(he ? glm::vec3(1.2f) : kGhostWhite, 1.0f));
            }
            const bool his = m_act == Act::Enter && static_cast<int>(i) == m_hostMirror && m_actTime > 0.9f;
            const bool shining = rays && static_cast<int>(i) <= m_active;
            put(a.glass, m, his ? glm::vec4(0.75f, 0.3f, 1.1f, 1.0f) : shining ? glm::vec4(0.9f, 0.85f, 0.6f, 1.0f) : glm::vec4(0.2f, 0.42f, 0.55f, 1.0f), his || shining);
        }
        if (m_prank >= 0.0f) {
            const float s = std::min(m_prank / 0.75f, 1.0f);
            put(waving(a.ghost, 2.0f * m_age), ghostPose(prankPlace(), 0.5f + 0.7f * s, kEye3), glm::vec4(kGhostGreen, 1.0f)).creature = true;
        }
        if ((m_act != Act::Dawn || m_rayTries >= 2) && !(m_act == Act::Shuffle || m_act == Act::Choose)) { // the host
            const float swell = 1.0f + 0.35f * m_hostSwell + 0.12f * m_hostPain * std::sin(38.0f * m_realAge);
            const glm::mat4 m = hostPose(swell);
            const glm::vec3 skin = glm::mix(glm::vec3(0.72f, 0.55f, 1.0f), glm::vec3(1.9f, 1.3f, 0.6f), glm::clamp(0.5f * m_hostPain + 0.4f * m_hostSwell, 0.0f, 1.0f));
            put(waving(a.sheet, 0.7f * m_age), m, glm::vec4(skin, 1.0f), m_act == Act::Blast).creature = true;
            const bool face = m_act == Act::Face;
            const auto hurtPart = [&](int part) {
                for (size_t k = 0; k < m_next && k < m_order.size(); ++k) {
                    if (face && m_order[k] == part)
                        return true;
                }
                return false;
            };
            for (int i = 0; i < 2; ++i) {
                const float s = i ? 1.0f : -1.0f;
                glm::mat4 e = turned(moved({s * 0.42f, 0.2f, 0.88f}), s * 0.32f, kY);
                e = turned(e, s * -0.25f, kZ);
                put(a.eye, m * sized(e, glm::vec3(1.15f, hurtPart(i) ? 0.2f : 1.15f, 1.15f)));
            }
            const float laugh = 1.0f + 0.35f * std::sin(9.0f * m_age);
            put(a.mouth, m * sized(moved({0.0f, -0.52f, 0.92f}), {1.0f, hurtPart(2) ? 0.35f : laugh, 1.0f}));
            put(a.hat, m * turned(turned(moved({0.12f, hurtPart(3) ? 1.25f : 0.82f, 0.0f}), -0.2f + (hurtPart(3) ? 0.5f : 0.0f), kZ), 0.1f, kX));
            put(a.tie, m * moved({0.0f, -1.12f, 1.12f}));
        }
        if (rays) {
            put(a.lamp, turned(moved(kLamp), headingOf(kRayMirrors[0] - kLamp), kY));
            const glm::vec3 gold(2.4f, 1.9f, 0.8f), lift(0.0f, kMirrorMiddle, 0.0f);
            glm::vec3 from = kLamp;
            for (int i = 0; i <= m_active; ++i) {
                const glm::vec3 at = kRayMirrors[static_cast<size_t>(i)] + lift;
                rayBetween(from, at, 0.2f, gold);
                from = at;
            }
            if (m_active != 1 || m_veil <= 0.0f)
                rayBetween(from, rayEnd(), m_act == Act::Blast ? 0.5f + 0.9f * m_actTime : 0.2f, gold);
            if (m_active == 1 && m_veil > 0.0f) {
                const glm::vec3 p = kRayMirrors[1] + glm::vec3(0.35f * std::sin(3.0f * m_age), 4.6f + 0.2f * std::sin(5.0f * m_age), 3.0f);
                Prop& prop = put(waving(a.ghost, m_age), ghostPose(p, 1.45f + 0.2f * (1.0f - m_veil), {0.0f, 22.0f, 22.0f}), glm::vec4(kGhostPink, 1.0f));
                prop.dissolve = 0.6f * (1.0f - m_veil);
            }
        }
        if (m_act == Act::Dawn) { // the others are free and fly home
            for (int i = 0; i < 9; ++i) {
                const float t = std::max(m_actTime - 0.12f * static_cast<float>(i), 0.0f);
                const float w = 0.7f * static_cast<float>(i) + 1.6f * t;
                if (t > 0.0f)
                    put(waving(a.ghost, m_age + static_cast<float>(i)), ghostPose({(3.0f + 3.5f * t) * std::sin(w), 14.0f + 4.5f * t, 4.0f + 4.0f * std::cos(w)}, std::min(1.4f * t, 1.3f), {0.0f, 14.0f, 23.0f}), glm::vec4(partyColor(i), 1.0f));
            }
        }
    }
}

glm::mat4 GhostHouse::dollPose(const Doll& d) const
{
    const glm::vec3 place = dollPlace(d);
    const float hop = std::abs(std::sin(kPi * d.step)), leap = d.leap < 0.0f ? 0.0f : ease(d.leap / kLeap);
    const float rise = std::max(hud::easeOutBack(glm::clamp((0.6f - d.wait) / 0.6f, 0.0f, 1.0f)), 0.03f); // out of the planks
    const float sway = 0.13f * std::sin(kPi * d.step) * (static_cast<int>(std::floor(d.step)) % 2 ? 1.0f : -1.0f);
    const float bend = 0.18f * glm::clamp((8.0f - d.d) / 5.0f, 0.0f, 1.0f);                                     // over the visitor
    const float lift = 0.25f * hop + 1.7f * (std::abs(std::sin(sway)) + std::sin(bend)) + 0.5f * std::sin(kPi * leap); // tilts over the edge of its dress
    glm::mat4 m = moved(place + glm::vec3(0.0f, lift, 0.0f));
    m = turned(m, -eyeAngle(place), kY);
    m = turned(m, sway, kZ);
    m = turned(m, bend, kX);
    if (d.lit && !d.jester)
        m = turned(m, 0.02f * d.crack * std::sin(80.0f * m_realAge), kZ);
    return sized(m, {std::min(0.4f + rise, 1.0f), rise, std::min(0.4f + rise, 1.0f)});
}

// Layers of a soft light.
void glowAt(const Canvas& c, const ImVec2& p, float radius, const glm::vec3& color, float strength)
{
    for (int i = 0; i < 16; ++i)
        c.list->AddCircleFilled(p, radius * (1.0f - 0.06f * static_cast<float>(i)), paint(color, 0.022f * strength), 40);
}

void drawFlame(const Canvas& c, const ImVec2& p, float size, float time, float strength)
{
    const auto drop = [&](float s, ImU32 color, float lift) {
        ImVec2 points[14];
        for (int i = 0; i < 14; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / 14.0f;
            const float up = std::max(-std::cos(a), 0.0f);
            points[i] = ImVec2(p.x + s * 0.62f * std::sin(a) * (1.0f - 0.55f * std::max(std::cos(a), 0.0f)) + 0.22f * s * std::max(std::cos(a), 0.0f) * std::sin(13.0f * time),
                               p.y + lift - s * (std::cos(a) > 0.0f ? 1.5f * std::cos(a) : -0.62f * up));
        }
        c.list->AddConcavePolyFilled(points, 14, color);
    };
    drop(size * 1.18f, hud::kInk, 1.0f);
    drop(size, hud::kOrange, 0.0f);
    drop(size * 0.62f * (0.4f + 0.6f * strength), hud::kGold, 0.12f * size);
    drop(size * 0.3f, hud::kPaper, 0.2f * size);
}

void GhostHouse::drawHud(const Canvas& c, const Stage& stage) const
{
    const float u = c.u;
    const float h720 = c.height / 720.0f;
    const ImVec2 pointer(m_pointer.x * h720, m_pointer.y * h720);
    const auto at = [&](const glm::vec3& local) { return c.project(stage.at(local)); };
    const auto label = [&](const ImVec2& p, float size, ImU32 color, const char* text) { c.text(p.x, p.y - 0.5f * size * u, size * u, color, text, Canvas::Align::Center); };
    const auto eyes = [&](const Ghost& g) { // shine in the dark
        const glm::mat4 pose = ghostPose(g.p, g.size * g.grow, {0.0f, 12.0f, 23.0f});
        const float scale = focal() * h720 * g.size * g.grow / std::max(glm::distance(g.p, glm::vec3(0.0f, 12.0f, 23.6f)), 1.0f);
        for (const float s : {-1.0f, 1.0f}) {
            const hud::ScreenPoint q = at(glm::vec3(pose * glm::vec4(s * 0.38f, 0.2f, 1.03f, 1.0f)));
            if (q.visible)
                c.list->AddEllipseFilled(q.position, ImVec2(0.11f * scale, 0.18f * scale), paint(g.color), 0.0f, 14);
        }
    };

    // The torch: its cone comes from the hand of the player.
    const float spot = m_radius * h720;
    if (m_night > 0.1f && m_radius > 25.0f && !m_carrying) {
        const ImVec2 hand(0.5f * c.width + 0.25f * (pointer.x - 0.5f * c.width), c.height + 40.0f * u);
        glm::vec2 way(pointer.x - hand.x, pointer.y - hand.y);
        way /= std::max(glm::length(way), 1.0f);
        const glm::vec2 side(-way.y, way.x);
        const ImU32 near = IM_COL32(255, 240, 180, m_beam ? 74 : 34), far = IM_COL32(255, 240, 180, 0);
        const int first = c.list->VtxBuffer.Size;
        c.list->AddQuadFilled(ImVec2(hand.x - 22.0f * u * side.x, hand.y - 22.0f * u * side.y), ImVec2(pointer.x - 0.9f * spot * side.x, pointer.y - 0.9f * spot * side.y),
                              ImVec2(pointer.x + 0.9f * spot * side.x, pointer.y + 0.9f * spot * side.y), ImVec2(hand.x + 22.0f * u * side.x, hand.y + 22.0f * u * side.y), near);
        for (int i = first; i < c.list->VtxBuffer.Size; ++i) { // fades towards the wall
            ImDrawVert& v = c.list->VtxBuffer[i];
            if (std::hypot(v.pos.x - hand.x, v.pos.y - hand.y) > 60.0f * u && (v.col >> IM_COL32_A_SHIFT) > 0)
                v.col = far;
        }
    }
    if (m_night > 0.1f && !m_carrying) {
        c.list->AddCircle(pointer, 9.0f * u, hud::kInk, 20, 5.0f * u);
        c.list->AddCircle(pointer, 9.0f * u, m_beam ? hud::kGold : hud::kPaper, 20, 2.5f * u);
    }

    char buffer[48];
    if (m_round == 0) {
        for (const Ghost& g : m_ghosts) {
            if (!g.seen() || g.grow <= 0.0f)
                continue;
            if (!g.lit && !(g.mood == Mood::Rising && g.t < 0.2f) && std::fmod(m_realAge + g.phase, 2.3f) > 0.12f)
                eyes(g);
            const hud::ScreenPoint q = at(g.p);
            if (!q.visible)
                continue;
            const float r = focal() * h720 * 1.5f * g.size * g.grow / glm::distance(g.p, glm::vec3(0.0f, 12.0f, 23.6f));
            if (g.kind != Kind::Parade && g.burn > 0.02f)
                c.timeRing(q.position, std::max(r, 26.0f * u), 1.0f - g.burn, paint(g.color));
            if (g.mood == Mood::Lunging && g.t > 0.3f) {
                if (g.burn <= 0.02f)
                    c.list->AddCircle(q.position, r * (1.1f + 0.12f * std::sin(20.0f * m_realAge)), hud::kRed, 40, 5.0f * u);
                label(ImVec2(q.position.x, q.position.y - r - 26.0f * u), 30.0f, hud::kRed, "LIGHT IT!");
            }
        }
        if (m_finish < 0.0f) {
            const float x = c.width - 262.0f * u, y = c.height - 46.0f * u;
            c.text(x, y - 32.0f * u, 21.0f * u, m_empty > 0.0f ? hud::kRed : hud::kPaper, m_empty > 0.0f ? "EMPTY!" : "BEAM");
            c.bar(x, y, 220.0f * u, 18.0f * u, m_battery, m_battery < 0.3f ? hud::kRed : hud::kGold, 4);
            if (m_paradeTime >= 0.0f) {
                const auto left = std::count_if(m_ghosts.begin(), m_ghosts.end(), [](const Ghost& g) { return g.kind == Kind::Parade && !g.dead(); });
                std::snprintf(buffer, sizeof(buffer), "PARADE  %d / %d", kParade - static_cast<int>(left), kParade);
                c.text(0.5f * c.width, 24.0f * u, 38.0f * u, hud::kGold, buffer, Canvas::Align::Center);
            }
        }
    } else if (m_round == 1) {
        const float pulse = 0.5f + 0.5f * std::sin(6.0f * m_realAge);
        const bool leaping = std::any_of(m_dolls.begin(), m_dolls.end(), [](const Doll& d) { return d.alive && d.leap >= 0.0f; });
        const auto covered = [&](const glm::vec3& p) { // by a doll that stands before it
            return std::any_of(m_dolls.begin(), m_dolls.end(), [&](const Doll& d) {
                const glm::vec3 head = dollPlace(d) + glm::vec3(0.0f, 4.1f, 0.0f);
                return d.alive && distance(kEye2, p, head) < 1.5f; });
        };
        for (const Lantern& l : m_lanterns) {
            const hud::ScreenPoint q = at(lanternHead(l));
            if (!q.visible || leaping || (l.lit && covered(lanternHead(l))))
                continue;
            if (l.glow > 0.02f) {
                glowAt(c, q.position, (150.0f + 6.0f * std::sin(11.0f * m_realAge + l.angle)) * l.glow * u, {1.0f, 0.62f, 0.15f}, 1.5f);
                drawFlame(c, q.position, 17.0f * l.glow * u, m_realAge + l.angle, 1.0f);
            } else if (m_finish < 0.0f) {
                c.list->AddCircle(q.position, (34.0f + (m_carrying ? 8.0f * pulse : 0.0f)) * u, hud::kInk, 30, 7.0f * u);
                c.list->AddCircle(q.position, (34.0f + (m_carrying ? 8.0f * pulse : 0.0f)) * u, m_carrying ? hud::kGold : hud::withAlpha(hud::kPaper, 0.55f), 30, 3.0f * u);
            }
        }
        for (const Doll& d : m_dolls) {
            if (!d.alive || d.wait > 0.6f || m_finish >= 0.0f)
                continue;
            const glm::vec3 head = dollPlace(d) + glm::vec3(0.0f, 4.0f, 0.0f);
            const float far = glm::distance(head, kEye2);
            const hud::ScreenPoint q = at(head);
            if (!d.lit) { // eyes in the dark
                const glm::mat4 pose = dollPose(d);
                for (const float s : {-1.0f, 1.0f}) {
                    const hud::ScreenPoint e = at(glm::vec3(pose * glm::vec4(s * 0.44f, 4.05f, 1.06f, 1.0f)));
                    if (e.visible)
                        c.list->AddCircleFilled(e.position, 0.13f * focal() * h720 / std::max(far - 1.0f, 1.8f), d.jester ? hud::kGold : hud::kRed, 16);
                }
            }
            if (d.crack > 0.03f && q.visible)
                c.timeRing(ImVec2(q.position.x, q.position.y), std::max(focal() * h720 * 1.5f / far, 30.0f * u), 1.0f - d.crack, hud::kTeal);
            if (d.jester && d.lit && q.visible)
                label(ImVec2(q.position.x, q.position.y - 100.0f * u), 30.0f, hud::kRed, "LOOK AWAY!");
            if (d.d < 7.5f && d.leap < 0.0f && !d.jester && !d.lit && q.visible)
                label(ImVec2(q.position.x, std::max(q.position.y - 700.0f * u / d.d, 120.0f * u)), 30.0f, hud::kRed, "LIGHT IT!");
            if (!q.visible) { // steps beside the picture
                const float side = dollAngle(d) > m_yaw ? 1.0f : -1.0f;
                const ImVec2 p(side > 0.0f ? c.width - 46.0f * u : 46.0f * u, 0.5f * c.height);
                c.arrow(p, {side, 0.0f}, (15.0f + 12.0f * glm::clamp((13.0f - d.d) / 9.0f, 0.0f, 1.0f) + 4.0f * pulse) * u, d.d < 8.0f ? hud::kRed : hud::kOrange);
            }
        }
        if (m_batLamp >= 0 && m_batTime > kBatWarns && m_batTime < kBatGone) {
            const hud::ScreenPoint q = at(batPlace());
            if (q.visible) {
                c.list->AddCircle(q.position, (batReach() - 8.0f) * u, hud::kInk, 40, 8.0f * u);
                c.list->AddCircle(q.position, (batReach() - 8.0f) * u, hud::kRed, 40, 4.0f * u);
                if (m_batTime < kBatDives)
                    label(ImVec2(q.position.x, q.position.y + (q.position.y < 170.0f * u ? 84.0f : -84.0f) * u), 34.0f, hud::kRed, "PULL BACK!");
            }
        }
        if (m_finish < 0.0f && !m_failed && !leaping) {
            const hud::ScreenPoint q = at(kPumpkin + glm::vec3(0.0f, kPumpkinFlame, 0.0f));
            const bool ready = m_ember >= 1.0f;
            if (q.visible && !m_carrying) {
                glowAt(c, q.position, (30.0f + 75.0f * m_ember) * u, {1.0f, 0.5f, 0.1f}, 1.0f);
                drawFlame(c, q.position, (7.0f + (ready ? 17.0f : 8.0f * m_ember)) * u, m_realAge, 1.0f);
                if (ready)
                    c.list->AddCircle(q.position, (42.0f + 8.0f * pulse) * u, hud::kGold, 30, 4.0f * u);
                else
                    c.timeRing(q.position, 36.0f * u, m_ember, hud::kOrange);
            } else if (!q.visible && !m_carrying) {
                c.arrow(ImVec2(0.5f * c.width, c.height - 95.0f * u), {m_yaw > 0.0f ? -1.0f : 1.0f, 0.0f}, 16.0f * u, hud::kGold);
            }
            if (m_carrying) {
                int beside = 0; // no dark lamp in the picture: where is the next one?
                for (const Lantern& l : m_lanterns) {
                    if (l.lit)
                        continue;
                    const bool shown = at(lanternHead(l)).visible;
                    beside = shown ? 9 : beside == 9 ? 9 : l.angle > m_yaw ? 1 : -1;
                }
                if (beside == 1 || beside == -1) {
                    const float side = static_cast<float>(beside), x = 0.5f * c.width + side * (0.5f * c.width - 60.0f * u);
                    c.arrow(ImVec2(x, 0.36f * c.height), {side, 0.0f}, (24.0f + 5.0f * pulse) * u, hud::kGold);
                    label(ImVec2(x - side * 18.0f * u, 0.36f * c.height + 48.0f * u), 26.0f, hud::kGold, "LAMP");
                }
                glowAt(c, pointer, 120.0f * u * (0.5f + 0.5f * m_flame), {1.0f, 0.55f, 0.12f}, 1.2f);
                drawFlame(c, pointer, (14.0f + 18.0f * m_flame) * u, m_realAge, m_flame);
                if (m_catch > 0.0f)
                    c.timeRing(pointer, 48.0f * u, m_catch, hud::kGold);
                else if (m_flame < 0.95f)
                    c.timeRing(pointer, 44.0f * u, m_flame, m_flame < 0.5f ? hud::kRed : hud::kOrange);
            }
        }
        if (m_failed) {
            const ImVec2 p(0.5f * c.width, 0.43f * c.height);
            const float phase = m_beat / kBeat;
            const float closing = 1.0f - (phase - std::floor(phase));
            const bool now = std::abs(phase - std::round(phase)) * kBeat < 0.15f;
            c.list->AddCircleFilled(p, 46.0f * u, hud::withAlpha(hud::kInk, 0.75f), 40);
            c.list->AddCircle(p, 46.0f * u, now ? hud::kGold : hud::kPaper, 40, (now ? 9.0f : 5.0f) * u);
            c.list->AddCircle(p, (46.0f + 90.0f * closing) * u, hud::withAlpha(hud::kTeal, 1.0f - 0.6f * closing), 48, 6.0f * u);
            if (m_goodBeat > 0.0f)
                c.list->AddCircle(p, (46.0f + 60.0f * (1.0f - m_goodBeat)) * u, hud::withAlpha(hud::kGold, m_goodBeat), 48, 10.0f * u);
            c.keyLine(p.x - 0.5f * c.keyLineWidth("[SPACE]", 22.0f * u), p.y, 22.0f * u, hud::kPaper, "[SPACE]");
            c.bar(p.x - 90.0f * u, p.y + 74.0f * u, 180.0f * u, 16.0f * u, m_shakeUp, hud::kTeal, 3);
        }
        if (m_finish < 0.0f) {
            for (int i = 0; i < kLanterns; ++i) {
                const ImVec2 p(0.5f * c.width + 40.0f * (static_cast<float>(i) - 1.5f) * u, 44.0f * u);
                c.list->AddCircleFilled(p, 17.0f * u, hud::kInk, 24);
                c.list->AddCircleFilled(p, 13.5f * u, IM_COL32(90, 74, 104, 255), 24);
                if (i < m_lit)
                    drawFlame(c, ImVec2(p.x, p.y + 4.0f * u), 9.5f * u, m_realAge + static_cast<float>(i), 1.0f);
            }
        }
    } else {
        if (m_act == Act::Choose) {
            c.timeRing(ImVec2(216.0f * u, 54.0f * u), 26.0f * u, 1.0f - spent() / m_chooseSpan, spent() > 0.65f * m_chooseSpan ? hud::kRed : hud::kGold);
            for (size_t i = 0; i < m_mirrors.size(); ++i) {
                const Mirror& m = m_mirrors[i];
                const hud::ScreenPoint q = at(m.p + glm::vec3(0.0f, 4.0f, 0.5f));
                const bool over = static_cast<int>(i) == m_over3; // this one a click would smash
                if (!m.broken && q.visible && m.seen < 0.3f)
                    label(q.position, (over ? 66.0f : 44.0f) + 5.0f * std::sin(6.0f * m_realAge + m.p.x), over ? hud::kGold : hud::kPaper, "?");
            }
        } else if (m_act == Act::Face) {
            const float left = 1.0f - spent() / m_faceSpan;
            c.timeRing(ImVec2(216.0f * u, 54.0f * u), 26.0f * u, left, left < 0.35f ? hud::kRed : hud::kGold);
            for (size_t i = m_order.size(); i-- > m_next;) {
                const hud::ScreenPoint q = at(facePoint(m_order[i]));
                if (!q.visible)
                    continue;
                const bool next = i == m_next;
                const float r = (next ? 42.0f + 5.0f * std::sin(12.0f * m_realAge) : 30.0f) * u;
                c.list->AddCircle(q.position, r, hud::kInk, 40, (next ? 12.0f : 8.0f) * u);
                c.list->AddCircle(q.position, r, next ? hud::kGold : hud::withAlpha(hud::kPaper, 0.6f), 40, (next ? 6.5f : 3.5f) * u);
                if (next && m_hold > 0.0f)
                    c.timeRing(q.position, r + 11.0f * u, m_hold / m_faceHold, hud::kRed);
                std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(i) + 1);
                label(q.position, next ? 46.0f : 30.0f, next ? hud::kGold : hud::kPaper, buffer);
            }
        } else if (m_act == Act::Rays || m_act == Act::Blast) {
            const glm::vec3 lift(0.0f, kMirrorMiddle, 0.0f);
            const auto shine = [&](const glm::vec3& a, const glm::vec3& b, float width) {
                const hud::ScreenPoint p = at(a), q = at(b);
                for (const float w : {3.6f, 2.2f, 1.0f})
                    c.list->AddLine(p.position, q.position, w < 1.5f ? IM_COL32(255, 246, 200, 235) : IM_COL32(255, 214, 90, 58), w * width * u);
            };
            const float wide = m_act == Act::Blast ? 10.0f + 26.0f * m_actTime : 7.0f + std::sin(30.0f * m_realAge);
            const auto short3 = [](const glm::vec3& a, const glm::vec3& b) { return a + std::min(2.7f / glm::distance(a, b), 1.0f) * (b - a); };
            glm::vec3 from = kLamp;
            for (int i = 0; i <= m_active; ++i) { // the first mirror turns its back to the visitor and hides what happens there
                const glm::vec3 to = kRayMirrors[static_cast<size_t>(i)] + lift;
                if (m_act != Act::Blast) // then he stands before these
                    shine(i == 1 ? short3(from, to) : from, i == 0 ? short3(to, from) : to, wide);
                from = to;
            }
            if (m_active != 1 || m_veil <= 0.0f)
                shine(m_active == 0 ? short3(from, rayEnd()) : from, rayEnd(), wide);
            if (m_act == Act::Rays) {
                for (int i = 1; i <= m_active; ++i)
                    glowAt(c, at(kRayMirrors[static_cast<size_t>(i)] + lift).position, 60.0f * u, {1.0f, 0.8f, 0.3f}, 1.2f);
                const ImVec2 p = at(kRayMirrors[static_cast<size_t>(m_active)] + glm::vec3(0.0f, -0.6f, 1.5f)).position;
                c.keyLine(p.x - 0.5f * c.keyLineWidth("[A] [D]", 19.0f * u), std::min(p.y + 16.0f * u, c.height - 100.0f * u), 19.0f * u, hud::kPaper, "[A] [D]", m_realAge);
                const glm::vec3 goal = m_active < 2 ? kRayMirrors[static_cast<size_t>(m_active) + 1] + lift : m_host;
                const ImVec2 g = at(goal).position;
                const float r = (m_active < 2 ? 48.0f : 70.0f) * u;
                c.list->AddCircle(g, r + 5.0f * std::sin(8.0f * m_realAge) * u, hud::kInk, 40, 9.0f * u);
                c.list->AddCircle(g, r + 5.0f * std::sin(8.0f * m_realAge) * u, hud::kRed, 40, 4.5f * u);
                if (m_charge > 0.0f)
                    c.timeRing(g, r + 14.0f * u, m_charge, hud::kGold);
                c.timeRing(ImVec2(216.0f * u, 54.0f * u), 26.0f * u, 1.0f - spent() / m_raySpan, spent() > 0.75f * m_raySpan ? hud::kRed : hud::kGold);
            }
        }
    }

    if (m_lessonFor > 0.0f) { // jumps in, big enough that nobody overlooks it
        const float in = hud::easeOutBack(glm::clamp((kLesson - m_lessonFor) / 0.25f, 0.0f, 1.0f));
        const float big = 50.0f * in * u, size = 29.0f * u;
        const float w = std::max(c.measure(m_what, 50.0f * u).x, c.keyLineWidth(m_how, size));
        const float y = (m_low ? 566.0f : 88.0f) * u;
        c.slab(0.5f * (c.width - w) - 34.0f * u, y, w + 68.0f * u, 118.0f * u, hud::withAlpha(hud::kInk, 0.86f));
        c.text(0.5f * c.width, y + 32.0f * u - 0.5f * big, big, m_whatColor, m_what, Canvas::Align::Center);
        c.keyLine(0.5f * (c.width - c.keyLineWidth(m_how, size)), y + 88.0f * u, size, hud::kPaper, m_how, m_realAge);
    }
    if (m_hintFor > 0.0f && m_lessonFor <= 0.0f) {
        const float in = hud::easeOutBack(std::min((m_hintSpan - m_hintFor) / 0.25f, 1.0f));
        const float size = 27.0f * u;
        const float w = c.keyLineWidth(m_hint, size);
        const float y = c.height - 46.0f * u + 80.0f * u * (1.0f - in);
        const float x = std::min(0.5f * (c.width - w), m_round == 0 ? c.width - 300.0f * u - w : 1e6f);
        c.slab(x - 20.0f * u, y - 25.0f * u, w + 40.0f * u, 50.0f * u, hud::withAlpha(hud::kInk, 0.72f));
        c.keyLine(x, y, size, hud::kPaper, m_hint, m_realAge);
    }
}

// ---------------------------------------------------------------- the good player

Input GhostHouse::autoplay(const Stage& stage, const PassView& view)
{
    const float aspect = view.projection[1][1] / view.projection[0][0];
    const glm::vec2 centre(360.0f * aspect, 360.0f);
    const auto see = [&](const glm::vec3& local) { return onCanvas(view, stage.at(local)); };
    glm::vec2 goal = centre + glm::vec2(130.0f * std::sin(0.9f * m_realAge), 60.0f * std::sin(1.4f * m_realAge));
    int key = -1;          // what it looks at; a new thing needs time to be noticed
    bool wantsHold = false, precise = false;
    float quick = m_round == 0 ? 7.0f : 10.0f, fastest = 2600.0f;
    Input in;

    if (m_round == 0) {
        float best = -1e9f;
        for (size_t i = 0; i < m_ghosts.size(); ++i) {
            const Ghost& g = m_ghosts[i];
            if (!g.seen())
                continue;
            float urgent = g.mood == Mood::Lunging ? 100.0f + 10.0f * g.t : g.mood == Mood::Out ? 10.0f + g.t : 5.0f;
            urgent += 4.0f * g.burn + (static_cast<int>(i) == m_aimKey ? 2.0f : 0.0f);
            if (g.kind == Kind::Parade)
                urgent = 50.0f - 0.01f * glm::distance(see(g.p), m_hand);
            if (urgent > best) {
                best = urgent;
                key = static_cast<int>(i);
            }
        }
        if (key >= 0) {
            const Ghost& g = m_ghosts[static_cast<size_t>(key)];
            goal = see(g.p);
            const float d = glm::distance(goal, m_hand);
            wantsHold = d < 75.0f && m_battery > (m_handHeld ? 0.06f : 0.3f) && (g.kind != Kind::Peeker || g.mood == Mood::Lunging || m_battery > 0.8f) && g.kind != Kind::Parade;
            if (g.kind == Kind::Shy) { // the beam goes on before the light gets there
                wantsHold = m_battery > 0.05f;
                precise = true;
            }
        } else {
            for (const Ghost& g : m_ghosts) { // turns away from those who are shy
                if (g.kind == Kind::Shy && (g.mood == Mood::Waiting || g.mood == Mood::Hiding))
                    goal = see(spotOutside(g.spot, g.size)) + glm::vec2(spotOutside(g.spot, g.size).x > 0.0f ? -330.0f : 330.0f, -120.0f);
            }
        }
    } else if (m_round == 1) {
        const Doll* near = nullptr;
        float wanted = 0.0f; // the direction of what it looks at
        for (const Doll& d : m_dolls) {
            if (d.alive && !d.jester && (!near || d.d < near->d))
                near = &d;
        }
        const bool jesterNear = std::any_of(m_dolls.begin(), m_dolls.end(), [](const Doll& d) { return d.alive && d.jester && d.lit && d.d < 5.5f; });
        const float danger = near ? near->d - (near->crack > 0.0f ? 3.0f : 0.0f) : 99.0f;
        if (m_failed) {
            const float phase = m_beat / kBeat;
            in.action = m_beat > 0.3f && phase - std::floor(phase) < 0.12f && m_pressWait <= 0.0f;
            if (in.action)
                m_pressWait = 0.3f;
            goal = m_hand;
        } else if (m_carrying || (danger > 6.8f && m_ember >= 1.0f && m_finish < 0.0f)) {
            const Lantern* next = nullptr;
            for (const int i : {1, 0, 2, 3}) {
                if (!next && !m_lanterns[static_cast<size_t>(i)].lit)
                    next = &m_lanterns[static_cast<size_t>(i)];
            }
            const glm::vec3 source = kPumpkin + glm::vec3(0.0f, kPumpkinFlame, 0.0f);
            key = m_carrying ? 101 : 100;
            goal = m_carrying && next ? see(lanternHead(*next)) : see(source);
            wanted = m_carrying && next ? next->angle : 0.0f;
            if (m_carrying && m_batLamp >= 0 && m_batTime > kBatWarns + 0.3f && m_batTime < kBatGone - 0.05f) // out of the way of the bat
                goal += glm::vec2(goal.x > centre.x ? -60.0f : 60.0f, 165.0f);
            fastest = m_carrying ? 900.0f : 2200.0f;
            wantsHold = m_carrying || glm::distance(goal, m_hand) < 45.0f;
        } else if (near) {
            key = 200 + static_cast<int>(near - m_dolls.data());
            goal = see(dollChest(*near));
            wanted = dollAngle(*near);
            if (jesterNear && near->d > 5.0f) // rather nobody than the red one
                goal.y = 90.0f;
        }
        if (key >= 100 && std::abs(wanted - m_yaw) > 0.7f) // beside the picture: turn there first
            goal = {wanted > m_yaw ? 2.0f * centre.x : 0.0f, 330.0f};
        goal = glm::clamp(goal, glm::vec2(70.0f, 60.0f), glm::vec2(2.0f * centre.x - 70.0f, 640.0f));
    } else {
        if (m_act == Act::Enter && m_actTime > 0.8f) {
            goal = see(m_mirrors[static_cast<size_t>(m_hostMirror)].p + glm::vec3(0.0f, 4.0f, 0.0f));
            key = 300;
        } else if (m_act == Act::Shuffle || m_act == Act::Choose) {
            goal = see(m_mirrors[static_cast<size_t>(m_hostMirror)].p + glm::vec3(0.0f, 4.0f, 0.0f));
            key = 300;
            quick = 12.0f;
            wantsHold = m_act == Act::Choose && m_actReal > (m_cycle == 0 ? 0.55f : 0.95f) && glm::distance(goal, m_hand) < 40.0f;
        } else if (m_act == Act::Face && m_next < m_order.size()) {
            goal = see(facePoint(m_order[m_next]));
            key = 400 + static_cast<int>(m_next);
            quick = 11.0f;
        } else if (m_act == Act::Rays) {
            if (m_active == 1 && m_veil > 0.0f) {
                goal = see(kRayMirrors[1] + glm::vec3(0.0f, 4.6f, 3.0f));
                key = 500;
                wantsHold = glm::distance(goal, m_hand) < 60.0f;
            } else {
                goal = see(m_active == 2 ? m_host : kRayMirrors[static_cast<size_t>(m_active) + 1] + glm::vec3(0.0f, 3.0f, 0.0f));
                key = 510 + m_active;
            }
            const float off = wrappedAngle(m_mirrors[static_cast<size_t>(m_active)].turn - wishedTurn(m_active)) * m_sign[static_cast<size_t>(m_active)];
            if (m_actReal > 0.5f && std::abs(off) > 0.018f) {
                in.right = off > 0.0f;
                in.left = off < 0.0f;
            }
        }
    }

    m_pressWait -= m_real;
    if (key != m_seenKey) {
        m_seenKey = key;
        m_seenFor = 0.0f;
    }
    m_seenFor += m_real;
    if (m_seenFor > (key >= 400 && key < 500 ? 0.12f : m_round == 0 && m_paradeTime < 0.0f ? 0.3f : 0.2f) || key < 0)
        m_aimKey = key;
    if (m_aimKey == key) {
        glm::vec2 step = (goal - m_hand) * (1.0f - std::exp(-quick * m_real));
        const float most = fastest * m_real;
        if (glm::length(step) > most)
            step *= most / glm::length(step);
        m_hand += step;
    } else {
        wantsHold = wantsHold && (m_handHeld || precise);
    }
    const glm::vec2 ndc(m_hand.x / centre.x - 1.0f, 1.0f - m_hand.y / 360.0f);
    const glm::vec3 local(ndc.x / view.projection[0][0], ndc.y / view.projection[1][1], -1.0f);
    in.aim = {view.eye, glm::normalize(glm::transpose(glm::mat3(view.view)) * local)};
    in.pointer = m_hand;
    in.held = wantsHold;
    in.pressed = wantsHold && !m_handHeld;
    in.released = !wantsHold && m_handHeld;
    m_handHeld = wantsHold;
    return in;
}

} // namespace

std::unique_ptr<Attraction> makeGhostHouse() { return std::make_unique<GhostHouse>(); }

} // namespace park
