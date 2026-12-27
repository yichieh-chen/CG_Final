#include "core/ModelKit.h"
#include "park/Attraction.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

// The runaway coaster. In every round the real train runs on a track of its own around the building: first the
// player brakes and pumps, then leans, dashes and stops, then jumps.
namespace park {

namespace {

using namespace models;
using namespace models::kit;
using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kTwoPi = 6.2831853f;
constexpr float kNose = 4.5f;   // of the locomotive, ahead of the place of the train
constexpr float kTail = 20.0f;  // the end of the caboose, behind it
constexpr float kStart = 25.0f; // the whole train stands behind the seam of the track

const glm::vec3 kRed = srgb(0xE23B2E), kCream = srgb(0xFFF1D2), kGold = srgb(0xFFC22E), kBlue = srgb(0x2F6BE0), kNavy = srgb(0x1D2C66);
const glm::vec3 kWood = srgb(0xB9743C), kDarkWood = srgb(0x7F4A28), kSteel = srgb(0xC9D3DE), kIron = srgb(0x2E2440), kTeal = srgb(0x22B8A8);
const glm::vec3 kPink = srgb(0xFF4F9A), kOrange = srgb(0xFF7A1E);

glm::mat4 moved(const glm::vec3& p) { return glm::translate(glm::mat4(1.0f), p); }
glm::mat4 turned(float angle, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), angle, axis); }
glm::mat4 scaled(const glm::vec3& s) { return glm::scale(glm::mat4(1.0f), s); }
float eased(float t)
{
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
template <typename Build>
MeshPtr made(Build build)
{
    MeshData mesh;
    build(mesh);
    return std::make_shared<const MeshData>(std::move(mesh));
}

MeshData bar(const glm::vec3& a, const glm::vec3& b, float radius, const glm::vec3& color, int sides = 6)
{
    return tube({a, b}, {radius, radius}, sides, color);
}

std::vector<glm::vec2> starOutline(float radius, float inner, int points = 5)
{
    std::vector<glm::vec2> outline;
    for (int i = 0; i < 2 * points; ++i) {
        const float a = 0.5f * glm::pi<float>() + glm::pi<float>() * static_cast<float>(i) / static_cast<float>(points);
        outline.push_back((i % 2 ? inner : radius) * glm::vec2(std::cos(a), std::sin(a)));
    }
    return outline;
}

MeshData disc(float radius, float thick, int segments, const glm::vec3& color) // faces +Z
{
    MeshData mesh;
    mesh.append(cylinder(radius, radius, thick, segments, color), place({0.0f, 0.0f, -0.5f * thick}) * alongZ());
    return mesh;
}

// ---- The building ----------------------------------------------------------------------------------------------------

constexpr float kDeck = 3.2f;

// The little coaster on the building. x runs through the station, a loop stands in the middle of the deck.
const Track& smallTrack()
{
    static const Track track = [] {
        std::vector<ControlPoint> p;
        const auto add = [&p](float x, float y, float z, const glm::vec3& up = {0.0f, 1.0f, 0.0f}) { p.push_back({{x, y, z}, up}); };
        for (const float x : {9.0f, 3.0f, -3.0f, -9.0f})
            add(x, 5.6f, 11.5f);
        add(-15.5f, 5.8f, 9.0f, {0.3f, 1.0f, -0.2f});
        add(-18.0f, 7.0f, 2.0f, {0.4f, 1.0f, 0.0f});
        add(-17.0f, 9.5f, -6.0f, {0.4f, 1.0f, 0.1f});
        add(-12.0f, 13.5f, -12.0f, {0.2f, 1.0f, 0.3f});
        add(-4.0f, 19.5f, -14.5f);
        add(4.0f, 26.5f, -14.5f);
        add(10.5f, 31.0f, -12.5f, {0.0f, 1.0f, 0.2f});
        add(15.5f, 31.0f, -8.0f, {-0.4f, 1.0f, 0.2f});
        add(18.0f, 25.0f, -2.0f, {-0.5f, 1.0f, 0.0f});
        add(16.0f, 15.0f, 3.0f, {-0.6f, 1.0f, -0.4f});
        add(10.0f, 8.0f, 4.5f, {-0.2f, 1.0f, -0.2f});
        constexpr float kLoop = 6.4f;
        for (int i = 0; i <= 8; ++i) {
            const float a = 0.785398f * static_cast<float>(i);
            const glm::vec3 out(-std::sin(a), -std::cos(a), 0.0f);
            const glm::vec3 at = glm::vec3(1.0f, 6.2f + kLoop, 3.4f - 0.6f * static_cast<float>(i)) + kLoop * out;
            add(at.x, at.y, at.z, -out);
        }
        add(-7.5f, 6.8f, -2.6f, {0.2f, 1.0f, -0.2f});
        add(-12.0f, 7.4f, -5.5f, {0.6f, 1.0f, 0.0f});
        add(-8.0f, 7.4f, -9.0f, {0.0f, 1.0f, 0.5f});
        add(1.0f, 7.0f, -9.5f);
        add(11.0f, 6.4f, -8.5f, {0.0f, 1.0f, 0.4f});
        add(17.5f, 6.0f, -2.0f, {-0.5f, 1.0f, 0.2f});
        add(18.0f, 5.7f, 6.0f, {-0.5f, 1.0f, 0.0f});
        add(14.5f, 5.6f, 11.0f, {-0.3f, 1.0f, -0.3f});
        Track t;
        t.setCurveType(CurveType::BSpline);
        t.setPoints(std::move(p));
        return t;
    }();
    return track;
}
// Of the small track the dragon has torn out this part: the way down and the loop.
constexpr float kTornFrom = 0.43f, kTornTo = 0.72f;

MeshData smallRails(float from, float to)
{
    const Track& track = smallTrack();
    const float length = track.length();
    MeshData mesh;
    std::array<std::vector<glm::vec3>, 3> lines;
    const int count = static_cast<int>((to - from) * length / 0.9f);
    for (int i = 0; i <= count; ++i) {
        const Frame f = track.frameAt(length * glm::mix(from, to, static_cast<float>(i) / static_cast<float>(count)));
        lines[0].push_back(f.position + 0.8f * f.right);
        lines[1].push_back(f.position - 0.8f * f.right);
        lines[2].push_back(f.position - 0.75f * f.up);
        if (i % 2 == 0) {
            mesh.append(prism({{-1.0f, 0.0f}, {-0.2f, -0.85f}, {0.2f, -0.85f}, {1.0f, 0.0f}}, 0.22f, kCream), f.matrix());
        }
    }
    for (size_t k = 0; k < 3; ++k)
        mesh.append(tube(lines[k], std::vector<float>(lines[k].size(), k == 2 ? 0.3f : 0.2f), 6, k == 2 ? kRed : kGold));
    for (float s = from * length + 1.0f; s < to * length; s += 5.2f) { // columns down to the deck
        const Frame f = track.frameAt(s);
        const glm::vec3 top = f.position - 0.9f * f.up;
        if (f.up.y < 0.75f || top.y < kDeck + 1.0f || top.y - kDeck < 1.2f)
            continue;
        mesh.append(bar({top.x, kDeck, top.z}, top, 0.26f, kCream));
        mesh.append(cylinder(0.6f, 0.45f, 0.4f, 8, kRed), place({top.x, kDeck, top.z}));
        if (top.y > 14.0f) { // leaning struts for the tall ones
            const glm::vec3 side = glm::normalize(glm::vec3(f.right.x, 0.0f, f.right.z));
            const glm::vec3 foot = glm::vec3(top.x, kDeck, top.z) + 3.0f * side;
            if (glm::length(glm::vec2(foot.x, foot.z)) < 20.5f)
                mesh.append(bar(foot, top - glm::vec3(0.0f, 2.0f, 0.0f), 0.2f, kCream));
        }
    }
    return mesh;
}

MeshData deckMesh()
{
    MeshData mesh;
    mesh.append(lathe({{19.6f, 1.5f}, {21.6f, 1.9f}, {21.9f, 2.5f}, {21.6f, kDeck}, {0.0f, kDeck}}, 28, kDarkWood));
    for (int i = 0; i < 17; ++i) { // planks in two woods
        const float x = -20.0f + 2.5f * static_cast<float>(i);
        const float half = std::sqrt(std::max(21.0f * 21.0f - (std::abs(x) + 1.2f) * (std::abs(x) + 1.2f), 1.0f));
        mesh.append(bevelBox({1.16f, 0.12f, half}, 0.06f, i % 2 ? kWood : 0.82f * kWood), place({x, kDeck + 0.04f, 0.0f}));
    }
    for (int i = 0; i < 28; ++i) { // a striped skirt with scallops
        const float a = kTwoPi * (static_cast<float>(i) + 0.5f) / 28.0f;
        const glm::vec3 color = i % 2 ? kCream : kRed;
        MeshData cloth = prism({{-2.4f, 1.0f}, {-2.4f, -0.4f}, {-1.6f, -1.2f}, {0.0f, -1.6f}, {1.6f, -1.2f}, {2.4f, -0.4f}, {2.4f, 1.0f}}, 0.3f, color);
        mesh.append(cloth, turned(a, {0.0f, 1.0f, 0.0f}) * moved({0.0f, 1.7f, 21.75f}));
    }
    for (int i = 0; i < 14; ++i) { // piles in the sea, posts and a rope on the edge
        const float a = kTwoPi * static_cast<float>(i) / 14.0f;
        const glm::vec3 out(std::sin(a), 0.0f, std::cos(a));
        mesh.append(cylinder(0.85f, 0.75f, 9.5f, 9, kDarkWood), place(18.6f * out + glm::vec3(0.0f, -7.6f, 0.0f)));
        mesh.append(cylinder(1.05f, 1.05f, 0.5f, 9, kCream), place(18.6f * out + glm::vec3(0.0f, 0.5f, 0.0f)));
        if (std::abs(a) < 0.5f || a > kTwoPi - 0.5f)
            continue; // the steps to the railway
        const glm::vec3 foot = 20.8f * out + glm::vec3(0.0f, kDeck, 0.0f);
        mesh.append(cylinder(0.32f, 0.26f, 1.7f, 8, kRed), place(foot));
        mesh.append(ellipsoid(glm::vec3(0.42f), 8, kGold), place(foot + glm::vec3(0.0f, 1.95f, 0.0f)));
        const float b = kTwoPi * static_cast<float>(i + 1) / 14.0f;
        const glm::vec3 next = 20.8f * glm::vec3(std::sin(b), 0.0f, std::cos(b)) + glm::vec3(0.0f, kDeck, 0.0f);
        if (i < 13)
            mesh.append(tube({foot + glm::vec3(0.0f, 1.5f, 0.0f), 0.5f * (foot + next) + glm::vec3(0.0f, 0.8f, 0.0f), next + glm::vec3(0.0f, 1.5f, 0.0f)}, {0.13f, 0.13f, 0.13f}, 5, kCream));
    }
    return mesh;
}

// Hall with a striped barrel roof, a ticket booth and the lift tower.
MeshData stationMesh()
{
    MeshData mesh;
    mesh.append(bevelBox({11.0f, 0.7f, 2.0f}, 0.15f, kBlue), place({0.0f, kDeck + 0.7f, 15.4f}));
    mesh.append(bevelBox({11.2f, 0.16f, 2.2f}, 0.08f, kGold), place({0.0f, kDeck + 1.4f, 15.4f}));
    for (int i = 0; i < 3; ++i)
        mesh.append(bevelBox({3.0f, 0.24f, 0.6f}, 0.06f, kCream), place({0.0f, kDeck + 0.25f + 0.42f * static_cast<float>(2 - i), 17.8f + 0.9f * static_cast<float>(i)}));
    for (const float x : {-10.0f, -3.6f, 3.6f, 10.0f}) {
        for (const float z : {8.2f, 16.6f}) {
            mesh.append(lathe({{0.75f, 0.0f}, {0.75f, 0.5f}, {0.42f, 0.8f}, {0.36f, 7.0f}, {0.7f, 7.6f}, {0.7f, 8.0f}}, 10, kCream), place({x, kDeck + (z > 10.0f ? 1.3f : 0.0f), z}));
            mesh.append(cylinder(0.5f, 0.5f, 0.9f, 10, kRed), place({x, kDeck + 3.6f, z}));
        }
    }
    constexpr int kStripes = 12;
    for (int i = 0; i < kStripes; ++i) {
        std::vector<glm::vec2> arch;
        for (int k = 0; k <= 12; ++k) {
            const float a = glm::pi<float>() * static_cast<float>(k) / 12.0f;
            arch.push_back({5.9f * std::cos(a), 4.2f * std::sin(a)});
        }
        for (int k = 12; k >= 0; --k) {
            const float a = glm::pi<float>() * static_cast<float>(k) / 12.0f;
            arch.push_back({5.3f * std::cos(a), 3.6f * std::sin(a) - 0.1f});
        }
        const float width = 23.0f / kStripes;
        const float x = -11.5f + width * (static_cast<float>(i) + 0.5f);
        const glm::vec3 color = i % 2 ? kCream : kRed;
        mesh.append(prism(arch, width, color, 30.0f), place({x, kDeck + 9.0f, 12.4f}, {0.0f, 90.0f, 0.0f}));
        for (const float z : {6.6f, 18.2f}) // scallops
            mesh.append(prism({{-0.96f, 0.2f}, {-0.96f, -0.5f}, {-0.5f, -1.0f}, {0.5f, -1.0f}, {0.96f, -0.5f}, {0.96f, 0.2f}}, 0.35f, color), place({x, kDeck + 9.0f, z}));
    }
    // The booth
    const glm::mat4 booth = place({-15.4f, kDeck, 13.6f}, {0.0f, -38.0f, 0.0f});
    mesh.append(lathe({{2.2f, 0.0f}, {2.2f, 0.5f}, {1.9f, 0.7f}, {1.9f, 4.4f}, {2.3f, 4.7f}, {2.3f, 5.0f}}, 8, kTeal), booth);
    for (int i = 0; i < 8; ++i) {
        MeshData gore;
        const float a = kTwoPi * static_cast<float>(i) / 8.0f, b = a + kTwoPi / 8.0f;
        addPolygon(gore, {{2.9f * std::sin(a), 4.9f, 2.9f * std::cos(a)}, {2.9f * std::sin(b), 4.9f, 2.9f * std::cos(b)}, {0.0f, 7.6f, 0.0f}}, i % 2 ? kCream : kPink);
        mesh.append(gore, booth);
    }
    mesh.append(ellipsoid(glm::vec3(0.5f), 10, kGold), booth * moved({0.0f, 7.8f, 0.0f}));
    mesh.append(prism({{-1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.5f}, {0.5f, 2.0f}, {-0.5f, 2.0f}, {-1.0f, 1.5f}}, 0.3f, kCream), booth * moved({0.0f, 2.1f, 1.78f}));
    mesh.append(glowing(prism({{-0.75f, 0.2f}, {0.75f, 0.2f}, {0.75f, 1.4f}, {0.4f, 1.75f}, {-0.4f, 1.75f}, {-0.75f, 1.4f}}, 0.4f, srgb(0x9FDCEB)), Glow::Window), booth * moved({0.0f, 2.1f, 1.8f}));
    // The lift tower: four legs, rings and crosses
    const glm::vec3 middle(12.5f, kDeck, -14.0f);
    const auto leg = [&](int k, float t) {
        const float w = glm::mix(3.6f, 2.1f, t);
        return middle + glm::vec3((k == 0 || k == 3) ? w : -w, 29.0f * t, k < 2 ? w : -w);
    };
    for (int k = 0; k < 4; ++k) {
        mesh.append(bar(leg(k, 0.0f), leg(k, 1.0f), 0.42f, kRed, 8));
        for (int level = 0; level < 5; ++level) {
            const float a = static_cast<float>(level) / 5.0f, b = a + 0.2f;
            mesh.append(bar(leg(k, b), leg((k + 1) % 4, b), 0.24f, kCream));
            mesh.append(bar(leg(k, a), leg((k + 1) % 4, b), 0.17f, kCream));
            mesh.append(bar(leg((k + 1) % 4, a), leg(k, b), 0.17f, kCream));
        }
    }
    return mesh;
}

MeshData towerRoof() // turns when the ride runs; origin on top of the tower
{
    MeshData mesh;
    mesh.append(lathe({{3.2f, 0.0f}, {4.3f, 0.3f}, {4.3f, 0.8f}, {3.6f, 1.0f}}, 12, kBlue));
    for (int i = 0; i < 6; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / 6.0f;
        mesh.append(bar({3.4f * std::sin(a), 0.9f, 3.4f * std::cos(a)}, {3.4f * std::sin(a), 4.4f, 3.4f * std::cos(a)}, 0.2f, kGold));
    }
    for (int i = 0; i < 12; ++i) { // a striped onion
        const float a = kTwoPi * static_cast<float>(i) / 12.0f, b = a + kTwoPi / 12.0f;
        const std::array<glm::vec2, 5> profile{{{4.9f, 4.2f}, {4.2f, 5.8f}, {2.2f, 7.4f}, {0.8f, 9.4f}, {0.0f, 11.6f}}};
        MeshData gore;
        const auto at = [](const glm::vec2& p, float angle) { return glm::vec3(p.x * std::sin(angle), p.y, p.x * std::cos(angle)); };
        for (size_t k = 0; k + 1 < profile.size(); ++k) {
            if (profile[k + 1].x > 0.0f)
                addPolygon(gore, {at(profile[k], a), at(profile[k], b), at(profile[k + 1], b), at(profile[k + 1], a)}, i % 2 ? kCream : kRed);
            else
                addPolygon(gore, {at(profile[k], a), at(profile[k], b), at(profile[k + 1], a)}, i % 2 ? kCream : kRed);
        }
        addPolygon(gore, {at(profile[0], b), at(profile[0], a), {0.0f, 4.4f, 0.0f}}, kNavy);
        mesh.append(gore);
    }
    mesh.append(ellipsoid(glm::vec3(0.6f), 10, kGold), place({0.0f, 11.7f, 0.0f}));
    mesh.append(bar({0.0f, 11.7f, 0.0f}, {0.0f, 15.6f, 0.0f}, 0.14f, kCream));
    return mesh;
}

MeshData signBoard() // faces +Z, hangs at the origin
{
    MeshData mesh;
    std::vector<glm::vec2> outline{{-10.8f, -2.4f}, {10.8f, -2.4f}, {11.6f, 0.0f}, {10.8f, 2.4f}};
    for (int i = 1; i < 8; ++i) {
        const float a = glm::pi<float>() * static_cast<float>(i) / 8.0f;
        outline.push_back({5.6f * std::cos(a), 2.4f + 2.3f * std::sin(a)});
    }
    outline.push_back({-10.8f, 2.4f});
    outline.push_back({-11.6f, 0.0f});
    std::vector<glm::vec2> rim = outline;
    for (glm::vec2& p : rim)
        p *= glm::vec2(1.05f, 1.13f);
    mesh.append(prism(rim, 0.7f, kGold));
    mesh.append(prism(outline, 1.0f, kNavy));
    mesh.append(prism(starOutline(1.25f, 0.55f), 1.5f, kGold), place({0.0f, 3.2f, 0.0f}));
    for (const float x : {-6.0f, 6.0f})
        mesh.append(bar({x, -5.0f, -0.6f}, {x, 0.0f, -0.6f}, 0.3f, kIron));
    return mesh;
}

// COASTER in blocks; index -1 gives all but the O, which hangs loose while the ride is a ruin.
MeshData signLetters(bool loose)
{
    constexpr std::array<std::array<const char*, 7>, 7> kLetters{{
        {{".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
        {{".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
        {{".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
        {{".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
        {{"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
        {{"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
        {{"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
    }};
    constexpr float kCell = 0.5f;
    MeshData mesh;
    for (size_t k = 0; k < kLetters.size(); ++k) {
        if ((k == 1) != loose)
            continue;
        const float left = loose ? -2.5f * kCell : 2.95f * (static_cast<float>(k) - 3.0f) - 2.5f * kCell;
        for (int row = 0; row < 7; ++row) {
            const char* line = kLetters[k][static_cast<size_t>(row)];
            for (int from = 0; from < 5; ++from) {
                if (line[from] != '#')
                    continue;
                int to = from;
                while (to + 1 < 5 && line[to + 1] == '#')
                    ++to;
                const float x = left + kCell * 0.5f * static_cast<float>(from + to + 1);
                mesh.append(box({0.5f * kCell * static_cast<float>(to - from + 1) + 0.02f, 0.5f * kCell + 0.02f, 0.3f}, glm::vec3(1.0f)),
                            place({x, kCell * (3.0f - static_cast<float>(row)), 0.0f}));
                from = to;
            }
        }
    }
    return mesh;
}

// Lamps in two sets that take turns.
MeshData bulbs(int set)
{
    MeshData mesh;
    int i = 0;
    const auto lamp = [&](const glm::vec3& p, float r) {
        if (i++ % 2 == set)
            mesh.append(ellipsoid(glm::vec3(r), 6, glm::vec3(1.0f)), moved(p));
    };
    for (int k = 0; k < 24; ++k) // along the front of the roof
        lamp({-11.5f + static_cast<float>(k), kDeck + 9.35f, 18.6f}, 0.26f);
    for (int k = 0; k < 56; ++k) { // around the deck
        const float a = kTwoPi * static_cast<float>(k) / 56.0f;
        lamp({22.0f * std::sin(a), 2.95f, 22.0f * std::cos(a)}, 0.3f);
    }
    for (int leg = 0; leg < 4; ++leg) { // up the tower
        for (int k = 1; k < 9; ++k) {
            const float t = static_cast<float>(k) / 9.0f, w = glm::mix(3.6f, 2.1f, t) + 0.45f;
            lamp({12.5f + ((leg == 0 || leg == 3) ? w : -w), kDeck + 29.0f * t, -14.0f + (leg < 2 ? w : -w)}, 0.36f);
        }
    }
    return mesh;
}

MeshData cartMesh(bool first) // 3 long, on the rail plane, faces +Z
{
    MeshData mesh;
    const glm::vec3 color = first ? kRed : kTeal;
    mesh.append(bevelBox({1.15f, 0.2f, 1.5f}, 0.08f, kIron), place({0.0f, 0.45f, 0.0f}));
    mesh.append(prism({{-1.45f, 0.6f}, {1.5f, 0.6f}, {1.75f, 1.1f}, {1.3f, 1.75f}, {0.5f, 1.6f}, {-0.9f, 1.5f}, {-1.4f, 2.5f}, {-1.7f, 2.4f}}, 2.3f, color), place({0.0f, 0.0f, 0.0f}, {0.0f, -90.0f, 0.0f}));
    mesh.append(bevelBox({1.2f, 0.12f, 1.5f}, 0.05f, kGold), place({0.0f, 1.0f, 0.0f}));
    for (const float x : {-0.55f, 0.55f}) { // two guests, hands up
        mesh.append(ellipsoid({0.36f, 0.5f, 0.34f}, 8, x < 0.0f ? kBlue : kPink), place({x, 1.9f, -0.5f}));
        mesh.append(ellipsoid(glm::vec3(0.34f), 8, srgb(0xF2BE94)), place({x, 2.6f, -0.5f}));
        for (const float s : {-1.0f, 1.0f})
            mesh.append(bar({x + 0.28f * s, 2.1f, -0.45f}, {x + 0.42f * s, 3.1f, -0.2f}, 0.1f, srgb(0xF2BE94), 5));
    }
    if (first) { // a bull's head
        appendPair(mesh, tube({{0.5f, 1.6f, 1.4f}, {1.1f, 1.9f, 1.6f}, {1.3f, 2.5f, 1.8f}}, {0.22f, 0.17f, 0.0f}, 6, kCream), glm::mat4(1.0f));
        appendPair(mesh, ellipsoid({0.26f, 0.3f, 0.15f}, 8, kCream), place({0.5f, 1.35f, 1.66f}));
        appendPair(mesh, ellipsoid({0.11f, 0.14f, 0.1f}, 6, kIron), place({0.46f, 1.32f, 1.8f}));
    }
    return mesh;
}

MeshData pennant() // along +Z, on a pole of 5
{
    MeshData mesh;
    mesh.append(bar({0.0f, 0.0f, 0.0f}, {0.0f, 5.0f, 0.0f}, 0.13f, kCream));
    MeshData cloth;
    addPolygon(cloth, {{0.03f, 2.9f, 0.1f}, {0.03f, 3.9f, 3.3f}, {0.03f, 4.9f, 0.1f}}, glm::vec3(1.0f));
    addPolygon(cloth, {{-0.03f, 4.9f, 0.1f}, {-0.03f, 3.9f, 3.3f}, {-0.03f, 2.9f, 0.1f}}, glm::vec3(1.0f));
    mesh.append(cloth);
    return mesh;
}

// ---- What stands on the tracks -----------------------------------------------------------------------------------------
// Models of obstacles: +Z looks at the train that comes, +X is to the right of its driver, y = 0 the top of the rails.

const MeshPtr& chevronMesh() // points to +X
{
    static const MeshPtr mesh = made([](MeshData& m) {
        m.append(bevelBox({2.6f, 1.5f, 0.14f}, 0.1f, glm::vec3(1.0f, 0.05f, 0.03f)));
        for (const float z : {-0.18f, 0.18f}) {
            for (const float x : {-1.35f, 0.25f})
                m.append(prism({{x - 0.4f, -1.05f}, {x + 0.35f, -1.05f}, {x + 1.15f, 0.0f}, {x + 0.35f, 1.05f}, {x - 0.4f, 1.05f}, {x + 0.4f, 0.0f}}, 0.1f, glm::vec3(1.0f, 0.95f, 0.8f)), moved({0.0f, 0.0f, z}));
        }
    });
    return mesh;
}

const MeshPtr& postsMesh() // two posts and a girder over the track
{
    static const MeshPtr mesh = made([](MeshData& m) {
        for (const float x : {-9.0f, 9.0f}) {
            m.append(cylinder(1.0f, 0.75f, 33.0f, 9, kDarkWood), place({x, -18.0f, 0.0f}));
            for (int i = 0; i < 5; ++i)
                m.append(cylinder(0.98f, 0.98f, 1.3f, 9, i % 2 ? kCream : kRed), place({x, 1.0f + 2.6f * static_cast<float>(i), 0.0f}));
            m.append(ellipsoid(glm::vec3(1.1f), 10, kGold), moved({x, 15.4f, 0.0f}));
        }
        m.append(bevelBox({9.4f, 0.9f, 0.8f}, 0.2f, kRed), moved({0.0f, 13.4f, 0.0f}));
        m.append(bevelBox({9.5f, 0.25f, 0.95f}, 0.08f, kGold), moved({0.0f, 13.4f, 0.0f}));
    });
    return mesh;
}

const MeshPtr& blockMesh() // hangs on the +X side; its edge is as a leaning train
{
    static const MeshPtr mesh = made([](MeshData& m) {
        const auto edge = [](float y) { return 1.1f + 2.7f * (12.5f - y) / 8.5f; }; // where it begins at a height
        constexpr int kBands = 6;
        for (int i = 0; i < kBands; ++i) {
            const float low = 4.0f + 8.5f * static_cast<float>(i) / kBands, high = low + 8.5f / kBands;
            m.append(prism({{edge(low), low}, {8.1f, low}, {8.1f, high}, {edge(high), high}}, 1.8f, i % 2 ? srgb(0xFFD21E) : kIron));
        }
        for (const float z : {-1.0f, 1.0f}) { // the way past it
            m.append(prism({{7.4f, 7.2f}, {7.4f, 9.4f}, {5.4f, 9.4f}, {5.4f, 10.8f}, {2.6f, 8.3f}, {5.4f, 5.8f}, {5.4f, 7.2f}}, 0.25f, kCream), moved({0.0f, 0.0f, z}));
        }
    });
    return mesh;
}

const MeshPtr& gloveBoxMesh() // on the +X side
{
    static const MeshPtr mesh = made([](MeshData& m) {
        m.append(cylinder(1.5f, 1.1f, 20.0f, 9, kDarkWood), place({14.0f, -18.0f, 0.0f}));
        m.append(bevelBox({3.0f, 3.4f, 3.0f}, 0.35f, kBlue), moved({14.0f, 5.4f, 0.0f}));
        m.append(bevelBox({3.15f, 0.4f, 3.15f}, 0.1f, kGold), moved({14.0f, 8.4f, 0.0f}));
        m.append(bevelBox({3.15f, 0.4f, 3.15f}, 0.1f, kGold), moved({14.0f, 2.4f, 0.0f}));
        for (const float z : {-3.05f, 3.05f})
            m.append(prism(starOutline(2.1f, 0.95f), 0.3f, kGold), moved({14.0f, 5.4f, z}));
        m.append(ellipsoid({0.5f, 0.9f, 0.9f}, 8, kRed), moved({14.6f, 9.4f, 0.0f}));
    });
    return mesh;
}

const MeshPtr& gloveMesh() // strikes towards -X; the knuckles are at the origin
{
    static const MeshPtr mesh = made([](MeshData& m) {
        const glm::vec3 red = srgb(0xF02A22);
        m.append(ellipsoid({2.3f, 2.3f, 2.1f}, 16, red), moved({2.2f, 0.0f, 0.0f}));
        m.append(ellipsoid({1.5f, 0.9f, 0.9f}, 12, red), moved({2.4f, 1.0f, 1.9f}));
        m.append(cylinder(1.7f, 1.95f, 1.5f, 14, kCream), place({5.6f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}));
        m.append(cylinder(1.78f, 1.86f, 0.4f, 14, red), place({5.1f, 0.0f, 0.0f}, {0.0f, 0.0f, 90.0f}));
    });
    return mesh;
}

const MeshPtr& springMesh() // from the origin 1 unit along +X
{
    static const MeshPtr mesh = made([](MeshData& m) {
        std::vector<glm::vec3> p;
        for (int i = 0; i <= 50; ++i) {
            const float t = static_cast<float>(i) / 50.0f;
            p.push_back({10.0f * t, 1.0f * std::cos(5.0f * kTwoPi * t), 1.0f * std::sin(5.0f * kTwoPi * t)});
        }
        m.append(tube(p, std::vector<float>(p.size(), 0.24f), 6, kSteel), scaled({0.1f, 1.0f, 1.0f}));
    });
    return mesh;
}

// The sheet of a paper wall: whole, or with a ragged hole and flaps that hang out on the far side.
const MeshPtr& paperMesh(bool torn)
{
    const auto build = [](bool hole) {
        return made([hole](MeshData& m) {
            constexpr int kSpokes = 32;
            const auto rim = [](float a) {
                const glm::vec2 d(std::cos(a), std::sin(a));
                return glm::vec2(0.0f, 6.0f) + d * (6.4f / std::max(std::abs(d.x) / 1.2f, std::abs(d.y)));
            };
            constexpr std::array<float, 5> kRings{{0.0f, 0.24f, 0.48f, 0.72f, 1.0f}};
            for (int i = 0; i < kSpokes; ++i) {
                const float a = kTwoPi * static_cast<float>(i) / kSpokes, b = kTwoPi * static_cast<float>(i + 1) / kSpokes;
                for (size_t k = hole ? 3 : 0; k + 1 < kRings.size(); ++k) {
                    const auto at = [&](float angle, float r, int spoke, float z) {
                        if (hole && k == 3 && r < 0.8f)
                            r = spoke % 2 ? 0.62f : 0.86f;
                        return glm::vec3(glm::mix(glm::vec2(0.0f, 6.0f), rim(angle), r), z);
                    };
                    const glm::vec3 color = k % 2 ? kCream : kRed;
                    std::vector<glm::vec3> front{at(a, kRings[k], i, 0.06f), at(a, kRings[k + 1], i, 0.06f), at(b, kRings[k + 1], i + 1, 0.06f)};
                    if (k > 0)
                        front.push_back(at(b, kRings[k], i + 1, 0.06f));
                    std::vector<glm::vec3> back;
                    for (size_t q = front.size(); q-- > 0;)
                        back.push_back({front[q].x, front[q].y, -0.06f});
                    addPolygon(m, front, color);
                    addPolygon(m, back, kCream);
                }
                if (hole && i % 3 == 0) {
                    const glm::vec2 root = glm::mix(glm::vec2(0.0f, 6.0f), rim(a), 0.86f), other = glm::mix(glm::vec2(0.0f, 6.0f), rim(b), 0.74f);
                    const glm::vec2 tip = glm::mix(glm::vec2(0.0f, 6.0f), rim(a), 0.72f);
                    addPolygon(m, {{root, 0.0f}, {other, 0.0f}, {tip, -2.6f}}, kCream);
                    addPolygon(m, {{tip, -2.6f}, {other, 0.0f}, {root, 0.0f}}, kCream);
                }
            }
        });
    };
    static const MeshPtr whole = build(false), broken = build(true);
    return torn ? broken : whole;
}

const MeshPtr& hammerPostMesh() // on the +X side
{
    static const MeshPtr mesh = made([](MeshData& m) {
        for (const float z : {-1.7f, 1.7f}) {
            m.append(cylinder(1.1f, 0.8f, 24.0f, 9, kDarkWood), place({12.0f, -18.0f, z}));
            m.append(ellipsoid(glm::vec3(0.95f), 10, kGold), moved({12.0f, 6.6f, z}));
        }
        m.append(cylinder(0.6f, 0.6f, 5.0f, 10, kSteel), place({12.0f, 4.6f, -2.5f}, {90.0f, 0.0f, 0.0f}));
        m.append(bevelBox({2.6f, 0.5f, 3.4f}, 0.2f, kBlue), moved({12.5f, 0.6f, 0.0f}));
    });
    return mesh;
}

const MeshPtr& hammerMesh() // turns around Z at the origin; lies along -X, its head 12 away
{
    static const MeshPtr mesh = made([](MeshData& m) {
        m.append(bar({1.5f, 0.0f, 0.0f}, {-11.0f, 0.0f, 0.0f}, 0.7f, kWood, 10));
        m.append(lathe({{2.7f, -4.0f}, {3.1f, -3.6f}, {3.1f, -2.6f}, {2.8f, -2.4f}, {2.8f, 2.4f}, {3.1f, 2.6f}, {3.1f, 3.6f}, {2.7f, 4.0f}}, 18, kRed), moved({-12.0f, 0.0f, 0.0f}));
        for (const float y : {-3.1f, 3.1f})
            m.append(cylinder(3.22f, 3.22f, 0.7f, 18, kGold), place({-12.0f, y - 0.35f, 0.0f}));
        m.append(cylinder(2.9f, 2.9f, 1.4f, 18, kCream), place({-12.0f, -0.7f, 0.0f}));
    });
    return mesh;
}

const MeshPtr& whaleMesh() // about 25 long, swims along +Z
{
    static const MeshPtr mesh = made([](MeshData& m) {
        const glm::vec3 blue = srgb(0x2E63C8), belly = srgb(0xF6EBD2);
        MeshData body;
        body.append(lathe({{0.0f, 0.0f}, {1.0f, 0.8f}, {2.0f, 5.0f}, {3.7f, 10.0f}, {4.7f, 15.0f}, {4.6f, 19.0f}, {3.6f, 22.0f}, {1.8f, 23.8f}, {0.0f, 24.3f}}, 20, blue), moved({0.0f, 0.0f, -13.0f}) * alongZ());
        for (Vertex& v : body.vertices) {
            v.position.y *= 0.88f;
            if (v.position.y < -0.7f && v.position.z > -8.0f)
                v.color = belly;
        }
        m.append(body);
        for (int i = -3; i <= 3; ++i) // grooves of the throat
            m.append(tube({{0.8f * static_cast<float>(i), -3.5f + 0.09f * static_cast<float>(i * i), 0.0f}, {0.9f * static_cast<float>(i), -3.95f + 0.13f * static_cast<float>(i * i), 4.0f}, {0.7f * static_cast<float>(i), -3.0f + 0.1f * static_cast<float>(i * i), 8.6f}}, {0.1f, 0.13f, 0.1f}, 5, srgb(0xC8B79A)));
        appendPair(m, prism({{0.0f, 0.0f}, {2.6f, -1.9f}, {5.4f, -4.4f}, {6.0f, -3.2f}, {4.0f, 0.4f}, {0.8f, 2.2f}}, 0.55f, blue), place({-0.4f, 0.4f, -11.5f}, {128.0f, 0.0f, 0.0f})); // flukes
        appendPair(m, prism({{0.0f, 1.6f}, {0.0f, -1.6f}, {4.6f, -4.4f}, {6.0f, -4.2f}, {5.0f, -1.6f}}, 0.55f, blue), place({3.6f, -1.6f, 3.0f}, {90.0f, 0.0f, -18.0f}));
        appendPair(m, ellipsoid({0.35f, 0.8f, 0.8f}, 10, kCream), place({4.1f, 0.7f, 6.6f}, {0.0f, -14.0f, 0.0f}));
        appendPair(m, ellipsoid({0.3f, 0.45f, 0.45f}, 8, kIron), place({4.38f, 0.7f, 6.8f}, {0.0f, -14.0f, 0.0f}));
        m.append(tube({{4.3f, -0.7f, 7.0f}, {3.4f, -1.2f, 9.2f}, {0.0f, -1.3f, 11.0f}, {-3.4f, -1.2f, 9.2f}, {-4.3f, -0.7f, 7.0f}}, {0.1f, 0.2f, 0.2f, 0.2f, 0.1f}, 5, kIron)); // the smile
    });
    return mesh;
}

const MeshPtr& starMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) { m.append(prism(starOutline(1.6f, 0.75f), 0.7f, glm::vec3(1.0f, 0.72f, 0.08f))); });
    return mesh;
}

const MeshPtr& lampMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) { m.append(ellipsoid(glm::vec3(1.0f), 12, glm::vec3(1.0f))); });
    return mesh;
}

const MeshPtr& lampPostMesh() // the lamp belongs 5.4 above the rails
{
    static const MeshPtr mesh = made([](MeshData& m) {
        m.append(cylinder(0.45f, 0.35f, 22.0f, 8, kCream), moved({0.0f, -18.0f, 0.0f}));
        m.append(disc(1.7f, 0.5f, 18, kIron), moved({0.0f, 5.4f, -0.2f}));
        m.append(bevelBox({1.5f, 0.35f, 0.9f}, 0.1f, kRed), moved({0.0f, 7.3f, 0.3f}));
    });
    return mesh;
}

const MeshPtr& brickWallMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) {
        for (int row = 0; row < 10; ++row) {
            for (int k = -4; k <= 4; ++k) {
                const float x = 3.4f * static_cast<float>(k) + (row % 2 ? 1.7f : 0.0f);
                if (std::abs(x) > 13.7f)
                    continue;
                const float shade = 0.75f + 0.25f * std::sin(17.0f * static_cast<float>(row * 9 + k));
                m.append(bevelBox({1.62f, 0.92f, 1.5f}, 0.2f, shade * srgb(0x8C5AA8)), moved({x, -1.5f + 1.95f * static_cast<float>(row), 0.0f}));
            }
        }
        for (const float x : {-15.6f, 15.6f}) { // towers with tops
            m.append(cylinder(2.7f, 2.3f, 36.0f, 12, srgb(0x5B3A78)), place({x, -18.0f, 0.0f}));
            m.append(lathe({{2.9f, 0.0f}, {3.1f, 1.2f}, {3.1f, 2.0f}, {0.0f, 6.0f}}, 12, kRed), place({x, 17.5f, 0.0f}));
        }
        for (int k = -4; k <= 4; ++k)
            m.append(bevelBox({1.0f, 1.1f, 1.6f}, 0.2f, srgb(0x5B3A78)), moved({3.0f * static_cast<float>(k), 18.6f, 0.0f}));
        // The face of the dragon
        appendPair(m, prism({{-2.6f, -0.4f}, {2.4f, 1.6f}, {2.6f, 2.8f}, {-2.6f, 1.0f}}, 1.2f, kIron), moved({5.0f, 12.6f, 1.6f}));
        m.append(prism({{-7.5f, 5.4f}, {-6.0f, 2.6f}, {-3.0f, 0.8f}, {3.0f, 0.8f}, {6.0f, 2.6f}, {7.5f, 5.4f}, {4.0f, 4.6f}, {-4.0f, 4.6f}}, 0.8f, kIron), moved({0.0f, 0.0f, 1.5f}));
        for (int k = -3; k <= 3; ++k)
            m.append(prism({{-0.8f, 0.0f}, {0.0f, -1.9f}, {0.8f, 0.0f}}, 0.7f, kCream), moved({1.75f * static_cast<float>(k), 4.7f + 0.08f * static_cast<float>(k * k), 1.9f}));
    });
    return mesh;
}
constexpr std::array<glm::vec3, 3> kWeak{{{-5.4f, 11.2f, 2.2f}, {5.4f, 11.2f, 2.2f}, {0.0f, 2.8f, 2.4f}}};

const MeshPtr& weakMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) {
        m.append(disc(2.0f, 0.5f, 20, {1.0f, 0.1f, 0.05f}));
        m.append(disc(1.35f, 0.7f, 20, {1.0f, 0.95f, 0.8f}));
        m.append(disc(0.7f, 0.9f, 16, {1.0f, 0.1f, 0.05f}));
    });
    return mesh;
}

const MeshPtr& brickMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) { m.append(bevelBox({1.62f, 0.92f, 1.5f}, 0.25f, srgb(0x8C5AA8))); });
    return mesh;
}

constexpr float kFireRadius = 9.5f;
const MeshPtr& fireRingMesh() // around the way of the train, faces +Z
{
    static const MeshPtr mesh = made([](MeshData& m) {
        std::vector<glm::vec2> profile;
        for (int i = 0; i <= 8; ++i)
            profile.push_back({kFireRadius + 0.9f * std::cos(kTwoPi * static_cast<float>(i) / 8.0f), 0.9f * std::sin(kTwoPi * static_cast<float>(i) / 8.0f)});
        profile.back() = profile.front();
        m.append(lathe(profile, 32, srgb(0x5B2A2A)), alongZ());
        for (int i = 0; i < 12; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 12.0f;
            m.append(bevelBox({0.7f, 1.2f, 1.2f}, 0.2f, kGold), turned(a, {0.0f, 0.0f, 1.0f}) * moved({kFireRadius, 0.0f, 0.0f}));
        }
    });
    return mesh;
}
const MeshPtr& flamesMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) {
        for (int i = 0; i < 24; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / 24.0f;
            const float length = 2.4f + 1.5f * std::abs(std::sin(5.3f * static_cast<float>(i)));
            const glm::mat4 at = turned(a, {0.0f, 0.0f, 1.0f}) * moved({kFireRadius, 0.0f, 0.0f}) * turned(-1.35f, {0.0f, 0.0f, 1.0f});
            m.append(tube({{0.0f, -0.3f, 0.0f}, {0.0f, 0.8f, 0.0f}, {0.5f, 0.3f + 0.6f * length, 0.0f}, {0.3f, 0.3f + length, 0.0f}}, {0.7f, 1.0f, 0.6f, 0.0f}, 7, glm::vec3(1.0f)), at);
        }
    });
    return mesh;
}

const MeshPtr& brokenEndMesh() // of the rails; +Z is towards the gap
{
    static const MeshPtr mesh = made([](MeshData& m) {
        for (const float x : {-2.5f, 2.5f}) {
            m.append(tube({{x, -0.3f, -1.0f}, {x, -0.2f, 1.2f}, {1.15f * x, 0.6f, 2.8f}, {1.4f * x, 2.1f, 3.8f}}, {0.34f, 0.34f, 0.3f, 0.16f}, 6, kSteel));
            m.append(bevelBox({0.45f, 0.35f, 2.2f}, 0.1f, kDarkWood), place({0.8f * x, -1.5f, 0.6f}, {24.0f, 8.0f * x, 5.0f}));
        }
        m.append(bevelBox({3.4f, 0.35f, 0.45f}, 0.1f, kWood), place({0.6f, -1.2f, 0.8f}, {14.0f, 16.0f, 10.0f}));
        for (int i = -3; i <= 3; ++i) // hazard stripes across the edge
            m.append(bevelBox({0.5f, 0.12f, 0.8f}, 0.04f, i % 2 ? srgb(0xFFD21E) : kIron), moved({static_cast<float>(i), 0.02f, -1.2f}));
    });
    return mesh;
}

// The face that the ink makes: eyes that glow, brows and a grin. Looks along +Z.
const MeshPtr& beastEyesMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) {
        appendPair(m, prism({{-1.5f, 0.5f}, {-0.8f, -0.9f}, {0.8f, -0.9f}, {1.6f, 0.2f}, {1.5f, 1.7f}}, 0.6f, glm::vec3(1.0f)), moved({2.1f, 1.9f, 0.0f}));
        for (int i = -4; i <= 4; ++i) {
            const float x = 0.95f * static_cast<float>(i), sag = 0.1f * static_cast<float>(i * i);
            m.append(prism({{-0.46f, 0.0f}, {0.0f, -1.3f}, {0.46f, 0.0f}}, 0.5f, glm::vec3(1.0f)), moved({x, -1.0f + sag, 0.1f}));
            m.append(prism({{-0.46f, 0.0f}, {0.46f, 0.0f}, {0.0f, 1.2f}}, 0.5f, glm::vec3(1.0f)), moved({x + 0.45f, -3.4f + sag, 0.0f}));
        }
    });
    return mesh;
}
const MeshPtr& beastPupilsMesh()
{
    static const MeshPtr mesh = made([](MeshData& m) { appendPair(m, ellipsoid({0.42f, 0.6f, 0.3f}, 8, glm::vec3(1.0f)), moved({1.8f, 1.75f, 0.45f})); });
    return mesh;
}

// ---- The tracks --------------------------------------------------------------------------------------------------------

// Turns the ups towards the inside of the bends.
std::vector<ControlPoint> banked(const std::vector<glm::vec3>& places, float bank)
{
    std::vector<ControlPoint> points;
    const size_t n = places.size();
    for (size_t i = 0; i < n; ++i) {
        glm::vec3 in = places[i] - places[(i + n - 1) % n], out = places[(i + 1) % n] - places[i];
        in.y = out.y = 0.0f;
        const glm::vec3 bend = (glm::normalize(out) - glm::normalize(in)) / (0.5f * (glm::length(in) + glm::length(out)));
        points.push_back({places[i], glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + bank * bend)});
    }
    return points;
}

// In the coordinates of the pad. Clear of the building, the islands and themselves.
const std::array<std::vector<glm::vec3>, 3> kTracks{{
    // A climb, hairpins behind the building, a balcony on the left, a dive and room for the loop
    {{-22, 12, 33}, {2, 12, 34}, {24, 14, 33}, {42, 24, 20}, {46, 36, 2}, {47, 44, -16}, {49, 37, -36}, {47, 24, -56}, {36, 14, -69},
     {23, 13, -63}, {20, 19, -48}, {16, 25, -36}, {5, 27, -33}, {-4, 23, -42}, {-6, 15, -56}, {-16, 10, -68}, {-29, 11, -65}, {-34, 17, -51},
     {-40, 23, -38}, {-49, 26, -26}, {-56, 30, -12}, {-53, 33, 2}, {-40, 35, 7}, {-28, 36, 14}, {-28, 34, 28}, {-41, 29, 33}, {-53, 23, 40},
     {-46, 17, 54}, {-28, 13, 60}, {-10, 12, 59}, {14, 12, 57}, {40, 12, 55}, {60, 12, 42}, {67, 12, 20}, {62, 10.5f, -2}, {46, 9, -17},
     {28, 8.5f, -26}, {4, 8.5f, -30}, {-20, 9.5f, -29}, {-33, 11, -12}, {-35, 12, 10}},
    // A wide ring with soft hills, where one can see far ahead
    {{-22, 14, 44}, {4, 13, 46}, {30, 14, 44}, {54, 17, 30}, {66, 20, 4}, {56, 18, -24}, {32, 14, -44}, {4, 12, -47}, {-24, 13, -44},
     {-46, 17, -28}, {-54, 20, 2}, {-44, 17, 30}},
    // Three ramps; the last flight leads through a loop in front of the building
    {{43, 12, 22}, {44, 12, 4}, {42, 11, -14}, {31, 11, -30}, {16, 15, -36}, {4, 23, -37}, {-10, 25, -36}, {-22, 17, -33}, {-31, 12, -24},
     {-35, 11, -6}, {-34, 11, 14}, {-24, 12, 36}, {-4, 13, 52}, {22, 14, 60}, {46, 16, 57}, {62, 19, 44}, {67, 20, 26}, {67, 26, 10},
     {67, 31, -6}, {67, 28, -22}, {64, 19, -40}, {52, 16, -57}, {30, 24, -65}, {4, 34, -65}, {-24, 40, -59}, {-46, 39, -42}, {-56, 30, -22},
     {-58, 20, 0}, {-52, 20, 18}, {-36, 27, 31}, {-14, 28, 37}, {16, 28, 37}, {34, 19, 34}},
}};
constexpr std::array<int, 3> kLoopAfter{{30, -1, 30}};
constexpr std::array<float, 3> kBank{{6.0f, 3.0f, 6.0f}};

// ---- The ride ----------------------------------------------------------------------------------------------------------

struct Bend {
    float begin = 0.0f, end = 0.0f;
    float limit = 20.0f;
    int side = 1; // it turns to the right, or to the left for -1
    float most = 0.0f; // the highest speed in it
    bool done = false, tipped = false;
};

struct Obstacle {
    enum class Kind { Star, Block, Glove, Paper, Whale, Hammer, Wall } kind = Kind::Star;
    float place = 0.0f;
    int side = 0; // where it is; a star may be in the middle
    bool passed = false, hit = false;
    float clock = -1.0f; // runs from when the train comes near
};

struct Jump {
    float begin, end;
    float least, most; // speed at the edge
    int tricks;
    float seconds; // of the player, in the air
};
constexpr std::array<Jump, 3> kJumps{{{84.0f, 126.0f, 30.0f, 99.0f, 2, 3.4f}, {322.0f, 382.0f, 25.0f, 33.0f, 3, 4.4f}, {577.0f, 767.0f, 44.0f, 99.0f, 4, 8.2f}}};

constexpr float kFallPull = 19.0f; // half of what pulls the ink out of the loop

struct Chunk {
    glm::vec3 position, velocity, axis;
    float age = 0.0f;
};

class Coaster final : public Attraction {
public:
    RideId id() const override { return RideId::Coaster; }
    const char* name() const override { return "RUNAWAY COASTER"; }
    const char* verb() const override { return "BRAKE, DASH, JUMP"; }
    ImU32 color() const override { return hud::kBlue; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"NO BRAKEMAN!", "[W] full steam   [S] brake at red bends   [A] [D] hold on"},
                 {"LOW BRIDGE!", "[A] [D] lean   [SHIFT] tear paper   [S] brake"},
                 {"LEAP OF FAITH!", "[W] speed   [SPACE] at the edge   then do the tricks"}}};
    }

    void begin(Stage& stage, int round) override;
    void update(Stage& stage, const Input& input, float dt) override;
    bool over() const override { return m_over; }
    float quality() const override
    {
        float sum = 0.0f;
        for (int i = 0; i <= m_round; ++i)
            sum += roundQuality(i);
        return sum / static_cast<float>(m_round + 1);
    }
    void end(Stage& stage) override;

    Shot shot(const Stage& stage) const override;
    void addBuilding(World& world, const Stage& stage, float restored) const override;
    void addActors(World& world, const Stage& stage) const override;
    void drawHud(const hud::Canvas& c, const Stage& stage) const override;
    Input autoplay(const Stage& stage, const PassView& view) override;

private:
    enum class Phase { Run, Air };

    // Places on the track. right is to the right of the driver.
    static glm::vec3 on(const World& world, float way, float right, float up)
    {
        const Frame f = world.track.frameAt(way);
        return f.position - right * f.right + up * f.up;
    }
    // Upright, +Z back towards the train, +X to the right of the driver.
    static glm::mat4 facing(const World& world, float way, bool swapped = false)
    {
        const Frame f = world.track.frameAt(way);
        const glm::vec3 z = (swapped ? 1.0f : -1.0f) * glm::normalize(glm::vec3(f.tangent.x, 0.0f, f.tangent.z));
        const glm::vec3 y(0.0f, 1.0f, 0.0f);
        return glm::mat4(glm::vec4(glm::cross(y, z), 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(f.position, 1.0f));
    }
    glm::vec3 trainAt(const World& world) const { return on(world, m_way - 3.0f, 0.0f, 4.0f); }

    void slow(Stage& stage, float scale)
    {
        stage.fx.slowMotion(scale, 0.08f);
        m_slow = scale;
        m_slowed = true;
    }
    void hurt(Stage& stage, const glm::vec3& p, const char* word)
    {
        stage.fx.hurt(p);
        stage.fx.word(word, p + glm::vec3(0.0f, 4.0f, 0.0f), hud::kRed, 1.0f);
        stage.fx.explosion(p, 1.3f);
        m_safe = 1.2f;
    }
    // The train loses its speed at once; the cruise control alone would take a second.
    void stopAt(Stage& stage, float speed)
    {
        World& world = stage.world;
        world.train.place(world.track, world.train.position());
        m_v = speed;
    }
    void setGap(World& world, int jump) const
    {
        const Jump& j = kJumps[static_cast<size_t>(jump)];
        world.gapBegin = j.begin;
        world.gapEnd = j.end;
    }

    void findBends(const World& world);
    void drive(Stage& stage, float acceleration, float least, float most, float dt);
    void updateBends(Stage& stage, const Input& input, float dt, float seconds);
    void updateShake(Stage& stage, const Input& input, float seconds);
    void updateBeast(Stage& stage, float dt);
    void addStars(World& world, float t) const;
    void drawStars(const hud::Canvas& c, const World& world) const;
    void updateObstacles(Stage& stage, const Input& input, float dt, float seconds);
    void updateJumps(Stage& stage, const Input& input, float dt, float seconds);
    void breakWall(Stage& stage, Obstacle& wall, bool clean);
    float roundQuality(int round) const { return glm::clamp(m_earned[static_cast<size_t>(round)] / std::max(m_possible[static_cast<size_t>(round)], 1.0f), 0.0f, 1.0f); }
    float beastWay() const { return m_beast; }
    float airShare() const
    {
        const Jump& j = kJumps[static_cast<size_t>(m_jump)];
        return glm::clamp((m_way - j.begin) / (j.end - j.begin), 0.0f, 1.0f);
    }
    std::pair<float, float> trickWindow(int k) const // shares of the flight
    {
        const int n = kJumps[static_cast<size_t>(m_jump)].tricks;
        const float from = 0.07f, to = 0.86f, step = (to - from) / static_cast<float>(n);
        return {from + step * static_cast<float>(k), from + step * (static_cast<float>(k) + 0.93f)};
    }
    void dial(const hud::Canvas& c, float low, float high, const char* note) const;
    static void banner(const hud::Canvas& c, const char* line, ImU32 color, float y, float size, float time);

    // What has been changed in the world
    struct Kept {
        std::vector<ControlPoint> points;
        CurveType type = CurveType::BSpline;
        float place = 0.0f;
        bool running = false, arcLength = true, physics = false;
        float cruise = 0.0f, boost = 0.0f, lean = 0.0f;
        float gapBegin = 0.0f, gapEnd = 0.0f;
    } m_kept;
    bool m_live = false;
    Shot m_lastShot;

    int m_round = 0;
    bool m_over = false;
    bool m_cut = false;
    float m_age = 0.0f;       // of the round, seconds of the player
    float m_clock = 0.0f;     // the same in the time of the world
    float m_slow = 1.0f;
    bool m_slowed = false;
    float m_safe = 0.0f;
    float m_way = kStart;     // of the train since the seam; goes on from lap to lap
    float m_lastPlace = 0.0f;
    float m_v = 0.0f;
    float m_lean = 0.0f;      // to the right of the driver
    float m_emit = 0.0f;
    bool m_emitNow = false;
    std::array<float, 3> m_earned{}, m_possible{{1.0f, 1.0f, 1.0f}};
    bool m_wasLeft = false, m_wasRight = false, m_wasDown = false; // for the edges of keys that are held
    Input m_in;

    // One
    std::vector<Bend> m_bends;
    int m_tipping = -1;
    float m_tip = 0.0f;       // seconds of the player since it tips
    float m_wrong = 0.0f;
    float m_loopBegin = 0.0f, m_loopTop = 0.0f, m_loopEnd = 0.0f;
    float m_loopSpeed = 0.0f;
    enum class Shake { ToCome, On, Done } m_shake = Shake::ToCome; // the ink holds the caboose
    float m_shakeTime = 0.0f; // seconds of the player
    int m_shakes = 0, m_shakeSide = 0; // so many swings, and the side of the last one
    float m_flung = 0.0f;     // seconds that it still flies back
    float m_beast = 0.0f;     // its place on the track
    float m_fall = -1.0f;     // seconds since it lost its hold
    bool m_splashed = false;
    float m_done = 0.0f;
    glm::vec3 m_fallFrom{0.0f};

    // Two
    std::vector<Obstacle> m_obstacles;
    std::array<bool, 3> m_weakHit{};
    float m_wallTime = 0.0f;
    float m_dash = 0.0f;
    std::vector<Chunk> m_chunks;
    bool m_wallGone = false;

    // Three
    Phase m_phase = Phase::Run;
    int m_jump = 0;
    bool m_taken = false;     // space was pressed in time
    float m_edge = 0.0f;      // how well, 0..1
    bool m_failed = false;
    std::array<char, 4> m_keys{};
    std::array<int, 4> m_trick{}; // 0 = to come, 1 = done, -1 = missed
    int m_trickNow = 0;
    float m_spin = 0.0f, m_spinTo = 0.0f;
    float m_early = 0.0f;
    float m_fired = 0.0f;     // seconds since the ring of fire was left, 0 = not yet
    float m_fallingTo = 0.0f; // the rails that break behind the train
    float m_reaction = 0.0f;  // of the good player
};

void Coaster::begin(Stage& stage, int round)
{
    World& world = stage.world;
    Train& train = world.train;
    if (!m_live) {
        m_kept = {world.track.points(), world.track.curveType(), train.position(), train.running, train.useArcLength, train.usePhysics,
                  train.cruiseSpeed, train.boost, train.lean, world.gapBegin, world.gapEnd};
        m_live = true;
    }
    if (round == 0) {
        m_earned = {};
        m_possible = {{1.0f, 1.0f, 1.0f}};
    }
    m_round = round;
    const size_t r = static_cast<size_t>(round);
    std::vector<ControlPoint> points = banked(kTracks[r], kBank[r]);
    for (ControlPoint& p : points) {
        p.position = stage.at(p.position);
        p.up = stage.along(p.up);
    }
    world.track.setCurveType(CurveType::BSpline);
    world.track.setPoints(std::move(points));
    if (kLoopAfter[r] >= 0)
        world.track.insertLoop(kLoopAfter[r]);
    world.gapBegin = world.gapEnd = 0.0f;
    train.place(world.track, kStart);
    train.running = true;
    train.useArcLength = true;
    train.usePhysics = false;
    train.cruiseSpeed = train.boost = train.lean = 0.0f;

    m_over = m_slowed = m_wallGone = m_taken = m_failed = m_splashed = false;
    m_cut = true;
    m_loopSpeed = m_shakeTime = m_flung = m_edge = m_fallingTo = 0.0f; // the ride may start again after a loss
    m_shake = Shake::ToCome;
    m_shakes = m_shakeSide = 0;
    m_wasLeft = m_wasRight = m_wasDown = true;
    m_age = m_clock = m_safe = m_v = m_lean = m_emit = m_tip = m_wrong = m_done = m_wallTime = m_dash = m_early = m_fired = m_reaction = 0.0f;
    m_slow = 1.0f;
    m_way = kStart;
    m_lastPlace = train.position();
    m_tipping = -1;
    m_fall = -1.0f;
    m_jump = 0;
    m_phase = Phase::Run;
    m_spin = m_spinTo = 0.0f;
    m_bends.clear();
    m_obstacles.clear();
    m_chunks.clear();
    m_weakHit = {};
    m_in = {};

    if (round == 0) {
        findBends(world);
        m_beast = kStart - kTail - 26.0f;
        m_possible[0] = static_cast<float>(m_bends.size()) + 2.5f;
    } else if (round == 1) {
        using Kind = Obstacle::Kind;
        const int a = stage.rng.uniform() < 0.5f ? 1 : -1, b = stage.rng.uniform() < 0.5f ? 1 : -1;
        const auto add = [&](Kind kind, float place, int side) { m_obstacles.push_back({kind, place, side}); };
        for (int i = 0; i < 4; ++i) {
            add(Kind::Star, 66.0f + 6.0f * static_cast<float>(i), a);
            add(Kind::Star, 106.0f + 6.0f * static_cast<float>(i), -a);
        }
        add(Kind::Block, 172.0f, a);
        add(Kind::Glove, 222.0f, -a);
        add(Kind::Paper, 278.0f, 0);
        add(Kind::Glove, 326.0f, b);
        add(Kind::Glove, 356.0f, -b);
        add(Kind::Whale, 436.0f, 0);
        for (int i = 0; i < 4; ++i)
            add(Kind::Star, 466.0f + 6.0f * static_cast<float>(i), -b);
        add(Kind::Block, 512.0f, b);
        add(Kind::Hammer, 572.0f, a);
        add(Kind::Hammer, 612.0f, -a);
        add(Kind::Block, 656.0f, -b);
        for (int i = 0; i < 4; ++i)
            add(Kind::Paper, 716.0f + 34.0f * static_cast<float>(i), 0);
        add(Kind::Wall, 884.0f, 0);
        m_possible[1] = 0.0f;
        for (const Obstacle& o : m_obstacles)
            m_possible[1] += o.kind == Kind::Star ? 0.1f : o.kind == Kind::Wall ? 2.0f : 1.0f;
    } else {
        setGap(world, 0);
        int side = stage.rng.uniform() < 0.5f ? 1 : -1;
        for (const float from : {168.0f, 214.0f, 418.0f, 462.0f}) { // something to do between the jumps
            for (int i = 0; i < 3; ++i)
                m_obstacles.push_back({Obstacle::Kind::Star, from + 7.0f * static_cast<float>(i), side});
            side = -side;
        }
        m_possible[2] = 3.0f;
    }
}

void Coaster::end(Stage& stage)
{
    if (!m_live)
        return;
    m_lastShot = shot(stage); // the camera stays where it is
    m_lastShot.cut = false;
    m_live = false;
    World& world = stage.world;
    world.track.setCurveType(m_kept.type);
    world.track.setPoints(std::move(m_kept.points));
    Train& train = world.train;
    train.place(world.track, m_kept.place);
    train.running = m_kept.running;
    train.useArcLength = m_kept.arcLength;
    train.usePhysics = m_kept.physics;
    train.cruiseSpeed = m_kept.cruise;
    train.boost = m_kept.boost;
    train.lean = m_kept.lean;
    world.gapBegin = m_kept.gapBegin;
    world.gapEnd = m_kept.gapEnd;
}

// Reads the bends from the track itself, so the limits are always true.
void Coaster::findBends(const World& world)
{
    constexpr float kStep = 2.0f, kReach = 5.0f;
    const Track& track = world.track;
    m_loopBegin = m_loopTop = 0.0f;
    float highest = -1.0f;
    for (float s = 440.0f; s < track.length(); s += 1.0f) {
        const Frame f = track.frameAt(s);
        if (f.up.y > 0.2f)
            continue;
        if (m_loopBegin == 0.0f)
            m_loopBegin = s - 26.0f;
        if (f.position.y > highest) {
            highest = f.position.y;
            m_loopTop = s;
        }
        m_loopEnd = s + 26.0f;
    }
    Bend now;
    float tightest = 1e9f;
    bool inside = false;
    for (float s = 120.0f; s < std::min(m_loopBegin - 10.0f, 470.0f); s += kStep) {
        const glm::vec3 a = track.frameAt(s - kReach).tangent, b = track.frameAt(s + kReach).tangent;
        const float turn = std::atan2(a.z * b.x - a.x * b.z, a.x * b.x + a.z * b.z); // to the left
        const float radius = 2.0f * kReach / std::max(std::abs(turn), 1e-4f);
        if (radius < 24.0f) {
            if (!inside) {
                now = {};
                now.begin = s;
                tightest = 1e9f;
                inside = true;
            }
            now.end = s;
            now.side = turn > 0.0f ? -1 : 1;
            tightest = std::min(tightest, radius);
        } else if (inside) {
            inside = false;
            now.limit = std::sqrt(42.0f * std::max(tightest, 9.0f));
            m_bends.push_back(now);
        }
    }
}

void Coaster::drive(Stage& stage, float acceleration, float least, float most, float dt)
{
    m_v += glm::clamp(acceleration, -19.0f, 19.0f) * dt; // no more than the train can follow
    m_v = m_v < least ? std::min(m_v + 19.0f * dt, least) : m_v > most ? std::max(m_v - 19.0f * dt, most) : m_v;
    stage.world.train.cruiseSpeed = m_v;
    if (m_slow > 0.7f) // in slow motion one looks at the train
        stage.fx.speedLines(0.8f * glm::clamp((m_v - 34.0f) / 14.0f, 0.0f, 1.0f));
}

void Coaster::update(Stage& stage, const Input& input, float dt)
{
    World& world = stage.world;
    const float seconds = dt / std::max(m_slow, 0.05f); // of the player
    m_slowed = false;
    m_cut = m_age == 0.0f;
    m_age += seconds;
    m_clock += dt;
    m_safe = std::max(m_safe - seconds, 0.0f);
    m_emit += dt;
    m_emitNow = m_emit > 1.0f / 40.0f;
    if (m_emitNow)
        m_emit = 0.0f;
    m_in = input;
    const float length = world.track.length();
    float gone = world.train.position() - m_lastPlace;
    gone -= length * std::round(gone / length);
    m_way += gone;
    m_lastPlace = world.train.position();

    switch (m_round) {
    case 0: updateBends(stage, input, dt, seconds); break;
    case 1: updateObstacles(stage, input, dt, seconds); break;
    default: updateJumps(stage, input, dt, seconds); break;
    }
    if (input.down && m_v > 8.0f && m_emitNow && m_phase == Phase::Run) { // the brakes glow
        for (const float side : {-2.5f, 2.5f})
            stage.fx.sparks(on(world, m_way - 1.0f, side, 0.2f), -glm::vec3(world.track.frameAt(m_way).tangent) + glm::vec3(0.0f, 0.5f, 0.0f), 3);
    }
    for (Chunk& c : m_chunks) {
        c.age += dt;
        c.velocity.y -= 26.0f * dt;
        const bool above = c.position.y > 0.0f;
        c.position += dt * c.velocity;
        if (above && c.position.y <= 0.0f)
            stage.fx.splash({c.position.x, 0.0f, c.position.z}, 0.8f);
    }
    if (!m_slowed)
        m_slow = std::min(m_slow + 3.5f * seconds, 1.0f);
}

constexpr float kGrabAt = 290.0f; // where the ink jumps at the train: the only long straight between the bends
constexpr int kShakes = 6;
constexpr float kShakeTime = 4.4f;
const glm::vec3 kInkChips{0.2f, 0.04f, 0.42f};

// ---- One: speed --------------------------------------------------------------------------------------------------------

void Coaster::updateBends(Stage& stage, const Input& input, float dt, float seconds)
{
    World& world = stage.world;
    Fx& fx = stage.fx;
    const float slope = 0.5f * (world.track.frameAt(m_way).tangent.y + world.track.frameAt(m_way - 12.0f).tangent.y);

    if (m_way > m_loopBegin) { // the loop drives itself: nobody can steer upside down
        if (m_loopSpeed == 0.0f) {
            m_loopSpeed = m_v;
            if (m_v < 29.0f) {
                hurt(stage, on(world, m_way - kTail, 0.0f, 5.0f), "CHOMP!");
                m_loopSpeed = 33.0f;
            } else {
                m_earned[0] += 1.5f;
                fx.score(200, trainAt(world));
                fx.sound(Sound::Whistle);
            }
            m_beast = std::max(m_beast, m_way - kTail - 24.0f);
        }
        const float up = glm::clamp((world.track.frameAt(m_way - 8.0f).position.y - 12.0f) / 32.0f, 0.0f, 1.0f);
        if (m_fall >= 0.0f && !m_splashed) // stays to watch
            drive(stage, 8.0f * (22.0f - m_v), 14.0f, 47.0f, dt);
        else
            drive(stage, 8.0f * (glm::mix(std::max(m_loopSpeed, 34.0f), 25.0f, up) - m_v), 14.0f, 47.0f, dt);
        if (std::abs(m_way - m_loopTop) < 13.0f)
            slow(stage, 0.32f);
        if (m_emitNow)
            fx.trail(on(world, m_way - kTail, 0.0f, 1.0f), 1.0f);
    } else if (m_shake == Shake::On) {
        drive(stage, 0.0f, 12.0f, 30.0f, dt);
    } else if (m_tipping < 0) {
        float a = -13.0f * slope;
        a += input.up ? 13.0f : -1.4f - 0.03f * m_v;
        if (input.down)
            a = std::min(a, 0.0f) - 19.0f;
        drive(stage, a, 5.0f, 46.0f, dt);
    }

    for (size_t i = 0; i < m_bends.size(); ++i) {
        Bend& bend = m_bends[i];
        if (bend.done || m_way < bend.begin - 2.0f)
            continue;
        bend.most = std::max(bend.most, m_v);
        const glm::vec3 p = trainAt(world);
        if (m_tipping < 0 && m_shake != Shake::On && !bend.tipped && m_v > bend.limit + 1.2f && m_way < bend.end - 4.0f && m_safe <= 0.0f) {
            bend.tipped = true;
            m_tipping = static_cast<int>(i);
            m_tip = m_wrong = 0.0f;
            fx.word("SCREEECH!", p - glm::vec3(0.0f, 7.0f, 0.0f), hud::kOrange, 0.85f);
            fx.soundAt(Sound::TrackBreak, p, 0.6f);
            fx.shake(0.35f);
        }
        if (m_way > bend.end + 2.0f && m_tipping != static_cast<int>(i)) {
            bend.done = true;
            if (!bend.tipped) {
                const bool brave = bend.most > 0.8f * bend.limit;
                m_earned[0] += brave ? 1.0f : 0.7f;
                fx.score(brave ? 100 : 50, p);
                if (brave)
                    fx.word("SMOOTH!", p + glm::vec3(0.0f, 5.0f, 0.0f), hud::kTeal, 0.7f);
                fx.sound(Sound::Pickup, 0.6f);
            }
        }
    }

    float wish = 0.0f; // lean, to the right
    if (m_tipping >= 0) {
        Bend& bend = m_bends[static_cast<size_t>(m_tipping)];
        constexpr float kChance = 1.9f; // seconds to answer
        m_tip += seconds;
        const int key = (input.right ? 1 : 0) - (input.left ? 1 : 0);
        if (key == -bend.side)
            m_wrong += seconds;
        slow(stage, 0.17f);
        wish = -static_cast<float>(bend.side) * (0.22f + 0.5f * eased((m_tip + m_wrong) / kChance));
        if (m_emitNow) // the outer rail burns
            fx.sparks(on(world, m_way - 4.0f, -2.5f * static_cast<float>(bend.side), 0.3f), world.track.frameAt(m_way).tangent * -1.0f + glm::vec3(0.0f, 0.7f, 0.0f), 4);
        if (key == bend.side && m_tip > 0.15f) {
            m_tipping = -1;
            m_v = std::min(m_v, bend.limit);
            m_earned[0] += 0.6f;
            const glm::vec3 p = trainAt(world);
            fx.hitStop(0.08f);
            fx.shake(0.5f);
            fx.score(60, p);
            fx.word("SAVED!", p + glm::vec3(0.0f, 6.0f, 0.0f), hud::kGreen, 1.0f);
            fx.sparks(on(world, m_way - 2.0f, 2.5f * static_cast<float>(bend.side), 0.3f), {0.0f, 1.0f, 0.0f}, 24);
            fx.soundAt(Sound::WeakHit, p, 0.8f);
        } else if (m_tip + m_wrong > kChance) {
            m_tipping = -1;
            hurt(stage, trainAt(world), "CRASH!");
            stopAt(stage, 11.0f);
        }
    }
    if (m_shake == Shake::ToCome && m_way > kGrabAt && m_tipping < 0) {
        m_shake = Shake::On;
        m_cut = true;
        fx.sound(Sound::BossRoar, 0.6f);
        fx.shake(0.6f);
    }
    if (m_shake == Shake::On) {
        updateShake(stage, input, seconds);
        wish = 0.42f * static_cast<float>(m_shakeSide);
        m_lean += (wish - m_lean) * std::min(16.0f * seconds, 1.0f);
    }
    if (m_flung > 0.0f) {
        m_flung -= seconds;
        if (m_flung > 0.35f)
            slow(stage, 0.35f);
        else if (m_flung <= 0.0f)
            m_cut = true; // back behind the train
    }
    m_wasLeft = input.left;
    m_wasRight = input.right;
    m_lean += (wish - m_lean) * std::min((wish == 0.0f ? 14.0f : 30.0f) * dt, 1.0f);
    world.train.lean = std::abs(m_lean) < 0.004f ? 0.0f : -m_lean;
    updateBeast(stage, dt);
    if (m_done > 1.7f)
        m_over = true;
}

// It has caught the caboose: swing the train from side to side until it loses its hold.
void Coaster::updateShake(Stage& stage, const Input& input, float seconds)
{
    World& world = stage.world;
    Fx& fx = stage.fx;
    m_shakeTime += seconds;
    slow(stage, 0.14f);
    const float tail = m_way - kTail;
    m_beast += (tail - 4.5f - m_beast) * std::min(9.0f * seconds, 1.0f);
    const glm::vec3 p = on(world, tail, 0.0f, 5.0f);
    const int key = (input.right && !m_wasRight ? 1 : 0) - (input.left && !m_wasLeft ? 1 : 0);
    if (key != 0 && key != m_shakeSide) {
        m_shakeSide = key;
        ++m_shakes;
        fx.shake(0.28f);
        fx.shatter(p + 3.0f * static_cast<float>(key) * -world.track.frameAt(tail).right, 2.5f, 16, kInkChips, 1.2f);
        fx.sparks(on(world, m_way - 12.0f, 2.5f * static_cast<float>(key), 0.3f), {0.0f, 1.0f, 0.0f}, 10);
        fx.soundAt(Sound::WeakHit, p, 0.4f + 0.08f * static_cast<float>(m_shakes));
    }
    if (m_shakes >= kShakes) {
        m_shake = Shake::Done;
        m_flung = 1.15f;
        m_earned[0] += 1.0f;
        fx.hitStop(0.1f);
        fx.impact(0.1f);
        fx.shake(0.8f);
        fx.explosion(p, 2.4f);
        fx.shatter(p, 4.0f, 80, kInkChips, 1.6f);
        fx.word("GET OFF!", trainAt(world) + glm::vec3(0.0f, 9.0f, 0.0f), hud::kGold, 1.3f);
        fx.score(200, p);
        fx.sound(Sound::MonsterHurt);
        m_v = 26.0f;
    } else if (m_shakeTime > kShakeTime) {
        m_shake = Shake::Done;
        m_cut = true;
        m_beast = tail - 30.0f;
        hurt(stage, p, "CHOMP!");
        m_v = 24.0f;
    }
}

// The ink that woke up: it eats who is too slow, and falls out of the loop.
void Coaster::updateBeast(Stage& stage, float dt)
{
    World& world = stage.world;
    Fx& fx = stage.fx;
    const float tail = m_way - kTail;
    if (m_fall >= 0.0f) {
        m_fall += dt;
        const float y = m_fallFrom.y - m_fall - kFallPull * m_fall * m_fall;
        if (!m_splashed) {
            slow(stage, m_fall < 0.9f ? 0.36f : 0.55f);
            if (m_emitNow)
                fx.shatter({m_fallFrom.x, y + 4.0f, m_fallFrom.z}, 3.0f, 4, kInkChips, 1.4f);
            if (y < 1.0f) {
                m_splashed = true;
                const glm::vec3 p(m_fallFrom.x, 0.0f, m_fallFrom.z);
                fx.splash(p, 6.0f);
                fx.ripple(p, 14.0f, -9.0f);
                for (int i = 0; i < 9; ++i) { // a crown of ink
                    const float a = kTwoPi * static_cast<float>(i) / 9.0f;
                    const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
                    fx.shatter(p + 5.0f * out + glm::vec3(0.0f, 3.0f, 0.0f), 3.0f, 22, i % 3 ? kInkChips : glm::vec3(0.5f, 0.1f, 0.85f), 2.2f);
                    fx.streak(p + 4.0f * out, p + 24.0f * out + glm::vec3(0.0f, 17.0f, 0.0f), 0.6f);
                }
                fx.splash(p + glm::vec3(7.0f, 0.0f, 0.0f), 4.0f);
                fx.splash(p - glm::vec3(7.0f, 0.0f, 0.0f), 4.0f);
                fx.impact(0.12f);
                fx.hitStop(0.1f);
                fx.shake(0.9f);
                fx.word("SPLAT!", p + glm::vec3(0.0f, 25.0f, 0.0f), hud::kViolet, 1.7f);
                fx.sound(Sound::MonsterDown);
                fx.score(300, p + glm::vec3(0.0f, 8.0f, 0.0f));
            }
        } else {
            const float before = m_done;
            m_done += dt;
            for (int i = 0; i < 4; ++i) { // jets around the place where it went down
                const float at = 0.15f + 0.22f * static_cast<float>(i);
                if (before < at && m_done >= at) {
                    const float a = 1.7f * static_cast<float>(i);
                    fx.firework(m_fallFrom + glm::vec3(16.0f * std::sin(a), 4.0f + 3.0f * static_cast<float>(i), 16.0f * std::cos(a)), i % 2 ? glm::vec3(1.0f, 0.6f, 0.05f) : glm::vec3(0.1f, 0.75f, 0.9f));
                }
            }
        }
        return;
    }
    if (m_loopSpeed > 0.0f) { // right behind, until the top
        m_beast += (tail - 9.0f - m_beast) * std::min(3.0f * dt, 1.0f) + m_v * dt * 0.7f;
        m_beast = std::min(m_beast, tail - 6.0f);
        if (m_beast > m_loopTop - 2.0f) {
            m_fall = 0.0f;
            const Frame f = world.track.frameAt(m_beast);
            m_fallFrom = f.position + 3.0f * f.up;
            fx.word("?!", m_fallFrom + glm::vec3(0.0f, -6.0f, 0.0f), hud::kViolet, 0.9f);
            fx.sound(Sound::MonsterHurt);
        }
        return;
    }
    if (m_age < 0.8f || m_shake == Shake::On)
        return;
    if (m_flung > 0.0f) {
        m_beast -= 42.0f * dt;
        if (m_emitNow)
            fx.shatter(on(world, m_beast, 0.0f, 8.0f), 3.0f, 4, kInkChips, 1.3f);
        return;
    }
    const float gap = tail - m_beast;
    m_beast += glm::clamp(16.0f + 0.4f * (gap - 14.0f), 11.0f, 43.0f) * dt;
    if (m_beast > tail - 5.0f && m_tipping < 0) {
        if (m_safe <= 0.0f) {
            hurt(stage, on(world, tail, 0.0f, 5.0f), "CHOMP!");
            fx.sound(Sound::BossRoar, 0.5f);
            m_v = std::max(m_v, 20.0f); // it throws the train ahead
        }
        m_beast = tail - 30.0f;
    }
    if (m_emitNow && gap < 40.0f)
        fx.shatter(on(world, m_beast + 2.0f, 0.0f, 1.0f), 2.5f, 1, {0.03f, 0.02f, 0.05f}, 1.2f);
}

// ---- Two: obstacles ------------------------------------------------------------------------------------------------------

constexpr float kCalm = 27.0f, kDash = 46.0f;
constexpr float kWallNear = 50.0f; // where the time slows down before the last wall
constexpr float kWallTime = 3.8f;

void Coaster::breakWall(Stage& stage, Obstacle& wall, bool clean)
{
    World& world = stage.world;
    Fx& fx = stage.fx;
    const glm::mat4 at = facing(world, wall.place);
    const glm::vec3 p(at * glm::vec4(0.0f, 7.0f, 0.0f, 1.0f));
    const glm::vec3 ahead = -glm::vec3(at[2]);
    m_wallGone = true;
    wall.passed = true;
    for (int i = 0; i < 46; ++i) {
        const glm::vec3 from(stage.rng.range(-13.0f, 13.0f), stage.rng.range(-1.0f, 17.0f), 0.0f);
        Chunk c;
        c.position = glm::vec3(at * glm::vec4(from, 1.0f));
        c.velocity = ahead * stage.rng.range(6.0f, 34.0f) + glm::vec3(at[0]) * (1.7f * from.x + stage.rng.range(-5.0f, 5.0f)) + glm::vec3(0.0f, stage.rng.range(4.0f, 22.0f), 0.0f);
        c.axis = glm::normalize(glm::vec3(stage.rng.range(-1.0f, 1.0f), 1.1f, stage.rng.range(-1.0f, 1.0f)));
        m_chunks.push_back(c);
    }
    fx.explosion(p, 4.0f);
    fx.explosion(p + 8.0f * glm::vec3(at[0]), 2.2f);
    fx.explosion(p - 8.0f * glm::vec3(at[0]), 2.2f);
    fx.shatter(p, 9.0f, 140, {0.35f, 0.13f, 0.5f}, 1.7f);
    fx.shake(1.0f);
    fx.sound(Sound::Explosion);
    if (clean) {
        fx.impact(0.14f);
        fx.hitStop(0.12f);
        fx.flash({1.0f, 0.9f, 0.6f}, 0.25f);
        fx.word("KA-BOOM!", p + glm::vec3(0.0f, 19.0f, 0.0f), hud::kOrange, 1.9f);
        fx.score(400, p);
        m_earned[1] += 2.0f;
    }
}

void Coaster::updateObstacles(Stage& stage, const Input& input, float dt, float seconds)
{
    using Kind = Obstacle::Kind;
    World& world = stage.world;
    Fx& fx = stage.fx;
    const Obstacle& wall = m_obstacles.back();
    const float toWall = wall.place - m_way - kNose;

    const int side = (input.right ? 1 : 0) - (input.left ? 1 : 0);
    m_lean += (0.56f * static_cast<float>(side) - m_lean) * std::min(10.0f * dt, 1.0f);
    world.train.lean = std::abs(m_lean) < 0.004f ? 0.0f : -m_lean;
    const int lane = m_lean > 0.2f ? 1 : m_lean < -0.2f ? -1 : 0;

    const bool last = !wall.passed && toWall < kWallNear;
    const bool dashing = (input.dash && !input.down) || last || m_wallGone;
    if (dashing && m_dash <= 0.0f && !last && !m_wallGone)
        fx.sound(Sound::PowerUp, 0.35f);
    m_dash = glm::clamp(m_dash + (dashing ? 5.0f : -5.0f) * seconds, 0.0f, 1.0f);
    const float wish = input.down && !last ? 3.0f : dashing ? kDash : kCalm;
    drive(stage, m_v < wish ? 19.0f : -19.0f, 3.0f, std::max(wish, m_v), dt);
    if (m_v < wish + 0.4f && m_v > wish - 0.4f)
        m_v = wish;
    if (dashing && m_emitNow) {
        for (const float x : {-1.9f, 1.9f})
            fx.trail(on(world, m_way - kTail, x, 1.6f), 1.3f);
    }

    for (Obstacle& o : m_obstacles) {
        const float ahead = o.place - m_way - kNose; // of the buffers
        if (o.clock >= 0.0f)
            o.clock += dt;
        if (o.passed || ahead > 70.0f)
            continue;
        const glm::vec3 front = on(world, m_way + kNose, 0.0f, 5.0f);
        const auto fail = [&](const char* word, float speed) {
            o.passed = o.hit = true;
            if (m_safe <= 0.0f) {
                hurt(stage, front, word);
                stopAt(stage, speed);
            }
        };
        const auto pass = [&](int points) {
            o.passed = true;
            m_earned[1] += o.kind == Kind::Star ? 0.1f : 1.0f;
            fx.score(points, front + glm::vec3(0.0f, 5.0f, 0.0f));
        };
        switch (o.kind) {
        case Kind::Star:
            if (ahead < 1.0f) {
                if (lane == o.side) {
                    pass(25);
                    o.hit = true;
                    fx.shatter(on(world, o.place, 6.2f * static_cast<float>(o.side), 6.5f), 0.8f, 12, {1.0f, 0.7f, 0.05f}, 0.8f);
                    fx.sound(Sound::Pickup, 0.6f);
                } else {
                    o.passed = true;
                    fx.miss();
                }
            }
            break;
        case Kind::Block:
        case Kind::Glove:
            if (o.kind == Kind::Glove && o.clock < 0.0f && ahead < 15.0f) {
                o.clock = 0.0f;
                fx.soundAt(Sound::FanShot, on(world, o.place, 8.0f * static_cast<float>(o.side), 5.0f), 0.8f);
            }
            if (ahead < 0.0f) {
                if (lane == -o.side) {
                    pass(80);
                    fx.streak(front, front - 14.0f * world.track.frameAt(m_way).tangent, 0.4f);
                    if (o.kind == Kind::Glove)
                        fx.word("WHIFF!", on(world, o.place, 7.0f * static_cast<float>(o.side), 9.0f), hud::kTeal, 0.65f);
                } else {
                    fail(o.kind == Kind::Glove ? "POW!" : "BONK!", 13.0f);
                }
            }
            break;
        case Kind::Paper:
            if (ahead < 0.5f) {
                const glm::vec3 p = on(world, o.place, 0.0f, 6.0f);
                o.hit = true;
                fx.shatter(p, 4.5f, 50, {1.0f, 0.88f, 0.68f}, 1.5f);
                fx.shatter(p, 3.0f, 26, {0.85f, 0.06f, 0.04f}, 1.3f);
                if (m_v > 37.0f) {
                    pass(100);
                    fx.hitStop(0.05f);
                    fx.shake(0.45f);
                    fx.word("RRRIP!", p + glm::vec3(0.0f, 6.0f, 0.0f), hud::kPink, 1.0f);
                    fx.soundAt(Sound::FishLeap, p);
                    for (int i = -2; i <= 2; ++i)
                        fx.streak(p, p + 26.0f * world.track.frameAt(o.place).tangent + glm::vec3(0.0f, 3.0f * static_cast<float>(i), 0.0f) + 3.0f * static_cast<float>(i) * world.track.frameAt(o.place).right, 0.35f);
                } else {
                    fail("BOING!", 9.0f);
                }
            }
            break;
        case Kind::Whale: {
            if (o.clock < 0.0f && ahead < 58.0f) {
                o.clock = 0.0f;
                fx.word("!", on(world, o.place, 0.0f, 16.0f), hud::kRed, 1.2f);
                fx.sound(Sound::Whirlpool, 0.6f);
            }
            const float t = o.clock;
            const auto passes = [&](float when) { return t >= when && t - dt < when; };
            if (passes(1.35f)) {
                const glm::vec3 p = on(world, o.place, 25.0f, 0.0f);
                fx.splash({p.x, 0.0f, p.z}, 4.0f);
                fx.ripple({p.x, 0.0f, p.z}, 9.0f, -5.0f);
                fx.sound(Sound::Splash);
            }
            if (passes(3.35f)) {
                const glm::vec3 p = on(world, o.place, -25.0f, 0.0f);
                fx.splash({p.x, 0.0f, p.z}, 6.0f);
                fx.ripple({p.x, 0.0f, p.z}, 13.0f, -8.0f);
                fx.shake(0.4f);
                fx.word("SPLOOSH!", {p.x, 9.0f, p.z}, hud::kBlue, 1.1f);
                fx.sound(Sound::Splash);
            }
            if (t > 1.2f && t < 3.0f && m_emitNow) {
                const glm::vec3 p = on(world, o.place, glm::mix(25.0f, -25.0f, (t - 1.35f) / 2.0f), 2.0f);
                fx.puff(p, {0.0f, -3.0f, 0.0f}, 1.0f);
            }
            if (ahead < -1.0f) {
                if (t < 2.85f)
                    fail("WHALE!", 8.0f);
                else
                    pass(120);
            }
            break;
        }
        case Kind::Hammer: {
            if (o.clock < 0.0f && ahead < (o.place < 600.0f ? 56.0f : 41.0f))
                o.clock = 0.0f;
            const auto lands = [&](float when) { return o.clock >= when && o.clock - dt < when; };
            for (const float when : {0.35f, 1.35f, 2.35f, 5.6f}) {
                if (lands(when)) {
                    const glm::vec3 p = on(world, o.place, 0.0f, 0.5f);
                    fx.shake(0.4f);
                    fx.sparks(p, {0.0f, 1.0f, 0.0f}, 26);
                    fx.puff(p, {0.0f, 3.0f, 0.0f}, 2.0f);
                    fx.word("BAM!", p + glm::vec3(0.0f, 12.0f, 0.0f), hud::kOrange, 0.7f);
                    fx.soundAt(Sound::Explosion, p, 0.4f);
                }
            }
            if (ahead < -1.0f) {
                if (o.clock < 2.75f || (o.clock > 5.4f && o.clock < 6.4f)) {
                    fail("BAM!", 8.0f);
                } else {
                    pass(120);
                    fx.sound(Sound::Whistle, 0.5f);
                }
            }
            break;
        }
        case Kind::Wall:
            if (toWall < kWallNear) {
                m_wallTime += seconds;
                // As much time as the player has, spread over the way that is left
                const float left = std::max(kWallTime - m_wallTime, 0.05f);
                slow(stage, glm::clamp((toWall - 12.0f) / (left * std::max(m_v, 20.0f)), 0.06f, 0.6f));
                float nearest = 0.062f; // radians: about 50 units of the canvas
                size_t aimed = kWeak.size();
                for (size_t i = 0; i < kWeak.size() && input.pressed; ++i) {
                    const glm::vec3 p(facing(world, o.place) * glm::vec4(kWeak[i], 1.0f));
                    const float off = std::acos(glm::clamp(glm::dot(glm::normalize(p - input.aim.origin), input.aim.direction), -1.0f, 1.0f));
                    if (!m_weakHit[i] && off < nearest) {
                        nearest = off;
                        aimed = i;
                    }
                }
                if (aimed < kWeak.size()) {
                    const glm::vec3 p(facing(world, o.place) * glm::vec4(kWeak[aimed], 1.0f));
                    m_weakHit[aimed] = true;
                    fx.explosion(p, 1.4f);
                    fx.shatter(p, 1.5f, 40, {0.35f, 0.13f, 0.5f}, 1.3f);
                    fx.hitStop(0.06f);
                    fx.shake(0.4f);
                    fx.word("CRACK!", p + glm::vec3(0.0f, 4.5f, 0.0f), hud::kGold, 0.8f);
                    fx.score(80, p);
                    fx.sound(Sound::WeakHit);
                }
                if (m_weakHit[0] && m_weakHit[1] && m_weakHit[2]) {
                    if (toWall > 3.0f)
                        slow(stage, 0.75f); // off it goes
                    else
                        breakWall(stage, o, true);
                } else if (m_wallTime > kWallTime) {
                    hurt(stage, front, "OUCH!");
                    breakWall(stage, o, false);
                    stopAt(stage, 14.0f);
                }
            }
            break;
        }
    }
    if (m_wallGone) {
        const float before = m_done;
        m_done += seconds;
        if (m_done < 1.1f)
            slow(stage, m_done < 0.8f ? 0.3f : 0.6f);
        for (int i = 0; i < 5; ++i) {
            const float at = 0.7f + 0.3f * static_cast<float>(i);
            if (before < at && m_done >= at)
                fx.firework(on(world, wall.place + 14.0f * static_cast<float>(i), i % 2 ? 15.0f : -15.0f, 20.0f + 3.0f * static_cast<float>(i)), i % 2 ? glm::vec3(1.0f, 0.2f, 0.5f) : glm::vec3(1.0f, 0.65f, 0.05f));
        }
        if (m_done > 2.9f)
            m_over = true;
    }
}

// ---- Three: jumps --------------------------------------------------------------------------------------------------------

constexpr float kEarly = 17.0f; // before the edge the jump counts from here

void Coaster::updateJumps(Stage& stage, const Input& input, float dt, float seconds)
{
    World& world = stage.world;
    Fx& fx = stage.fx;
    const bool left = input.left && !m_wasLeft, right = input.right && !m_wasRight, pull = input.down && !m_wasDown;
    m_wasLeft = input.left;
    m_wasRight = input.right;
    m_wasDown = input.down;
    m_early = std::max(m_early - seconds, 0.0f);

    if (m_phase == Phase::Run) {
        const float slope = world.track.frameAt(m_way - 4.0f).tangent.y;
        const bool dashing = input.dash && !input.down;
        const float most = dashing ? 52.0f : 40.0f;
        float a = -9.0f * slope + (dashing ? 19.0f : input.up ? 14.0f : -2.5f);
        if (input.down)
            a = std::min(a, 0.0f) - 17.0f;
        drive(stage, a, 17.0f, std::max(most, m_v - 6.0f * dt), dt);
        if (dashing && m_emitNow) {
            for (const float x : {-1.9f, 1.9f})
                fx.trail(on(world, m_way - kTail, x, 1.6f), 1.4f);
        }
        if (m_jump >= 3) {
            const float before = m_done;
            m_done += seconds;
            for (int i = 0; i < 6; ++i) {
                const float at = 0.25f + 0.24f * static_cast<float>(i);
                if (before < at && m_done >= at) {
                    const float angle = 1.05f * static_cast<float>(i) + 0.4f;
                    fx.firework(stage.at({34.0f * std::sin(angle), 26.0f + 5.0f * static_cast<float>(i % 3), 34.0f * std::cos(angle)}),
                                i % 3 == 0 ? glm::vec3(1.0f, 0.2f, 0.15f) : i % 3 == 1 ? glm::vec3(1.0f, 0.7f, 0.05f) : glm::vec3(0.1f, 0.7f, 0.95f));
                }
            }
            if (m_done > 2.3f)
                m_over = true;
            return;
        }
        const Jump& jump = kJumps[static_cast<size_t>(m_jump)];
        const float ahead = jump.begin - m_way;
        const int wish = ahead > 55.0f ? (input.right ? 1 : 0) - (input.left ? 1 : 0) : 0;
        m_lean += (0.56f * static_cast<float>(wish) - m_lean) * std::min(10.0f * dt, 1.0f);
        world.train.lean = std::abs(m_lean) < 0.004f ? 0.0f : -m_lean;
        for (Obstacle& o : m_obstacles) {
            if (o.passed || o.place - m_way - kNose > 1.0f)
                continue;
            o.passed = true;
            if (m_lean * static_cast<float>(o.side) < 0.2f)
                continue;
            o.hit = true;
            const glm::vec3 p = on(world, o.place, 6.2f * static_cast<float>(o.side), 6.5f);
            fx.score(40, p);
            fx.shatter(p, 0.8f, 14, {1.0f, 0.7f, 0.05f}, 0.8f);
            fx.sound(Sound::Pickup, 0.6f);
            if (m_jump == 2) // steam for the turbo
                m_v = std::min(m_v + 2.0f, 50.0f);
        }
        // Behind the first landing the old rails fall to pieces; it looks worse than it is.
        if (m_jump == 1 && m_way - m_fallingTo > 44.0f) {
            m_fallingTo = std::max(m_fallingTo, 140.0f) + 13.0f;
            if (m_fallingTo < m_way - 25.0f && m_fallingTo < jump.begin - 30.0f) {
                const glm::vec3 p = on(world, m_fallingTo, 0.0f, 0.0f);
                fx.explosion(p, 1.7f);
                fx.shatter(p, 2.0f, 18, kWood, 1.6f);
                fx.shake(0.16f);
                fx.soundAt(Sound::TrackBreak, p, 0.6f);
            }
        }
        const bool fits = m_v >= jump.least - 0.5f && m_v <= jump.most + 0.5f;
        if (ahead < 30.0f && ahead > -2.0f && !m_taken)
            slow(stage, 0.45f);
        if (input.action && !m_taken && ahead < 60.0f) {
            if (ahead > kEarly) {
                m_early = 0.7f;
            } else {
                m_taken = true;
                m_edge = glm::clamp(1.0f - (ahead - 6.0f) / (kEarly - 6.0f), 0.35f, 1.0f);
                fx.puff(on(world, m_way, 0.0f, 9.0f), {0.0f, 8.0f, 0.0f}, 2.0f);
                fx.sound(Sound::Whistle);
            }
        }
        if (ahead <= 0.0f) {
            m_phase = Phase::Air;
            m_lean = 0.0f;
            m_failed = !m_taken || !fits;
            m_trick = {};
            m_trickNow = 0;
            m_spin = m_spinTo = 0.0f;
            constexpr std::array<char, 3> kChoice{{'A', 'D', 'A'}};
            const size_t turn = stage.rng.uniform() < 0.5f ? 0u : 1u;
            for (size_t k = 0; k < m_keys.size(); ++k)
                m_keys[k] = kChoice[(k + turn) % 2];
            if (m_jump == 1)
                m_keys[1] = m_keys[0]; // twice the same way
            if (m_jump == 2)
                m_keys[0] = 'S'; // pull back
            const glm::vec3 p = on(world, jump.begin, 0.0f, 1.0f);
            fx.explosion(p, 1.6f);
            fx.sparks(p, world.track.frameAt(jump.begin).tangent, 40);
            fx.shake(0.4f);
            if (m_failed) {
                fx.word(!m_taken ? "TOO LATE!" : m_v < jump.least ? "TOO SLOW!" : "TOO FAST!", trainAt(world) + glm::vec3(0.0f, 6.0f, 0.0f), hud::kRed, 1.0f);
                m_v = std::max(m_v, 27.0f);
            } else {
                fx.hitStop(0.07f);
                fx.word(m_edge > 0.95f ? "PERFECT!" : "JUMP!", trainAt(world) + glm::vec3(0.0f, 6.0f, 0.0f), hud::kGold, 1.1f);
                fx.score(m_edge > 0.95f ? 150 : 100, trainAt(world));
                m_v = std::max(m_v, 34.0f);
            }
            if (m_jump == 2) // the sea rises under the last flight
                fx.bigWave(stage.at({0.0f, 0.0f, 84.0f}), stage.along({0.0f, 0.0f, -1.0f}), 9.0f, 100.0f);
        }
        return;
    }

    // In the air. The way through the gap is a part of the track that nobody sees.
    const Jump& jump = kJumps[static_cast<size_t>(m_jump)];
    const float share = airShare();
    m_v = std::max(m_v, 27.0f);
    drive(stage, m_jump == 2 && m_v < 44.0f ? 19.0f : 0.0f, 27.0f, 52.0f, dt);
    if (m_failed) {
        m_spinTo = 0.45f * std::sin(9.0f * m_clock); // it wobbles down
        m_spin += (m_spinTo - m_spin) * std::min(8.0f * dt, 1.0f);
        slow(stage, 0.75f);
        if (m_emitNow)
            fx.puff(trainAt(world), {0.0f, 2.0f, 0.0f}, 1.6f);
    } else {
        const float whole = (jump.end - jump.begin) / (m_v * jump.seconds);
        slow(stage, share < 0.9f ? std::min(whole, 0.7f) : 0.8f);
        const int count = jump.tricks;
        if (m_trickNow < count) {
            const size_t k = static_cast<size_t>(m_trickNow);
            const auto [from, to] = trickWindow(m_trickNow);
            const int pressed = (left ? 1 : 0) + (right ? 1 : 0) + (pull ? 1 : 0);
            if (share >= from - 0.3f / jump.seconds && pressed > 0) { // a little early is not too early
                const bool good = pressed == 1 && ((m_keys[k] == 'A' && left) || (m_keys[k] == 'D' && right) || (m_keys[k] == 'S' && pull));
                m_trick[k] = good ? 1 : -1;
                ++m_trickNow;
                const glm::vec3 p = trainAt(world);
                if (good) {
                    if (m_keys[k] != 'S')
                        m_spinTo += (right ? 1.0f : -1.0f) * kTwoPi;
                    constexpr std::array<const char*, 4> kWords{{"WOOSH!", "TWIST!", "CRAZY!", "LEGEND!"}};
                    fx.word(m_keys[k] == 'S' ? "BACKFLIP!" : kWords[k], p + glm::vec3(0.0f, m_jump == 2 ? 13.0f : 7.0f, 0.0f), k % 2 ? hud::kPink : hud::kTeal, 0.75f + 0.12f * static_cast<float>(k));
                    fx.score(80 + 40 * static_cast<int>(k), p);
                    fx.sound(Sound::PowerUp, 0.7f);
                    fx.shake(0.2f);
                    fx.shatter(p, 3.0f, 30, k % 2 ? glm::vec3(1.0f, 0.15f, 0.45f) : glm::vec3(0.05f, 0.8f, 0.7f), 0.9f);
                } else {
                    fx.miss();
                    fx.word("OOPS!", p + glm::vec3(0.0f, 6.0f, 0.0f), hud::kRed, 0.7f);
                }
            } else if (share > to) {
                m_trick[k] = -1;
                ++m_trickNow;
                fx.miss();
            }
        }
        m_spin += (m_spinTo - m_spin) * std::min(5.5f * seconds, 1.0f);
        if (m_emitNow) {
            for (const float x : {-2.2f, 2.2f})
                fx.trail(on(world, m_way - kTail, x, 0.8f), m_jump == 2 ? 2.0f : 1.3f);
        }
        if (m_jump == 2 && m_fired == 0.0f && m_emitNow) { // it burns
            const Frame f = world.track.frameAt(glm::mix(jump.begin, jump.end, 0.9f));
            for (int i = 0; i < 7; ++i) {
                const float a = stage.rng.range(0.0f, kTwoPi);
                fx.trail(f.position + 3.5f * f.up + (kFireRadius + stage.rng.range(0.0f, 2.0f)) * (std::cos(a) * f.right + std::sin(a) * f.up), stage.rng.range(1.2f, 2.4f));
            }
        }
        if (m_jump == 2 && m_fired == 0.0f && share > 0.89f) { // through the ring of fire
            m_fired = 0.001f;
            const glm::vec3 p = trainAt(world);
            fx.impact(0.14f);
            fx.hitStop(0.12f);
            fx.shake(1.0f);
            fx.explosion(p, 4.0f);
            fx.word("FWOOOSH!", p + glm::vec3(0.0f, 21.0f, 0.0f), hud::kOrange, 1.7f);
            fx.sound(Sound::Explosion);
            fx.score(300, p);
            for (int i = 0; i < 12; ++i) {
                const float a = kTwoPi * static_cast<float>(i) / 12.0f;
                const glm::vec3 out = std::cos(a) * world.track.frameAt(m_way).right + std::sin(a) * world.track.frameAt(m_way).up;
                fx.streak(p + 6.0f * out, p + 34.0f * out, 0.6f);
            }
        }
    }
    if (m_fired > 0.0f)
        m_fired += seconds;
    world.train.lean = std::abs(m_spin) < 0.004f || std::abs(std::abs(m_spin) - kTwoPi) < 0.004f ? 0.0f : -m_spin;
    if (m_way < jump.end)
        return;

    // Down again
    const glm::vec3 p = on(world, m_way, 0.0f, 1.0f);
    world.train.lean = 0.0f;
    m_spin = m_spinTo = 0.0f;
    m_phase = Phase::Run;
    m_taken = false;
    fx.sparks(p, world.track.frameAt(m_way).tangent + glm::vec3(0.0f, 0.4f, 0.0f), 60);
    if (m_failed) {
        hurt(stage, p, "CRUNCH!");
        stopAt(stage, 17.0f);
    } else {
        int done = 0;
        for (int k = 0; k < jump.tricks; ++k)
            done += m_trick[static_cast<size_t>(k)] > 0 ? 1 : 0;
        m_earned[2] += 0.45f + 0.15f * m_edge + 0.4f * static_cast<float>(done) / static_cast<float>(jump.tricks);
        fx.hitStop(0.09f);
        fx.shake(0.7f);
        fx.explosion(p, 1.6f);
        fx.word(done == jump.tricks ? "WHAT A LANDING!" : "LANDED!", p + glm::vec3(0.0f, 9.0f, 0.0f), hud::kGold, done == jump.tricks && m_jump < 2 ? 1.0f : 0.75f);
        fx.score(100 + 100 * done, p);
        fx.sound(Sound::Win, 0.35f);
    }
    ++m_jump;
    m_fallingTo = m_way - 30.0f;
    if (m_jump < 3)
        setGap(world, m_jump);
}

// ---- The camera ------------------------------------------------------------------------------------------------------------

Shot Coaster::shot(const Stage& stage) const
{
    if (!m_live)
        return m_lastShot;
    const World& world = stage.world;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    Shot s;
    s.cut = m_cut;
    s.follow = 11.0f;
    if (m_age == 0.0f) { // behind the card: the train from its front, low and wide
        const float t = 0.12f * std::sin(0.5f * stage.time);
        const Frame f = world.track.frameAt(m_way);
        s.eye = f.position + (20.0f + 8.0f * t) * f.tangent + (11.0f + 20.0f * t) * (m_round == 1 ? 1.0f : -1.0f) * f.right + 5.5f * up;
        s.target = f.position - 5.0f * f.tangent + 6.0f * up;
        s.fov = 1.05f;
        return s;
    }
    const auto chase = [&](float back, float height, float ahead, float aim) {
        s.eye = world.track.frameAt(m_way - back).position + height * up;
        s.target = world.track.frameAt(m_way + ahead).position + aim * up;
    };
    const glm::vec3 train = trainAt(world);
    const float fast = glm::clamp((m_v - 20.0f) / 26.0f, 0.0f, 1.0f);
    s.fov = 0.98f + 0.24f * fast;

    if (m_round == 0) {
        if (m_loopSpeed > 0.0f) { // from the sea side: the loop stands before the building
            const glm::vec3 middle = world.track.frameAt(m_loopTop).position;
            const glm::vec3 out = stage.along({0.0f, 0.0f, 1.0f});
            s.eye = glm::vec3(middle.x, 7.0f, middle.z) + 33.0f * out + stage.along({-27.0f, 0.0f, 0.0f});
            glm::vec3 look = train;
            if (m_fall >= 0.0f)
                look = glm::mix(train, glm::vec3(m_fallFrom.x, std::max(m_fallFrom.y - kFallPull * m_fall * m_fall, 6.0f), m_fallFrom.z), 0.85f);
            s.target = glm::mix(glm::vec3(middle.x, 22.0f, middle.z), look, 0.5f);
            s.fov = 1.12f;
            s.roll = 0.05f * std::sin(0.8f * m_age);
            s.follow = 6.0f;
            return s;
        }
        if (m_shake == Shake::On || m_flung > 0.0f) { // beside the train, face to face with the ink
            const Frame f = world.track.frameAt(m_way - kTail);
            const float t = std::min(m_shakeTime / kShakeTime, 1.0f);
            s.eye = f.position + (17.0f - 3.0f * t) * f.tangent - 14.0f * f.right + (13.0f - 2.0f * t) * up;
            s.target = f.position + 1.0f * f.tangent + 9.0f * up;
            s.fov = 1.0f;
            s.roll = 0.1f * m_lean;
            return s;
        }
        const float near = m_tipping >= 0 ? 0.0f : eased((34.0f - (m_way - kTail - m_beast)) / 16.0f); // over the ink that comes close
        chase(37.0f + 3.0f * near, 12.5f + 12.0f * near, 14.0f - 14.0f * near, 3.0f);
        if (m_tipping >= 0) { // low behind the outer rail
            const float side = static_cast<float>(m_bends[static_cast<size_t>(m_tipping)].side);
            const Frame f = world.track.frameAt(m_way - 6.0f);
            s.eye = f.position - 25.0f * f.tangent + side * 11.0f * f.right + 7.0f * up; // -right is the right of the driver
            s.target = f.position + 6.0f * f.tangent + 3.5f * up;
            s.fov = 0.86f;
            s.roll = 0.16f * side;
            s.follow = 9.0f;
        }
        return s;
    }
    if (m_round == 1) {
        const Obstacle& wall = m_obstacles.back();
        if (m_wallGone) {
            const glm::mat4 at = facing(world, wall.place);
            s.eye = glm::vec3(at * glm::vec4(25.0f, 15.0f, -44.0f, 1.0f)); // the train bursts out towards the eye
            s.target = glm::mix(glm::vec3(at * glm::vec4(0.0f, 9.0f, -4.0f, 1.0f)), train, 0.75f * eased((m_done - 0.5f) / 1.2f));
            s.fov = 1.05f;
            s.cut = m_cut || m_done < 0.02f;
            s.follow = 3.0f;
            return s;
        }
        if (wall.place - m_way - kNose < kWallNear) {
            const glm::mat4 at = facing(world, wall.place);
            const float near = std::max(wall.place - m_way, 10.0f);
            s.eye = glm::vec3(at * glm::vec4(7.0f, 19.0f, near + 36.0f, 1.0f));
            s.target = glm::vec3(at * glm::vec4(0.0f, 7.0f, 0.0f, 1.0f));
            s.fov = 0.8f;
            s.follow = 6.0f;
            return s;
        }
        chase(35.0f, 16.0f, 27.0f, 3.5f);
        s.roll = -0.09f * m_lean;
        for (const Obstacle& o : m_obstacles) { // the whale needs a look upwards
            if (o.kind == Obstacle::Kind::Whale && o.clock > 0.0f && o.clock < 3.6f)
                s.fov += 0.12f;
        }
        return s;
    }
    if (m_phase == Phase::Air) {
        const float t = airShare();
        const Frame f = world.track.frameAt(m_way - 8.0f);
        const glm::vec3 flat = glm::normalize(glm::vec3(f.tangent.x, 0.0f, f.tangent.z));
        if (m_jump == 2) { // from the crest of the wave: train, loop, ring and building
            s.eye = stage.at({glm::mix(-26.0f, 24.0f, eased(t)), 13.0f, 82.0f});
            s.target = glm::mix(stage.at({0.0f, 34.0f, 36.0f}), train, 0.55f);
            s.fov = 1.0f;
            s.roll = 0.1f * std::sin(5.0f * t);
            s.follow = t < 0.05f ? 14.0f : 6.0f;
            s.cut = m_cut || (t < 0.015f);
            return s;
        }
        // Around the train while it turns
        const glm::vec3 side = m_jump == 0 ? -f.right : f.right;
        const float a = glm::mix(2.75f, 1.0f, eased(t));
        const float reach = m_jump == 0 ? 24.0f : 28.0f;
        s.eye = f.position + reach * (std::cos(a) * flat + std::sin(a) * side) + (6.0f + 4.0f * std::sin(3.0f * t)) * up;
        s.target = f.position + 3.0f * flat + 3.5f * up;
        s.fov = 0.98f;
        s.roll = 0.13f * std::sin(3.1f * t);
        s.follow = 6.0f;
        return s;
    }
    if (m_jump < 3) {
        const float ahead = kJumps[static_cast<size_t>(m_jump)].begin - m_way;
        chase(34.0f, 11.0f, 18.0f, 3.5f);
        if (ahead < 34.0f) { // down to the rails before the edge
            const float t = eased((34.0f - ahead) / 24.0f);
            s.eye += t * glm::vec3(0.0f, -1.5f, 0.0f);
            s.target += t * glm::vec3(0.0f, 4.0f, 0.0f);
            s.fov += 0.12f * t;
        }
        return s;
    }
    s.eye = stage.at({16.0f, 26.0f, 74.0f});
    s.target = glm::mix(stage.at({6.0f, 20.0f, 0.0f}), train, 0.6f);
    s.fov = 1.02f;
    s.follow = 2.5f;
    return s;
}

// ---- What is seen ------------------------------------------------------------------------------------------------------------

void Coaster::addBuilding(World& world, const Stage& stage, float restored) const
{
    static const MeshPtr deck = made([](MeshData& m) {
        m = deckMesh();
        m.append(stationMesh());
        m.append(smallRails(kTornTo, 1.0f));
        m.append(smallRails(0.0f, kTornFrom));
    });
    static const MeshPtr torn = std::make_shared<const MeshData>(smallRails(kTornFrom, kTornTo));
    static const MeshPtr roof = std::make_shared<const MeshData>(towerRoof());
    static const MeshPtr board = std::make_shared<const MeshData>(signBoard());
    static const MeshPtr letters = std::make_shared<const MeshData>(signLetters(false));
    static const MeshPtr loose = std::make_shared<const MeshData>(signLetters(true));
    static const std::array<MeshPtr, 2> lamps{{std::make_shared<const MeshData>(bulbs(0)), std::make_shared<const MeshData>(bulbs(1))}};
    static const std::array<MeshPtr, 2> carts{{std::make_shared<const MeshData>(cartMesh(true)), std::make_shared<const MeshData>(cartMesh(false))}};
    static const MeshPtr flag = std::make_shared<const MeshData>(pennant());

    const float r = glm::clamp(restored, 0.0f, 1.0f), ruin = 1.0f - r;
    const float time = stage.time * r;
    const auto add = [&](const MeshPtr& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) {
        world.props.push_back(meshProp(mesh, stage.pad * m, tint, emissive));
    };
    add(deck, glm::mat4(1.0f));
    if (r > 0.02f) // the missing rails come up out of the sea
        add(torn, moved({0.0f, -26.0f * ruin * ruin, 0.0f}));
    // The roof of the tower has slipped
    add(roof, moved({12.5f + 1.2f * ruin, kDeck + 29.0f - 0.7f * ruin, -14.0f}) * turned(0.32f * ruin, {0.4f, 0.0f, -1.0f}) * turned(0.9f * time, {0.0f, 1.0f, 0.0f}));
    const glm::mat4 sign = moved({0.0f, kDeck + 16.4f - 1.2f * ruin, 16.4f}) * turned(-0.13f * ruin, {0.0f, 0.0f, 1.0f});
    add(board, sign);
    const glm::vec4 lit = r > 0.5f ? glm::vec4(1.15f, 0.62f, 0.06f, 0.0f) : glm::vec4(0.75f, 0.68f, 0.58f, 1.0f);
    add(letters, sign * moved({0.0f, 0.0f, 0.65f}), lit, r > 0.5f);
    add(loose, sign * moved({-5.9f, -1.9f * ruin, 0.65f + 0.3f * ruin}) * turned(0.7f * ruin, {0.0f, 0.0f, 1.0f}), lit, r > 0.5f);
    const bool blink = std::fmod(stage.time, 0.9f) < 0.45f;
    for (size_t i = 0; i < 2; ++i) {
        const bool on = r > 0.35f && blink == (i == 0);
        add(lamps[i], glm::mat4(1.0f), r > 0.35f ? (on ? glm::vec4(2.0f, 1.5f, 0.6f, 0.0f) : glm::vec4(0.95f, 0.35f, 0.12f, 0.0f)) : glm::vec4(0.35f, 0.33f, 0.36f, 1.0f), r > 0.35f);
    }
    const Track& track = smallTrack();
    for (int i = 0; i < 4; ++i) {
        // Slower uphill than down, as it should be
        const float lap = std::fmod(0.045f * time, 1.0f);
        const float place = lap < 0.55f ? 0.62f * lap / 0.55f * 0.68f : glm::mix(0.4216f, 1.0f, (lap - 0.55f) / 0.45f);
        const Frame f = track.frameAt(track.length() * place + 12.0f - 3.6f * static_cast<float>(i));
        glm::mat4 m = f.matrix();
        if (i == 3) // the last one has jumped the rails
            m = m * moved({-2.2f * ruin, -0.8f * ruin, -1.5f * ruin}) * turned(0.9f * ruin, {0.3f, 0.6f, 1.0f});
        add(carts[i == 0 ? 0 : 1], m, i == 2 ? glm::vec4(1.0f, 0.75f, 0.45f, 1.0f) : glm::vec4(1.0f));
    }
    constexpr std::array<glm::vec4, 5> kFlags{{{-18.6f, kDeck, -8.0f, 1.0f}, {18.8f, kDeck, 9.0f, 1.0f}, {-11.0f, kDeck + 11.0f, 12.4f, 0.9f}, {11.0f, kDeck + 11.0f, 12.4f, 0.9f}, {-6.0f, kDeck, -19.4f, 1.0f}}};
    const std::array<glm::vec3, 5> colors{{kGold, kPink, kTeal, kGold, kRed}};
    for (size_t i = 0; i < kFlags.size(); ++i) {
        const float sway = 0.35f * std::sin(2.7f * stage.time + 1.3f * static_cast<float>(i)) * (0.3f + 0.7f * r);
        const float hang = i % 2 ? 0.35f * ruin : 0.0f;
        add(flag, moved(glm::vec3(kFlags[i])) * turned(hang, {0.0f, 0.0f, 1.0f}) * turned(1.2f + sway, {0.0f, 1.0f, 0.0f}) * scaled(glm::vec3(1.0f, 1.2f, 1.0f) * kFlags[i].w), glm::vec4(colors[i], 1.0f));
    }
}

void Coaster::addStars(World& world, float t) const
{
    for (const Obstacle& o : m_obstacles) {
        const float ahead = o.place - m_way;
        if (o.kind != Obstacle::Kind::Star || o.hit || ahead < -26.0f || ahead > 125.0f)
            continue;
        const glm::mat4 m = facing(world, o.place) * moved({6.2f * static_cast<float>(o.side), 6.0f + 0.5f * std::sin(4.0f * t + o.place), 0.0f}) * turned(3.0f * t + 0.4f * o.place, {0.0f, 1.0f, 0.0f});
        world.props.push_back(meshProp(starMesh(), m, glm::vec4(1.35f, 1.35f, 1.35f, 0.0f), true));
    }
}

// The page has no colours far from the train, so the stars that come are drawn on it.
void Coaster::drawStars(const hud::Canvas& c, const World& world) const
{
    for (const Obstacle& o : m_obstacles) {
        const float ahead = o.place - m_way - kNose;
        if (o.kind != Obstacle::Kind::Star || o.passed || ahead < 9.0f || ahead > 75.0f)
            continue;
        const hud::ScreenPoint p = c.project(on(world, o.place, 6.2f * static_cast<float>(o.side), 6.0f));
        if (!p.visible)
            continue;
        const float size = 1050.0f / (ahead + 40.0f) * eased((75.0f - ahead) / 12.0f) * c.u;
        const auto star = [&](float radius, ImU32 color) {
            const auto corner = [&](int i) {
                const float a = 0.2f * glm::pi<float>() * static_cast<float>(i) - 0.5f * glm::pi<float>();
                const float r = i % 2 ? 0.48f * radius : radius;
                return ImVec2(p.position.x + r * std::cos(a), p.position.y + r * std::sin(a));
            };
            for (int i = 0; i < 10; i += 2)
                c.list->AddQuadFilled(p.position, corner(i + 9), corner(i), corner(i + 1), color);
        };
        star(1.35f * size, hud::kInk);
        star(size, hud::kGold);
    }
}

void Coaster::addActors(World& world, const Stage& stage) const
{
    if (!m_live)
        return;
    const auto add = [&](const MeshPtr& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) {
        world.props.push_back(meshProp(mesh, m, tint, emissive));
    };
    const float t = stage.time;
    if (m_round == 0) {
        for (const Bend& bend : m_bends) { // red arrows on the outside
            if (bend.end < m_way - 30.0f || bend.begin > m_way + 160.0f)
                continue;
            for (float s = bend.begin - 4.0f; s < bend.end + 2.0f; s += 6.6f) {
                const Frame f = world.track.frameAt(s);
                const glm::vec3 out = static_cast<float>(bend.side) * f.right; // away from the inside
                const glm::vec3 z = -glm::normalize(glm::vec3(out.x, 0.0f, out.z));
                const glm::vec3 y(0.0f, 1.0f, 0.0f);
                const glm::mat4 m(glm::vec4(glm::cross(y, z), 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(f.position + 6.6f * out + 3.0f * y, 1.0f));
                const float flow = 1.0f + 0.45f * std::sin(9.0f * t - 0.5f * s);
                // Seen from the inside the way goes to the left in a bend to the left: turn the board over for it
                add(chevronMesh(), bend.side > 0 ? m : m * turned(glm::pi<float>(), {0.0f, 0.0f, 1.0f}), glm::vec4(glm::vec3(flow), 0.0f), true);
            }
        }
        if (m_splashed)
            return;
        // The beast: a head and a body that crawls along the rails, or a heap of ink that falls
        Frame head = world.track.frameAt(m_beast);
        glm::vec3 middle = head.position + (4.2f + 0.7f * std::sin(7.0f * t)) * head.up;
        const float bite = glm::clamp(1.0f - (m_way - kTail - m_beast - 6.0f) / 16.0f, 0.0f, 1.0f);
        if (m_shake == Shake::On) // climbs on the roof
            middle += 4.5f * eased(4.0f * m_shakeTime) * head.up + 0.9f * m_lean * head.right;
        if (m_flung > 0.0f)
            middle.y += 4.5f * m_flung / 1.15f + 9.0f * std::sin(glm::pi<float>() * glm::clamp(1.0f - m_flung / 1.15f, 0.0f, 1.0f));
        if (m_fall >= 0.0f)
            middle = m_fallFrom + glm::vec3(0.0f, -m_fall - kFallPull * m_fall * m_fall, 0.0f);
        world.ink.push_back({middle, 4.3f + 0.6f * bite});
        world.ink.push_back({middle + 2.6f * head.up + 0.4f * head.right, 2.6f});
        for (int i = 1; i <= 5; ++i) {
            const float k = static_cast<float>(i);
            const Frame f = world.track.frameAt(m_beast - 4.2f * k);
            const glm::vec3 wave = 1.3f * std::sin(6.0f * t - 0.9f * k) * f.right + (2.6f + 0.8f * std::sin(8.0f * t - 1.3f * k)) * f.up;
            const glm::vec3 p = m_fall >= 0.0f ? middle + glm::vec3(2.0f * std::sin(2.4f * k + 3.0f * m_fall), 2.7f * k, 2.0f * std::cos(2.4f * k)) : f.position + wave;
            world.ink.push_back({p, 3.7f - 0.42f * k});
        }
        for (const float side : {-1.0f, 1.0f}) { // arms that reach for the train
            for (int i = 0; i < 4; ++i) {
                const float k = static_cast<float>(i), reach = 3.6f + 1.5f * k;
                const float swing = std::sin(9.0f * t + (side > 0.0f ? 0.0f : 3.1f));
                world.ink.push_back({middle + side * reach * head.right + (0.9f * k + 1.6f * swing) * head.up + (1.3f * k + 1.3f * bite * k) * head.tangent, 1.55f - 0.2f * k});
            }
        }
        const glm::mat4 face = moved(middle + 3.9f * head.tangent) * glm::mat4(glm::mat3(head.matrix())) * scaled(glm::vec3(1.0f + 0.12f * bite));
        add(beastEyesMesh(), face, glm::vec4(1.6f, 1.5f, 1.2f, 0.0f), true);
        add(beastPupilsMesh(), face, glm::vec4(1.3f, 0.05f, 0.05f, 0.0f), true);
        return;
    }

    if (m_round == 1) {
        using Kind = Obstacle::Kind;
        addStars(world, t);
        for (const Obstacle& o : m_obstacles) {
            const float ahead = o.place - m_way;
            if (ahead < -26.0f || ahead > (o.kind == Kind::Wall ? 190.0f : 125.0f))
                continue;
            const size_t first = world.props.size();
            const float side = static_cast<float>(o.side);
            const glm::mat4 at = facing(world, o.place), swapped = facing(world, o.place, o.side < 0);
            switch (o.kind) {
            case Kind::Star: break;
            case Kind::Block:
                add(postsMesh(), at);
                add(blockMesh(), swapped * moved({0.0f, o.hit ? 1.5f : 0.0f, 0.0f}) * (o.hit ? turned(0.35f, {0.0f, 1.0f, 0.2f}) : glm::mat4(1.0f)));
                if (!o.passed) // the sign for the next one may point elsewhere
                    add(chevronMesh(), at * moved({0.0f, 17.4f, 0.0f}) * (o.side > 0 ? turned(glm::pi<float>(), {0.0f, 0.0f, 1.0f}) : glm::mat4(1.0f)) * scaled(glm::vec3(1.35f)), glm::vec4(glm::vec3(1.0f + 0.5f * std::sin(12.0f * t)), 0.0f), true);
                break;
            case Kind::Glove: {
                const float out = o.clock < 0.0f ? 0.0f : o.clock < 0.16f ? eased(o.clock / 0.16f) * 1.12f : std::max(1.0f - 0.9f * std::max(o.clock - 0.6f, 0.0f), 0.0f);
                const float ready = o.clock < 0.0f && ahead < 60.0f ? 0.35f * std::sin(40.0f * t) : 0.0f; // it trembles
                const float x = 7.6f - 5.6f * out;
                add(gloveBoxMesh(), swapped);
                add(gloveMesh(), swapped * moved({x, 5.4f + 0.3f * ready, ready}) * scaled(glm::vec3(1.0f + 0.25f * out)));
                add(springMesh(), swapped * moved({x + 6.0f, 5.4f, 0.0f}) * scaled({std::max(11.4f - x - 6.0f, 0.4f), 1.0f, 1.0f}));
                if (!o.passed)
                    add(chevronMesh(), at * moved({-9.0f * side, 13.0f, 0.0f}) * (o.side > 0 ? turned(glm::pi<float>(), {0.0f, 0.0f, 1.0f}) : glm::mat4(1.0f)) * scaled(glm::vec3(1.35f)), glm::vec4(glm::vec3(1.0f + 0.5f * std::sin(12.0f * t)), 0.0f), true);
                break;
            }
            case Kind::Paper:
                add(postsMesh(), at);
                add(paperMesh(o.hit), at);
                break;
            case Kind::Whale: {
                const float k = (o.clock - 1.35f) / 2.0f;
                for (const float x : {-6.4f, 6.4f}) { // lamps that warn
                    add(lampPostMesh(), at * moved({x, 0.0f, 9.0f}));
                    add(lampMesh(), at * moved({x, 5.4f, 9.3f}), std::fmod(t + (x > 0.0f ? 0.25f : 0.0f), 0.5f) < 0.25f || o.clock > 3.0f ? glm::vec4(o.clock > 3.0f ? glm::vec3(0.1f, 1.7f, 0.3f) : glm::vec3(2.0f, 0.1f, 0.05f), 0.0f) : glm::vec4(0.3f, 0.05f, 0.05f, 0.0f), true);
                }
                if (k > -0.12f && k < 1.12f) {
                    const float x = glm::mix(25.0f, -25.0f, k), water = -glm::vec3(at[3]).y;
                    const float y = water - 5.0f + (13.0f - water) * 4.0f * k * (1.0f - k);
                    const float pitch = std::atan2((13.0f - water) * 4.0f * (1.0f - 2.0f * k), 50.0f);
                    add(whaleMesh(), at * moved({x, y, 0.0f}) * turned(-0.5f * glm::pi<float>(), {0.0f, 1.0f, 0.0f}) * turned(-pitch, {1.0f, 0.0f, 0.0f}) * turned(0.35f * std::sin(3.0f * k), {0.0f, 0.0f, 1.0f}) * scaled(glm::vec3(1.12f)));
                }
                break;
            }
            case Kind::Hammer: {
                // Three blows, then it rests, and one more for those who sleep
                const auto lift = [](float c) {
                    const auto blow = [c](float at) { return c < at ? eased((at - c) / 0.22f) : eased((c - at - 0.25f) / 0.45f); };
                    return c < 0.0f ? 1.0f : c < 0.85f ? blow(0.35f) : c < 1.85f ? blow(1.35f) : c < 4.0f ? blow(2.35f) : blow(5.6f);
                };
                const float high = lift(o.clock);
                const bool go = o.clock > 2.6f && o.clock < 5.0f;
                add(hammerPostMesh(), swapped);
                add(hammerMesh(), swapped * moved({12.0f, 4.6f, 0.0f}) * turned(-1.15f * high, {0.0f, 0.0f, 1.0f}));
                add(lampMesh(), swapped * moved({12.0f, 9.0f, 0.0f}) * scaled(glm::vec3(1.3f)), go ? glm::vec4(0.1f, 1.8f, 0.3f, 0.0f) : glm::vec4(2.0f, 0.1f, 0.05f, 0.0f), true);
                break;
            }
            case Kind::Wall:
                if (m_wallGone)
                    break;
                add(brickWallMesh(), at);
                for (size_t i = 0; i < kWeak.size(); ++i) {
                    if (!m_weakHit[i])
                        add(weakMesh(), at * moved(kWeak[i]) * scaled(glm::vec3(1.0f + 0.12f * std::sin(10.0f * t))), glm::vec4(1.4f, 1.4f, 1.4f, 0.0f), true);
                    else
                        add(lampMesh(), at * moved(kWeak[i]) * scaled({2.0f, 2.0f, 0.4f}), glm::vec4(0.05f, 0.02f, 0.08f, 1.0f));
                }
                break;
            }
            // What lies behind crumbles away before the camera runs into it
            const float gone = eased((-ahead - 12.0f) / 14.0f);
            for (size_t i = first; i < world.props.size() && gone > 0.0f; ++i)
                world.props[i].dissolve = gone;
        }
        for (const Chunk& c : m_chunks) {
            if (c.position.y > -4.0f)
                add(brickMesh(), moved(c.position) * turned(5.0f * c.age, c.axis));
        }
        return;
    }

    // Three: the edges of the gaps, arrows and the ring of fire
    addStars(world, t);
    for (int j = 0; j < 3; ++j) {
        const Jump& jump = kJumps[static_cast<size_t>(j)];
        if (jump.begin > m_way + 170.0f || jump.end < m_way - 60.0f)
            continue;
        if (j == m_jump || (j == m_jump - 1 && m_phase == Phase::Run)) {
            if (j == m_jump) {
                add(brokenEndMesh(), world.track.frameAt(jump.begin).matrix());
                add(brokenEndMesh(), world.track.frameAt(jump.end).matrix() * turned(glm::pi<float>(), {0.0f, 1.0f, 0.0f}));
            }
            for (int i = 0; i < 4; ++i) { // arrows along the ramp: they run towards the edge
                const float s = jump.begin - 4.0f - 8.0f * static_cast<float>(i);
                const Frame f = world.track.frameAt(s);
                const float flow = std::fmod(2.5f * t + 0.25f * static_cast<float>(i), 1.0f) < 0.4f ? 1.8f : 0.7f;
                for (const float side : {-1.0f, 1.0f}) {
                    const glm::mat4 m = f.matrix() * moved({5.2f * side, 2.2f, 0.0f}) * turned(-0.5f * glm::pi<float>(), {0.0f, 1.0f, 0.0f});
                    add(chevronMesh(), m * scaled(glm::vec3(0.85f)), glm::vec4(glm::vec3(flow), 0.0f), true);
                }
            }
            for (const float side : {-1.0f, 1.0f}) { // where to come down
                const Frame f = world.track.frameAt(jump.end + 3.0f);
                add(lampMesh(), moved(f.position + 5.0f * side * f.right + 2.0f * f.up) * scaled(glm::vec3(1.1f)), glm::vec4(0.1f, 1.7f, 0.4f, 0.0f), true);
            }
        }
    }
    if (m_jump == 2) {
        const Jump& jump = kJumps[2];
        const Frame f = world.track.frameAt(glm::mix(jump.begin, jump.end, 0.9f));
        const float burst = 1.0f + 5.0f * m_fired;
        if (m_fired < 0.7f) {
            const glm::mat4 m = moved(3.5f * f.up) * f.matrix() * scaled(glm::vec3(burst, burst, 1.0f));
            add(fireRingMesh(), m);
            add(flamesMesh(), m * turned(2.0f * t, {0.0f, 0.0f, 1.0f}) * scaled(glm::vec3(1.0f + 0.05f * std::sin(23.0f * t))), glm::vec4(2.0f, 0.5f, 0.05f, 0.0f), true);
            add(flamesMesh(), m * turned(-2.7f * t, {0.0f, 0.0f, 1.0f}) * scaled(glm::vec3(0.96f + 0.05f * std::sin(31.0f * t))), glm::vec4(2.2f, 1.4f, 0.2f, 0.0f), true);
        }
    }
}

// ---- Lettering ------------------------------------------------------------------------------------------------------------

// A speedometer: green is where one wants to be, red where one does not.
void Coaster::dial(const hud::Canvas& c, float low, float high, const char* note) const
{
    constexpr float kFrom = 2.62f, kTo = 6.81f, kMost = 54.0f;
    const float u = c.u;
    const ImVec2 p(122.0f * u, c.height - 104.0f * u);
    const float r = 82.0f * u;
    const auto angle = [&](float v) { return glm::mix(kFrom, kTo, glm::clamp(v / kMost, 0.0f, 1.0f)); };
    c.list->AddCircleFilled(ImVec2(p.x + 5.0f * u, p.y + 6.0f * u), r + 13.0f * u, hud::withAlpha(hud::kInk, 0.6f), 48);
    c.list->AddCircleFilled(p, r + 13.0f * u, hud::kInk, 48);
    c.list->AddCircleFilled(p, r + 8.0f * u, hud::kPaper, 48);
    const auto arc = [&](float a, float b, ImU32 color) {
        if (b <= a)
            return;
        c.list->PathArcTo(p, r - 8.0f * u, angle(a), angle(b), 32);
        c.list->PathStroke(color, ImDrawFlags_None, 17.0f * u);
    };
    arc(0.0f, kMost, IM_COL32(196, 178, 190, 255));
    arc(0.0f, low, IM_COL32(120, 150, 210, 255));
    arc(low, high, hud::kGreen);
    arc(high, kMost, hud::kRed);
    for (int i = 0; i <= 6; ++i) {
        const float a = glm::mix(kFrom, kTo, static_cast<float>(i) / 6.0f);
        c.list->AddLine(ImVec2(p.x + (r - 17.0f * u) * std::cos(a), p.y + (r - 17.0f * u) * std::sin(a)), ImVec2(p.x + r * std::cos(a), p.y + r * std::sin(a)), hud::kInk, 3.0f * u);
    }
    const float needle = angle(m_v + 0.35f * std::sin(40.0f * m_age));
    const glm::vec2 d(std::cos(needle), std::sin(needle)), n(-d.y, d.x);
    c.list->AddTriangleFilled(ImVec2(p.x + (r - 6.0f * u) * d.x, p.y + (r - 6.0f * u) * d.y), ImVec2(p.x + 8.0f * u * n.x, p.y + 8.0f * u * n.y), ImVec2(p.x - 8.0f * u * n.x, p.y - 8.0f * u * n.y), hud::kInk);
    c.list->AddCircleFilled(p, 12.0f * u, hud::kInk, 24);
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(3.0f * m_v));
    const bool good = m_v >= low && m_v <= high;
    c.text(p.x, p.y + 22.0f * u, 40.0f * u, good ? hud::kGreen : m_v > high ? hud::kRed : hud::kBlue, buffer, hud::Canvas::Align::Center);
    if (note)
        c.text(p.x + 108.0f * u, p.y + 48.0f * u, 24.0f * u, hud::kPaper, note);
}

void Coaster::banner(const hud::Canvas& c, const char* line, ImU32 color, float y, float size, float time)
{
    const float beat = 1.0f + 0.05f * std::sin(12.0f * time);
    const float s = size * beat * c.u;
    const float w = c.keyLineWidth(line, s);
    const float x = 0.5f * (c.width - w), pad = 26.0f * c.u;
    c.slab(x - pad - 5.0f * c.u, y * c.u - 1.05f * s - 5.0f * c.u, w + 2.0f * pad + 10.0f * c.u, 2.1f * s + 10.0f * c.u, hud::kInk);
    c.slab(x - pad, y * c.u - 1.05f * s, w + 2.0f * pad, 2.1f * s, color);
    c.keyLine(x, y * c.u, s, hud::kPaper, line, time);
}

void Coaster::drawHud(const hud::Canvas& c, const Stage& stage) const
{
    using hud::Canvas;
    const float u = c.u;
    const float low = c.height / u - 66.0f; // the line of the hints
    // Three arrows that run to one side
    const auto arrows = [&](int side, float y, ImU32 color, float size) {
        for (int i = 0; i < 3; ++i) {
            const float k = static_cast<float>(i) - 1.0f;
            const float lit = std::fmod(3.0f * m_age - 0.33f * static_cast<float>(side > 0 ? i : 2 - i) + 3.0f, 1.0f) < 0.45f ? 1.0f : 0.8f;
            c.arrow(ImVec2(0.5f * c.width + 1.7f * size * k * u, y * u), {static_cast<float>(side), 0.0f}, size * lit * u, lit > 0.9f ? color : hud::kPaper);
        }
    };

    if (m_round == 0 && (m_shake == Shake::On || m_flung > 0.0f)) {
        if (m_shake != Shake::On)
            return;
        banner(c, "IT'S GOT US!  SHAKE IT OFF!", hud::kViolet, 150.0f, 40.0f, m_age);
        const float middle = 0.5f * c.width, y = (low - 44.0f) * u, wide = 250.0f * u;
        c.bar(middle - 0.5f * wide, y - 17.0f * u, wide, 34.0f * u, static_cast<float>(m_shakes) / static_cast<float>(kShakes), hud::kGold, kShakes);
        c.timeRing(ImVec2(middle, y - 62.0f * u), 24.0f * u, std::max(1.0f - m_shakeTime / kShakeTime, 0.0f), m_shakeTime > 0.65f * kShakeTime ? hud::kRed : hud::kGold);
        for (const int side : {-1, 1}) { // one after the other
            const bool now = m_shakeSide == 0 ? (side < 0) == (std::fmod(m_age, 0.5f) < 0.25f) : side != m_shakeSide;
            const ImVec2 p(middle + static_cast<float>(side) * 205.0f * u, y);
            const float radius = (now ? 60.0f : 42.0f) * u, size = (now ? 46.0f : 30.0f) * u;
            c.list->AddCircleFilled(p, radius, hud::kInk, 40);
            c.list->AddCircleFilled(p, radius - 5.0f * u, now ? hud::kPink : hud::kDark, 40);
            const char* key = side < 0 ? "[A]" : "[D]";
            c.keyLine(p.x - 0.5f * c.keyLineWidth(key, size), p.y, size, hud::kPaper, key);
        }
        return;
    }
    if (m_round == 0) {
        const Bend* next = nullptr;
        for (const Bend& b : m_bends) {
            if (!b.done && b.begin - m_way < 62.0f) {
                next = &b;
                break;
            }
        }
        const bool loop = m_way > m_bends.back().end && m_loopSpeed == 0.0f;
        if (m_loopSpeed == 0.0f)
            dial(c, next ? 0.72f * next->limit : loop ? 29.0f : 24.0f, next ? next->limit : 54.0f, next ? "RED BEND" : loop ? "FOR THE LOOP" : nullptr);
        if (m_tipping >= 0) {
            const int side = m_bends[static_cast<size_t>(m_tipping)].side;
            banner(c, side > 0 ? "HOLD ON!  LEAN  [D]" : "HOLD ON!  LEAN  [A]", hud::kRed, 178.0f, 44.0f, m_age);
            arrows(side, 258.0f, hud::kGold, 34.0f);
            c.timeRing(ImVec2(0.5f * c.width, 330.0f * u), 26.0f * u, 1.0f - (m_tip + m_wrong) / 1.9f, hud::kGold);
        } else if (m_loopSpeed == 0.0f && m_way - kTail - m_beast < 20.0f && !(next && m_v > 0.95f * next->limit)) {
            banner(c, "IT BITES!  FASTER  [W]", hud::kViolet, 150.0f, 38.0f, m_age);
        } else if (next) {
            const bool fast = m_v > next->limit;
            arrows(next->side, 128.0f, hud::kRed, 30.0f);
            if (fast)
                banner(c, "BRAKE!  [S]", hud::kRed, 196.0f, 36.0f, m_age);
        } else if (loop) {
            banner(c, "LOOP AHEAD!  FULL STEAM  [W]", hud::kBlue, 150.0f, 34.0f, m_age);
        } else if (m_loopSpeed == 0.0f && m_v < 24.0f) {
            banner(c, "FASTER!  [W]", hud::kBlue, 150.0f, 34.0f, m_age);
        }
        if (m_loopSpeed == 0.0f) { // how far behind the ink is
            const float gap = std::max(m_way - kTail - m_beast - 5.0f, 0.0f);
            const float x = c.width - 330.0f * u, y = low * u;
            const bool close = gap < 13.0f;
            c.bar(x, y, 290.0f * u, 22.0f * u, 1.0f - gap / 60.0f, close ? hud::kRed : hud::kViolet, 0);
            c.text(x, y - 36.0f * u, 26.0f * u, close && std::fmod(m_age, 0.3f) < 0.15f ? hud::kRed : hud::kPaper, close ? "IT BITES!" : "THE INK");
        }
        return;
    }

    if (m_round == 1) {
        using Kind = Obstacle::Kind;
        drawStars(c, stage.world);
        const Obstacle* next = nullptr;
        for (const Obstacle& o : m_obstacles) {
            const float sight = o.kind == Kind::Block || o.kind == Kind::Glove ? 46.0f : 62.0f;
            if (!o.passed && o.place - m_way - kNose < sight && o.kind != Kind::Star) {
                next = &o;
                break;
            }
        }
        const bool stars = std::any_of(m_obstacles.begin(), m_obstacles.end(), [this](const Obstacle& o) { return o.kind == Kind::Star && !o.passed && o.place - m_way < 62.0f; });
        if (stars && !next)
            banner(c, "LEAN FOR THE STARS  [A]  [D]", hud::kBlue, 150.0f, 30.0f, m_age);
        if (!next)
            return;
        switch (next->kind) {
        case Kind::Block:
        case Kind::Glove:
            banner(c, next->side > 0 ? "LEAN LEFT  [A]" : "LEAN RIGHT  [D]", next->kind == Kind::Block ? hud::kOrange : hud::kRed, 150.0f, 38.0f, m_age);
            arrows(-next->side, 226.0f, hud::kGold, 30.0f);
            break;
        case Kind::Paper:
            banner(c, "HOLD  [SHIFT]  TEAR IT!", hud::kPink, 150.0f, 38.0f, m_age);
            break;
        case Kind::Whale:
            if (next->clock < 2.6f)
                banner(c, "WHALE!  BRAKE  [S]", hud::kRed, 150.0f, 40.0f, m_age);
            else
                banner(c, "GO!", hud::kGreen, 150.0f, 40.0f, m_age);
            break;
        case Kind::Hammer:
            if (next->clock < 2.6f || next->clock > 5.1f)
                banner(c, "HAMMER!  BRAKE  [S]", hud::kRed, 150.0f, 40.0f, m_age);
            else
                banner(c, "GO!", hud::kGreen, 150.0f, 40.0f, m_age);
            break;
        case Kind::Wall: {
            if (next->place - m_way - kNose > kWallNear)
                break;
            banner(c, "[MOUSE]  HIT THE WEAK POINTS!", hud::kRed, 150.0f, 40.0f, m_age);
            const glm::mat4 at = facing(stage.world, next->place);
            const float left = 1.0f - m_wallTime / kWallTime;
            for (size_t i = 0; i < kWeak.size(); ++i) {
                const hud::ScreenPoint p = c.project(glm::vec3(at * glm::vec4(kWeak[i], 1.0f)));
                if (m_weakHit[i] || !p.visible)
                    continue;
                const float drop = std::max(1.0f - 3.0f * m_wallTime, 0.0f);
                // The page has no colours there yet, so the target is drawn once more
                const float beat = (1.0f + 0.08f * std::sin(14.0f * m_age)) * u;
                c.list->AddCircleFilled(p.position, 35.0f * beat, hud::kInk, 32);
                c.list->AddCircleFilled(p.position, 31.0f * beat, hud::kRed, 32);
                c.list->AddCircleFilled(p.position, 20.0f * beat, hud::kPaper, 32);
                c.list->AddCircleFilled(p.position, 10.0f * beat, hud::kRed, 24);
                c.timeRing(p.position, (46.0f + 90.0f * drop) * u, left, left < 0.35f ? hud::kRed : hud::kGold);
            }
            break;
        }
        case Kind::Star: break;
        }
        return;
    }

    if (m_jump >= 3)
        return;
    const Jump& jump = kJumps[static_cast<size_t>(m_jump)];
    if (m_phase == Phase::Run) {
        const float ahead = jump.begin - m_way;
        bool starsNear = false;
        for (const Obstacle& o : m_obstacles)
            starsNear = starsNear || (!o.passed && o.place - m_way < 50.0f);
        drawStars(c, stage.world);
        dial(c, jump.least, std::min(jump.most, 54.0f), m_jump == 1 ? "SHORT LANDING" : m_jump == 2 ? "THE GREAT LEAP" : "THE GAP");
        if (m_taken) {
            banner(c, "HOLD ON!", hud::kGreen, 150.0f, 40.0f, m_age);
        } else if (m_early > 0.0f) {
            banner(c, "TOO EARLY!", hud::kOrange, 150.0f, 40.0f, m_age);
        } else if (ahead < 30.0f) {
            const bool now = ahead < kEarly;
            banner(c, now ? "NOW!  [SPACE]" : "READY...  [SPACE]", now ? hud::kGreen : hud::kOrange, 150.0f, now ? 48.0f : 38.0f, m_age);
            const hud::ScreenPoint p = c.project(on(stage.world, jump.begin, 0.0f, 1.0f));
            if (p.visible) // closes on the edge
                c.timeRing(p.position, (28.0f + 3.4f * std::max(ahead, 0.0f)) * u, 1.0f, now ? hud::kGreen : hud::kGold);
        } else if (starsNear) {
            banner(c, m_jump == 2 ? "CHARGE THE TURBO  [A]  [D]" : "GRAB THE STARS  [A]  [D]", hud::kBlue, 150.0f, 32.0f, m_age);
        } else if (m_v > jump.most) {
            banner(c, "TOO FAST!  BRAKE  [S]", hud::kRed, 150.0f, 34.0f, m_age);
        } else if (m_v < jump.least) {
            banner(c, m_jump == 2 ? "TURBO!  HOLD  [SHIFT]" : "MORE SPEED!  [W]", m_jump == 2 ? hud::kPink : hud::kBlue, 150.0f, 34.0f, m_age);
        } else if (ahead < 130.0f) {
            banner(c, m_jump == 0 ? "GOOD!  KEEP GOING  [W]" : m_jump == 1 ? "KEEP IT GREEN  [W]  [S]" : "TURBO!  KEEP IT ON  [SHIFT]", hud::kGreen, 150.0f, 28.0f, m_age);
        }
        if (ahead < 170.0f && ahead > 0.0f) {
            char buffer[24];
            std::snprintf(buffer, sizeof(buffer), "%d m", static_cast<int>(ahead));
            c.text(c.width - 40.0f * u, (low - 16.0f) * u, 40.0f * u, hud::kPaper, buffer, Canvas::Align::Right);
        }
        return;
    }
    if (m_failed)
        return;
    // The tricks: the one to press is large and has a clock
    const float share = airShare();
    const float gap = 132.0f, first = 0.5f * c.width - 0.5f * gap * static_cast<float>(jump.tricks - 1) * u;
    for (int k = 0; k < jump.tricks; ++k) {
        const size_t i = static_cast<size_t>(k);
        const auto [from, to] = trickWindow(k);
        const bool now = k == m_trickNow && share >= from - 0.3f / jump.seconds;
        const ImVec2 p(first + gap * static_cast<float>(k) * u, (low - 40.0f) * u);
        const float radius = (now ? 56.0f : 38.0f) * u;
        const ImU32 fill = m_trick[i] > 0 ? hud::kGreen : m_trick[i] < 0 ? IM_COL32(120, 90, 110, 255) : now ? hud::kPink : hud::kDark;
        c.list->AddCircleFilled(p, radius, hud::kInk, 40);
        c.list->AddCircleFilled(p, radius - 5.0f * u, fill, 40);
        const char key[4] = {'[', m_keys[i], ']', 0};
        const float size = (now ? 42.0f : 26.0f) * u;
        if (m_trick[i] == 0)
            c.keyLine(p.x - 0.5f * c.keyLineWidth(key, size), p.y, size, hud::kPaper, key, now ? m_age : 0.0f);
        else
            c.text(p.x, p.y - 17.0f * u, 34.0f * u, hud::kPaper, m_trick[i] > 0 ? "OK" : "X", Canvas::Align::Center);
        if (now)
            c.timeRing(p, 64.0f * u, glm::clamp(1.0f - (share - from) / (to - from), 0.0f, 1.0f), hud::kGold);
    }
}

// ---- A good player ------------------------------------------------------------------------------------------------------------

Input Coaster::autoplay(const Stage& stage, const PassView& view)
{
    Input in;
    const World& world = stage.world;
    if (m_round == 0) {
        if (m_tipping >= 0) { // sees it, then throws himself to the other side
            const int side = m_bends[static_cast<size_t>(m_tipping)].side;
            in.right = side > 0 && m_tip > 0.75f;
            in.left = side < 0 && m_tip > 0.75f;
            return in;
        }
        if (m_shake == Shake::On) {
            const int swing = static_cast<int>(std::floor((m_shakeTime - 0.7f) / 0.27f));
            in.left = swing >= 0 && swing % 2 == 0;
            in.right = swing >= 0 && swing % 2 == 1;
            return in;
        }
        float wish = 41.0f;
        for (size_t i = 0; i < m_bends.size(); ++i) {
            const Bend& b = m_bends[i];
            if (b.done || i == 5) // too late for this one: also good players lose their nerve
                continue;
            const float safe = b.limit - 1.2f, way = std::max(b.begin - 4.0f - m_way, 0.0f);
            wish = std::min(wish, std::sqrt(safe * safe + 2.0f * 13.0f * way));
        }
        in.up = m_v < wish - 0.8f;
        in.down = m_v > wish + 0.3f;
        return in;
    }
    if (m_round == 1) {
        using Kind = Obstacle::Kind;
        for (const Obstacle& o : m_obstacles) {
            const float ahead = o.place - m_way - kNose;
            if (ahead > 62.0f)
                break;
            const int away = o.kind == Kind::Star ? o.side : -o.side;
            if (o.kind == Kind::Star || o.kind == Kind::Block || o.kind == Kind::Glove) {
                if ((o.kind == Kind::Star ? !o.passed && ahead < 10.0f : ahead < 17.0f && ahead > -14.0f)) { // also the caboose has to get past
                    in.right = away > 0;
                    in.left = away < 0;
                    break;
                }
                continue;
            }
            if (o.passed)
                continue;
            if (o.kind == Kind::Paper)
                in.dash = ahead < 44.0f;
            else if (o.kind == Kind::Whale)
                in.down = o.clock > 0.35f && o.clock < 2.9f && m_v * std::max(3.0f - o.clock, 0.0f) > ahead - 5.0f;
            else if (o.kind == Kind::Hammer)
                in.down = o.clock > 0.35f && o.clock < 2.8f && m_v * std::max(2.9f - o.clock, 0.0f) > ahead - 5.0f;
            else if (ahead < kWallNear) {
                for (size_t i = 0; i < kWeak.size(); ++i) {
                    if (m_weakHit[i])
                        continue;
                    in = aimAt(view, glm::vec3(facing(world, o.place) * glm::vec4(kWeak[i], 1.0f)));
                    in.pressed = in.held = m_wallTime > 0.75f + 0.62f * static_cast<float>(i);
                    break;
                }
            }
            break;
        }
        return in;
    }
    if (m_jump >= 3)
        return in;
    const Jump& jump = kJumps[static_cast<size_t>(m_jump)];
    if (m_phase == Phase::Run) {
        const float ahead = jump.begin - m_way;
        const float wish = m_jump == 1 ? (ahead > 110.0f ? 39.0f : 29.5f) : 50.0f;
        in.up = m_v < wish - 0.5f;
        in.down = m_v > wish + 1.0f;
        in.dash = m_jump == 2 && ahead < 120.0f;
        in.action = ahead < 6.5f && !m_taken;
        for (const Obstacle& o : m_obstacles) {
            if (!o.passed && o.place - m_way - kNose < 11.0f) {
                in.right = o.side > 0;
                in.left = o.side < 0;
                break;
            }
        }
        return in;
    }
    if (!m_failed && m_trickNow < jump.tricks) {
        const auto [from, to] = trickWindow(m_trickNow);
        if (airShare() > glm::mix(from, to, 0.5f)) {
            const char key = m_keys[static_cast<size_t>(m_trickNow)];
            in.left = key == 'A';
            in.right = key == 'D';
            in.down = key == 'S';
        }
    }
    return in;
}

} // namespace

std::unique_ptr<Attraction> makeCoaster() { return std::make_unique<Coaster>(); }

} // namespace park
