// The drawing ride. The mouse is a brush, and what it draws becomes real: a loop turns into a whirlpool, a line
// into a wall or a route, a sign in the sky into the thing that it shows.
#include "core/ModelKit.h"
#include "park/Attraction.h"
#include "park/Solid.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace park {

namespace {

using namespace models::kit;
using hud::Canvas;

constexpr float kTau = 6.28318531f;
const glm::vec3 kInkBlack = srgb(0x241238), kCream = srgb(0xFFF1D6), kGoldPaint = srgb(0xF6B52C), kBrass = srgb(0xD9932B);
const glm::vec3 kRedPaint = srgb(0xE8402F), kTealPaint = srgb(0x1FB5AC), kWood = srgb(0xA5622F), kWoodDark = srgb(0x6E3B22);

// ---- Small mathematics. Everything on the sea is flat: x and z of the pad. ----

glm::vec3 onSea(const glm::vec2& p, float y = 0.0f) { return {p.x, y, p.y}; }
glm::vec2 unit(const glm::vec2& v)
{
    const float length = glm::length(v);
    return length > 1e-4f ? v / length : glm::vec2(1.0f, 0.0f);
}
glm::vec2 onRing(float angle) { return {std::cos(angle), std::sin(angle)}; }
float cross2(const glm::vec2& a, const glm::vec2& b) { return a.x * b.y - a.y * b.x; }
float ease(float t)
{
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

bool inside(const std::vector<glm::vec2>& loop, const glm::vec2& p)
{
    bool in = false;
    for (size_t i = 0, k = loop.size() - 1; i < loop.size(); k = i++) {
        if ((loop[i].y > p.y) != (loop[k].y > p.y) && p.x < (loop[k].x - loop[i].x) * (p.y - loop[i].y) / (loop[k].y - loop[i].y) + loop[i].x)
            in = !in;
    }
    return in;
}

bool crosses(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec2& d)
{
    const float x = cross2(b - a, d - c);
    if (std::abs(x) < 1e-6f)
        return false;
    const float s = cross2(c - a, d - c) / x, t = cross2(c - a, b - a) / x;
    return s >= 0.0f && s <= 1.0f && t >= 0.0f && t <= 1.0f;
}

glm::vec2 nearestOn(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
{
    const glm::vec2 way = b - a;
    return a + glm::clamp(glm::dot(p - a, way) / std::max(glm::dot(way, way), 1e-6f), 0.0f, 1.0f) * way;
}

float lengthOf(const std::vector<glm::vec2>& line)
{
    float sum = 0.0f;
    for (size_t i = 1; i < line.size(); ++i)
        sum += glm::distance(line[i - 1], line[i]);
    return sum;
}

glm::mat4 standing(const glm::vec3& position, float yaw, float size)
{
    return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), position), yaw, glm::vec3(0.0f, 1.0f, 0.0f)), glm::vec3(size));
}

// ---- Models ----

using Model = std::shared_ptr<const MeshData>;
Model share(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

// A flat ellipse that faces +Z, for painted pictures.
void addSpot(MeshData& mesh, const glm::vec2& at, const glm::vec2& radii, float z, const glm::vec3& color)
{
    std::vector<glm::vec3> corners;
    for (int i = 0; i < 18; ++i) {
        const glm::vec2 p = at + radii * onRing(kTau * static_cast<float>(i) / 18.0f);
        corners.emplace_back(p, z);
    }
    addPolygon(mesh, corners, color);
}

void addPatch(MeshData& mesh, const glm::vec2& low, const glm::vec2& high, float z, const glm::vec3& color)
{
    addPolygon(mesh, {{low.x, low.y, z}, {high.x, low.y, z}, {high.x, high.y, z}, {low.x, high.y, z}}, color);
}

// A carved gold frame around an opening of 2 x 2 units, with a white sheet at the back.
MeshData frameOf(const glm::vec2& half, float width, const glm::vec3& gold)
{
    MeshData mesh;
    const glm::vec3 shade = 0.55f * gold;
    for (const float side : {-1.0f, 1.0f}) {
        mesh.append(bevelBox({half.x + width, 0.5f * width, 0.32f * width}, 0.1f * width, gold), place({0.0f, side * (half.y + 0.5f * width), 0.0f}));
        mesh.append(bevelBox({0.5f * width, half.y + width, 0.32f * width}, 0.1f * width, gold), place({side * (half.x + 0.5f * width), 0.0f, 0.0f}));
        mesh.append(bevelBox({half.x, 0.12f * width, 0.4f * width}, 0.04f * width, shade), place({0.0f, side * (half.y + 0.05f * width), 0.0f}));
        mesh.append(bevelBox({0.12f * width, half.y, 0.4f * width}, 0.04f * width, shade), place({side * (half.x + 0.05f * width), 0.0f, 0.0f}));
        for (const float up : {-1.0f, 1.0f}) // a boss on every corner
            mesh.append(ellipsoid(glm::vec3(0.72f * width, 0.72f * width, 0.55f * width), 10, gold), place({side * (half.x + 0.5f * width), up * (half.y + 0.5f * width), 0.0f}));
    }
    mesh.append(bevelBox({half.x, half.y, 0.08f}, 0.02f, kCream), place({0.0f, 0.0f, -0.12f}));
    return mesh;
}

const Model& deckMesh()
{
    static const Model mesh = [] {
        MeshData deck = models::lathe({{0.0f, -1.2f}, {8.6f, -1.2f}, {9.7f, -0.2f}, {9.7f, 1.0f}}, 24, kWoodDark);
        deck.append(models::lathe({{9.7f, 1.0f}, {9.9f, 1.05f}, {9.9f, 1.5f}, {9.5f, 1.65f}, {0.0f, 1.65f}}, 24, kWood));
        for (int i = 0; i < 24; ++i) { // the striped skirt
            const float turn = 15.0f * static_cast<float>(i) + 7.5f;
            deck.append(bevelBox({1.2f, 0.72f, 0.14f}, 0.05f, i % 2 ? kCream : kTealPaint), place({0.0f, 0.0f, 0.0f}, {0.0f, turn, 0.0f}) * place({0.0f, 0.35f, 9.68f}));
            deck.append(bevelBox({0.05f, 0.05f, 4.2f}, 0.02f, kWoodDark), place({0.0f, 0.0f, 0.0f}, {0.0f, turn, 0.0f}) * place({0.0f, 1.66f, 5.2f}));
        }
        deck.append(bevelBox({1.7f, 0.35f, 0.9f}, 0.1f, kRedPaint), place({0.0f, 0.75f, 10.3f})); // steps
        deck.append(bevelBox({1.7f, 0.35f, 0.9f}, 0.1f, kRedPaint), place({0.0f, 0.1f, 11.2f}));
        for (int i = 0; i < 12; ++i) { // the railing, open at the steps
            const float a = 30.0f * static_cast<float>(i) + 15.0f;
            deck.append(models::lathe({{0.22f, 0.0f}, {0.12f, 0.3f}, {0.12f, 1.5f}, {0.3f, 1.8f}, {0.0f, 2.1f}}, 8, kGoldPaint), place(glm::vec3(0.0f), {0.0f, a, 0.0f}) * place({0.0f, 1.6f, 9.2f}));
            if (i == 11)
                continue;
            const auto rail = [](float degrees) { return glm::vec3(9.2f * std::sin(glm::radians(degrees)), 3.0f, 9.2f * std::cos(glm::radians(degrees))); };
            deck.append(tube({rail(a), rail(a + 15.0f), rail(a + 30.0f)}, {0.13f, 0.13f, 0.13f}, 6, kRedPaint));
        }
        return share(std::move(deck));
    }();
    return mesh;
}

const Model& potMesh()
{
    static const Model mesh = [] {
        const glm::vec3 glass = srgb(0x2A6FC4), bright = srgb(0x63B4F2), ink = srgb(0x4A1E86);
        MeshData pot = models::lathe({{0.0f, 0.0f}, {5.0f, 0.0f}, {5.6f, 0.6f}, {5.75f, 1.4f}}, 10, glass);
        pot.append(models::lathe({{5.75f, 1.4f}, {5.75f, 4.6f}}, 10, ink)); // that much is still in it
        pot.append(models::lathe({{5.75f, 4.6f}, {5.75f, 5.1f}}, 10, bright));
        pot.append(models::lathe({{5.75f, 5.1f}, {5.4f, 6.4f}, {4.0f, 7.6f}, {2.9f, 8.1f}, {2.9f, 9.4f}}, 10, glass));
        pot.append(models::lathe({{2.9f, 9.2f}, {3.7f, 9.2f}, {3.9f, 9.6f}, {3.9f, 10.3f}, {3.6f, 10.7f}, {2.6f, 10.7f}, {2.5f, 9.7f}, {0.0f, 9.7f}}, 20, kBrass));
        pot.append(models::cylinder(2.5f, 2.5f, 0.12f, 20, kInkBlack), place({0.0f, 9.72f, 0.0f}));
        for (int i = 0; i < 10; ++i) // light on the edges of the glass
            pot.append(bevelBox({0.12f, 1.5f, 0.12f}, 0.04f, bright), place(glm::vec3(0.0f), {0.0f, 36.0f * static_cast<float>(i), 0.0f}) * place({0.0f, 3.0f, 5.72f}));
        // The label: a blot with a grin.
        MeshData label = models::cylinder(2.35f, 2.35f, 0.3f, 24, kGoldPaint);
        label.append(models::cylinder(2.05f, 2.05f, 0.38f, 24, kCream));
        pot.append(label, place({0.0f, 3.2f, 5.45f}) * alongZ());
        std::vector<glm::vec2> blot;
        for (int i = 0; i < 20; ++i)
            blot.push_back((i % 2 ? 0.95f : 1.5f + 0.22f * std::sin(5.0f * static_cast<float>(i))) * onRing(kTau * static_cast<float>(i) / 20.0f));
        pot.append(prism(blot, 0.16f, kInkBlack), place({0.0f, 3.2f, 5.9f}));
        appendPair(pot, ellipsoid({0.26f, 0.36f, 0.08f}, 10, kCream), place({0.38f, 3.5f, 5.99f}));
        appendPair(pot, ellipsoid({0.11f, 0.17f, 0.06f}, 8, kInkBlack), place({0.33f, 3.46f, 6.06f}));
        pot.append(prism({{-0.55f, 0.0f}, {-0.3f, -0.3f}, {0.3f, -0.3f}, {0.55f, 0.0f}}, 0.1f, kRedPaint), place({0.0f, 2.85f, 5.99f}));
        return share(std::move(pot));
    }();
    return mesh;
}

// Stands on its nib at the origin.
const Model& quillMesh()
{
    static const Model mesh = [] {
        MeshData quill = tube({{0.0f, 0.0f, 0.0f}, {0.1f, 6.0f, 0.0f}, {0.6f, 14.0f, 0.0f}, {1.9f, 21.0f, 0.0f}}, {0.42f, 0.36f, 0.28f, 0.06f}, 8, kCream);
        const auto spine = [](float y) { return 0.1f + 0.0041f * y * y; };
        // The feather is made of barbs, leaning up; some are gone.
        for (const float side : {-1.0f, 1.0f}) {
            constexpr int kBarbs = 13;
            for (int i = 0; i < kBarbs; ++i) {
                const float y = 5.6f + 1.12f * static_cast<float>(i);
                const float width = (side > 0.0f ? 3.5f : 2.6f) * std::sin(0.55f + 2.35f * static_cast<float>(i) / kBarbs) * (i % 5 == 3 ? 0.72f : 1.0f);
                const glm::vec3 color = i < 5 ? kTealPaint : i < 9 ? kCream : kRedPaint;
                std::vector<glm::vec2> barb{{spine(y), y}, {spine(y) + side * width, y + 1.7f}, {spine(y) + side * width * 0.86f, y + 2.45f}, {spine(y + 1.3f), y + 1.35f}};
                if (side < 0.0f)
                    std::reverse(barb.begin(), barb.end());
                quill.append(prism(barb, 0.34f - 0.01f * static_cast<float>(i), color));
            }
        }
        quill.append(prism({{0.6f + spine(20.0f), 19.7f}, {0.4f + spine(20.0f), 21.6f}, {1.2f + spine(20.0f), 24.4f}, {-1.1f + spine(20.0f), 22.0f}, {-0.6f + spine(20.0f), 19.7f}}, 0.2f, kRedPaint));
        return share(std::move(quill));
    }();
    return mesh;
}

// The roof of the merry-go-round, around the neck of the pot.
const Model& canopyMesh()
{
    static const Model mesh = [] {
        constexpr int kSectors = 18;
        MeshData roof;
        for (int i = 0; i < kSectors; ++i) {
            const glm::vec3 color = i % 2 ? kCream : kRedPaint;
            const float a = kTau * static_cast<float>(i) / kSectors, b = kTau * static_cast<float>(i + 1) / kSectors;
            const auto at = [](float angle, float radius, float y) { return glm::vec3(radius * std::sin(angle), y, radius * std::cos(angle)); };
            addPolygon(roof, {at(a, 6.0f, 1.5f), at(b, 6.0f, 1.5f), at(b, 3.4f, 3.0f), at(a, 3.4f, 3.0f)}, color);
            addPolygon(roof, {at(a, 9.0f, 0.6f), at(b, 9.0f, 0.6f), at(b, 6.0f, 1.5f), at(a, 6.0f, 1.5f)}, color);
            addPolygon(roof, {at(b, 9.0f, 0.5f), at(a, 9.0f, 0.5f), at(a, 3.4f, 2.6f), at(b, 3.4f, 2.6f)}, 0.4f * color); // from below
            const float middle = 0.5f * (a + b);
            for (const bool back : {false, true}) { // scallops
                std::vector<glm::vec3> flap{at(a, 9.05f, 0.65f), at(a, 9.05f, -0.3f), at(middle, 9.15f, -0.95f), at(b, 9.05f, -0.3f), at(b, 9.05f, 0.65f)};
                if (back)
                    std::reverse(flap.begin(), flap.end());
                addPolygon(roof, flap, i % 2 ? kGoldPaint : kTealPaint);
            }
        }
        std::vector<glm::vec3> hoop;
        for (int i = 0; i <= 36; ++i)
            hoop.emplace_back(9.05f * std::sin(kTau * static_cast<float>(i) / 36.0f), 0.65f, 9.05f * std::cos(kTau * static_cast<float>(i) / 36.0f));
        roof.append(tube(hoop, std::vector<float>(hoop.size(), 0.24f), 6, kGoldPaint));
        roof.append(models::lathe({{3.3f, 2.5f}, {3.9f, 2.6f}, {3.9f, 3.1f}, {3.3f, 3.3f}}, 18, kGoldPaint));
        return share(std::move(roof));
    }();
    return mesh;
}

// Where a jet of the fountain is, t = 0 at the mouth of the pot and 1 on the sea.
constexpr int kJets = 6;
glm::vec3 jetAt(int jet, float t)
{
    constexpr std::array<float, kJets> kWays{{0.36f, -0.36f, 1.7f, -1.7f, 2.65f, -2.65f}}; // between the easels
    const float a = kWays[static_cast<size_t>(jet)], r = 1.6f + 10.9f * t;
    return {r * std::sin(a), 12.0f + 26.0f * t - 39.5f * t * t, r * std::cos(a)};
}
glm::vec3 jetColor(int jet)
{
    const std::array<glm::vec3, kJets> colors{{kRedPaint, kTealPaint, kGoldPaint, srgb(0xF0437E), srgb(0x8A45E0), srgb(0x3FBF4E)}};
    return colors[static_cast<size_t>(jet)];
}

// The colours that the park gets back: they spring from the pot as soon as it is restored.
const Model& fountainMesh()
{
    static const Model mesh = [] {
        MeshData fountain;
        for (int jet = 0; jet < kJets; ++jet) {
            std::vector<glm::vec3> points;
            std::vector<float> radii;
            for (int i = 0; i <= 22; ++i) {
                const float t = static_cast<float>(i) / 22.0f;
                points.push_back(jetAt(jet, t));
                radii.push_back(0.32f + 0.4f * t + 0.09f * std::sin(9.0f * t * t + static_cast<float>(jet)));
            }
            fountain.append(tube(points, radii, 8, jetColor(jet)));
            for (int i = 0; i < 6; ++i) { // where it meets the sea
                const float a = kTau * static_cast<float>(i) / 6.0f;
                fountain.append(ellipsoid(glm::vec3(0.55f + 0.2f * static_cast<float>(i % 2)), 8, i % 2 ? kCream : glm::mix(jetColor(jet), kCream, 0.5f)), place(jetAt(jet, 0.985f) * glm::vec3(1.0f, 0.0f, 1.0f) + glm::vec3(0.95f * std::cos(a), 0.15f, 0.95f * std::sin(a))));
            }
        }
        return share(std::move(fountain));
    }();
    return mesh;
}

// Lamps on a ring of radius 1, every second one of them.
const Model& bulbMesh()
{
    static const Model mesh = [] {
        MeshData bulbs;
        for (int i = 0; i < 12; ++i)
            bulbs.append(ellipsoid({0.05f, 0.05f, 0.05f}, 8, glm::vec3(1.0f)), place({std::sin(kTau * static_cast<float>(i) / 12.0f), 0.0f, std::cos(kTau * static_cast<float>(i) / 12.0f)}));
        return share(std::move(bulbs));
    }();
    return mesh;
}

void paintPicture(MeshData& mesh, int subject, const glm::vec2& half, float z)
{
    const glm::vec3 sky[4] = {srgb(0xFFB13D), srgb(0x57C7F0), srgb(0x3B2A78), srgb(0xF77F9B)};
    const glm::vec3 sea[4] = {srgb(0x1E8E9C), srgb(0x2562C9), srgb(0x1B5C8C), srgb(0x5A35A8)};
    addPatch(mesh, -half, half, z, sky[subject % 4]);
    const float step = 0.02f;
    const float line = -0.25f * half.y;
    if (subject % 4 == 2) {
        for (int i = 0; i < 6; ++i)
            addSpot(mesh, {half.x * (-0.8f + 0.31f * static_cast<float>(i)), half.y * (0.35f + 0.42f * std::sin(5.0f * static_cast<float>(i)))}, 0.05f * half, z + step, kCream);
        addSpot(mesh, {0.45f * half.x, 0.45f * half.y}, glm::vec2(0.24f * half.y), z + step, srgb(0xFFE07A));
    } else {
        addSpot(mesh, {-0.35f * half.x, 0.3f * half.y}, glm::vec2(0.34f * half.y), z + step, subject % 4 ? kCream : kRedPaint);
    }
    addPatch(mesh, -half, {half.x, line}, z + 2.0f * step, sea[subject % 4]);
    const float s = 0.42f * half.y;
    switch (subject % 4) {
    case 0: // a sailing boat
        addPolygon(mesh, {{0.0f, line - 0.3f * s, z + 3.0f * step}, {1.2f * s, line - 0.3f * s, z + 3.0f * step}, {1.5f * s, line + 0.2f * s, z + 3.0f * step}, {-0.4f * s, line + 0.2f * s, z + 3.0f * step}}, kWoodDark);
        addPolygon(mesh, {{0.0f, line + 0.3f * s, z + 3.0f * step}, {1.3f * s, line + 0.3f * s, z + 3.0f * step}, {0.6f * s, line + 2.3f * s, z + 3.0f * step}}, kCream);
        break;
    case 1: // a lighthouse
        for (int i = 0; i < 4; ++i)
            addPatch(mesh, {(0.32f + 0.03f * static_cast<float>(i)) * half.x, line + 0.5f * s * static_cast<float>(i)}, {(0.62f - 0.03f * static_cast<float>(i)) * half.x, line + 0.5f * s * static_cast<float>(i + 1)}, z + 3.0f * step, i % 2 ? kCream : kRedPaint);
        addSpot(mesh, {0.47f * half.x, line + 2.2f * s}, glm::vec2(0.3f * s), z + 3.0f * step, kGoldPaint);
        break;
    case 2: // a whale
        addSpot(mesh, {-0.2f * half.x, line}, {1.5f * s, 0.75f * s}, z + 3.0f * step, srgb(0x5C8FE0));
        addSpot(mesh, {-0.2f * half.x + 0.9f * s, line + 0.2f * s}, glm::vec2(0.1f * s), z + 4.0f * step, kInkBlack);
        break;
    default: // the train on its bridge
        addPatch(mesh, {-half.x, line + 0.55f * s}, {half.x, line + 0.75f * s}, z + 3.0f * step, kWoodDark);
        for (int i = 0; i < 3; ++i)
            addPatch(mesh, {(-0.75f + 0.5f * static_cast<float>(i)) * half.x, line + 0.75f * s}, {(-0.33f + 0.5f * static_cast<float>(i)) * half.x, line + 1.55f * s}, z + 3.0f * step, i == 2 ? kInkBlack : kRedPaint);
        addPatch(mesh, {0.5f * half.x, line + 1.5f * s}, {0.58f * half.x, line + 2.1f * s}, z + 3.0f * step, kInkBlack);
        break;
    }
}

// A seat of the merry-go-round: a picture on two ropes with a bench in front of it. Hangs from the origin.
const Model& gondolaMesh(int subject)
{
    static const std::array<Model, 4> meshes = [] {
        std::array<Model, 4> all;
        for (int i = 0; i < 4; ++i) {
            constexpr glm::vec2 kHalf(1.65f, 1.35f);
            MeshData gondola;
            MeshData picture = frameOf(kHalf, 0.42f, i % 2 ? kGoldPaint : kRedPaint);
            paintPicture(picture, i, kHalf, 0.0f);
            gondola.append(picture, place({0.0f, -3.9f, 0.0f}));
            appendPair(gondola, tube({{1.7f, 0.0f, 0.0f}, {1.7f, -2.1f, 0.0f}}, {0.09f, 0.09f}, 5, kWoodDark), glm::mat4(1.0f));
            gondola.append(bevelBox({1.9f, 0.14f, 0.65f}, 0.06f, kTealPaint), place({0.0f, -5.95f, 0.75f}));
            all[static_cast<size_t>(i)] = share(std::move(gondola));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(subject % 4)];
}

constexpr glm::vec2 kCanvasHalf(3.0f, 2.6f);

// An easel on a small raft.
const Model& easelMesh()
{
    static const Model mesh = [] {
        MeshData easel = models::lathe({{0.0f, -0.8f}, {2.6f, -0.7f}, {3.2f, 0.3f}, {3.0f, 0.8f}, {0.0f, 0.8f}}, 14, kWood);
        appendPair(easel, tube({{2.5f, 0.6f, 1.1f}, {0.55f, 11.2f, -0.6f}}, {0.26f, 0.2f}, 7, kWoodDark), glm::mat4(1.0f));
        easel.append(tube({{0.0f, 0.6f, -2.3f}, {0.0f, 11.6f, -0.7f}}, {0.26f, 0.2f}, 7, kWoodDark));
        easel.append(bevelBox({2.7f, 0.2f, 0.45f}, 0.08f, kGoldPaint), place({0.0f, 3.2f, 1.1f}));
        easel.append(ellipsoid(glm::vec3(0.5f), 8, kRedPaint), place({0.0f, 11.8f, -0.65f}));
        for (int i = 0; i < 3; ++i) { // pots of paint
            const glm::vec3 color = i == 0 ? kRedPaint : i == 1 ? kGoldPaint : kTealPaint;
            easel.append(models::cylinder(0.45f, 0.5f, 0.75f, 10, kCream), place({-1.5f + 1.2f * static_cast<float>(i), 0.8f, 2.2f}));
            easel.append(models::cylinder(0.38f, 0.38f, 0.12f, 10, color), place({-1.5f + 1.2f * static_cast<float>(i), 1.5f, 2.2f}));
        }
        easel.append(frameOf(kCanvasHalf, 0.5f, kGoldPaint), place({0.0f, 6.6f, 0.75f}, {-8.0f, 0.0f, 0.0f}));
        return share(std::move(easel));
    }();
    return mesh;
}

const Model& paintingMesh(int subject)
{
    static const std::array<Model, 2> meshes = [] {
        std::array<Model, 2> all;
        for (int i = 0; i < 2; ++i) {
            MeshData picture;
            paintPicture(picture, i ? 3 : 0, kCanvasHalf, 0.02f);
            MeshData placed;
            placed.append(picture, place({0.0f, 6.6f, 0.75f}, {-8.0f, 0.0f, 0.0f}));
            all[static_cast<size_t>(i)] = share(std::move(placed));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(subject)];
}

// The sea monster of the game in other colours: the sea around this ride is as violet as its own skin.
const Model& beastMesh(int kind)
{
    static const std::array<Model, 2> meshes = [] {
        std::array<Model, 2> all;
        for (int i = 0; i < 2; ++i) {
            MeshData beast = models::seaMonster(2);
            for (Vertex& v : beast.vertices) {
                const glm::vec3 c = v.color;
                if (c.b > c.r && c.b > 1.6f * c.g) // skin
                    v.color = i == 0 ? glm::vec3(1.75f * c.b, 0.75f * c.b, 0.12f * c.b) : glm::vec3(1.75f * c.b, 0.16f * c.b, 0.3f * c.b);
            }
            if (i == 1) { // the crown of their king
                MeshData crown = models::lathe({{2.7f, 0.0f}, {2.9f, 0.1f}, {2.9f, 1.1f}, {2.7f, 1.2f}}, 14, kGoldPaint);
                for (int k = 0; k < 7; ++k) {
                    const float a = kTau * static_cast<float>(k) / 7.0f;
                    crown.append(tube({{2.8f * std::sin(a), 1.0f, 2.8f * std::cos(a)}, {3.3f * std::sin(a), 3.2f, 3.3f * std::cos(a)}}, {0.62f, 0.05f}, 6, kGoldPaint));
                    crown.append(ellipsoid(glm::vec3(0.36f), 7, k % 2 ? kTealPaint : kCream), place({3.3f * std::sin(a), 3.35f, 3.3f * std::cos(a)}));
                }
                beast.append(crown, place({0.0f, 10.6f, -1.6f}, {-12.0f, 0.0f, 0.0f}));
            }
            all[static_cast<size_t>(i)] = share(std::move(beast));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(kind)];
}

const Model& swimmerMesh()
{
    static const Model mesh = [] {
        MeshData swimmer = models::lifebuoy();
        swimmer.append(models::riderBody(), place({0.0f, -0.4f, 0.0f}));
        return share(std::move(swimmer));
    }();
    return mesh;
}

// Both arms up; the origin lies between the shoulders.
const Model& armsMesh()
{
    static const Model mesh = [] {
        MeshData arms;
        appendPair(arms, tube({{0.5f, 0.0f, 0.0f}, {1.0f, 0.7f, 0.1f}, {0.95f, 1.6f, 0.2f}}, {0.23f, 0.2f, 0.16f}, 7, srgb(0xE8503A)), glm::mat4(1.0f));
        appendPair(arms, ellipsoid(glm::vec3(0.27f), 8, srgb(0xF2B27A)), place({0.95f, 1.75f, 0.2f}));
        return share(std::move(arms));
    }();
    return mesh;
}

const Model& kegMesh()
{
    static const Model mesh = [] {
        MeshData keg = models::lathe({{0.0f, -1.2f}, {1.05f, -1.2f}, {1.4f, -0.3f}, {1.4f, 0.4f}, {1.05f, 1.4f}, {0.0f, 1.4f}}, 14, kRedPaint);
        for (const float y : {-0.75f, 0.85f})
            keg.append(models::cylinder(1.36f, 1.36f, 0.3f, 14, kInkBlack), place({0.0f, y, 0.0f}));
        keg.append(models::cylinder(1.48f, 1.48f, 0.55f, 14, kCream), place({0.0f, -0.2f, 0.0f}));
        keg.append(tube({{0.0f, 1.4f, 0.0f}, {0.1f, 2.0f, 0.1f}, {0.6f, 2.4f, 0.2f}}, {0.12f, 0.11f, 0.1f}, 5, kCream));
        keg.append(ellipsoid(glm::vec3(0.3f), 7, kGoldPaint), place({0.65f, 2.45f, 0.2f}));
        return share(std::move(keg));
    }();
    return mesh;
}

// A squid with a funnel for a mouth, looks along +Z; about 7 units tall.
const Model& squidMesh()
{
    static const Model mesh = [] {
        const glm::vec3 skin = srgb(0xF0437E), pale = srgb(0xFFB3C4), dark = srgb(0xA31C57);
        MeshData squid = models::lathe({{0.0f, -1.0f}, {1.9f, -0.6f}, {2.3f, 0.8f}, {2.0f, 2.2f}, {2.2f, 3.4f}, {1.9f, 5.2f}, {1.0f, 7.0f}, {0.0f, 7.9f}}, 16, skin);
        for (const float y : {4.0f, 5.2f, 6.2f}) // stripes
            squid.append(models::lathe({{2.3f - 0.55f * std::max(y - 4.0f, 0.0f), y}, {2.24f - 0.58f * std::max(y - 3.8f, 0.0f), y + 0.42f}}, 16, dark));
        appendPair(squid, prism({{0.0f, 0.0f}, {2.6f, -0.4f}, {2.9f, 0.5f}, {0.0f, 2.3f}}, 0.4f, dark), place({1.0f, 5.0f, -0.2f}));
        appendPair(squid, ellipsoid(glm::vec3(0.95f), 14, kCream), place({1.25f, 2.7f, 1.35f}));
        appendPair(squid, ellipsoid({0.42f, 0.55f, 0.3f}, 10, kInkBlack), place({1.3f, 2.65f, 2.15f}));
        appendPair(squid, bevelBox({0.95f, 0.22f, 0.4f}, 0.08f, dark), place({1.3f, 3.5f, 1.85f}, {0.0f, 0.0f, 24.0f}));
        MeshData funnel = models::lathe({{0.65f, 0.0f}, {0.6f, 1.2f}, {1.05f, 1.9f}, {1.15f, 2.2f}, {0.9f, 2.25f}, {0.45f, 1.4f}, {0.0f, 1.3f}}, 12, pale);
        squid.append(funnel, place({0.0f, 1.5f, 1.7f}) * alongZ());
        for (int i = 0; i < 7; ++i) {
            const float a = kTau * (static_cast<float>(i) + 0.5f) / 7.0f;
            const auto at = [&](float r, float y) { return glm::vec3(r * std::sin(a), y, r * std::cos(a)); };
            squid.append(tube({at(1.4f, 0.2f), at(2.9f, 0.1f), at(3.7f, 0.7f), at(3.5f, 1.6f)}, {0.6f, 0.5f, 0.35f, 0.1f}, 7, i % 2 ? skin : dark));
        }
        return share(std::move(squid));
    }();
    return mesh;
}

const Model& ballMesh()
{
    static const Model mesh = share(models::sphere(1.0f, 16, glm::vec3(1.0f)));
    return mesh;
}

// What the great beast throws: a mine with a temper. Looks along +Z, radius 1.
const Model& mineMesh()
{
    static const Model mesh = [] {
        const glm::vec3 shell = srgb(0xC4122F), dark = srgb(0x4A0C2C);
        MeshData mine = models::sphere(1.0f, 18, shell);
        mine.append(models::cylinder(1.03f, 1.03f, 0.2f, 20, dark), place({0.0f, -0.1f, 0.0f}, {0.0f, 0.0f, 16.0f}) * place({0.0f, -0.32f, 0.0f}));
        for (int i = 0; i < 16; ++i) { // spikes, but none in its face
            const float z = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / 16.0f, a = 2.39996f * static_cast<float>(i);
            const glm::vec3 way(std::sqrt(1.0f - z * z) * std::cos(a), std::sqrt(1.0f - z * z) * std::sin(a), z);
            if (z < 0.45f)
                mine.append(tube({0.9f * way, 1.12f * way, 1.5f * way}, {0.24f, 0.19f, 0.02f}, 7, i % 3 ? kInkBlack : kGoldPaint));
        }
        appendPair(mine, ellipsoid({0.27f, 0.2f, 0.12f}, 10, kCream), place({0.36f, 0.16f, 0.9f}, {0.0f, 0.0f, 24.0f}));
        appendPair(mine, ellipsoid({0.09f, 0.12f, 0.06f}, 8, kInkBlack), place({0.32f, 0.13f, 1.02f}));
        appendPair(mine, bevelBox({0.3f, 0.07f, 0.1f}, 0.03f, kInkBlack), place({0.36f, 0.38f, 0.9f}, {0.0f, 0.0f, 24.0f}));
        for (int i = 0; i < 5; ++i) // teeth
            mine.append(prism({{-0.09f, 0.1f}, {0.0f, -0.12f}, {0.09f, 0.1f}}, 0.1f, kCream), place({-0.34f + 0.17f * static_cast<float>(i), -0.36f, 0.92f}));
        return share(std::move(mine));
    }();
    return mesh;
}

const Model& blockMesh()
{
    static const Model mesh = share(bevelBox(glm::vec3(1.0f), 0.05f, glm::vec3(1.0f)));
    return mesh;
}

// Folded from a sheet of paper, bow along +Z.
const Model& paperBoatMesh()
{
    static const Model mesh = [] {
        MeshData boat;
        const glm::vec3 white = srgb(0xFFFDF4), shade = srgb(0xC9D7E8);
        const auto both = [&](std::vector<glm::vec3> corners, const glm::vec3& color) {
            addPolygon(boat, corners, color);
            std::reverse(corners.begin(), corners.end());
            addPolygon(boat, corners, 0.9f * color);
        };
        for (const float s : {-1.0f, 1.0f}) {
            both({{0.0f, -0.6f, -1.8f}, {0.0f, -0.6f, 1.8f}, {s * 1.5f, 1.1f, 1.2f}, {s * 1.5f, 1.1f, -1.2f}}, s > 0.0f ? white : shade);
            both({{0.0f, -0.6f, 1.8f}, {0.0f, 2.2f, 3.9f}, {s * 1.5f, 1.1f, 1.2f}}, s > 0.0f ? white : shade);
            both({{0.0f, -0.6f, -1.8f}, {0.0f, 2.2f, -3.9f}, {s * 1.5f, 1.1f, -1.2f}}, s > 0.0f ? shade : white);
            both({{s * 0.12f, 0.4f, -1.7f}, {s * 0.12f, 0.4f, 1.7f}, {0.0f, 3.9f, 0.0f}}, white); // the peak of the sheet
        }
        boat.append(tube({{0.0f, 3.6f, 0.0f}, {0.0f, 5.0f, 0.0f}}, {0.08f, 0.08f}, 5, kWoodDark));
        boat.append(prism({{0.0f, 0.0f}, {1.5f, 0.4f}, {0.0f, 0.9f}}, 0.12f, kRedPaint), place({0.0f, 4.1f, 0.0f}, {0.0f, 90.0f, 0.0f}));
        for (const float z : {-1.6f, 1.6f}) {
            MeshData rider;
            rider.append(models::riderBody(), glm::scale(glm::mat4(1.0f), glm::vec3(0.8f)));
            rider.append(*armsMesh(), glm::scale(place({0.0f, 0.95f, 0.0f}), glm::vec3(0.75f)));
            boat.append(rider, place({0.0f, 0.75f, z}, {0.0f, 90.0f, 0.0f}));
        }
        return share(std::move(boat));
    }();
    return mesh;
}

const Model& harbourMesh()
{
    static const Model mesh = [] {
        MeshData port = models::lathe({{0.0f, -1.0f}, {3.6f, -0.8f}, {4.0f, 0.5f}, {3.7f, 1.1f}, {0.0f, 1.2f}}, 12, srgb(0x8C8499));
        for (int i = 0; i < 7; ++i) // the pier
            port.append(bevelBox({0.36f, 0.14f, 1.3f}, 0.05f, i % 2 ? kWood : srgb(0xC07C42)), place({3.3f + 0.78f * static_cast<float>(i), 1.15f, 0.0f}));
        for (const float x : {4.6f, 7.6f})
            for (const float z : {-1.2f, 1.2f})
                port.append(models::cylinder(0.2f, 0.2f, 3.4f, 7, kWoodDark), place({x, -1.2f, z}));
        for (int i = 0; i < 4; ++i) // a small lighthouse
            port.append(models::lathe({{1.35f - 0.14f * static_cast<float>(i), 1.4f * static_cast<float>(i)}, {1.35f - 0.14f * static_cast<float>(i + 1), 1.4f * static_cast<float>(i + 1)}}, 14, i % 2 ? kCream : kRedPaint), place({-0.8f, 1.1f, -1.6f}));
        port.append(models::cylinder(1.15f, 1.15f, 0.25f, 14, kInkBlack), place({-0.8f, 6.7f, -1.6f}));
        port.append(glowing(models::cylinder(0.65f, 0.65f, 1.0f, 12, srgb(0xFFD85C)), Glow::Lamp), place({-0.8f, 6.95f, -1.6f}));
        port.append(models::lathe({{1.1f, 0.0f}, {0.5f, 0.7f}, {0.0f, 1.2f}}, 14, kRedPaint), place({-0.8f, 7.9f, -1.6f}));
        port.append(bevelBox({1.2f, 1.0f, 1.0f}, 0.08f, kCream), place({0.4f, 2.1f, 1.6f}));
        port.append(prism({{-1.5f, 0.0f}, {1.5f, 0.0f}, {0.0f, 1.3f}}, 2.5f, kTealPaint), place({0.4f, 3.1f, 1.6f}));
        port.append(bevelBox({0.32f, 0.6f, 0.08f}, 0.03f, kRedPaint), place({0.4f, 1.75f, 2.63f}));
        return share(std::move(port));
    }();
    return mesh;
}

const Model& reefMesh(int i)
{
    static const std::array<Model, 3> meshes = [] {
        std::array<Model, 3> all;
        for (int k = 0; k < 3; ++k) {
            MeshData reef = models::rock({2.5f, 0.4f, static_cast<unsigned>(k + 5)});
            reef.append(models::rock({1.6f, 0.4f, static_cast<unsigned>(k + 21)}), place({1.4f, 1.6f, -0.4f}));
            for (Vertex& v : reef.vertices)
                v.color = glm::mix(srgb(0x6B5E78), srgb(0xB9A9BC), glm::clamp(0.3f * v.position.y, 0.0f, 1.0f));
            all[static_cast<size_t>(k)] = share(std::move(reef));
        }
        return all;
    }();
    return meshes[static_cast<size_t>(i % 3)];
}

// A small bottle of colour for those who draw a fine curve.
const Model& flaskMesh()
{
    static const Model mesh = share(models::lathe({{0.0f, -1.0f}, {0.8f, -1.0f}, {0.95f, -0.7f}, {0.9f, 0.2f}, {0.35f, 0.65f}, {0.35f, 1.1f}, {0.55f, 1.15f}, {0.55f, 1.45f}, {0.0f, 1.45f}}, 12, glm::vec3(1.0f)));
    return mesh;
}

std::vector<glm::vec2> starOutline(float radius)
{
    std::vector<glm::vec2> points;
    for (int i = 0; i < 10; ++i)
        points.push_back((i % 2 ? 0.44f : 1.0f) * radius * onRing(0.25f * kTau + 0.1f * kTau * static_cast<float>(i)));
    return points;
}

const Model& starMesh()
{
    static const Model mesh = share(prism(starOutline(1.0f), 0.4f, glm::vec3(1.0f)));
    return mesh;
}

// An eye of the great beast, looks along +Z, radius 1.
const Model& eyeMesh(bool pupil)
{
    static const std::array<Model, 2> meshes = [] {
        std::array<Model, 2> all;
        MeshData ball = ellipsoid(glm::vec3(1.0f), 18, srgb(0xFFE24A));
        all[0] = share(std::move(ball));
        MeshData slit = ellipsoid({0.26f, 0.72f, 0.16f}, 12, srgb(0x1B0A24));
        slit.append(ellipsoid({0.13f, 0.16f, 0.08f}, 8, glm::vec3(1.0f)), place({0.24f, 0.4f, 0.12f}));
        all[1] = share(std::move(slit));
        return all;
    }();
    return meshes[pupil ? 1 : 0];
}

// Its teeth: a jagged grin in the plane z = 0, about 5 units wide.
const Model& grinMesh()
{
    static const Model mesh = [] {
        MeshData grin;
        for (int i = 0; i < 9; ++i) {
            const float x = -2.6f + 0.65f * static_cast<float>(i), y = 0.075f * x * x;
            const float z = -0.09f * x * x;
            grin.append(prism({{-0.34f, 0.35f}, {0.0f, -0.75f}, {0.34f, 0.35f}}, 0.35f, kCream), place({x, y + 0.45f, z}));
            grin.append(prism({{-0.34f, -0.35f}, {0.34f, -0.35f}, {0.0f, 0.65f}}, 0.35f, kCream), place({x + 0.32f, y - 0.75f, z}));
        }
        return share(std::move(grin));
    }();
    return mesh;
}

constexpr glm::vec2 kLastHalf(6.6f, 6.2f);

// What becomes of the beast: a picture of itself.
const Model& portraitMesh()
{
    static const Model mesh = [] {
        MeshData picture = frameOf(kLastHalf, 1.5f, kGoldPaint);
        const glm::vec3 skin = srgb(0x7A3CC2), pale = srgb(0xB68AF0);
        addPatch(picture, -kLastHalf, kLastHalf, 0.0f, srgb(0xFFC247));
        for (int i = 0; i < 10; ++i) { // rays behind it
            const float a = kTau * static_cast<float>(i) / 10.0f, b = a + 0.05f * kTau;
            addPolygon(picture, {{0.0f, 0.0f, 0.02f}, {6.2f * std::cos(a), 6.2f * std::sin(a), 0.02f}, {6.2f * std::cos(b), 6.2f * std::sin(b), 0.02f}}, srgb(0xFF8A3C));
        }
        addPatch(picture, -kLastHalf, {kLastHalf.x, -2.6f}, 0.04f, srgb(0x1C93A8));
        for (int i = 0; i < 6; ++i) { // arms
            const float side = i % 2 ? 1.0f : -1.0f, reach = 2.4f + 1.4f * static_cast<float>(i / 2);
            for (int k = 0; k < 6; ++k) {
                const float t = static_cast<float>(k) / 5.0f;
                addSpot(picture, {side * (reach + 0.7f * std::sin(4.0f * t)), -3.4f + (4.6f - 0.7f * static_cast<float>(i / 2)) * t}, glm::vec2(0.75f - 0.5f * t), 0.06f, k % 2 ? skin : pale);
            }
        }
        addSpot(picture, {0.0f, 0.6f}, {2.9f, 3.6f}, 0.1f, skin);
        addSpot(picture, {0.0f, -1.9f}, {2.3f, 1.5f}, 0.12f, pale);
        for (const float side : {-1.0f, 1.0f}) { // it has not seen that coming
            addSpot(picture, {1.2f * side, 1.0f}, {0.95f, 1.1f}, 0.14f, kCream);
            addSpot(picture, {1.05f * side, 0.9f}, {0.28f, 0.36f}, 0.16f, kInkBlack);
        }
        addSpot(picture, {0.0f, -1.5f}, {0.7f, 0.95f}, 0.16f, kInkBlack);
        return share(std::move(picture));
    }();
    return mesh;
}

// ---- What happens on the sheet ----

constexpr float kInkLength = 80.0f;     // units that a full brush draws
constexpr float kFreezeTime = 11.0f;    // of the player; so long a full brush lasts when it rests
constexpr float kRefill = 0.8f;         // per second
constexpr float kLesson = 3.6f;         // of the player: so long a new rule is explained, and nothing can go wrong

// What the player has to learn. The first mistake with each of them costs no heart, but on Hard.
enum class Rule { Swimmer, Beasts, Harbour, Rocks, Boat, BigInk, Signs, Bombs, BigBomb };

enum class Way { Drift, Orbit, Divers, Parade };
struct Beast {
    enum class State { Free, Charge, Caught, Fleeing, Gone };
    enum class Kind { Small, King, Keg };
    Kind kind = Kind::Small;
    State state = State::Free;
    glm::vec2 p{0.0f}, v{0.0f};
    float size = 1.0f;
    float under = 1.0f;  // 0 = up, 1 = out of sight; below 0 it stays up for a moment more
    float phase = 0.0f;
    float t = 0.0f;      // since the state began
    float angle = 0.0f, away = 0.0f; // in the whirlpool
    float yaw = 0.0f;
    float struck = 0.0f; // the king, after he broke out
    bool marked = false; // inside of what is being drawn
    glm::vec2 push{0.0f}; // off its way, to pass somebody

    bool there() const { return (state == State::Free || state == State::Charge) && under < 0.5f; }
};
// How a body is seen on the flat sheet: its middle and eight points around it.
using Outline = std::array<glm::vec2, 9>;
struct Swimmer {
    glm::vec2 p{0.0f}, home{0.0f};
    float hit = -1.0f; // seconds since a monster got it, or below 0
    bool marked = false;
};
struct Pool {
    std::vector<glm::vec2> loop;
    glm::vec2 center{0.0f};
    float radius = 8.0f;
    float reach = 5.0f; // of those who are in it
    float t = -1.0f; // below 0: none
    int caught = 0;
    bool king = false, keg = false, last = false, burst = false;
    bool wrong = false; // it has got a swimmer

    float turns() const { return last ? 2.3f : wrong ? 0.45f : 1.45f; } // seconds that it goes round
    float inward() const { return 1.0f - 0.85f * ease(1.8f * t / turns()); } // first together, then round: a long loop must not sweep the sea
    float turned() const { return 6.5f * t * t / turns(); }
};

struct Ball {
    glm::vec2 p{0.0f}, v{0.0f};
    float size = 1.25f;
    float age = 0.0f;
    bool returned = false, gone = false, big = false;
    float wait = 0.0f; // before it is fired
};
struct Wall {
    std::vector<glm::vec2> points;
    float age = 0.0f;
    bool gone = false;
};
struct Boat {
    glm::vec2 p{0.0f}, v{0.0f};
    float yaw = 0.0f;
    std::vector<glm::vec2> route;
    bool there = false, home = false;
    float homeFor = 0.0f, bumped = 0.0f;
    float adrift = 0.0f; // seconds without a route
    float sink = -1.0f;  // seconds since it went down, or below 0
    bool lost = false;   // that was its last try
    float side = 1.0f;   // of the pier

    bool sails() const { return there && !home && sink < 0.0f; }
    // From the hull to a point on the sea; it is shorter at the water than above.
    float distance(const glm::vec2& q, float half = 2.3f) const
    {
        const glm::vec2 way = half * glm::vec2(std::sin(yaw), std::cos(yaw));
        return glm::distance(nearestOn(p - way, p + way, q), q);
    }
};
constexpr float kBoatSize = 0.85f;
constexpr float kReefRadius = 2.2f; // of one of size 1, at the water

struct Bomb {
    glm::vec3 from{0.0f}, to{0.0f}, p{0.0f};
    float t = 0.0f;
    int cuts = 1;
    glm::vec3 spot{0.0f}; // the weak point, from the middle
    bool gone = false;
};

constexpr glm::vec2 kHarbour(-18.6f, 9.0f);
constexpr glm::vec2 kDock(-7.4f, 9.0f); // off the end of the pier
constexpr float kPierEnd = -10.2f;
constexpr glm::vec3 kEyeSea{0.0f, 35.0f, 24.0f}; // in the first two rounds
constexpr float kFovSky = 0.98f;                  // in the third round
constexpr glm::vec3 kEyeSky{0.0f, 17.0f, 24.0f};
constexpr glm::vec3 kLookSky{0.0f, 9.0f, 0.0f};
constexpr glm::vec3 kSheetSky{0.0f, 9.6f, 6.5f};  // the middle of the upright sheet in front of the beast
constexpr glm::vec3 kWhack{0.5f, 13.6f, 15.5f};   // where its arm hits the glass
constexpr float kLash = 0.6f;                     // seconds from the threat to the blow
constexpr glm::vec2 kSealMiddle(0.0f, 1.1f);
constexpr float kSealRadius = 6.9f;
constexpr float kTouch = 40.0f;                   // canvas units

glm::vec3 skyUp()
{
    static const glm::vec3 up = [] {
        const glm::vec3 d = glm::normalize(kLookSky - kEyeSky);
        return glm::normalize(glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), d));
    }();
    return up;
}
glm::vec3 onSky(const glm::vec2& p) { return kSheetSky + p.x * glm::vec3(1.0f, 0.0f, 0.0f) + p.y * skyUp(); }

glm::vec2 spiralAt(float t) // 0..1
{
    const float a = 0.25f * kTau + 1.65f * kTau * t;
    return (1.3f + 5.6f * t) * onRing(a) * glm::vec2(1.15f, 1.0f);
}

// The way of the king: a figure of eight, by the length that has been swum.
glm::vec2 paradeAt(float along)
{
    constexpr int kParts = 256;
    const auto at = [](float a) { return glm::vec2(17.0f * std::sin(a), 9.2f + 5.4f * std::sin(2.0f * a)); };
    static const std::array<float, kParts + 1> lengths = [&] {
        std::array<float, kParts + 1> sum{};
        for (int i = 1; i <= kParts; ++i)
            sum[static_cast<size_t>(i)] = sum[static_cast<size_t>(i - 1)] + glm::distance(at(kTau * static_cast<float>(i - 1) / kParts), at(kTau * static_cast<float>(i) / kParts));
        return sum;
    }();
    along -= std::floor(along / lengths.back()) * lengths.back();
    const size_t i = std::clamp<size_t>(static_cast<size_t>(std::upper_bound(lengths.begin(), lengths.end(), along) - lengths.begin()), 1, kParts);
    const float part = (along - lengths[i - 1]) / (lengths[i] - lengths[i - 1]);
    return at(kTau * (static_cast<float>(i - 1) + part) / kParts);
}

class InkCircle final : public Attraction {
public:
    RideId id() const override { return RideId::InkCircle; }
    const char* name() const override { return "INK CIRCLE"; }
    const char* verb() const override { return "FREEZE AND DRAW"; }
    ImU32 color() const override { return hud::kTeal; }
    std::array<Round, 3> rounds() const override
    {
        return {{{"ROUND UP", "[DRAG] circle the beasts, never a swimmer"},
                 {"DRAW THE LINE", "[DRAG] walls against the ink, then a way for the boat"},
                 {"LIVING PICTURE", "[DRAG] along the numbers, and right through the bombs"}}};
    }

    void begin(Stage& stage, int round) override;
    void update(Stage& stage, const Input& input, float dt) override;
    bool over() const override { return m_over; }
    float quality() const override
    {
        float sum = 0.0f;
        for (int i = 0; i <= m_round; ++i)
            sum += glm::clamp(m_quality[static_cast<size_t>(i)], 0.0f, 1.0f);
        return sum / static_cast<float>(m_round + 1);
    }
    void end(Stage&) override;
    Shot shot(const Stage& stage) const override;
    void addBuilding(World& world, const Stage& stage, float restored) const override;
    void addActors(World& world, const Stage& stage) const override;
    void drawHud(const Canvas& c, const Stage& stage) const override;
    bool hidesPointer() const override { return true; }
    Input autoplay(const Stage& stage, const PassView& view) override;

private:
    // Time. Remembers how slow the world has been asked to be, to know the seconds of the player.
    void slow(Stage& stage, float scale, float seconds)
    {
        if (m_slowFor > 0.0f && m_scale < scale)
            return;
        m_scale = scale;
        m_slowFor = seconds;
        stage.fx.slowMotion(scale, seconds);
    }
    // Big: what happens, and which key helps. Until it is gone nothing comes closer and no clock runs.
    void teach(const char* what, const char* how, ImU32 color = hud::kGold)
    {
        m_what = what;
        m_how = how;
        m_whatColor = color;
        m_lessonFor = m_grace = kLesson;
        m_lineFor = 0.0f;
    }
    void hurt(Stage& stage, const glm::vec3& where, Rule rule)
    {
        constexpr std::array<const char*, 9> kHow{"[DRAG] around the beasts only, leave him outside", "Beasts eat swimmers! [DRAG] a loop around them in time", "[DRAG] a wall across the way of the ink",
                                                  "[DRAG] the way of the boat around the rocks", "[DRAG] a wall between the squid and the boat", "[DRAG] a long wall in front of the big one",
                                                  "Keep [DRAG] held down until the sign is finished", "Hold [DRAG] and swipe through every gold ring", "Hold [DRAG] and cut the gold ring, then the next one"};
        const size_t i = static_cast<size_t>(rule);
        const bool free = stage.difficulty < Difficulty::Hard && !(m_known >> i & 1u);
        m_known |= 1u << i;
        if (free) {
            stage.fx.flash({0.5f, 0.9f, 0.9f}, 0.2f);
            teach("THIS ONE WAS FREE!", kHow[i]);
            return;
        }
        stage.fx.hurt(where);
        say(kHow[i], 3.5f);
        if (m_round > 0)
            addTo(m_round, -0.1f);
    }
    // The world stands nearly still while one draws, but not for ever: who only holds the button gets less and less.
    float freeze(float scale)
    {
        m_calm += m_step60;
        return glm::mix(scale, 0.75f, ease((m_calm - 9.0f) / 5.0f));
    }
    static glm::vec3 local(const Stage& stage, const glm::vec3& world) { return glm::vec3(glm::inverse(stage.pad) * glm::vec4(world, 1.0f)); }
    static glm::vec2 seaPoint(const Stage& stage, const Ray& aim)
    {
        const glm::vec3 eye = local(stage, aim.origin), way = glm::transpose(glm::mat3(stage.pad)) * aim.direction;
        const float t = way.y < -0.05f ? -eye.y / way.y : 400.0f;
        const glm::vec3 p = eye + t * way;
        return {glm::clamp(p.x, -34.0f, 34.0f), glm::clamp(p.z, -24.0f, 24.0f)};
    }
    static glm::vec2 skyPoint(const Stage& stage, const Ray& aim)
    {
        const glm::vec3 eye = local(stage, aim.origin), way = glm::transpose(glm::mat3(stage.pad)) * aim.direction;
        const glm::vec3 n = glm::normalize(glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), skyUp()));
        const float along = glm::dot(way, n);
        const glm::vec3 p = eye + (std::abs(along) > 0.05f ? glm::dot(kSheetSky - eye, n) / along : 20.0f) * way - kSheetSky;
        return {p.x, glm::dot(p, skyUp())};
    }
    // Canvas units between the pointer and a point of the sky round, near the middle of the picture.
    static float missOf(const Stage& stage, const Ray& aim, const glm::vec3& point)
    {
        const glm::vec3 way = stage.at(point) - aim.origin;
        const float along = glm::dot(way, aim.direction);
        if (along < 0.5f)
            return 1e4f;
        return glm::length(way - along * aim.direction) / along * 360.0f / std::tan(0.5f * kFovSky);
    }
    glm::vec3 wet(const Stage& stage, const glm::vec2& p, float lift = 0.0f) const // on the swell, in the world
    {
        glm::vec3 w = stage.at(onSea(p));
        w.y = stage.waterHeight(glm::vec2(w.x, w.z)) + lift;
        return w;
    }
    // Where a point of the world covers the flat sea in the picture: there one has to draw to be at it.
    static glm::vec2 seen(const Stage& stage, const glm::vec3& world)
    {
        const glm::vec3 p = local(stage, world);
        const glm::vec3 q = kEyeSea + kEyeSea.y / (kEyeSea.y - p.y) * (p - kEyeSea);
        return {q.x, q.z};
    }
    static Outline outlineOf(const Stage& stage, const glm::mat4& pose, const glm::vec3& middle, const glm::vec3& wide, const glm::vec3& tall)
    {
        Outline points;
        for (size_t i = 0; i < points.size(); ++i) {
            const glm::vec2 way = i == 0 ? glm::vec2(0.0f) : onRing(0.125f * kTau * static_cast<float>(i));
            points[i] = seen(stage, glm::vec3(pose * glm::vec4(middle + way.x * wide + way.y * tall, 1.0f)));
        }
        return points;
    }
    // The middle has to be in, and so many of the points as well.
    static bool circled(const std::vector<glm::vec2>& loop, const Outline& body, int least)
    {
        return loop.size() > 2 && inside(loop, body[0]) && std::count_if(body.begin(), body.end(), [&](const glm::vec2& p) { return inside(loop, p); }) >= least;
    }
    glm::mat4 poseOf(const Stage& stage, const Beast& b) const;
    glm::mat4 poseOf(const Stage& stage, const Swimmer& s) const;
    Outline outlineOf(const Stage& stage, const Beast& b) const
    {
        if (b.kind == Beast::Kind::Keg)
            return outlineOf(stage, poseOf(stage, b), {0.0f, 0.1f, 0.0f}, {1.3f, 0.0f, 0.0f}, {0.0f, 1.2f, 0.0f});
        return outlineOf(stage, poseOf(stage, b), {0.0f, 4.2f, 1.0f}, {3.8f, 0.0f, 0.0f}, {0.0f, 5.2f, 0.0f});
    }
    Outline outlineOf(const Stage& stage, const Swimmer& s) const { return outlineOf(stage, poseOf(stage, s), {0.0f, 0.5f, 0.0f}, {1.9f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.9f}); }
    bool catches(const std::vector<glm::vec2>& loop, const Stage& stage, const Beast& b) const { return b.there() && circled(loop, outlineOf(stage, b), 5); }
    bool catches(const std::vector<glm::vec2>& loop, const Stage& stage, const Swimmer& s) const { return s.hit < 0.0f && circled(loop, outlineOf(stage, s), 7); }
    static glm::vec3 placeOf(const Ball& ball) // it rolls on the water
    {
        return onSea(ball.p, 0.45f * ball.size + 0.35f * std::abs(std::sin(5.0f * ball.age)));
    }
    void addTo(int round, float share) { m_quality[static_cast<size_t>(round)] += share; }
    void say(const char* line, float seconds) // small; never beside a lesson
    {
        if (m_lessonFor > 0.0f)
            return;
        m_line = line;
        m_lineFor = seconds;
    }
    bool drawTo(const glm::vec2& p, float budget); // false when the brush is dry

    // Round one
    void startWave(Stage& stage, int wave);
    void updateHunt(Stage& stage, const Input& input, float dt);
    // Seconds until they have waited long enough; the first waves teach.
    float patienceOf(const Stage& stage) const { return (m_wave == 0 ? 2.0f : 1.6f) * stage.pick(9.0f, m_wave < 2 ? 1.6f : 1.4f, m_wave < 2 ? 0.65f : 0.6f, m_wave < 2 ? 0.46f : 0.44f); }
    void moveBeasts(Stage& stage, float dt);
    void closeLoop(Stage& stage);
    void updatePool(Stage& stage, float dt);
    void burst(Stage& stage);
    void endWave(Stage& stage);
    // Round two
    void updateLines(Stage& stage, const Input& input, float dt);
    void placeSquid(Stage& stage, const glm::vec2& at);
    void fire(Stage& stage, const glm::vec2& target, bool big, float wait, float speed = 8.2f);
    void updateBalls(Stage& stage, float dt);
    void launchBoat(Stage& stage, bool second);
    void updateBoat(Stage& stage, float dt);
    static void moor(Boat& boat, float dt);
    void goLines(int phase)
    {
        m_phase = phase;
        m_phaseTime = m_phaseReal = 0.0f;
        m_calm = std::max(m_calm - 6.0f, 0.0f);
    }
    glm::vec2 squidMark() const { return m_squid - glm::vec2(0.0f, 1.0f); }
    // Round three
    void updateSky(Stage& stage, const Input& input, float dt);
    void goSky(Stage& stage, int step);
    void updateTrace(Stage& stage, const Input& input, bool drawing);
    void updateBombs(Stage& stage, const Input& input, bool drawing, float dt);
    void updateStrike(Stage& stage, float dt);
    void lash(Stage& stage);
    float timeAllowed() const { return m_grace + m_patient * (m_step == 1 ? 8.0f : m_step == 4 ? 9.0f : m_step == 7 ? 11.0f : 10.0f); }
    glm::vec3 beastAt() const;

    // Pictures
    static void rope(World& world, const Stage& stage, const std::vector<glm::vec2>& line, float radius, const glm::vec3& color, bool closed);
    void strokeOnCanvas(const Canvas& c, const std::vector<ImVec2>& line, float width, ImU32 core) const;
    void drawBrush(const Canvas& c) const;
    void drawInk(const Canvas& c) const;
    void drawGuide(const Canvas& c, const Stage& stage, const std::vector<glm::vec2>& line) const;
    void addHunt(World& world, const Stage& stage) const;
    void addLines(World& world, const Stage& stage) const;
    void addSky(World& world, const Stage& stage) const;
    void drawHunt(const Canvas& c, const Stage& stage) const;
    void drawLines(const Canvas& c, const Stage& stage) const;
    void drawSky(const Canvas& c, const Stage& stage) const;

    // The good player
    std::vector<glm::vec2> planLoop(const Stage& stage) const;
    std::vector<glm::vec2> planLine(bool early = false) const; // early: also against what is about to be fired
    bool skyTarget(const Stage& stage, const PassView& view, glm::vec2& target, bool& hold) const;

    int m_round = 0;
    bool m_over = false;
    bool m_playing = false;
    float m_changed = 0.0f; // when it was begun or left, for the building
    std::array<float, 3> m_quality{};
    float m_clock = 0.0f;  // of the world
    float m_real = 0.0f;   // of the player
    float m_step60 = 1.0f / 60.0f; // seconds of the player in the last step
    float m_scale = 1.0f, m_slowFor = 0.0f;
    const char* m_line = "";
    float m_lineFor = 0.0f;
    const char *m_what = "", *m_how = "";
    ImU32 m_whatColor = hud::kGold;
    float m_lessonFor = 0.0f, m_grace = 0.0f; // m_grace: what a sign gets on top of its time
    unsigned m_known = 0;                     // rules whose free mistake is gone

    // The brush
    std::vector<glm::vec2> m_stroke;
    bool m_drawing = false;
    bool m_spent = false; // this press has had its stroke
    float m_ink = 1.0f;
    glm::vec2 m_pointer{640.0f, 420.0f};
    Ray m_aim, m_before;
    float m_pressure = 0.0f;

    // Round one
    bool m_ready = false; // the swimmers are where they belong
    int m_wave = 0, m_loops = 0, m_waveHurts = 0, m_waveSize = 0, m_waveCaught = 0;
    float m_waveTime = 0.0f, m_patience = 0.0f, m_rest = 0.0f, m_ending = 0.0f, m_calm = 0.0f;
    Way m_way = Way::Drift;
    std::vector<Beast> m_beasts;
    std::array<Swimmer, 2> m_swimmers;
    Pool m_pool;

    // Round two
    int m_phase = 0;
    float m_phaseTime = 0.0f, m_phaseReal = 0.0f;
    std::vector<Ball> m_balls;
    std::vector<Wall> m_walls;
    std::vector<glm::vec3> m_reefs; // x, z and size
    struct Flask {
        glm::vec2 p;
        bool taken;
    };
    std::vector<Flask> m_flasks;
    std::vector<Boat> m_moored; // they have made it
    std::vector<glm::vec2> m_gates; // the way between the reefs, for the good player
    Boat m_boat;
    bool m_routing = false;
    glm::vec2 m_squid{18.0f, 4.0f}, m_squidNext{18.0f, 4.0f};
    float m_squidUp = 0.0f;   // 0..1
    float m_squidPuff = 0.0f; // it takes a breath
    float m_squidHurt = 0.0f;
    glm::vec2 m_squidPush{0.0f}; // from the blow
    float m_squidFlies = -1.0f;
    float m_quake = 0.0f; // of the harbour, after a hit
    float m_nextShot = 0.0f;
    int m_shots = 0, m_backs = 0; // of the first part: fired, and sent back
    int m_hits = 0, m_volley = 0, m_crashes = 0, m_boatHits = 0;
    float m_mirror = 1.0f;

    // Round three
    int m_step = 0;
    float m_stepTime = 0.0f, m_stepReal = 0.0f;
    std::vector<glm::vec2> m_nodes;
    std::vector<bool> m_lit;
    int m_next = 0;
    float m_spark = 0.0f; // along the spiral
    float m_touched = 0.0f;
    bool m_struck = false, m_framed = false;
    std::array<int, 4> m_done{}; // 0 = not yet, 1 = drawn, 2 = missed
    std::vector<Bomb> m_bombs;
    float m_flinch = 0.0f, m_slam = 0.0f, m_blot = 0.0f, m_fury = 0.0f;
    int m_arms = 6;
    float m_armsShown = 6.0f; // they shrink away
    int m_after = 0;          // the step that follows the blow
    float m_patient = 1.0f;

    struct Hand {
        glm::vec2 at{760.0f, 430.0f};
        bool down = false;
        std::vector<glm::vec3> plan; // in the coordinates of the pad
        size_t next = 0;
        bool began = false;   // it has seen its ink on the sheet
        float since = 0.0f;   // it went down
        float wait = 0.4f;
        float speed = 0.0f;
    } m_hand;
};

// ---- Common ----

void InkCircle::begin(Stage& stage, int round)
{
    if (round == 0) {
        m_quality = {};
        m_known = 0;
    }
    m_lessonFor = m_grace = 0.0f;
    m_round = round;
    if (!m_playing)
        m_changed = stage.time;
    m_playing = true;
    m_quality[static_cast<size_t>(round)] = 0.0f;
    m_over = false;
    m_clock = m_real = 0.0f;
    m_scale = 1.0f;
    m_slowFor = 0.0f;
    m_stroke.clear();
    m_drawing = m_routing = m_spent = false;
    m_ink = 1.0f;
    m_lineFor = 0.0f;
    m_beasts.clear();
    m_balls.clear();
    m_walls.clear();
    m_bombs.clear();
    m_pool = {};
    m_hand = {};
    m_ending = m_calm = 0.0f;
    m_patient = stage.pick(2.2f, 0.65f, 0.52f, 0.48f);
    if (round == 0) {
        m_swimmers[0] = {{-13.0f, 11.0f}, {-13.0f, 11.0f}, -1.0f, false};
        m_swimmers[1] = {{-6.0f, 4.0f}, {-6.0f, 4.0f}, -1.0f, false};
        startWave(stage, 0);
    } else if (round == 1) {
        m_shots = m_backs = m_hits = m_volley = m_crashes = m_boatHits = 0;
        m_squidUp = m_squidPuff = m_squidHurt = 0.0f;
        m_squidFlies = -1.0f;
        m_squidPush = glm::vec2(0.0f);
        m_quake = 0.0f;
        m_boat = {};
        m_moored.clear();
        m_reefs.clear();
        m_flasks.clear();
        m_mirror = stage.rng.uniform() < 0.5f ? 1.0f : -1.0f;
        placeSquid(stage, {18.0f, 9.0f + 5.0f * m_mirror});
        goLines(0);
    } else {
        m_done = {};
        m_arms = 6;
        m_armsShown = 6.0f;
        m_flinch = m_slam = m_blot = m_fury = 0.0f;
        m_framed = false;
        goSky(stage, 0);
    }
}

void InkCircle::end(Stage& stage)
{
    if (m_playing)
        m_changed = stage.time;
    m_playing = false;
    m_beasts.clear();
    m_balls.clear();
    m_walls.clear();
    m_bombs.clear();
    m_stroke.clear();
    m_drawing = false;
}

Shot InkCircle::shot(const Stage& stage) const
{
    Shot shot;
    if (m_round == 2) {
        const float closer = m_step == 10 ? ease(m_stepTime / 0.5f) * (1.0f - ease((m_stepTime - 0.8f) / 1.2f)) : 0.0f;
        shot.eye = stage.at(glm::mix(kEyeSky, glm::vec3(0.0f, 13.0f, 21.0f), closer));
        shot.target = stage.at(kLookSky);
        shot.fov = kFovSky;
    } else {
        shot.eye = stage.at(kEyeSea);
        shot.target = stage.at({0.0f, 0.0f, 3.6f});
        shot.fov = 0.93f;
        if (m_round == 1 && m_squidFlies > 0.0f) { // look after it
            const float t = ease(m_squidFlies / 0.7f);
            shot.target = stage.at(glm::mix(glm::vec3(0.0f, 0.0f, 3.6f), glm::vec3(5.0f, 15.0f, -6.0f), t));
        }
    }
    shot.follow = 5.0f;
    return shot;
}

bool InkCircle::drawTo(const glm::vec2& p, float budget)
{
    if (m_stroke.empty()) {
        m_stroke.push_back(p);
        return true;
    }
    const float far = glm::distance(m_stroke.back(), p);
    if (far < 0.55f)
        return m_ink > 0.0f;
    const int parts = static_cast<int>(far / 1.6f) + 1;
    const glm::vec2 from = m_stroke.back();
    for (int i = 1; i <= parts; ++i)
        m_stroke.push_back(glm::mix(from, p, static_cast<float>(i) / static_cast<float>(parts)));
    m_ink = std::max(m_ink - far / budget, 0.0f);
    return m_ink > 0.0f;
}

void InkCircle::update(Stage& stage, const Input& input, float dt)
{
    m_step60 = std::min(dt / std::max(m_scale, 0.05f), 0.05f);
    m_clock += dt;
    m_real += m_step60;
    m_lineFor -= m_step60;
    m_lessonFor -= m_step60;
    if (input.pressed || !input.held)
        m_spent = false;
    m_pointer = input.pointer;
    m_before = m_real <= 1.5f * m_step60 ? input.aim : m_aim;
    m_aim = input.aim;
    m_pressure += ((input.held ? 1.0f : 0.0f) - m_pressure) * std::min(18.0f * m_step60, 1.0f);
    if (m_round == 0)
        updateHunt(stage, input, dt);
    else if (m_round == 1)
        updateLines(stage, input, dt);
    else
        updateSky(stage, input, dt);
    if (!m_drawing)
        m_ink = std::min(m_ink + kRefill * m_step60, 1.0f);
    // The same as in the mode, so that both agree on how fast the next step runs.
    m_slowFor -= m_step60;
    if (m_slowFor <= 0.0f)
        m_scale = std::min(m_scale + 3.5f * m_step60, 1.0f);
}

// ---- Round one: a loop becomes a whirlpool ----

void InkCircle::startWave(Stage& stage, int wave)
{
    m_wave = wave;
    m_waveTime = m_patience = 0.0f;
    m_rest = 0.0f;
    m_ready = false;
    m_calm = std::max(m_calm - 6.0f, 0.0f);
    m_loops = m_waveHurts = m_waveCaught = 0;
    m_beasts.clear();
    const float side = stage.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    const auto add = [&](const glm::vec2& p, Beast::Kind kind, float phase) {
        Beast b;
        b.kind = kind;
        b.p = p;
        b.phase = phase;
        b.size = kind == Beast::Kind::King ? 1.75f : kind == Beast::Kind::Keg ? 1.0f : stage.rng.range(0.98f, 1.12f);
        b.v = stage.pick(1.0f, 1.5f, 2.0f, 2.8f) * onRing(stage.rng.range(0.0f, kTau));
        m_beasts.push_back(b);
    };
    using Kind = Beast::Kind;
    switch (wave) {
    case 0: // three sleepy ones
        m_way = Way::Drift;
        m_swimmers[0].home = {-13.0f * side, 12.0f};
        m_swimmers[1].home = {-7.0f * side, 4.0f};
        for (Swimmer& s : m_swimmers)
            s.p = s.home;
        for (int i = 0; i < 3; ++i)
            add({side * (7.0f + 6.0f * static_cast<float>(i)), 9.5f + 4.0f * std::sin(2.4f * static_cast<float>(i) + 0.5f)}, Kind::Small, 0.0f);
        teach("DRAW A LOOP AROUND THE BEASTS!", "Hold [DRAG] and go once around them. Time stands still", hud::kTeal);
        break;
    case 1: // two pairs dance around a swimmer
        m_way = Way::Orbit;
        m_swimmers[0].home = {-3.0f * side, 9.8f};
        m_swimmers[1].home = {17.0f * side, 13.0f};
        for (int i = 0; i < 4; ++i)
            add(m_swimmers[0].home, Kind::Small, 0.5f * kTau * static_cast<float>(i / 2) + 0.95f * static_cast<float>(i % 2));
        teach("DO NOT CATCH THE SWIMMER!", "[DRAG] around the beasts only, he stays outside", hud::kGreen);
        break;
    case 2: // now you see them, now you don't
        m_way = Way::Divers;
        m_swimmers[0].home = {-16.0f * side, 5.0f};
        m_swimmers[1].home = {14.0f * side, 14.0f};
        for (int i = 0; i < stage.pick(4, 4, 5); ++i)
            add({side * (-8.0f + 6.0f * static_cast<float>(i)), 8.0f + 3.0f * std::sin(2.1f * static_cast<float>(i))}, Kind::Small, 0.0f);
        add({side * 2.0f, 14.5f}, Kind::Keg, 0.0f);
        teach("THEY DIVE!", "Wait until they are up, then [DRAG] a loop around them", hud::kTeal);
        break;
    default: // the king and his court on a figure of eight
        m_way = Way::Parade;
        m_swimmers[0].home = {0.0f, 16.0f};
        m_swimmers[1].home = {-21.0f * side, 15.0f};
        add(paradeAt(0.0f), Kind::King, 0.0f);
        for (int i = 0; i < 4; ++i) // units behind him
            add(paradeAt(0.0f), Kind::Small, 9.0f + 6.2f * static_cast<float>(i));
        teach("THE KING NEEDS TWO LOOPS!", "[DRAG] around him, and then once more");
    }
    m_waveSize = static_cast<int>(std::count_if(m_beasts.begin(), m_beasts.end(), [](const Beast& b) { return b.kind != Kind::Keg; }));
}

glm::mat4 InkCircle::poseOf(const Stage& stage, const Beast& b) const
{
    const float t = m_clock + 1.7f * b.phase, under = std::max(b.under, 0.0f);
    const bool caught = b.state == Beast::State::Caught;
    const float funnel = caught ? 5.0f * ease(b.t) * (1.0f - b.away * 0.02f) : 0.0f;
    const float small = caught ? 0.6f + 0.4f * m_pool.inward() : 1.0f; // so that they fit into the funnel
    const glm::mat4 turn(glm::mat3(stage.pad));
    const glm::vec3 at = wet(stage, b.p, -funnel);
    if (b.kind == Beast::Kind::Keg) {
        const glm::mat4 m = glm::translate(glm::mat4(1.0f), at + glm::vec3(0.0f, 0.5f - 4.0f * under, 0.0f)) * turn * place(glm::vec3(0.0f), {10.0f * std::sin(1.7f * t), glm::degrees(b.yaw), 12.0f * std::sin(1.3f * t)});
        return glm::scale(m, glm::vec3(1.1f * small));
    }
    const float angry = b.state == Beast::State::Charge ? 1.0f : 0.0f;
    const float squash = 1.0f + (0.07f + 0.05f * angry) * std::sin((3.0f + 9.0f * angry) * t) + 0.5f * std::max(-b.under, 0.0f);
    const float size = 0.4f * b.size * (1.0f - 0.35f * under) * small;
    const float jitter = 0.25f * b.struck * std::sin(50.0f * m_clock);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), at + glm::vec3(jitter, -0.3f * b.size - 5.6f * b.size * under, 0.0f)) * turn;
    m = glm::rotate(m, b.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, -0.86f + 0.12f * std::sin(2.1f * t), glm::vec3(1.0f, 0.0f, 0.0f)); // looks up at the player
    m = glm::rotate(m, 0.12f * std::sin(1.6f * t), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::scale(m, size * glm::vec3(2.0f - squash, squash, 2.0f - squash));
}

glm::mat4 InkCircle::poseOf(const Stage& stage, const Swimmer& s) const
{
    glm::vec3 at = wet(stage, s.p, 0.1f);
    float spin = 0.35f * std::sin(0.8f * m_clock + s.home.x);
    if (s.hit >= 0.0f) { // thrown back onto the steps
        const float t = std::min(s.hit / 1.3f, 1.0f);
        at = glm::mix(at, stage.at({0.0f, 1.3f, -2.6f}), t) + glm::vec3(0.0f, 10.0f * std::sin(0.5f * kTau * t), 0.0f);
        spin += 11.0f * t;
    }
    glm::mat4 m = glm::translate(glm::mat4(1.0f), at) * glm::mat4(glm::mat3(stage.pad));
    m = glm::rotate(m, spin, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, -0.25f + 0.1f * std::sin(1.9f * m_clock), glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::scale(m, glm::vec3(1.1f));
}

void InkCircle::moveBeasts(Stage& stage, float dt)
{
    const bool angry = m_patience > patienceOf(stage);
    const float hunt = stage.pick(3.0f, 5.8f, 7.4f, 8.8f);
    for (size_t i = 0; i < m_beasts.size(); ++i) {
        Beast& b = m_beasts[i];
        b.t += dt;
        b.struck = std::max(b.struck - dt, 0.0f);
        b.push *= std::exp(-1.2f * dt);
        const glm::vec2 before = b.p;
        // They lie on their backs, so two of them need more room one behind the other.
        const auto partFrom = [&](const Beast& other) {
            if (&other == &b || other.state == Beast::State::Caught || other.state == Beast::State::Gone)
                return;
            const glm::vec2 way = (b.p - other.p) * glm::vec2(1.0f, 0.68f);
            const float least = 2.15f * (b.size + other.size), d = glm::length(way);
            if (d < least)
                b.p += std::min(4.0f * dt, least - d) * unit(way);
        };
        if (b.state == Beast::State::Fleeing) {
            b.under = std::min(b.under + 1.6f * dt, 1.0f);
            if (b.under >= 1.0f)
                b.state = Beast::State::Gone;
        }
        if (b.state != Beast::State::Free && b.state != Beast::State::Charge)
            continue;
        if (angry && b.state == Beast::State::Free && b.kind != Beast::Kind::Keg) {
            b.state = Beast::State::Charge;
            b.t = 0.0f;
            stage.fx.soundAt(Sound::MonsterHurt, stage.at(onSea(b.p)), 0.8f);
        }
        float under = 0.0f;
        if (b.state == Beast::State::Charge) {
            const Swimmer* prey = nullptr;
            for (const Swimmer& s : m_swimmers) {
                if (s.hit < 0.0f && (!prey || glm::distance(s.p, b.p) < glm::distance(prey->p, b.p)))
                    prey = &s;
            }
            if (prey)
                b.p += std::min((ease((b.t - 0.35f) / 0.35f) * hunt - 1.2f * ease(3.0f * b.t) * (1.0f - ease((b.t - 0.25f) / 0.2f))) * dt, // first they draw back
                    glm::distance(prey->p, b.p)) * unit(prey->p - b.p);
            for (const Beast& other : m_beasts)
                partFrom(other);
        } else {
            const float t = m_waveTime;
            switch (m_way) {
            case Way::Orbit:
                if (b.kind != Beast::Kind::Keg) {
                    const float a = b.phase + stage.pick(0.32f, 0.58f, 0.72f, 0.88f) * t;
                    b.p = m_swimmers[0].home + glm::vec2(7.8f, 6.3f) * onRing(a) + b.push;
                    break;
                }
                [[fallthrough]];
            case Way::Divers:
            case Way::Drift: {
                if (m_way == Way::Divers && b.kind != Beast::Kind::Keg) {
                    const float up = stage.pick(5.0f, 3.1f, 2.1f, 1.8f), cycle = std::fmod(t, up + 1.4f);
                    under = t < 0.5f ? 1.0f : 1.0f - ease((cycle - 0.4f) / 0.4f) * (1.0f - ease((cycle - 0.4f - up) / 0.4f));
                }
                b.p += (b.kind == Beast::Kind::Keg ? 0.4f : 1.0f) * dt * b.v;
                const float turn = 0.5f * std::sin(0.8f * t + 2.0f * static_cast<float>(i)) * dt;
                b.v = {b.v.x * std::cos(turn) - b.v.y * std::sin(turn), b.v.x * std::sin(turn) + b.v.y * std::cos(turn)};
                const auto keepOff = [&](const glm::vec2& p, float least) {
                    const glm::vec2 way = b.p - p;
                    const float d = glm::length(way);
                    if (d < least)
                        b.p += std::min(4.0f * dt, least - d) * unit(way);
                };
                for (const Swimmer& s : m_swimmers)
                    keepOff(s.home, 6.5f);
                for (const Beast& other : m_beasts)
                    partFrom(other);
                if (m_pool.t >= 0.0f)
                    keepOff(m_pool.center, m_pool.radius + 3.0f);
                if (std::abs(b.p.x) > 20.0f)
                    b.v.x = std::copysign(b.v.x, -b.p.x);
                if (b.p.y < 4.8f || b.p.y > 15.0f)
                    b.v.y = std::copysign(b.v.y, 9.5f - b.p.y);
                b.p = glm::clamp(b.p, glm::vec2(-21.0f, 4.0f), glm::vec2(21.0f, 16.0f));
                break;
            }
            case Way::Parade: {
                b.p = paradeAt(stage.pick(3.8f, 5.5f, 7.2f, 8.0f) * t + 4.0f - b.phase) + b.push;
                break;
            }
            }
            // Those who have a way of their own go round a whirlpool and the swimmers as well.
            const auto goRound = [&](const glm::vec2& p, float least) {
                const glm::vec2 way = b.p - p;
                const float step = std::min(14.0f * dt, least - glm::length(way));
                if (step > 0.0f) {
                    b.push += step * unit(way);
                    b.p += step * unit(way);
                }
            };
            if ((m_way == Way::Orbit || m_way == Way::Parade) && b.kind != Beast::Kind::Keg) {
                if (m_pool.t >= 0.0f)
                    goRound(m_pool.center, m_pool.radius + 2.5f);
                for (const Swimmer& s : m_swimmers)
                    if (s.hit < 0.0f && m_ready)
                        goRound(s.p + glm::vec2(0.0f, 1.2f * b.size), 1.9f * b.size + 3.6f);
            }
            b.p.y = std::max(b.p.y, 3.6f);
        }
        // They wait below until the swimmers are in their places.
        if (!m_ready || m_waveTime < 0.5f + 0.12f * static_cast<float>(i))
            under = 1.0f;
        const bool wasUnder = b.under > 0.5f;
        b.under += (under - b.under) * std::min(9.0f * dt, 1.0f);
        if (wasUnder != (b.under > 0.5f))
            stage.fx.splash(stage.at(onSea(b.p)), 0.9f * b.size);
        const glm::vec2 way = b.p - before;
        if (glm::length(way) > 0.2f * dt) {
            // They look at the player, and a little where they swim.
            const float wish = 0.75f * std::atan2(way.x, std::abs(way.y) + 0.6f * glm::length(way));
            b.yaw += (wish - b.yaw) * std::min(4.0f * dt, 1.0f);
        }
    }
}

void InkCircle::closeLoop(Stage& stage)
{
    std::vector<glm::vec2> loop = std::move(m_stroke);
    m_stroke.clear();
    m_drawing = false;
    const float length = lengthOf(loop);
    if (loop.size() < 5 || length < 7.0f)
        return;
    if (glm::distance(loop.front(), loop.back()) > stage.pick(0.55f, 0.5f, 0.45f, 0.42f) * length) {
        say("Not closed! End your [DRAG] where it began", 3.0f);
        stage.fx.miss();
        return;
    }
    ++m_loops;
    if (m_pool.t >= 0.0f && !m_pool.burst && !m_pool.wrong) // a quick hand: the sea swallows the last catch at once
        burst(stage);
    glm::vec2 center(0.0f);
    for (const glm::vec2& p : loop)
        center += p / static_cast<float>(loop.size());
    for (Swimmer& s : m_swimmers) {
        if (!catches(loop, stage, s))
            continue;
        s.hit = 0.0f;
        ++m_waveHurts;
        const glm::vec3 at = stage.at(onSea(s.p, 2.0f));
        hurt(stage, at, Rule::Swimmer);
        stage.fx.word("NOT HIM!", at, hud::kRed, 0.8f);
        stage.fx.splash(at, 2.5f);
        m_pool = {};
        m_pool.loop = loop;
        m_pool.center = center;
        m_pool.radius = 5.5f;
        m_pool.t = 0.0f;
        m_pool.wrong = true;
        stage.fx.sound(Sound::Whirlpool, 0.5f);
        return;
    }
    Pool pool;
    pool.loop = loop;
    pool.center = center;
    pool.t = 0.0f;
    for (const glm::vec2& p : loop)
        pool.reach = std::max(pool.reach, glm::distance(p, center));
    pool.radius = std::clamp(0.95f * pool.reach, 5.0f, 13.0f);
    for (const Swimmer& s : m_swimmers) // it does not reach for those who are outside
        if (s.hit < 0.0f)
            pool.radius = std::max(std::min(pool.radius, glm::distance(s.p, center) - 1.0f), 5.0f);
    const auto capture = [&](Beast& b, const glm::vec2& middle) {
        const glm::vec2 way = outlineOf(stage, b)[0] - middle; // its body, and not the point that it stands on
        b.state = Beast::State::Caught;
        b.t = 0.0f;
        b.away = glm::length(way);
        b.angle = std::atan2(way.y, way.x);
    };
    bool kingBreaks = false;
    for (Beast& b : m_beasts) {
        if (!catches(loop, stage, b))
            continue;
        if (b.kind == Beast::Kind::King && b.size > 1.5f) { // his first one costs him only his size
            b.size = 1.3f;
            b.struck = 1.2f;
            kingBreaks = true;
            continue;
        }
        if (b.kind == Beast::Kind::Keg)
            pool.keg = true;
        else
            ++pool.caught;
        pool.king |= b.kind == Beast::Kind::King;
        capture(b, center);
    }
    if (kingBreaks) {
        const glm::vec3 at = stage.at(onSea(m_beasts.front().p, 6.0f));
        stage.fx.word("CLANG!", at, hud::kGold, 0.95f);
        stage.fx.impact(0.07f);
        stage.fx.hitStop(0.08f);
        stage.fx.shake(0.4f);
        stage.fx.shatter(at, 1.5f, 40, kGoldPaint);
        stage.fx.sparks(at, {0.0f, 1.0f, 0.0f}, 24);
        stage.fx.score(150, at);
        stage.fx.soundAt(Sound::WeakHit, at);
        say("His crown is off! [DRAG] around him once more", 3.5f);
        m_patience = std::min({m_patience, 1.0f, 0.3f * patienceOf(stage)});
    }
    if (pool.caught + (pool.keg ? 1 : 0) == 0) {
        if (!kingBreaks) {
            say("Nobody inside: [DRAG] around whole beasts", 3.0f);
            stage.fx.miss();
        }
        return;
    }
    m_waveCaught += pool.caught;
    pool.last = pool.king;
    stage.fx.hitStop(pool.king ? 0.12f : 0.06f);
    if (pool.caught >= 2)
        stage.fx.flash({0.75f, 1.0f, 0.97f}, 0.07f);
    stage.fx.sound(Sound::Whirlpool, 0.9f);
    if (pool.king) {
        stage.fx.impact(0.16f);
        stage.fx.shake(0.8f);
        slow(stage, 0.3f, 0.9f);
        stage.fx.sound(Sound::BossRoar, 0.7f);
        for (Beast& b : m_beasts) { // without him the others go along
            if (b.state != Beast::State::Free && b.state != Beast::State::Charge)
                continue;
            capture(b, center);
            ++m_waveCaught;
        }
        pool.radius = 14.0f;
        for (Swimmer& s : m_swimmers) { // to safety, and the whirl leaves them their place
            s.home.x = glm::clamp(center.x + std::copysign(17.5f, s.p.x - center.x), -23.0f, 23.0f);
            s.home.y = center.y < 9.5f ? 16.5f : 3.5f;
            if (s.hit < 0.0f)
                pool.radius = std::clamp(glm::distance(s.home, center) - 2.0f, 7.0f, pool.radius);
        }
        if (glm::distance(m_swimmers[0].home, m_swimmers[1].home) < 6.0f)
            m_swimmers[1].home.x -= std::copysign(6.0f, m_swimmers[1].home.x);
    }
    m_pool = std::move(pool);
}

void InkCircle::burst(Stage& stage)
{
    Pool& pool = m_pool;
    const glm::vec3 middle = stage.at(onSea(pool.center, 1.0f));
    for (Beast& b : m_beasts)
        if (b.state == Beast::State::Caught)
            b.state = Beast::State::Gone;
    pool.burst = true;
    stage.fx.splash(middle, pool.last ? 7.0f : 2.2f + 0.7f * static_cast<float>(pool.caught));
    stage.fx.shatter(middle, 2.0f, 16 + 12 * pool.caught, {1.0f, 0.42f, 0.06f});
    stage.fx.soundAt(Sound::MonsterDown, middle);
    stage.fx.shake(0.2f + 0.08f * static_cast<float>(pool.caught));
    stage.fx.score(100 * pool.caught * std::max(pool.caught, 1) * (pool.keg ? 2 : 1) + (pool.last ? 1000 : 0), middle);
    if (pool.keg) {
        stage.fx.explosion(middle + glm::vec3(0.0f, 2.0f, 0.0f), 3.0f);
        stage.fx.soundAt(Sound::Explosion, middle);
        stage.fx.shake(0.4f);
        stage.fx.word("DOUBLE!", middle, hud::kOrange, 0.9f);
    } else if (pool.caught >= 2 && !pool.last) {
        constexpr const char* kWords[] = {"GULP x2", "GULP x3", "GULP x4", "GULP x5"};
        stage.fx.word(kWords[std::min(pool.caught, 5) - 2], middle, hud::kGold, 0.75f + 0.1f * static_cast<float>(pool.caught));
    }
    if (pool.last) {
        stage.fx.impact(0.1f);
        stage.fx.word("SPLASH!", middle + glm::vec3(0.0f, 5.0f, 0.0f), hud::kTeal, 1.4f);
        for (int i = 0; i < 10; ++i)
            stage.fx.splash(stage.at(onSea(pool.center + 8.0f * onRing(0.1f * kTau * static_cast<float>(i)))), 3.0f);
        stage.fx.explosion(middle, 3.5f);
    }
}

void InkCircle::updatePool(Stage& stage, float dt)
{
    Pool& pool = m_pool;
    if (pool.t < 0.0f)
        return;
    pool.t += dt;
    const float turns = pool.turns();
    const float strength = ease(pool.t / 0.35f) * (1.0f - ease((pool.t - turns + 0.15f) / 0.6f));
    stage.fx.whirlpool(stage.at(onSea(pool.center)), pool.radius, strength);
    for (Beast& b : m_beasts) {
        if (b.state != Beast::State::Caught)
            continue;
        const float share = glm::clamp(b.t / turns, 0.0f, 1.0f);
        const float lean = 1.5f * b.size * pool.inward() * (b.kind == Beast::Kind::Keg ? 0.0f : 1.0f);
        b.p = pool.center + b.away * pool.inward() * onRing(b.angle + pool.turned()) + lean * glm::vec2(std::sin(b.yaw), std::cos(b.yaw));
        for (const Swimmer& s : m_swimmers) { // past those who are not meant
            const glm::vec2 way = b.p - lean * glm::vec2(std::sin(b.yaw), std::cos(b.yaw)) - s.p; // of their middles
            const float least = 2.4f * b.size + 2.9f, d = glm::length(way);
            if (s.hit < 0.0f && d < least)
                b.p += (least - d) * unit(way);
        }
        b.p.y = std::max(b.p.y, 3.6f); // not through the deck
        b.yaw += 9.0f * dt;
        b.under = 0.6f * ease((share - 0.65f) / 0.35f);
        if (share >= 1.0f)
            b.state = Beast::State::Gone;
        const int beat = static_cast<int>(b.t * 14.0f);
        if (beat != static_cast<int>((b.t - dt) * 14.0f))
            stage.fx.foam(stage.at(onSea(b.p, 0.4f)), 0.9f);
    }
    if (pool.wrong) {
        if (pool.t > turns + 0.5f)
            pool.t = -1.0f;
        return;
    }
    if (!pool.burst && pool.t > turns)
        burst(stage);
    if (pool.last && pool.burst) { // a ring of fountains and fireworks, one after another
        const int beat = static_cast<int>((pool.t - turns) / 0.22f), old = static_cast<int>((pool.t - turns - dt) / 0.22f);
        if (beat != old && beat < 9) {
            const glm::vec2 out = 13.0f * onRing(0.62f * static_cast<float>(beat));
            stage.fx.firework(stage.at(onSea(glm::vec2(0.0f, 5.0f) + out, 8.0f)), beat % 3 == 0 ? glm::vec3(1.0f, 0.7f, 0.1f) : beat % 3 == 1 ? glm::vec3(0.1f, 0.9f, 0.8f) : glm::vec3(1.0f, 0.2f, 0.45f));
            stage.fx.splash(stage.at(onSea(pool.center + 0.7f * out)), 2.4f);
        }
    }
    if (pool.t > turns + 0.7f && !pool.last)
        pool.t = -1.0f;
}

void InkCircle::endWave(Stage& stage)
{
    const int par = m_wave == 0 ? 1 : 2;
    const float caught = static_cast<float>(m_waveCaught) / static_cast<float>(std::max(m_waveSize, 1));
    float value = 0.7f * caught;
    if (m_waveCaught >= m_waveSize) // few loops, and quick ones
        value += 0.15f - 0.08f * static_cast<float>(std::max(m_loops - par, 0)) + 0.25f * glm::clamp(1.4f - m_patience / patienceOf(stage), 0.0f, 0.6f);
    addTo(0, 0.25f * glm::clamp(value - 0.3f * static_cast<float>(m_waveHurts), 0.0f, 1.0f));
    if (m_wave < 3)
        startWave(stage, m_wave + 1);
    else
        m_ending = 0.001f;
}

void InkCircle::updateHunt(Stage& stage, const Input& input, float dt)
{
    if (m_ending > 0.0f) {
        updatePool(stage, dt);
        for (Swimmer& s : m_swimmers)
            s.p += std::min(8.0f * dt, glm::distance(s.p, s.home)) * unit(s.home - s.p);
        m_ending += dt;
        m_over = m_ending > (m_pool.last ? 2.5f : 0.8f);
        return;
    }
    const glm::vec2 brush = seaPoint(stage, input.aim);
    if ((input.pressed || input.held) && !m_spent && !m_drawing && m_ink > 0.12f) { // also when the button went down too early
        m_spent = true;
        m_drawing = true;
        m_stroke.clear();
        stage.fx.sound(Sound::PowerUp, 0.35f);
    }
    if (m_drawing) {
        slow(stage, freeze(0.05f), 0.05f);
        stage.fx.page(1.0f);
        m_ink -= m_step60 / kFreezeTime;
        const size_t old = m_stroke.size();
        const bool wet = drawTo(brush, kInkLength);
        bool closed = false;
        for (size_t i = std::max<size_t>(old, 1); i < m_stroke.size() && !closed; ++i) { // it snaps shut where it meets itself
            for (size_t k = 0; k + 4 < i; ++k) {
                if (!crosses(m_stroke[k], m_stroke[k + 1], m_stroke[i - 1], m_stroke[i]))
                    continue;
                std::vector<glm::vec2> loop(m_stroke.begin() + static_cast<std::ptrdiff_t>(k + 1), m_stroke.begin() + static_cast<std::ptrdiff_t>(i));
                if (lengthOf(loop) < 9.0f)
                    continue;
                m_stroke = std::move(loop);
                closed = true;
                break;
            }
        }
        const bool full = m_stroke.size() > 4;
        for (Beast& b : m_beasts)
            b.marked = full && catches(m_stroke, stage, b);
        for (Swimmer& s : m_swimmers)
            s.marked = full && catches(m_stroke, stage, s);
        if (closed || !wet || !input.held || input.released)
            closeLoop(stage);
    } else {
        for (Beast& b : m_beasts)
            b.marked = false;
        for (Swimmer& s : m_swimmers)
            s.marked = false;
    }

    m_waveTime += dt;
    if (m_wave == 2 && m_lessonFor <= 0.0f && m_lessonFor > -1.5f * m_step60)
        say("Catch the barrel as well: double points!", 3.5f);
    m_ready |= m_waveTime > 2.5f || std::all_of(m_swimmers.begin(), m_swimmers.end(), [](const Swimmer& s) { return glm::distance(s.p, s.home) < 1.0f; });
    if (m_ready && m_lessonFor <= 0.0f)
        m_patience += std::max(dt, 0.45f * m_step60); // it runs on a little while the page stands still
    moveBeasts(stage, dt);
    updatePool(stage, dt);
    for (Swimmer& s : m_swimmers) {
        if (s.hit >= 0.0f) {
            s.hit += dt;
            continue;
        }
        glm::vec2 goal = s.home;
        const float clear = m_pool.radius + 1.0f;
        const bool washed = m_pool.t >= 0.0f && !m_pool.burst && std::min(glm::distance(goal, m_pool.center), glm::distance(s.p, m_pool.center) + 0.1f) < clear; // by the rim
        if (washed)
            goal = glm::clamp(m_pool.center + clear * unit(s.p - m_pool.center), glm::vec2(-22.0f, 3.0f), glm::vec2(22.0f, 17.0f));
        s.p += std::min((m_pool.last ? 26.0f : washed ? 11.0f : !m_ready ? 15.0f : 8.0f) * dt, glm::distance(s.p, goal)) * unit(goal - s.p);
        for (const Beast& b : m_beasts) { // he paddles aside
            const glm::vec2 way = s.p - (b.p - glm::vec2(0.0f, 1.2f * b.size));
            const float least = b.kind == Beast::Kind::Keg ? 4.2f : 2.0f * b.size + 2.8f, d = glm::length(way);
            if (b.state == Beast::State::Free && b.under < 0.8f && d < least)
                s.p += std::min(9.0f * dt, least - d) * unit(way);
        }
        const glm::vec3 body = glm::vec3(poseOf(stage, s) * glm::vec4(0.0f, 0.7f, 0.0f, 1.0f));
        for (Beast& b : m_beasts) {
            if (b.state != Beast::State::Charge || b.under > 0.3f)
                continue;
            const glm::mat4 pose = poseOf(stage, b);
            if (distance(glm::vec3(pose * glm::vec4(0.0f, -1.0f, 0.0f, 1.0f)), glm::vec3(pose * glm::vec4(0.0f, 8.0f, 0.0f, 1.0f)), body) > 1.7f * b.size + 1.7f)
                continue;
            s.hit = 0.0f;
            b.under = -0.6f; // it has its mouth full, and goes down last
            b.struck = 0.35f;
            ++m_waveHurts;
            const glm::vec3 at = stage.at(onSea(s.p, 2.0f));
            hurt(stage, at, Rule::Beasts);
            stage.fx.word("CHOMP!", at, hud::kRed);
            stage.fx.splash(at, 3.0f);
            for (Beast& other : m_beasts) // they have had their fun
                if (other.state == Beast::State::Free || other.state == Beast::State::Charge)
                    other.state = Beast::State::Fleeing;
            m_beasts.front().t = 0.0f;
            break;
        }
    }
    const bool busy = std::any_of(m_beasts.begin(), m_beasts.end(), [](const Beast& b) {
        return b.kind != Beast::Kind::Keg && b.state != Beast::State::Gone;
    });
    if (m_pool.last && m_pool.burst) {
        m_lessonFor = 0.0f;
        endWave(stage);
    } else if (!busy) {
        for (Beast& b : m_beasts) // a keg that is left over
            if (b.state == Beast::State::Free)
                b.state = Beast::State::Fleeing;
        m_rest += dt;
        if (m_rest > 0.55f && m_lessonFor <= 0.0f) {
            for (Swimmer& s : m_swimmers) { // whoever has been bitten comes back from the deck
                if (s.hit >= 0.0f) {
                    s.p = {4.5f, 0.5f};
                    s.hit = -1.0f;
                }
            }
            endWave(stage);
        }
    }
}

// ---- Round two: a line is a wall or a route ----

void InkCircle::placeSquid(Stage& stage, const glm::vec2& at)
{
    m_squid = m_squidNext = at;
    m_squidUp = 0.0f;
    m_squidPush = glm::vec2(0.0f);
    stage.fx.splash(stage.at(onSea(at)), 2.0f);
}

void InkCircle::fire(Stage&, const glm::vec2& target, bool big, float wait, float speed)
{
    Ball ball;
    ball.big = big;
    ball.size = big ? 2.7f : 1.3f;
    ball.wait = wait;
    ball.p = m_squid + 3.4f * unit(target - m_squid); // at its mouth
    ball.v = speed * unit(target - m_squid);
    m_balls.push_back(ball);
}

void InkCircle::launchBoat(Stage& stage, bool second)
{
    if (m_boat.home)
        m_moored.push_back(m_boat);
    m_boat = {};
    m_boat.there = true;
    m_boat.p = {20.0f, 9.0f + 5.5f * m_mirror};
    m_boat.yaw = -0.25f * kTau;
    m_routing = false;
    const auto put = [&](float x, float z) { return glm::vec2(x + stage.rng.range(-0.5f, 0.5f), 9.0f + (z + stage.rng.range(-0.4f, 0.4f)) * m_mirror); };
    m_reefs.clear();
    m_flasks.clear();
    const auto reef = [&](const glm::vec2& p, float size) { m_reefs.emplace_back(p, size); };
    if (!second) {
        m_gates = {put(12.5f, 3.6f), put(6.0f, -2.4f), put(-1.5f, 3.6f)};
        reef(put(13.0f, -4.0f), 1.15f);
        reef(put(5.2f, 6.2f), 1.2f);
        reef(put(-1.8f, -4.2f), 1.25f);
        reef(put(-6.5f, 8.4f), 0.95f);
    } else {
        m_gates = {put(12.0f, 6.0f), put(3.0f, 1.5f), put(-3.5f, -2.5f)};
        reef(put(4.0f, 9.0f), 1.15f);
        reef(put(-4.2f, 4.8f), 1.1f);
    }
    for (const glm::vec2& gate : m_gates)
        m_flasks.push_back({gate, false});
    stage.fx.splash(stage.at(onSea(m_boat.p)), 1.6f);
    stage.fx.sound(Sound::Whistle, 0.4f);
}

// Around the end of the pier and alongside, out of the way of the ink.
void InkCircle::moor(Boat& boat, float dt)
{
    boat.homeFor += dt;
    const glm::vec2 berth(-12.2f, kHarbour.y + 3.2f * boat.side);
    const glm::vec2 goal = std::abs(boat.p.y - berth.y) > 0.4f && boat.p.x > kPierEnd ? glm::vec2(-6.4f, berth.y) : berth;
    const float far = glm::distance(boat.p, berth);
    const glm::vec2 way = goal - boat.p;
    boat.p += std::min(std::min(5.0f, 1.0f + 1.5f * far) * dt, glm::length(way)) * unit(way);
    const float wish = far > 0.6f ? std::atan2(way.x - 3.0f, way.y) : -0.25f * kTau;
    boat.yaw += std::remainder(wish - boat.yaw, kTau) * std::min(5.0f * dt, 1.0f);
}

void InkCircle::updateBoat(Stage& stage, float dt)
{
    for (Boat& moored : m_moored)
        moor(moored, dt);
    Boat& boat = m_boat;
    if (!boat.there)
        return;
    boat.bumped = std::max(boat.bumped - dt, 0.0f);
    if (boat.home) {
        moor(boat, dt);
        return;
    }
    if (boat.sink >= 0.0f) { // thrown back from the rock, and down
        boat.sink += dt;
        boat.p += std::max(1.0f - 2.0f * boat.sink, 0.0f) * dt * boat.v;
        if (boat.sink < 1.15f)
            return;
        if (boat.lost) {
            boat.there = false;
            return;
        }
        boat = {};
        boat.there = true;
        boat.p = {20.0f, 9.0f + 5.5f * m_mirror};
        boat.yaw = -0.25f * kTau;
        m_phaseTime = 0.0f;
        stage.fx.splash(stage.at(onSea(boat.p)), 1.6f);
        stage.fx.sound(Sound::Whistle, 0.3f);
        return;
    }
    const float kPatience = stage.pick(10.0f, 5.5f, 3.6f, 2.8f);
    const glm::vec2 before = boat.p;
    if (!boat.route.empty()) {
        boat.adrift = 0.0f;
        float left = (m_phase == 1 ? 8.5f : 6.0f) * (0.6f + 0.4f * ease(m_phaseTime)) * dt;
        while (left > 0.0f && !boat.route.empty()) {
            const float far = glm::distance(boat.p, boat.route.front());
            if (far > left) {
                boat.p += left * unit(boat.route.front() - boat.p);
                break;
            }
            boat.p = boat.route.front();
            boat.route.erase(boat.route.begin());
            left -= far;
        }
    } else if ((boat.adrift += m_lessonFor > 0.0f ? 0.0f : dt) > kPatience && !m_reefs.empty()) { // the current takes it to the nearest reef
        const auto near = std::min_element(m_reefs.begin(), m_reefs.end(), [&](const glm::vec3& a, const glm::vec3& b) { return glm::distance(glm::vec2(a), boat.p) < glm::distance(glm::vec2(b), boat.p); });
        boat.p += 1.8f * dt * unit(glm::vec2(*near) - boat.p);
        if (boat.adrift - dt <= kPatience)
            say("It drifts onto the rocks! [DRAG] from the boat to the green ring", 3.5f);
    }
    boat.v = dt > 1e-5f ? (boat.p - before) / dt : glm::vec2(0.0f);
    if (glm::length(boat.v) > 1.5f) {
        const float wish = std::atan2(boat.v.x, boat.v.y);
        boat.yaw += std::remainder(wish - boat.yaw, kTau) * std::min(7.0f * dt, 1.0f);
        const int beat = static_cast<int>(m_clock * 8.0f);
        if (beat != static_cast<int>((m_clock - dt) * 8.0f))
            stage.fx.foam(stage.at(onSea(boat.p, 0.2f)), 0.8f);
    }
    for (Flask& f : m_flasks) {
        if (f.taken || boat.distance(f.p) > 1.9f)
            continue;
        f.taken = true;
        const glm::vec3 at = stage.at(onSea(f.p, 2.0f));
        stage.fx.score(60, at);
        stage.fx.shatter(at, 0.8f, 18, {1.0f, 0.65f, 0.08f});
        stage.fx.soundAt(Sound::Pickup, at, 0.8f);
        addTo(1, 0.03f);
    }
    if (glm::distance(boat.p, kDock) < 3.0f) {
        boat.home = true;
        boat.side = m_phase == 1 ? m_mirror : -m_mirror;
        boat.route.clear();
        const glm::vec3 at = stage.at(onSea(kDock, 3.0f));
        stage.fx.score(m_phase == 1 ? 300 : 400, at);
        stage.fx.word("SAFE!", at, hud::kGreen, 0.9f);
        stage.fx.sound(Sound::PowerUp);
        for (int i = 0; i < 3; ++i)
            stage.fx.firework(stage.at(onSea(kHarbour + glm::vec2(5.0f * static_cast<float>(i), 0.0f), 9.0f + 2.0f * static_cast<float>(i % 2))), i == 1 ? glm::vec3(1.0f, 0.7f, 0.1f) : glm::vec3(0.1f, 0.9f, 0.8f));
    }
    for (const glm::vec3& reef : m_reefs) {
        const glm::vec2 rock(reef);
        if (boat.home || boat.distance(rock, 1.6f) > kReefRadius * reef.z + 0.85f)
            continue;
        const glm::vec3 at = stage.at(onSea(rock + kReefRadius * reef.z * unit(boat.p - rock), 1.5f)); // where they touch
        ++m_crashes;
        hurt(stage, at, Rule::Rocks);
        stage.fx.word("CRUNCH!", at, hud::kRed);
        stage.fx.shatter(at, 1.4f, 40, kCream);
        stage.fx.splash(at, 2.5f);
        stage.fx.shake(0.4f);
        stage.fx.soundAt(Sound::TrackBreak, at, 0.8f);
        boat.v = 5.0f * unit(boat.p - rock);
        boat.sink = 0.0f;
        boat.route.clear();
        m_routing = false;
        if (m_drawing) {
            m_drawing = false;
            m_stroke.clear();
        }
        boat.lost = m_crashes >= (m_phase == 1 ? 2 : 1);
        break;
    }
}

void InkCircle::updateBalls(Stage& stage, float dt)
{
    const auto strike = [&](Ball& ball, const std::vector<glm::vec2>& line) {
        const glm::vec2 body = seen(stage, stage.at(placeOf(ball))); // on the sheet, where the line is
        for (size_t i = 1; i < line.size(); ++i) {
            const glm::vec2 on = nearestOn(line[i - 1], line[i], body);
            if (glm::distance(on, body) > ball.size + 0.7f || glm::dot(ball.v, on - body) <= 0.0f) // with half the thickness of the ink
                continue;
            // The wall as a whole decides, not the shaky bit that was hit.
            glm::vec2 along = unit(line[std::min(i + 3, line.size() - 1)] - line[i > 4 ? i - 4 : 0]);
            glm::vec2 out(-along.y, along.x);
            if (glm::dot(out, ball.v) > 0.0f)
                out = -out;
            const float speed = glm::length(ball.v);
            glm::vec2 way = unit(glm::reflect(ball.v, out));
            const glm::vec2 home = unit(m_squid - ball.p);
            if (glm::dot(way, home) > 0.72f) // a good wall is good enough
                way = home;
            ball.v = way * speed * (ball.big ? 3.6f : 2.0f);
            ball.returned = true;
            const glm::vec3 at = stage.at(onSea(on, 1.2f));
            for (size_t k = 0; k < line.size(); k += 2) // the wall bursts
                stage.fx.shatter(stage.at(onSea(line[k], 0.6f)), 0.5f, 5, {0.14f, 0.05f, 0.26f}, 0.8f);
            stage.fx.hitStop(ball.big ? 0.12f : 0.05f);
            stage.fx.shake(ball.big ? 0.7f : 0.25f);
            stage.fx.sparks(at, stage.along(onSea(way, 0.5f)), 18);
            stage.fx.shatter(at, 1.6f, 26, {0.25f, 0.08f, 0.5f});
            stage.fx.soundAt(Sound::WeakHit, at, 0.8f);
            stage.fx.word(ball.big ? "KA-BOING!" : "BOING!", at, hud::kTeal, ball.big ? 1.2f : 0.7f);
            stage.fx.score(50, at);
            if (ball.big)
                stage.fx.impact(0.12f);
            return true;
        }
        return false;
    };
    const Solid pier{place({0.5f * (kPierEnd + kHarbour.x), 0.0f, kHarbour.y}), {0.5f * (kPierEnd - kHarbour.x), 2.0f, 1.3f}};
    for (Ball& ball : m_balls) {
        if (ball.gone)
            continue;
        if (ball.wait > 0.0f) {
            ball.wait -= dt;
            m_squidPuff = std::max(m_squidPuff, glm::clamp(1.0f - ball.wait / 0.6f, 0.0f, 1.0f));
            if (ball.wait > 0.0f)
                continue;
            const glm::vec3 at = stage.at(onSea(ball.p, 1.6f));
            stage.fx.soundAt(Sound::InkBomb, at);
            stage.fx.puff(at, stage.along(onSea(4.0f * unit(ball.v))), 1.6f);
            m_squidPuff = 0.0f;
        }
        const float before = ball.age;
        ball.age += dt;
        ball.p += dt * ball.v;
        const glm::vec3 at = stage.at(placeOf(ball));
        if (ball.returned) {
            stage.fx.trail(at, 1.1f * ball.size);
        } else if (static_cast<int>(ball.age * 7.0f) != static_cast<int>(before * 7.0f)) {
            stage.fx.foam(stage.at(onSea(ball.p, 0.2f)), 0.8f * ball.size);
        }
        if (!ball.returned && ball.age > 0.1f) {
            for (Wall& wall : m_walls) {
                if (!wall.gone && strike(ball, wall.points)) {
                    wall.gone = true;
                    break;
                }
            }
            if (!ball.returned && m_drawing && !m_routing && m_stroke.size() > 2 && strike(ball, m_stroke)) {
                m_drawing = false;
                m_stroke.clear();
            }
        }
        if (ball.returned) {
            if (glm::distance(ball.p, m_squid) < 2.2f + ball.size && m_squidUp > 0.4f) {
                ball.gone = true;
                ++m_hits;
                m_squidHurt = 1.0f;
                m_squidPush = 2.4f * unit(ball.v);
                stage.fx.explosion(at, ball.big ? 4.5f : 2.0f);
                stage.fx.shatter(at, 1.5f, 34, {1.0f, 0.1f, 0.35f});
                stage.fx.soundAt(Sound::MonsterHurt, at);
                stage.fx.score(ball.big ? 1000 : 200, at);
                stage.fx.shake(0.4f);
                if (ball.big) {
                    m_squidFlies = 0.001f;
                    stage.fx.impact(0.14f);
                    stage.fx.hitStop(0.12f);
                    slow(stage, 0.35f, 0.8f);
                    stage.fx.sound(Sound::Explosion);
                    addTo(1, 0.22f);
                } else {
                    stage.fx.word("RIGHT BACK!", at + stage.along({0.0f, 4.0f, -5.0f}), hud::kPink, 0.7f);
                    if (m_phase == 0)
                        ++m_backs;
                }
            }
        } else if (m_boat.sails() && m_boat.distance(ball.p) < ball.size + 0.8f) {
            ball.gone = true;
            ++m_boatHits;
            m_boat.bumped = 1.0f;
            hurt(stage, at, Rule::Boat);
            stage.fx.word("SPLAT!", at, hud::kRed);
            stage.fx.shatter(at, 1.6f, 40, {0.12f, 0.04f, 0.25f});
            stage.fx.splash(at, 2.0f);
            if (m_boatHits >= 3) {
                m_boat.sink = 0.0f;
                m_boat.lost = true;
                m_boat.v = 4.0f * unit(ball.v);
                m_boat.route.clear();
            }
        } else if (glm::distance(ball.p, kHarbour) < ball.size + 3.8f || touch(pier, onSea(ball.p), ball.size - 0.15f)) {
            ball.gone = true;
            m_quake = 1.0f;
            stage.fx.shake(ball.big ? 0.8f : 0.45f);
            hurt(stage, at, ball.big ? Rule::BigInk : Rule::Harbour);
            stage.fx.word("SPLAT!", at + stage.along({0.0f, 4.0f, -5.0f}), hud::kRed, ball.big ? 1.3f : 0.9f);
            stage.fx.explosion(at, ball.big ? 3.0f : 1.2f);
            stage.fx.shatter(at, 2.0f, 50, {0.12f, 0.04f, 0.25f});
            stage.fx.splash(at, 2.0f);
        }
        for (const glm::vec3& reef : m_reefs) { // a rock takes it as well
            if (ball.gone || m_phase == 3 || glm::distance(glm::vec2(reef), ball.p) > kReefRadius * reef.z + 0.8f * ball.size)
                continue;
            ball.gone = true;
            stage.fx.shatter(at, 1.4f, 34, {0.12f, 0.04f, 0.25f});
            stage.fx.splash(at, 1.4f);
            stage.fx.soundAt(Sound::Splash, at, 0.7f);
        }
        if (std::abs(ball.p.x) > 32.0f || ball.p.y < -20.0f || ball.p.y > 27.0f)
            ball.gone = true;
    }
    m_balls.erase(std::remove_if(m_balls.begin(), m_balls.end(), [](const Ball& b) { return b.gone; }), m_balls.end());
}

void InkCircle::updateLines(Stage& stage, const Input& input, float dt)
{
    m_phaseTime += dt;
    m_phaseReal += m_step60;
    m_squidHurt = std::max(m_squidHurt - 1.4f * dt, 0.0f);
    m_squidPush *= std::exp(-3.0f * dt);
    m_quake = std::max(m_quake - 1.1f * dt, 0.0f);
    const glm::vec2 brush = seaPoint(stage, input.aim);
    const bool canDraw = m_squidFlies < 0.0f && !m_over;
    if ((input.pressed || input.held) && !m_spent && !m_drawing && m_ink > 0.1f && canDraw) {
        m_spent = true;
        m_drawing = true;
        m_stroke.clear();
        const bool calm = std::none_of(m_balls.begin(), m_balls.end(), [](const Ball& b) { return !b.returned; });
        m_routing = m_boat.sails() && glm::distance(brush, m_boat.p - glm::vec2(0.0f, 0.8f)) < (calm ? 5.0f : 3.2f);
    }
    if (m_drawing) {
        slow(stage, freeze(m_routing ? 0.16f : stage.pick(0.12f, 0.2f, 0.29f, 0.37f)), 0.05f);
        stage.fx.page(0.45f);
        bool stop = !drawTo(brush, m_routing ? kInkLength : 40.0f);
        if (m_routing) {
            for (size_t i = 0; i < m_stroke.size() && !stop; ++i) { // no ink holds on a rock
                for (const glm::vec3& reef : m_reefs) {
                    if (glm::distance(glm::vec2(reef), m_stroke[i]) > kReefRadius * reef.z + 1.5f || glm::distance(m_stroke[i], m_boat.p) < 2.6f) // it may lie close to one
                        continue;
                    const glm::vec2 end = m_stroke[i];
                    m_stroke.resize(i);
                    while (!m_stroke.empty() && glm::distance(m_stroke.back(), end) < 3.4f) // room for the bow
                        m_stroke.pop_back();
                    say("Not through the rocks! [DRAG] on from the boat", 3.0f);
                    stop = true;
                    break;
                }
            }
        } else if (lengthOf(m_stroke) > 15.0f) {
            stop = true;
        }
        if (stop || !input.held || input.released) {
            m_drawing = false;
            if (m_routing) {
                if (m_stroke.size() > 2 && m_boat.sails())
                    m_boat.route = m_stroke;
            } else if (lengthOf(m_stroke) > 1.8f) {
                m_walls.push_back({m_stroke, 0.0f, false});
                stage.fx.sound(Sound::Splash, 0.35f);
                for (size_t i = 0; i < m_stroke.size(); i += 3)
                    stage.fx.splash(stage.at(onSea(m_stroke[i])), 0.5f);
            }
            m_stroke.clear();
            m_routing = false;
        }
    }
    for (Wall& wall : m_walls) {
        wall.age += dt;
        wall.gone |= wall.age > 5.5f;
    }
    m_walls.erase(std::remove_if(m_walls.begin(), m_walls.end(), [](const Wall& w) { return w.gone; }), m_walls.end());
    if (m_walls.size() > stage.pick<size_t>(2, 3, 3)) // one for each shot
        m_walls.erase(m_walls.begin());

    updateBalls(stage, dt);
    updateBoat(stage, dt);

    // The squid comes up, aims, and goes somewhere else.
    const bool squidWanted = m_phase == 0 || m_phase == 2 || m_phase == 3;
    if (glm::distance(m_squid, m_squidNext) > 0.1f && m_squidUp < 0.05f)
        placeSquid(stage, m_squidNext);
    const bool moves = !squidWanted || glm::distance(m_squid, m_squidNext) > 0.1f;
    m_squidUp = glm::clamp(m_squidUp + (moves ? -2.6f : 2.2f) * dt, 0.0f, 1.0f);
    if (m_balls.empty())
        m_squidPuff = std::max(m_squidPuff - 3.0f * dt, 0.0f);

    switch (m_phase) {
    case 0: { // walls
        if (!m_balls.empty() || m_phaseTime < 0.9f || m_squidHurt > 0.35f || m_lessonFor > 0.0f)
            break;
        if ((m_hits >= 3 && m_volley >= 3) || m_volley >= 5) {
            addTo(1, 0.33f * static_cast<float>(m_backs) / static_cast<float>(std::max(m_shots, 1)));
            goLines(1);
            launchBoat(stage, false);
            teach("BRING THE BOAT HOME!", "[DRAG] from the boat to the green ring, around the rocks", hud::kTeal);
            break;
        }
        const std::array<glm::vec2, 5> places{{{18.0f, 9.0f + 5.0f * m_mirror}, {9.0f, 9.0f - 7.5f * m_mirror}, {18.5f, 9.0f}, {5.0f, 9.0f + 6.5f * m_mirror}, {18.0f, 9.0f - 5.0f * m_mirror}}};
        const glm::vec2 place = places[static_cast<size_t>(m_volley)];
        if (glm::distance(place, m_squid) > 0.5f) {
            m_squidNext = place;
            m_phaseTime = 0.0f;
            break;
        }
        const bool two = m_volley == 2 || m_volley == 4 || (m_volley > 2 && stage.difficulty != Difficulty::Easy);
        const bool three = m_volley > stage.pick(9, 3, 2, 1);
        const float volley = static_cast<float>(m_volley);
        const float speed = stage.pick(6.0f, 14.0f + volley, 16.0f + volley, 23.0f + volley), wait = m_volley == 0 || m_volley == 2 ? kLesson : 0.6f, gap = stage.pick(2.6f, 1.0f, 0.95f, 0.6f);
        if (m_volley == 0)
            teach("DRAW A WALL!", "[DRAG] a line in front of the squid: its ink bounces back", hud::kTeal);
        else if (m_volley == 2)
            teach("NOW IT SHOOTS TWICE!", "[DRAG] a new wall for each shot", hud::kPink);
        fire(stage, kHarbour + glm::vec2(1.0f, 0.0f), false, wait, speed);
        if (two)
            fire(stage, kHarbour + glm::vec2(1.0f, 0.0f), false, wait + gap, speed);
        if (three) {
            fire(stage, kHarbour + glm::vec2(1.0f, 0.0f), false, wait + 2.0f * gap, speed);
            say("Three of them! [DRAG] a wall for each", 2.5f);
        }
        m_shots += static_cast<int>(m_balls.size());
        ++m_volley;
        m_phaseTime = 0.0f;
        break;
    }
    case 1: // the route
        if ((m_boat.home && m_boat.homeFor > 1.3f) || !m_boat.there || (m_boat.sails() && (m_phaseTime > 18.0f || m_phaseReal > 30.0f))) {
            addTo(1, m_boat.home ? std::max(0.24f - 0.12f * static_cast<float>(m_crashes), 0.0f) : 0.0f);
            m_crashes = 0;
            m_volley = 0;
            m_squidNext = {19.0f, 9.0f - 6.5f * m_mirror};
            placeSquid(stage, m_squidNext);
            goLines(2);
            launchBoat(stage, true);
            m_nextShot = 0.0f;
            teach("PROTECT THE BOAT!", "[DRAG] its way first, then a wall if the squid shoots", hud::kPink);
        }
        break;
    case 2: { // both
        if (m_boat.sails() && m_volley < stage.pick(1, 3, 4, 6) && m_lessonFor <= 0.0f && m_phaseTime > m_nextShot && m_balls.empty() && m_squidUp > 0.9f && (m_boat.p.x < 13.5f || m_phaseTime > 6.0f) && !m_drawing) {
            const float speed = stage.pick(4.8f, 10.0f, 12.0f, 14.5f), breath = stage.pick(1.5f, 0.7f, 0.55f, 0.45f); // it is close: slower, and it can be seen coming
            const float seconds = std::max(glm::distance(m_boat.p, m_squid) - 3.4f, 0.0f) / speed + breath;
            fire(stage, m_boat.p + seconds * m_boat.v, false, breath, speed);
            m_nextShot = m_phaseTime + stage.pick(4.0f, 2.2f, 1.4f, 1.1f);
            ++m_volley;
        }
        if (((m_boat.home && m_boat.homeFor > 1.1f) || !m_boat.there || (m_boat.sails() && (m_phaseTime > 18.0f || m_phaseReal > 30.0f))) && m_balls.empty() && m_lessonFor <= 0.0f) {
            addTo(1, m_boat.home ? std::max(0.12f - 0.05f * static_cast<float>(m_crashes + m_boatHits), 0.0f) : 0.0f);
            m_boat.there = m_boat.home;
            m_squidNext = {15.5f, 9.0f - 3.0f * m_mirror};
            goLines(3);
            teach("ONE HUGE SHOT!", "[DRAG] a long wall right in front of it", hud::kRed);
        }
        break;
    }
    case 3: // the big one
        if (m_phaseTime > 1.0f)
            m_reefs.clear(); // they have sunk
        if (m_volley < 10 && m_phaseTime > 0.9f && m_squidUp > 0.9f) {
            m_volley = 10;
            fire(stage, kHarbour + glm::vec2(1.0f, 0.0f), true, 2.4f, stage.pick(6.0f, 9.0f, 13.0f, 16.0f));
            stage.fx.sound(Sound::BossRoar, 0.6f);
        }
        for (const Ball& ball : m_balls) {
            if (ball.big && ball.wait <= 0.0f && !ball.returned && ball.age > 0.4f && ball.p.x > -8.0f)
                slow(stage, stage.pick(0.42f, 0.48f, 0.6f, 0.66f), 0.05f);
        }
        if (m_volley == 10 && m_balls.empty()) {
            m_volley = 11;
            m_phaseTime = 0.0f;
        }
        if (m_volley == 11 && m_lessonFor <= 0.0f && m_phaseTime > (m_squidFlies > 0.0f ? 3.0f : 1.3f))
            m_over = true;
        break;
    default:
        break;
    }
    if (m_squidFlies > 0.0f) { // up into the sky, with fireworks all the way
        const float before = m_squidFlies;
        m_squidFlies += dt;
        const auto along = [&](float t) { return onSea(m_squid + glm::vec2(-3.6f, -4.5f) * t, 3.0f + 17.0f * t - 2.5f * t * t); };
        if (m_squidFlies < 1.7f)
            stage.fx.trail(stage.at(along(m_squidFlies)), 1.7f);
        const int beat = static_cast<int>(m_squidFlies / 0.16f);
        if (beat != static_cast<int>(before / 0.16f)) {
            const glm::vec3 p = stage.at(along(std::min(m_squidFlies, 1.7f)) + glm::vec3(stage.rng.range(-3.0f, 3.0f), stage.rng.range(-2.0f, 2.0f), stage.rng.range(-3.0f, 3.0f)));
            if (m_squidFlies < 1.7f)
                stage.fx.explosion(p, 1.6f);
            else
                stage.fx.firework(p + glm::vec3(stage.rng.range(-9.0f, 9.0f), stage.rng.range(-7.0f, 3.0f), 0.0f), beat % 2 ? glm::vec3(1.0f, 0.2f, 0.5f) : glm::vec3(1.0f, 0.75f, 0.1f));
        }
        if (before < 1.7f && m_squidFlies >= 1.7f) {
            const glm::vec3 p = stage.at(along(1.7f));
            stage.fx.explosion(p, 6.0f);
            stage.fx.shatter(p, 3.0f, 90, {1.0f, 0.12f, 0.4f}, 1.6f);
            stage.fx.impact(0.1f);
            stage.fx.shake(0.8f);
            stage.fx.word("KA-BOOM!", p, hud::kPink, 1.5f);
            stage.fx.sound(Sound::Explosion);
        }
    }
}

// ---- Round three: signs in the sky ----

// 12 it lashes out; else 0 it rises, 1 bolt, 2 it strikes, 3 bombs, 4 star, 5 it flies, 6 the great bomb, 7 spiral, 8 the whirl, 9 the seal, 10 the picture
void InkCircle::goSky(Stage& stage, int step)
{
    m_step = step;
    m_stepTime = m_stepReal = 0.0f;
    m_struck = false;
    m_grace = std::max(m_lessonFor, 0.0f);
    if (step != 11)
        m_lineFor = 0.0f;
    m_next = 0;
    m_drawing = false;
    m_stroke.clear();
    m_nodes.clear();
    m_bombs.clear();
    const float flip = stage.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    const auto bomb = [&](const glm::vec2& offset, int cuts, float late) {
        Bomb b;
        b.from = beastAt() + glm::vec3(0.5f * offset.x, -1.6f, 6.2f); // out of its mouth
        const glm::vec3 way = glm::normalize(kLookSky - kEyeSky);
        const float near = cuts > 1 ? 7.0f : 5.5f; // it bursts on the glass
        b.to = kEyeSky + near * way + near / 8.0f * (offset.x * glm::vec3(1.0f, 0.0f, 0.0f) + offset.y * skyUp());
        b.p = b.from;
        b.t = -late;
        b.cuts = cuts;
        m_bombs.push_back(b);
    };
    switch (step) {
    case 1:
        m_nodes = {{3.0f * flip, 7.4f}, {-4.2f * flip, 2.0f}, {3.6f * flip, 1.4f}, {-3.0f * flip, -4.4f}};
        teach("DRAW THE LIGHTNING!", "Hold [DRAG] and go from 1 to 2, 3, 4");
        break;
    case 3:
        bomb({-3.3f * flip, 1.5f}, 1, 0.0f);
        bomb({0.1f, -1.2f}, 1, 0.1f);
        bomb({3.3f * flip, 1.2f}, 1, 0.2f);
        teach("BOMBS! CUT THEM!", "Hold [DRAG] and swipe through the gold rings", hud::kRed);
        break;
    case 4:
        for (int i = 0; i < 6; ++i)
            m_nodes.push_back(6.9f * onRing(0.25f * kTau + flip * 0.4f * kTau * static_cast<float>(i)) + glm::vec2(0.0f, 0.4f));
        teach("DRAW THE STAR!", "Hold [DRAG] and follow the numbers", hud::kOrange);
        break;
    case 6:
        bomb({0.0f, 0.2f}, stage.pick(3, 3, 4), 0.0f);
        m_bombs.front().spot = glm::vec3(-1.3f * flip, 0.7f, 1.0f);
        teach("THE BIG BOMB!", "Hold [DRAG] and cut one gold ring after another", hud::kRed);
        break;
    case 7:
        m_spark = 0.0f;
        teach("FOLLOW THE SPARK!", "Hold [DRAG] on the star and stay on it", hud::kTeal);
        break;
    case 9:
        for (int i = 0; i < 12; ++i)
            m_nodes.push_back(kSealRadius * onRing(0.25f * kTau - kTau * static_cast<float>(i) / 12.0f) + kSealMiddle);
        teach("CLOSE THE RING!", "Hold [DRAG] and touch all the stars around the beast");
        break;
    default:
        break;
    }
    m_lit.assign(m_nodes.size(), false);
}

glm::vec3 InkCircle::beastAt() const
{
    const float rise = m_step == 0 ? ease(m_stepTime / 1.3f) : 1.0f;
    const float shiver = 0.5f * m_flinch;
    return {1.2f * std::sin(0.7f * m_clock) + shiver * std::sin(47.0f * m_clock), 8.0f + 0.5f * std::sin(1.3f * m_clock) - 15.0f * (1.0f - rise) + shiver * std::sin(39.0f * m_clock), 0.8f - 1.4f * m_flinch};
}

// Its arm comes down on the player.
void InkCircle::lash(Stage& stage)
{
    m_struck = true;
    const glm::vec3 at = stage.at(kWhack);
    hurt(stage, at, Rule::Signs);
    stage.fx.word("WHACK!", at, hud::kRed, 1.2f);
    stage.fx.impact(0.08f);
    stage.fx.shake(0.9f);
    stage.fx.shatter(at, 1.2f, 40, {0.12f, 0.04f, 0.25f});
    stage.fx.soundAt(Sound::MonsterHurt, at);
}

void InkCircle::updateTrace(Stage& stage, const Input& input, bool drawing)
{
    const int sign = m_step == 1 ? 0 : m_step == 4 ? 1 : m_step == 7 ? 2 : 3;
    const float allowed = timeAllowed();
    slow(stage, drawing && m_next > 0 ? 0.35f : 0.6f, 0.05f);
    m_fury = glm::clamp(m_stepReal / allowed, 0.0f, 1.0f);
    stage.fx.dark(0.34f * ease(m_stepReal / 0.4f));
    bool done = false;
    const auto lit = [&](const glm::vec2& p, float power) {
        const glm::vec3 at = stage.at(onSky(p));
        stage.fx.sparks(at, stage.along({0.0f, 0.3f, 1.0f}), 9);
        stage.fx.soundAt(Sound::Pickup, at, power);
        stage.fx.score(20, at);
        m_touched = 1.0f;
    };
    for (int part = 1; part <= 6 && drawing && !done; ++part) { // a quick hand covers much in one step
        const Ray aim{input.aim.origin, glm::normalize(glm::mix(m_before.direction, input.aim.direction, static_cast<float>(part) / 6.0f))};
        if (m_step == 7) {
            if (missOf(stage, aim, onSky(spiralAt(m_spark))) > stage.pick(100.0f, 78.0f, 66.0f, 57.0f))
                continue;
            m_next = 1;
            const float before = m_spark;
            m_spark = std::min(m_spark + m_step60 / 6.0f / stage.pick(4.2f, 3.4f, 2.8f, 2.45f), 1.0f);
            if (static_cast<int>(before * 14.0f) != static_cast<int>(m_spark * 14.0f))
                lit(spiralAt(m_spark), 0.4f);
            done = m_spark >= 1.0f;
        } else if (m_step == 9) { // begin anywhere, either way round
            for (size_t i = 0; i < m_nodes.size(); ++i) {
                if (m_lit[i] || missOf(stage, aim, onSky(m_nodes[i])) > stage.pick(66.0f, 53.0f, 49.0f, 46.0f))
                    continue;
                m_lit[i] = true;
                ++m_next;
                lit(m_nodes[i], 0.5f);
                stage.fx.shake(0.12f);
            }
            done = m_next == static_cast<int>(m_nodes.size());
        } else if (missOf(stage, aim, onSky(m_nodes[static_cast<size_t>(m_next)])) < stage.pick(1.5f, 1.15f, 1.07f, 1.0f) * kTouch) {
            lit(m_nodes[static_cast<size_t>(m_next)], 0.6f);
            ++m_next;
            done = m_next == static_cast<int>(m_nodes.size());
        }
    }
    if (done) {
        m_done[static_cast<size_t>(sign)] = 1;
        addTo(2, 0.19f * glm::clamp(1.3f - std::max(m_stepReal - 1.5f, 0.0f) / allowed, 0.35f, 1.0f));
        stage.fx.score(sign == 3 ? 500 : 250, stage.at(kSheetSky));
        stage.fx.flash(sign == 1 ? glm::vec3(1.0f, 0.8f, 0.3f) : glm::vec3(0.7f, 0.95f, 1.0f), 0.2f);
        stage.fx.sound(Sound::PowerUp);
        goSky(stage, m_step + 1);
    } else if (m_stepReal > allowed) {
        m_done[static_cast<size_t>(sign)] = 2;
        m_after = m_step == 9 ? 11 : m_step + 2; // what was not drawn cannot strike
        goSky(stage, 12);
    }
}

void InkCircle::updateBombs(Stage& stage, const Input& input, bool drawing, float dt)
{
    const bool great = m_step == 6;
    float nearest = 0.0f;
    int left = 0;
    for (Bomb& b : m_bombs) {
        if (b.gone)
            continue;
        ++left;
        b.t += dt / (great ? 1.6f : 1.35f) * stage.pick(0.5f, 1.0f, 1.14f, 1.3f);
        if (m_lessonFor > 0.4f) // so far that one sees them, no farther
            b.t = std::min(b.t, 0.15f);
        const float t = glm::clamp(b.t, 0.0f, 1.0f);
        nearest = std::max(nearest, t);
        b.p = glm::mix(b.from, b.to, t) + glm::vec3(0.0f, 4.0f * std::sin(0.5f * kTau * t) * (1.0f - t), 0.0f);
        const glm::vec3 weak = b.p + b.spot;
        for (int part = 1; part <= 6 && drawing && t > 0.14f && !b.gone; ++part) {
            const Ray aim{input.aim.origin, glm::normalize(glm::mix(m_before.direction, input.aim.direction, static_cast<float>(part) / 6.0f))};
            if (missOf(stage, aim, weak) > stage.pick(74.0f, 55.0f, 52.0f, 49.0f))
                continue;
            --b.cuts;
            const glm::vec3 at = stage.at(b.p);
            stage.fx.sparks(at, stage.along({0.0f, 1.0f, 0.5f}), 20);
            stage.fx.score(great ? 80 : 100, at);
            if (b.cuts > 0) {
                const float a = stage.rng.range(0.0f, kTau);
                const glm::vec3 old = b.spot;
                b.spot = glm::vec3(1.5f * std::cos(a), 1.3f * std::sin(a), 0.9f);
                if (glm::distance(b.spot, old) < 1.7f) // it must be a way
                    b.spot = glm::vec3(-old.x, -old.y, old.z);
                stage.fx.soundAt(Sound::WeakHit, at);
                stage.fx.hitStop(0.04f);
                stage.fx.shatter(stage.at(weak), 0.6f, 14, {1.0f, 0.35f, 0.05f}, 0.6f);
                break;
            }
            b.gone = true;
            --left;
            stage.fx.explosion(at, great ? 2.3f : 1.3f);
            stage.fx.shatter(at, great ? 2.4f : 1.2f, great ? 90 : 30, {0.35f, 0.08f, 0.75f}, 0.8f);
            stage.fx.soundAt(Sound::Explosion, at, great ? 1.0f : 0.6f);
            stage.fx.hitStop(great ? 0.12f : 0.05f);
            stage.fx.shake(great ? 0.8f : 0.3f);
            if (great)
                stage.fx.impact(0.1f);
            if (std::all_of(m_bombs.begin(), m_bombs.end(), [](const Bomb& other) { return other.gone; })) {
                stage.fx.word(great ? "SLICED!" : "TRIPLE SLASH!", at, hud::kOrange, great ? 1.2f : 0.9f);
                addTo(2, 0.12f);
            }
        }
    }
    if (left > 0) {
        if (m_lessonFor <= 0.0f && m_lineFor < 0.4f) // stays as long as they fly
            say("Hold [DRAG] and swipe through the gold rings", 1.0f);
        if (nearest > 0.2f)
            slow(stage, great ? stage.pick(0.2f, 0.47f, 0.53f, 0.6f) : stage.pick(0.22f, 0.7f, 0.72f, 0.85f), 0.05f);
        if (nearest >= 1.0f) {
            for (Bomb& b : m_bombs) {
                if (b.gone)
                    continue;
                b.gone = true;
                stage.fx.shatter(stage.at(b.p), 1.5f, 40, {0.12f, 0.03f, 0.25f});
            }
            m_blot = 1.0f;
            hurt(stage, stage.at(kSheetSky), great ? Rule::BigBomb : Rule::Bombs);
            stage.fx.word("SPLAT!", stage.at(kSheetSky), hud::kRed, 1.3f);
        }
        m_stepTime = 0.0f;
    } else if (m_stepTime > (great ? 0.95f : 0.6f) && m_lessonFor <= 0.0f) {
        goSky(stage, m_step + 1);
    }
}

void InkCircle::updateStrike(Stage& stage, float dt)
{
    const glm::vec3 beast = stage.at(beastAt());
    const float t = m_stepTime;
    stage.fx.dark(m_step == 2 ? (t < 0.45f ? 0.34f + 0.9f * t : 0.0f) : 0.34f * (1.0f - ease(t / 0.4f))); // it gets darker, and then the lightning is all the brighter
    const auto at = [&](float moment) { return t >= moment && t - dt < moment; };
    if (m_step == 2) { // the sign flares up, then the sky answers
        if (at(0.45f)) {
            m_struck = true;
            m_flinch = 1.0f;
            m_arms = 4;
            stage.fx.impact(0.12f);
            stage.fx.hitStop(0.1f);
            stage.fx.flash({1.0f, 1.0f, 0.75f}, 0.25f);
            stage.fx.shake(0.9f);
            stage.fx.sound(Sound::Thunder);
            stage.fx.word("KRAKK!", beast - glm::vec3(0.0f, 5.5f, 0.0f), hud::kGold, 1.4f);
            stage.fx.explosion(beast + glm::vec3(0.0f, 4.0f, 0.0f), 3.0f);
            stage.fx.shatter(beast, 4.0f, 70, {0.35f, 0.1f, 0.7f}, 1.3f);
        }
        if (at(0.75f) || at(0.95f)) {
            stage.fx.explosion(beast + stage.along({t < 0.85f ? 5.0f : -5.0f, 0.0f, 3.0f}), 2.0f);
            stage.fx.shake(0.3f);
        }
        if (t > 1.7f)
            goSky(stage, 3);
    } else if (m_step == 5) { // it draws back, then bores into the beast
        if (t < 0.85f)
            stage.fx.trail(stage.at(onSky({0.0f, 0.4f}) + glm::vec3(0.0f, 0.0f, t < 0.5f ? 6.0f * t : 3.0f - 24.0f * (t - 0.5f))), 1.6f);
        if (at(0.85f)) {
            m_struck = true;
            m_flinch = 1.0f;
            m_arms = 3;
            stage.fx.impact(0.12f);
            stage.fx.hitStop(0.11f);
            stage.fx.shake(1.0f);
            stage.fx.explosion(beast + stage.along({0.0f, 0.0f, 4.0f}), 5.0f);
            stage.fx.sound(Sound::Explosion);
            stage.fx.word("STARBURST!", beast + glm::vec3(0.0f, 5.0f, 0.0f), hud::kOrange, 1.2f);
        }
        for (int i = 0; i < 5; ++i) { // its points go off one by one
            if (!at(1.0f + 0.12f * static_cast<float>(i)))
                continue;
            const glm::vec2 p = 8.0f * onRing(0.25f * kTau + 0.2f * kTau * static_cast<float>(i));
            stage.fx.firework(beast + stage.along({p.x, p.y, 3.0f}), i % 2 ? glm::vec3(1.0f, 0.75f, 0.1f) : glm::vec3(1.0f, 0.25f, 0.1f));
            stage.fx.shake(0.2f);
        }
        if (t > 2.0f)
            goSky(stage, 6);
    } else { // the spiral falls onto the sea and turns it
        const float strength = ease((t - 0.35f) / 0.4f) * (1.0f - ease((t - 2.0f) / 0.5f));
        stage.fx.whirlpool(stage.at({0.0f, 0.0f, 1.0f}), 16.0f, strength);
        if (at(0.4f)) {
            m_struck = true;
            m_arms = 2;
            stage.fx.hitStop(0.08f);
            stage.fx.shake(0.7f);
            stage.fx.sound(Sound::Whirlpool);
            stage.fx.word("WHOOSH!", beast + glm::vec3(0.0f, 4.0f, 0.0f), hud::kTeal, 1.3f);
        }
        if (m_struck) {
            m_flinch = std::max(m_flinch, 0.35f);
            if (static_cast<int>(t * 16.0f) != static_cast<int>((t - dt) * 16.0f)) {
                const float a = 7.0f * t;
                stage.fx.splash(stage.at(onSea(11.0f * onRing(a))), 1.7f);
                stage.fx.puff(stage.at(onSea(8.0f * onRing(a + 2.0f), 3.0f)), stage.along({-9.0f * std::sin(a), 5.0f, 9.0f * std::cos(a)}), 1.4f);
            }
        }
        if (t > 2.4f)
            goSky(stage, 9);
    }
}

void InkCircle::updateSky(Stage& stage, const Input& input, float dt)
{
    m_stepTime += dt;
    m_stepReal += m_step60;
    m_flinch = std::max(m_flinch - 1.3f * dt, 0.0f);
    // The arm draws back, comes down fast, stays for an instant and sinks.
    m_slam = m_step != 12 ? std::max(m_slam - 1.6f * dt, 0.0f) : m_stepTime < kLash - 0.16f ? -0.35f * ease(m_stepTime / 0.4f) : m_stepTime < kLash ? glm::mix(-0.35f, 1.0f, (m_stepTime - kLash + 0.16f) / 0.16f) : 1.0f - ease((m_stepTime - kLash - 0.15f) / 0.6f);
    m_armsShown = std::max(m_armsShown - 5.0f * dt, static_cast<float>(m_arms));
    m_blot = std::max(m_blot - 0.55f * m_step60, 0.0f);
    m_touched = std::max(m_touched - 5.0f * m_step60, 0.0f);
    const bool tracing = m_step == 1 || m_step == 4 || m_step == 7 || m_step == 9;
    const bool slashing = m_step == 3 || m_step == 6;
    m_drawing = input.held && (tracing || slashing);
    if (m_drawing) { // the wet end of the brush, which dries behind it
        m_stroke.push_back(skyPoint(stage, input.aim));
        if (m_stroke.size() > 16)
            m_stroke.erase(m_stroke.begin());
    } else if (!m_stroke.empty()) {
        m_stroke.erase(m_stroke.begin());
    }
    if (!tracing && m_step != 12)
        m_fury = std::max(m_fury - 2.0f * dt, 0.0f);
    if (tracing) {
        updateTrace(stage, input, m_drawing);
        return;
    }
    if (slashing) {
        updateBombs(stage, input, m_drawing, dt);
        return;
    }
    const auto at = [&](float moment) { return m_stepTime >= moment && m_stepTime - dt < moment; };
    if (m_step == 0) {
        if (at(0.25f)) {
            for (int i = 0; i < 8; ++i)
                stage.fx.splash(stage.at(onSea(6.0f * onRing(0.125f * kTau * static_cast<float>(i)))), 3.2f);
            stage.fx.shake(0.6f);
            stage.fx.sound(Sound::BossRoar);
        }
        if (m_stepTime > 1.6f)
            goSky(stage, 1);
        return;
    }
    if (m_step == 12) {
        if (m_stepTime >= kLash && !m_struck)
            lash(stage);
        if (m_stepTime > kLash + 0.75f && m_lessonFor <= 0.0f)
            goSky(stage, m_after);
        return;
    }
    if (m_step == 11) { // it got away; what is left of the round is a sad look
        m_over = m_stepTime > 1.4f && m_lessonFor <= 0.0f;
        return;
    }
    if (m_step != 10) {
        updateStrike(stage, dt);
        return;
    }
    // The ring closes, the beast becomes a picture.
    if (m_stepTime <= dt) {
        stage.fx.impact(0.15f);
        stage.fx.hitStop(0.12f);
        stage.fx.shake(0.8f);
        stage.fx.sound(Sound::Thunder, 0.8f);
        slow(stage, 0.45f, 0.7f);
        m_flinch = 1.0f;
    }
    if (m_stepTime < 0.45f)
        stage.fx.page(1.0f);
    if (at(0.8f)) {
        m_framed = true;
        const glm::vec3 p = stage.at({0.0f, 9.0f, 3.0f});
        stage.fx.impact(0.12f);
        stage.fx.hitStop(0.12f);
        stage.fx.shake(1.0f);
        stage.fx.flash({1.0f, 0.95f, 0.8f}, 0.3f);
        stage.fx.word("FRAMED!", stage.at({0.0f, 1.5f, 9.0f}), hud::kGold, 1.5f);
        stage.fx.sound(Sound::Explosion);
        stage.fx.sound(Sound::Win, 0.6f);
        stage.fx.explosion(p, 4.0f);
        stage.fx.shatter(p, 6.0f, 120, {0.4f, 0.12f, 0.8f}, 1.4f);
        for (int i = 0; i < 9; ++i)
            stage.fx.splash(stage.at(onSea(9.0f * onRing(kTau * static_cast<float>(i) / 9.0f))), 3.4f);
        stage.fx.ripple(stage.at(glm::vec3(0.0f)), 10.0f, 3.0f);
        stage.fx.score(1000, p);
        addTo(2, 0.02f);
    }
    for (int i = 0; i < 7; ++i) {
        if (!at(1.15f + 0.24f * static_cast<float>(i)))
            continue;
        const float side = i % 2 ? 1.0f : -1.0f;
        constexpr std::array<glm::vec3, 3> kColors{{{1.0f, 0.25f, 0.1f}, {0.1f, 0.85f, 0.75f}, {1.0f, 0.7f, 0.08f}}};
        stage.fx.firework(stage.at({side * stage.rng.range(9.0f, 16.0f), stage.rng.range(9.0f, 18.0f), -6.0f}), kColors[static_cast<size_t>(i % 3)]);
    }
    m_over = m_stepTime > 3.3f;
}

// ---- What is seen ----

void InkCircle::addBuilding(World& world, const Stage& stage, float restored) const
{
    const float t = stage.time;
    const float ruin = 1.0f - restored;
    // While somebody draws it stands small at the back of the sheet. Restored, it takes the whole place.
    const float since = ease((t - m_changed) / 1.1f);
    const float grown = restored * (m_playing ? 1.0f - since : m_changed > 0.0f ? since : 1.0f);
    const glm::mat4 base = stage.pad * glm::scale(place({0.0f, 0.12f * std::sin(0.8f * t), glm::mix(-14.6f, -4.5f, grown)}, {1.2f * ruin, 0.0f, 3.0f * ruin}), glm::vec3(1.0f + 0.6f * grown));
    const auto add = [&](const Model& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) { world.props.push_back(meshProp(mesh, m, tint, emissive)); };
    add(deckMesh(), base);
    add(potMesh(), base * place({0.0f, 1.6f, 0.0f}));
    // The quill leans over in its pot as long as nobody writes with it.
    const float write = 1.4f * t;
    add(quillMesh(), base * place({0.0f, 9.0f, 0.0f}, {glm::mix(6.0f * std::sin(write), -10.0f, ruin), 20.0f * std::sin(0.5f * write) * restored, glm::mix(-6.0f + 7.0f * std::cos(write), -38.0f, ruin)}));
    const float turn = 24.0f * t * restored;
    const glm::mat4 roof = base * place({0.0f, 9.6f - 0.5f * ruin, 0.0f}, {-5.0f * ruin, 0.0f, 9.0f * ruin});
    if (grown > 0.05f) {
        const float up = glm::clamp(1.6f * grown - 0.3f, 0.02f, 1.0f);
        const glm::mat4 jets = glm::scale(base, glm::vec3(0.55f + 0.45f * up, up * (1.0f + 0.03f * std::sin(5.0f * t)), 0.55f + 0.45f * up));
        add(fountainMesh(), jets);
        for (int i = 0; i < kJets; ++i) { // drops that ride on it
            const float along = std::fmod(0.55f * t + 0.37f * static_cast<float>(i), 1.0f);
            add(ballMesh(), glm::scale(jets * place(jetAt(i, along)), glm::vec3(0.65f + 0.4f * along)), glm::vec4(glm::mix(jetColor(i), glm::vec3(1.0f), 0.35f), 1.0f));
        }
    }
    add(canopyMesh(), roof * place(glm::vec3(0.0f), {0.0f, turn, 0.0f}));
    for (int i = 0; i < 6; ++i) {
        if (restored < 0.3f && (i == 1 || i == 4))
            continue; // fallen into the sea long ago
        const float swing = restored * (9.0f + 2.0f * std::sin(2.0f * t + static_cast<float>(i)));
        const float hang = i == 3 ? 24.0f * ruin : -7.0f * ruin * std::sin(static_cast<float>(i));
        const glm::mat4 m = roof * place(glm::vec3(0.0f), {0.0f, turn + 60.0f * static_cast<float>(i), 0.0f}) * place({0.0f, 0.5f, 7.9f}, {-swing, 0.0f, hang});
        add(gondolaMesh(i), glm::scale(m, glm::vec3(0.86f)));
    }
    for (int i = 0; i < 2; ++i) {
        const float side = i ? 1.0f : -1.0f;
        const glm::mat4 easel = stage.pad * place({glm::mix(16.5f, 17.0f, grown) * side, -0.1f + 0.15f * std::sin(0.9f * t + side), glm::mix(-9.5f, 9.0f, grown)}, {0.0f, -24.0f * side, (i ? -13.0f : 7.0f) * ruin});
        add(easelMesh(), easel);
        if (restored > 0.01f || (m_playing && m_round > i)) // every round that is won paints one
            add(paintingMesh(i), easel);
    }
    for (int i = 0; i < 4; ++i) { // running lights on the roof and on the deck
        const bool on = restored > 0.5f && std::fmod(2.2f * t + 0.5f * static_cast<float>(i % 2), 1.0f) < 0.5f;
        const glm::vec4 tint = on ? glm::vec4(2.2f, 1.6f, 0.5f, 1.0f) : glm::vec4(glm::mix(glm::vec3(0.25f, 0.22f, 0.26f), glm::vec3(0.75f, 0.45f, 0.1f), restored), 1.0f);
        const glm::mat4 ring = (i < 2 ? roof * place({0.0f, 1.0f, 0.0f}, {0.0f, turn + 15.0f * static_cast<float>(i), 0.0f}) : base * place({0.0f, 1.75f, 0.0f}, {0.0f, 15.0f * static_cast<float>(i), 0.0f}));
        add(bulbMesh(), glm::scale(ring, i < 2 ? glm::vec3(9.05f) : glm::vec3(9.75f, 8.0f, 9.75f)), tint, restored > 0.3f);
    }
}

// Ink that lies on the sea, as thick as a rope.
void InkCircle::rope(World& world, const Stage& stage, const std::vector<glm::vec2>& line, float radius, const glm::vec3& color, bool closed)
{
    std::vector<glm::vec3> points;
    const auto put = [&](const glm::vec2& p) {
        glm::vec3 w = stage.at(onSea(p));
        w.y = stage.waterHeight(glm::vec2(w.x, w.z)) + 0.35f;
        if (points.empty() || glm::distance(points.back(), w) > 0.5f)
            points.push_back(w);
    };
    for (const glm::vec2& p : line)
        put(p);
    if (closed && !line.empty())
        put(line.front());
    if (points.size() < 3)
        return;
    std::vector<float> radii(points.size());
    for (size_t i = 0; i < points.size(); ++i)
        radii[i] = radius * (closed ? 1.0f : 0.35f + 0.65f * std::min(1.0f, 0.4f * static_cast<float>(std::min(i, points.size() - 1 - i)))) * (1.0f + 0.16f * std::sin(2.3f * static_cast<float>(i)));
    world.dynamicMeshes.push_back(tube(points, radii, 6, color));
}

void InkCircle::addActors(World& world, const Stage& stage) const
{
    if (m_round == 0)
        addHunt(world, stage);
    else if (m_round == 1)
        addLines(world, stage);
    else
        addSky(world, stage);
}

void InkCircle::addHunt(World& world, const Stage& stage) const
{
    for (const Beast& b : m_beasts) {
        if (b.state == Beast::State::Gone || b.under > 0.97f)
            continue;
        const float angry = b.state == Beast::State::Charge ? 1.0f : 0.0f;
        const Model& mesh = b.kind == Beast::Kind::Keg ? kegMesh() : beastMesh(b.kind == Beast::Kind::King ? 1 : 0);
        Prop prop = meshProp(mesh, poseOf(stage, b), glm::vec4(glm::mix(glm::vec3(1.0f), glm::vec3(1.5f, 0.4f, 0.35f), 0.7f * angry), 1.0f));
        prop.creature = b.kind != Beast::Kind::Keg;
        world.props.push_back(prop);
    }
    if (m_pool.last && m_pool.burst) { // the sea spits them out, over the edge of the page
        const float t = m_ending;
        int i = 0;
        for (const Beast& b : m_beasts) {
            if (b.kind == Beast::Kind::Keg)
                continue;
            const bool king = b.kind == Beast::Kind::King;
            const glm::vec2 out = king ? glm::vec2(-0.12f * m_pool.center.x, m_pool.center.y < 9.5f ? 0.0f : 3.0f) : 15.0f * onRing(0.5f * kTau * (static_cast<float>(i % 4) + 0.2f) / 3.4f); // not into the deck
            const glm::vec3 p = onSea(m_pool.center + (t + (king ? 0.0f : 0.7f)) * out, (king ? 1.0f : 6.0f) + (king ? 23.0f : 25.0f) * t - (king ? 11.0f : 14.0f) * t * t);
            ++i;
            if (p.y < -5.0f)
                continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), stage.at(p)) * glm::mat4(glm::mat3(stage.pad));
            m = glm::rotate(m, (king ? 5.0f : 8.0f) * t, glm::normalize(glm::vec3(1.0f, 0.35f * static_cast<float>(i % 3 - 1), 0.5f)));
            Prop prop = meshProp(beastMesh(king ? 1 : 0), glm::scale(m, glm::vec3(0.4f * b.size)) * place({0.0f, -4.0f, 0.0f}));
            prop.creature = true;
            world.props.push_back(prop);
        }
    }
    for (const Swimmer& s : m_swimmers) {
        if (s.hit > 1.3f)
            continue;
        const glm::mat4 m = poseOf(stage, s);
        world.props.push_back(meshProp(swimmerMesh(), m));
        world.props.push_back(meshProp(armsMesh(), m * place({0.0f, 0.75f, 0.0f}, {0.0f, 0.0f, 16.0f * std::sin(7.0f * m_clock)})));
    }
    if (m_drawing)
        rope(world, stage, m_stroke, 0.34f, kInkBlack, false);
    if (m_pool.t >= 0.0f && m_pool.t < 0.8f * m_pool.turns()) { // the loop is drawn into the hole, with those who are in it
        std::vector<glm::vec2> loop = m_pool.loop;
        const float a = m_pool.turned(), shrink = m_pool.inward(), t = m_pool.t / (0.8f * m_pool.turns());
        for (glm::vec2& p : loop) {
            const glm::vec2 way = shrink * (p - m_pool.center);
            p = m_pool.center + glm::vec2(way.x * std::cos(a) - way.y * std::sin(a), way.x * std::sin(a) + way.y * std::cos(a));
        }
        rope(world, stage, loop, 0.42f * (1.0f - 0.7f * t * t), glm::mix(kInkBlack, kTealPaint, 0.6f), true);
    }
}

void InkCircle::addLines(World& world, const Stage& stage) const
{
    const glm::mat4 turn = glm::mat4(glm::mat3(stage.pad));
    world.props.push_back(meshProp(harbourMesh(), stage.pad * place(onSea(kHarbour, -0.5f * m_quake), glm::vec3(3.0f * std::sin(23.0f * m_clock), 0.0f, 7.0f * std::cos(19.0f * m_clock)) * m_quake * m_quake)));
    for (size_t i = 0; i < m_reefs.size(); ++i) {
        const float up = m_boat.there ? ease(m_phaseTime + (m_crashes > 0 ? 1.0f : 0.0f)) : 1.0f - ease(m_phaseTime);
        const float shown = m_phase == 3 ? 1.0f - ease(m_phaseTime) : up;
        if (shown > 0.02f)
            world.props.push_back(meshProp(reefMesh(static_cast<int>(i)), stage.pad * standing(onSea(glm::vec2(m_reefs[i]), -4.0f * (1.0f - shown)), 1.3f * static_cast<float>(i), m_reefs[i].z)));
    }
    const auto addBoat = [&](const Boat& boat) {
        const float down = std::max(boat.sink, 0.0f), t = m_clock + 2.0f * boat.side;
        const glm::vec3 at = wet(stage, boat.p, 0.35f + 1.6f * std::sin(std::min(5.0f * down, 0.5f * kTau)) - 6.0f * down * down);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), at) * turn * glm::rotate(glm::mat4(1.0f), boat.yaw + 6.28f * ease(1.0f - boat.bumped), glm::vec3(0.0f, 1.0f, 0.0f));
        m = m * place(glm::vec3(0.0f), {5.0f * std::sin(2.2f * t) - 45.0f * ease(down), 0.0f, 7.0f * std::sin(1.7f * t) + 65.0f * ease(down)});
        world.props.push_back(meshProp(paperBoatMesh(), glm::scale(m, glm::vec3(kBoatSize))));
    };
    for (const Boat& boat : m_moored)
        addBoat(boat);
    if (m_boat.there) {
        addBoat(m_boat);
        rope(world, stage, m_boat.route, 0.22f, srgb(0x1FB5AC), false);
        if (m_phase == 1 || m_phase == 2) {
            for (const Flask& f : m_flasks) {
                if (!f.taken)
                    world.props.push_back(meshProp(flaskMesh(), stage.pad * standing(onSea(f.p, 1.7f + 0.3f * std::sin(3.0f * m_clock + f.p.x)), 2.0f * m_clock, 0.95f), glm::vec4(1.0f, 0.6f, 0.05f, 1.0f)));
            }
        }
    }
    for (const Wall& wall : m_walls)
        rope(world, stage, wall.points, 0.62f * (1.0f - ease((wall.age - 4.8f) / 0.7f)) + 0.05f, kInkBlack, false);
    if (m_drawing)
        rope(world, stage, m_stroke, m_routing ? 0.25f : 0.5f, m_routing ? kTealPaint : kInkBlack, false);

    if (m_squidUp > 0.02f) {
        const glm::vec2 way = unit((m_boat.sails() && m_phase == 2 ? m_boat.p : kHarbour) - m_squid);
        const float yaw = std::atan2(way.x, way.y);
        glm::vec3 at = onSea(m_squid + m_squidPush, -7.0f * (1.0f - ease(m_squidUp)) + 0.25f * std::sin(2.0f * m_clock));
        glm::mat4 m(1.0f);
        const bool flies = m_squidFlies > 0.0f;
        if (flies) {
            const float t = m_squidFlies;
            at = onSea(m_squid + glm::vec2(-3.6f, -4.5f) * t, 3.0f + 17.0f * t - 2.5f * t * t);
            m = glm::rotate(glm::translate(glm::mat4(1.0f), at), 13.0f * t, glm::normalize(glm::vec3(1.0f, 0.3f, 0.6f)));
        } else {
            m = glm::rotate(glm::translate(glm::mat4(1.0f), at), yaw + 0.5f * m_squidHurt * std::sin(40.0f * m_clock), glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, -0.62f - 0.3f * m_squidPuff - 0.7f * m_squidHurt * m_squidHurt, glm::vec3(1.0f, 0.0f, 0.0f));
        }
        const float puff = m_squidPuff * (m_phase == 3 ? 0.55f : 0.25f), wobble = 0.04f * std::sin(4.0f * m_clock);
        const glm::vec3 size = 0.78f * glm::vec3(1.0f + puff - wobble, 1.0f + 0.3f * puff + wobble, 1.0f + puff - wobble);
        if (m_squidFlies < 1.7f) {
            Prop prop = meshProp(squidMesh(), stage.pad * glm::scale(m, size), glm::vec4(glm::mix(glm::vec3(1.0f), glm::vec3(1.9f, 1.4f, 1.0f), m_squidHurt), 1.0f));
            prop.creature = true;
            world.props.push_back(prop);
        }
    }
    for (const Ball& ball : m_balls) {
        if (ball.wait > 0.0f)
            continue;
        const glm::vec3 at = stage.at(placeOf(ball));
        if (ball.returned) {
            world.props.push_back(meshProp(ballMesh(), standing(at, 0.0f, 1.15f * ball.size), {1.6f, 0.75f, 0.1f, 1.0f}, true));
            continue;
        }
        world.ink.push_back({at, ball.size * ease(0.35f + 4.0f * ball.age)});
        const glm::vec3 back = -stage.along(onSea(unit(ball.v)));
        world.ink.push_back({at + 0.95f * ball.size * back + glm::vec3(0.0f, 0.3f * std::sin(9.0f * ball.age), 0.0f), 0.62f * ball.size});
        world.ink.push_back({at + 1.75f * ball.size * back + glm::vec3(0.0f, 0.4f * std::sin(9.0f * ball.age + 1.0f), 0.0f), 0.36f * ball.size});
    }
}

void InkCircle::addSky(World& world, const Stage& stage) const
{
    const float t = m_clock;
    const auto prop = [&](const Model& mesh, const glm::mat4& m, const glm::vec4& tint = glm::vec4(1.0f), bool emissive = false) { world.props.push_back(meshProp(mesh, stage.pad * m, tint, emissive)); };
    const float sucked = m_step == 10 ? ease(m_stepTime / 0.75f) : m_step == 11 ? 0.8f * ease(m_stepTime / 1.0f) : 0.0f;
    const float whirl = m_step == 8 && m_struck ? 9.0f * (m_stepTime - 0.4f) : 0.0f;
    const glm::vec3 beast = beastAt() - glm::vec3(0.0f, m_step == 11 ? 14.0f * sucked : 0.0f, 0.0f);
    if (!m_framed) {
        const float size = m_step == 11 ? 1.0f : 1.0f - 0.45f * sucked;
        const float breath = 0.12f * std::sin(2.4f * t) + 0.25f * m_fury * std::sin(17.0f * t) * 0.3f;
        const auto ball = [&](const glm::vec3& offset, float radius) {
            const glm::vec3 turned(offset.x * std::cos(whirl) + offset.z * std::sin(whirl), offset.y, offset.z * std::cos(whirl) - offset.x * std::sin(whirl));
            world.ink.push_back({stage.at(beast + size * turned), size * radius});
        };
        ball({0.0f, 0.5f, 0.0f}, 4.5f + breath);
        ball({0.0f, 3.6f, -0.6f}, 3.9f - breath);
        ball({1.9f, -3.0f, 0.4f}, 2.9f);
        ball({-1.9f, -3.0f, 0.4f}, 2.9f);
        ball({0.0f, -5.6f, 0.0f}, 3.4f);
        for (const float side : {-1.0f, 1.0f}) { // horns
            ball({3.0f * side, 5.6f, -0.4f}, 1.35f);
            ball({4.1f * side, 7.0f + 0.2f * std::sin(3.0f * t), -0.4f}, 0.85f);
            ball({4.5f * side, 8.2f + 0.3f * std::sin(3.0f * t), -0.4f}, 0.5f);
        }
        const float rise = m_step == 0 ? ease((m_stepTime - 0.3f) / 1.2f) : 1.0f;
        for (int arm = 0; arm < 6 && static_cast<float>(arm) < m_armsShown; ++arm) {
            const float whole = std::min(m_armsShown - static_cast<float>(arm), 1.0f);
            const float side = arm % 2 ? 1.0f : -1.0f, row = static_cast<float>(arm / 2);
            const float reach = 8.2f + 2.9f * row;
            const float lift = (8.5f - 1.6f * row + 2.5f * m_fury) * rise * (1.0f - sucked);
            constexpr int kJoints = 12;
            for (int k = 0; k < kJoints; ++k) {
                const float along = static_cast<float>(k) / (kJoints - 1);
                const float sway = std::sin(1.6f * t + 1.3f * static_cast<float>(arm) - 3.0f * along) * (0.4f + 1.5f * along);
                glm::vec3 p(side * (reach - 0.8f * row * along + 1.6f * std::sin(3.6f * along)) + sway, -1.5f + (lift + 1.5f) * along, 1.5f - 2.0f * row + 2.6f * m_fury * along);
                const bool striking = m_slam != 0.0f && arm == 0;
                if (striking && m_slam > 0.0f) // from the side, over its shoulder, onto the glass
                    p = glm::mix(p, glm::vec3(-8.5f * (1.0f - along) + kWhack.x * along, -1.5f + (kWhack.y + 1.5f) * along + 4.5f * std::sin(0.5f * kTau * along), 1.5f + (kWhack.z - 1.5f) * along * along), m_slam);
                else if (striking)
                    p += -m_slam * along * glm::vec3(-9.0f + 20.0f * along * along, 10.0f - 5.0f * along * along, -5.0f); // like a whip
                p = glm::mix(p, beast, sucked);
                if (whirl > 0.0f)
                    p = {p.x * std::cos(whirl) + p.z * std::sin(whirl), p.y, p.z * std::cos(whirl) - p.x * std::sin(whirl)};
                world.ink.push_back({stage.at(p), (1.45f - (striking ? 1.0f - 0.6f * std::max(m_slam, 0.0f) : 1.0f) * along) * (1.0f - 0.5f * sucked) * whole});
            }
        }
        // The face
        const glm::mat4 face = glm::rotate(glm::translate(glm::mat4(1.0f), beast), whirl, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(size));
        const bool blink = std::fmod(t, 3.1f) < 0.12f;
        const float open = blink || m_flinch > 0.6f ? 0.16f : 1.0f;
        for (const float side : {-1.0f, 1.0f}) {
            const glm::mat4 socket = face * place({1.9f * side, 2.1f, 4.0f}, {-12.0f, 14.0f * side, 0.0f});
            prop(eyeMesh(false), glm::scale(socket * place(glm::vec3(0.0f), {0.0f, 0.0f, 20.0f * side}), glm::vec3(1.45f, 1.3f * open, 0.8f)), glm::vec4(1.15f, 1.15f - 0.55f * m_fury, 1.0f, 1.0f), true);
            const glm::vec3 look(0.35f * std::sin(0.9f * t), 0.2f * std::cos(1.3f * t), 0.78f);
            prop(eyeMesh(true), glm::scale(socket * place(look), glm::vec3(1.25f, 1.3f * open, 1.0f)));
        }
        const float jaw = 1.0f + 0.35f * m_fury + 0.6f * m_flinch;
        prop(grinMesh(), glm::scale(face * place({0.0f, -1.2f, 4.75f}, {-8.0f, 0.0f, 0.0f}), {1.05f, jaw, 1.0f}));
        // It has come out of the pot, and still hangs on it.
        for (int k = 0; k < 7; ++k) {
            const float a = static_cast<float>(k) / 6.0f;
            world.ink.push_back({stage.at(glm::mix(glm::vec3(0.0f, 11.0f, -14.1f), beast + glm::vec3(0.0f, -1.0f, -3.0f), a) + glm::vec3(0.4f * std::sin(3.0f * t - 5.0f * a), -3.0f * std::sin(0.5f * kTau * a), 0.0f)), 1.1f + 0.5f * a + 0.25f * std::sin(5.0f * t - 7.0f * a)});
        }
    }
    for (const Bomb& b : m_bombs) {
        if (b.gone || b.t < 0.0f)
            continue;
        const bool great = m_step == 6;
        const float grown = ease(0.25f + 3.0f * b.t);
        prop(mineMesh(), glm::rotate(standing(b.p, 0.0f, (great ? 2.0f : 1.05f) * grown), -0.42f + 0.16f * std::sin(9.0f * m_real), glm::vec3(1.0f, 0.0f, 0.12f)));
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 o = (great ? 2.0f : 1.05f) * onRing(3.0f * m_real + 0.25f * kTau * static_cast<float>(k));
            world.ink.push_back({stage.at(b.p + glm::vec3(o.x, o.y, -0.4f)), great ? 0.8f : 0.42f});
        }
        prop(ballMesh(), standing(b.p + grown * (b.spot * (great ? 1.1f : 1.0f) + glm::vec3(0.0f, 0.0f, great ? 0.5f : 0.95f)), 0.0f, grown * (great ? 0.5f : 0.36f)), {1.8f, 0.45f + 0.3f * std::sin(20.0f * m_real), 0.05f, 1.0f}, true);
    }
    if (m_step == 2 && m_struck && m_stepTime < 1.05f) { // lightning, new in every blink
        const float fade = 1.0f - ease((m_stepTime - 0.75f) / 0.3f);
        const int blink = static_cast<int>(m_stepTime * 18.0f);
        for (int bolt = 0; bolt < 3; ++bolt) {
            const glm::vec3 from(3.0f + 7.0f * static_cast<float>(bolt - 1), 38.0f, -9.0f);
            const glm::vec3 to = beast + glm::vec3(3.2f * static_cast<float>(bolt - 1), 4.5f - 2.0f * std::abs(static_cast<float>(bolt - 1)), 2.5f);
            constexpr int kKinks = 8;
            glm::vec3 last = from;
            for (int k = 1; k <= kKinks; ++k) {
                const float a = static_cast<float>(k) / kKinks;
                const float n = static_cast<float>(k * 7 + blink * 13 + bolt * 31);
                glm::vec3 p = glm::mix(from, to, a);
                if (k < kKinks)
                    p += glm::vec3(2.6f * std::sin(12.9f * n), 0.7f * std::sin(7.7f * n), 1.2f * std::cos(9.1f * n));
                const glm::vec3 way = p - last;
                const float length = glm::length(way);
                const glm::vec3 y = way / length, x = glm::normalize(glm::cross(y, glm::vec3(0.0f, 0.0f, 1.0f))), z = glm::cross(x, y);
                const float thick = (bolt == 1 ? 0.62f : 0.36f) * (1.3f - 0.8f * a) * fade;
                for (const bool rim : {true, false}) { // with an ink rim: the sky is as bright as the light
                    const float wide = thick + (rim ? 0.24f * fade : 0.0f);
                    const glm::vec3 middle = 0.5f * (last + p) - glm::vec3(0.0f, 0.0f, rim ? 1.3f : 0.0f);
                    const glm::mat4 m(glm::vec4(wide * x, 0.0f), glm::vec4((0.5f * length + 0.6f * wide) * y, 0.0f), glm::vec4(0.3f * z, 0.0f), glm::vec4(middle, 1.0f));
                    prop(blockMesh(), m, rim ? glm::vec4(kInkBlack, 1.0f) : glm::vec4(1.8f, 1.15f, 0.1f, 1.0f), true);
                }
                last = p;
            }
        }
    }
    if (m_step == 5 && !m_struck) {
        const float a = m_stepTime;
        const float z = a < 0.5f ? 6.0f * a : 3.0f - 24.0f * (a - 0.5f);
        const float size = a < 0.5f ? 7.0f - 5.0f * a : 4.5f;
        prop(starMesh(), glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), onSky({0.0f, 0.4f}) + glm::vec3(0.0f, 0.0f, z)), 16.0f * a * a, glm::vec3(0.0f, 0.0f, 1.0f)), glm::vec3(size, size, 0.5f * size)), {1.7f, 1.0f, 0.12f, 1.0f}, true);
    }
    if (m_step == 10) {
        if (m_stepTime < 0.66f) { // the ring draws tight, until the picture falls into it
            Prop ring;
            ring.model = ModelId::BonusRing;
            const float a = ease(m_stepTime / 0.7f);
            ring.transform = stage.pad * glm::scale(glm::translate(glm::mat4(1.0f), onSky(kSealMiddle)), glm::vec3(glm::mix(kSealRadius, 4.2f, a), glm::mix(kSealRadius, 4.2f, a), 5.0f));
            ring.tint = {1.7f, 1.2f, 0.25f, 1.0f};
            ring.emissive = true;
            world.props.push_back(ring);
        }
        const float fall = ease((m_stepTime - 0.5f) / 0.3f);
        if (m_stepTime > 0.5f) {
            const float after = std::max(m_stepTime - 0.8f, 0.0f);
            const float rock = 9.0f * std::exp(-2.0f * after) * std::sin(9.0f * after);
            const float y = glm::mix(34.0f, 8.6f, fall * fall) + 0.5f * std::sin(2.0f * after);
            prop(portraitMesh(), place({0.0f, y, 5.0f}, {-14.0f + rock, 0.6f * rock, 0.5f * rock}));
        }
    }
}

// ---- Drawn over the picture ----

// Black ink with a rim of paper, thicker and thinner as from a brush.
void InkCircle::strokeOnCanvas(const Canvas& c, const std::vector<ImVec2>& line, float width, ImU32 core) const
{
    if (line.size() < 2)
        return;
    const size_t n = line.size();
    const auto half = [&](size_t i) {
        const float tail = std::min(1.0f, 0.3f + 0.14f * static_cast<float>(i));
        return 0.5f * width * c.u * tail * (1.0f + 0.2f * std::sin(0.9f * static_cast<float>(i)) + 0.1f * std::sin(2.7f * static_cast<float>(i)));
    };
    const auto pass = [&](float grow, float scale, ImU32 color) {
        for (size_t i = 0; i < n; ++i) {
            const float r = scale * half(i) + grow * c.u;
            c.list->AddCircleFilled(line[i], r, color, 14);
            if (i == 0)
                continue;
            const glm::vec2 a(line[i - 1].x, line[i - 1].y), b(line[i].x, line[i].y);
            const glm::vec2 d = unit(b - a), side(-d.y, d.x);
            const float ra = scale * half(i - 1) + grow * c.u;
            const glm::vec2 p = a + ra * side, q = b + r * side, s = b - r * side, t = a - ra * side;
            c.list->AddQuadFilled(ImVec2(p.x, p.y), ImVec2(q.x, q.y), ImVec2(s.x, s.y), ImVec2(t.x, t.y), color);
        }
    };
    pass(3.5f, 1.0f, hud::kPaper);
    pass(0.0f, 1.0f, hud::kInk);
    if (core)
        pass(0.0f, 0.42f, core);
    for (size_t i = 3; i < n; i += 5) { // drops that flew off
        const float a = 2.4f * static_cast<float>(i), far = (0.8f + 0.5f * std::sin(5.1f * static_cast<float>(i))) * width * c.u;
        c.list->AddCircleFilled(ImVec2(line[i].x + far * std::cos(a), line[i].y + far * std::sin(a)), (1.6f + 1.4f * std::abs(std::sin(3.3f * static_cast<float>(i)))) * c.u, hud::kInk, 8);
    }
}

// The tip is where the pointer is.
void InkCircle::drawBrush(const Canvas& c) const
{
    const float u = c.u;
    const glm::vec2 tip = u * m_pointer;
    const glm::vec2 d = glm::normalize(glm::vec2(0.62f - 0.12f * m_pressure, -0.8f)), n(-d.y, d.x);
    const auto at = [&](float along, float across) {
        const glm::vec2 p = tip + u * (along * d + across * n);
        return ImVec2(p.x, p.y);
    };
    const auto shape = [&](std::initializer_list<ImVec2> points, ImU32 color) {
        c.list->AddConvexPolyFilled(points.begin(), static_cast<int>(points.size()), color);
        c.list->AddPolyline(points.begin(), static_cast<int>(points.size()), hud::kInk, 3.0f * u, ImDrawFlags_Closed);
    };
    const float fat = 1.0f + 0.35f * m_pressure, shorter = 1.0f - 0.18f * m_pressure;
    c.list->AddCircleFilled(at(-3.0f, 0.0f), (13.0f + 4.0f * m_pressure) * u, hud::withAlpha(hud::kPaper, 0.55f), 24); // finds the eye
    shape({at(60.0f, -7.0f), at(150.0f, -5.0f), at(158.0f, 0.0f), at(150.0f, 5.0f), at(60.0f, 7.0f)}, hud::kRed);
    c.list->AddLine(at(66.0f, -2.5f), at(146.0f, -1.5f), hud::withAlpha(hud::kPaper, 0.7f), 2.5f * u);
    shape({at(38.0f, -9.5f), at(63.0f, -8.0f), at(63.0f, 8.0f), at(38.0f, 9.5f)}, hud::kGold);
    shape({at(0.0f, 0.0f), at(12.0f * shorter, -9.0f * fat), at(26.0f, -11.5f * fat), at(40.0f, -9.0f), at(40.0f, 9.0f), at(26.0f, 11.5f * fat), at(12.0f * shorter, 9.0f * fat)}, IM_COL32(52, 34, 84, 255));
    c.list->AddLine(at(14.0f, -3.5f * fat), at(35.0f, -4.5f), color(), 3.0f * u);
}

void InkCircle::drawInk(const Canvas& c) const
{
    const float u = c.u, x = 0.5f * c.width - 130.0f * u, y = c.height - 46.0f * u;
    const bool low = m_ink < 0.25f;
    c.bar(x, y, 260.0f * u, 20.0f * u, m_ink, low ? hud::kRed : hud::kTeal, 0);
    // A drop beside it
    const ImVec2 p(x - 26.0f * u, y + 12.0f * u);
    c.list->AddCircleFilled(p, 13.0f * u, hud::kPaper, 20);
    c.list->AddTriangleFilled(ImVec2(p.x, p.y - 27.0f * u), ImVec2(p.x + 11.5f * u, p.y - 7.0f * u), ImVec2(p.x - 11.5f * u, p.y - 7.0f * u), hud::kPaper);
    c.list->AddCircleFilled(p, 9.5f * u, hud::kInk, 20);
    c.list->AddTriangleFilled(ImVec2(p.x, p.y - 21.0f * u), ImVec2(p.x + 8.0f * u, p.y - 5.0f * u), ImVec2(p.x - 8.0f * u, p.y - 5.0f * u), hud::kInk);
}

// Shows a beginner what to draw: a dotted line with a light that runs along it.
void InkCircle::drawGuide(const Canvas& c, const Stage& stage, const std::vector<glm::vec2>& line) const
{
    if (line.size() < 2)
        return;
    const float whole = lengthOf(line), run = std::fmod(0.75f * m_real, 1.0f) * whole;
    float gone = 0.0f, next = 0.0f;
    for (size_t i = 1; i < line.size(); ++i) {
        const float part = std::max(glm::distance(line[i - 1], line[i]), 1e-4f);
        for (; next < gone + part; next += 0.95f) {
            const ImVec2 p = c.project(stage.at(onSea(glm::mix(line[i - 1], line[i], (next - gone) / part), 0.4f))).position;
            const float behind = run - next;
            const float glow = behind > 0.0f ? std::max(1.0f - behind / 7.0f, 0.0f) : 0.0f;
            c.list->AddCircleFilled(p, (6.0f + 3.0f * glow) * c.u, hud::withAlpha(hud::kInk, 0.9f), 12);
            c.list->AddCircleFilled(p, (3.6f + 3.0f * glow) * c.u, glow > 0.0f ? hud::kGold : hud::kPaper, 12);
        }
        gone += part;
    }
}

void InkCircle::drawHud(const Canvas& c, const Stage& stage) const
{
    if (m_round == 0)
        drawHunt(c, stage);
    else if (m_round == 1)
        drawLines(c, stage);
    else
        drawSky(c, stage);
    if (m_lessonFor > 0.0f) { // jumps in, big enough that nobody overlooks it
        const float u = c.u;
        const bool high = m_round == 2; // the signs begin near the top of the picture
        const float big = 50.0f * hud::easeOutBack(glm::clamp((kLesson - m_lessonFor) / 0.25f, 0.0f, 1.0f)) * u, size = 29.0f * u, y = (high ? 0.0f : 62.0f) * u;
        const float w = std::max(c.measure(m_what, 50.0f * u).x, c.keyLineWidth(m_how, size));
        c.slab(0.5f * (c.width - w) - 34.0f * u, y, w + 68.0f * u, (high ? 104.0f : 118.0f) * u, hud::withAlpha(hud::kInk, 0.86f));
        c.text(0.5f * c.width, y + (high ? 28.0f : 32.0f) * u - 0.5f * big, big, m_whatColor, m_what, Canvas::Align::Center);
        c.keyLine(0.5f * (c.width - c.keyLineWidth(m_how, size)), y + (high ? 78.0f : 88.0f) * u, size, hud::kPaper, m_how, m_real);
    } else if (m_lineFor > 0.0f) {
        const float text = c.keyLineWidth(m_line, 28.0f * c.u), w = text + 44.0f * c.u, y = 62.0f * c.u, alpha = std::min(3.0f * m_lineFor, 1.0f);
        c.slab(0.5f * (c.width - w), y, w, 48.0f * c.u, hud::withAlpha(hud::kInk, 0.75f * alpha));
        c.keyLine(0.5f * (c.width - text), y + 24.0f * c.u, 28.0f * c.u, hud::withAlpha(hud::kPaper, alpha), m_line, m_real);
    }
    drawBrush(c);
}

namespace {

void ringAt(const Canvas& c, const ImVec2& p, float radius, ImU32 color, float width = 5.0f)
{
    c.list->AddCircle(p, radius * c.u, hud::kInk, 36, (width + 4.5f) * c.u);
    c.list->AddCircle(p, radius * c.u, color, 36, width * c.u);
}

void crossAt(const Canvas& c, const ImVec2& p, float r)
{
    for (const bool ink : {true, false}) {
        const float w = (ink ? 13.0f : 7.0f) * c.u, s = r * c.u;
        c.list->AddLine(ImVec2(p.x - s, p.y - s), ImVec2(p.x + s, p.y + s), ink ? hud::kInk : hud::kRed, w);
        c.list->AddLine(ImVec2(p.x + s, p.y - s), ImVec2(p.x - s, p.y + s), ink ? hud::kInk : hud::kRed, w);
    }
}

} // namespace

void InkCircle::drawHunt(const Canvas& c, const Stage& stage) const
{
    std::vector<ImVec2> line;
    if (m_drawing) {
        for (const glm::vec2& p : m_stroke)
            line.push_back(c.project(stage.at(onSea(p))).position);
        if (line.size() > 4) { // how it would close
            const ImVec2 a = line.back(), b = line.front();
            const float far = std::hypot(b.x - a.x, b.y - a.y);
            for (float s = 6.0f * c.u; s < far; s += 17.0f * c.u)
                c.list->AddCircleFilled(ImVec2(a.x + (b.x - a.x) * s / far, a.y + (b.y - a.y) * s / far), 3.6f * c.u, hud::kTeal, 10);
        }
        strokeOnCanvas(c, line, 15.0f, 0);
    } else if (m_ending <= 0.0f && m_pool.t < 0.0f && ((m_wave == 0 && m_waveCaught == 0 && m_waveTime > 0.5f) || m_waveTime > stage.pick(0.8f, 1.5f, 5.0f))) {
        drawGuide(c, stage, planLoop(stage));
    }
    for (const Beast& b : m_beasts) {
        if (!b.there())
            continue;
        const ImVec2 p = c.project(stage.at(onSea(outlineOf(stage, b)[0]))).position;
        if (b.marked)
            ringAt(c, p, 34.0f * b.size, hud::kGold);
        else if (m_drawing && b.kind != Beast::Kind::Keg) // the page has no colours to tell them by
            c.list->AddCircleFilled(p, 34.0f * b.size * c.u, hud::withAlpha(hud::kOrange, 0.4f), 30);
    }
    for (const Swimmer& s : m_swimmers) {
        if (s.hit >= 0.0f)
            continue;
        const ImVec2 p = c.project(stage.at(onSea(outlineOf(stage, s)[0]))).position;
        const bool hunted = std::any_of(m_beasts.begin(), m_beasts.end(), [&](const Beast& b) { 
            return b.state == Beast::State::Charge && glm::distance(b.p, s.p) < 14.0f && std::none_of(m_swimmers.begin(), m_swimmers.end(), [&](const Swimmer& o) { return o.hit < 0.0f && glm::distance(b.p, o.p) < glm::distance(b.p, s.p); });
        });
        if (s.marked) {
            ringAt(c, p, 38.0f, hud::kRed);
            crossAt(c, p, 20.0f);
        } else if (m_drawing) {
            ringAt(c, p, 36.0f, hud::kGreen, 4.0f);
        }
        if (hunted)
            c.text(p.x, p.y - 74.0f * c.u, (31.0f + 4.0f * std::sin(14.0f * m_real)) * c.u, hud::kRed, "HELP!", Canvas::Align::Center);
    }
    drawInk(c);
}

void InkCircle::drawLines(const Canvas& c, const Stage& stage) const
{
    if (m_boat.sails() && m_boat.route.empty() && !m_routing) { // where to begin and where to go
        const ImVec2 a = c.project(stage.at(onSea(m_boat.p, 1.0f))).position, b = c.project(stage.at(onSea(kDock, 0.3f))).position;
        ringAt(c, a, 40.0f + 5.0f * std::sin(6.0f * m_real), hud::kTeal);
        ringAt(c, b, 34.0f + 5.0f * std::sin(6.0f * m_real + 2.0f), hud::kGreen);
        c.arrow(ImVec2(b.x, b.y - (54.0f + 6.0f * std::sin(6.0f * m_real)) * c.u), {0.0f, 1.0f}, 15.0f * c.u, hud::kGreen);
    } else if (m_routing) {
        ringAt(c, c.project(stage.at(onSea(kDock, 0.3f))).position, 34.0f + 5.0f * std::sin(6.0f * m_real), hud::kGreen);
    }
    std::vector<ImVec2> ink;
    const auto onPicture = [&](const std::vector<glm::vec2>& points) {
        ink.clear();
        for (const glm::vec2& p : points)
            ink.push_back(c.project(stage.at(onSea(p))).position);
    };
    for (const Wall& wall : m_walls) {
        onPicture(wall.points);
        strokeOnCanvas(c, ink, 23.0f * (1.0f - ease((wall.age - 4.8f) / 0.7f)) + 1.0f, 0);
    }
    if (m_boat.there && !m_boat.route.empty()) {
        onPicture(m_boat.route);
        for (size_t i = 0; i < ink.size(); i += 2) {
            c.list->AddCircleFilled(ink[i], 6.0f * c.u, hud::kInk, 10);
            c.list->AddCircleFilled(ink[i], 3.8f * c.u, hud::kTeal, 10);
        }
    }
    for (const Ball& ball : m_balls) {
        if (ball.wait > 0.0f || ball.returned)
            continue;
        const hud::ScreenPoint p = c.project(stage.at(placeOf(ball))), q = c.project(stage.at(placeOf(ball) + onSea(ball.v)));
        const glm::vec2 way = unit(glm::vec2(q.position.x - p.position.x, q.position.y - p.position.y));
        const float r = (ball.big ? 62.0f : 34.0f) * c.u;
        ringAt(c, p.position, r / c.u, hud::kRed, 4.0f);
        c.arrow(ImVec2(p.position.x + (r + 20.0f * c.u) * way.x, p.position.y + (r + 20.0f * c.u) * way.y), way, 12.0f * c.u, hud::kRed);
    }
    if (m_drawing) {
        std::vector<ImVec2> line;
        for (const glm::vec2& p : m_stroke)
            line.push_back(c.project(stage.at(onSea(p))).position);
        strokeOnCanvas(c, line, m_routing ? 13.0f : 21.0f, m_routing ? hud::kTeal : 0);
    }
    if (!m_drawing && ((m_phase == 0 && (m_hits == 0 || (m_lessonFor > 0.0f && stage.difficulty < Difficulty::Hard))) || (m_phase == 1 && m_phaseTime > 3.0f) || (m_phase > 0 && stage.difficulty < Difficulty::Hard)))
        drawGuide(c, stage, planLine(true));
    if (m_phase == 0 || m_phase == 3) { // how much the squid can take
        const ImVec2 p = c.project(stage.at(onSea(m_squid, 7.0f))).position;
        for (int i = 0; i < 3 && m_phase == 0 && m_squidUp > 0.8f; ++i) {
            const ImVec2 dot(p.x + 22.0f * static_cast<float>(i - 1) * c.u, p.y - 16.0f * c.u);
            c.list->AddCircleFilled(dot, 9.0f * c.u, hud::kInk, 16);
            c.list->AddCircleFilled(dot, 6.0f * c.u, i < 3 - m_hits ? hud::kPink : IM_COL32(96, 84, 108, 255), 16);
        }
    }
    drawInk(c);
}

void InkCircle::drawSky(const Canvas& c, const Stage& stage) const
{
    const float u = c.u;
    const auto spot = [&](const glm::vec2& p) { return c.project(stage.at(onSky(p))).position; };
    const auto starShape = [&](const ImVec2& p, float r, float turn, ImU32 color) {
        ImVec2 points[8];
        for (const float edge : {5.0f, 0.0f}) {
            for (int i = 0; i < 8; ++i) {
                const float a = turn + 0.125f * kTau * static_cast<float>(i), q = ((i % 2 ? 0.4f : 1.0f) * r + edge) * u;
                points[i] = ImVec2(p.x + q * std::cos(a), p.y + q * std::sin(a));
            }
            c.list->AddConcavePolyFilled(points, 8, edge > 0.0f ? hud::kInk : color);
        }
    };
    const bool tracing = !m_nodes.empty() || m_step == 7;
    const float pulse = 1.0f + 0.14f * std::sin(9.0f * m_real);
    if (tracing) {
        const float appear = std::min(m_stepReal / 0.35f, 1.0f);
        std::vector<ImVec2> line;
        if (m_step == 7) {
            for (int i = static_cast<int>(60.0f * m_spark) + 1; i <= static_cast<int>(60.0f * appear); i += 1) // the way ahead
                c.list->AddCircleFilled(spot(spiralAt(static_cast<float>(i) / 60.0f)), 4.5f * u, hud::withAlpha(hud::kPaper, 0.85f), 10);
            for (int i = 0; i <= static_cast<int>(60.0f * m_spark); ++i)
                line.push_back(spot(spiralAt(static_cast<float>(i) / 60.0f)));
            strokeOnCanvas(c, line, 17.0f, hud::kTeal);
            const ImVec2 p = spot(spiralAt(m_spark));
            ringAt(c, p, 34.0f * pulse, m_next && m_drawing ? hud::kTeal : hud::kGold);
            starShape(p, 21.0f * pulse, 3.0f * m_real, hud::kGold);
        } else if (m_step == 9) {
            const size_t n = m_nodes.size();
            for (size_t i = 0; i < n; ++i) {
                const ImVec2 a = spot(m_nodes[i]), b = spot(m_nodes[(i + 1) % n]);
                if (m_lit[i] && m_lit[(i + 1) % n]) {
                    strokeOnCanvas(c, {a, ImVec2(0.5f * (a.x + b.x), 0.5f * (a.y + b.y)), b}, 30.0f, hud::kGold);
                } else {
                    for (int k = 1; k < 5; ++k)
                        c.list->AddCircleFilled(ImVec2(a.x + 0.2f * static_cast<float>(k) * (b.x - a.x), a.y + 0.2f * static_cast<float>(k) * (b.y - a.y)), 3.5f * u, hud::kPaper, 8);
                }
            }
            for (size_t i = 0; i < n; ++i)
                starShape(spot(m_nodes[i]), (m_lit[i] ? 17.0f : 21.0f * pulse) * appear, static_cast<float>(i) + m_real, m_lit[i] ? hud::kOrange : hud::kGold);
        } else {
            for (size_t i = static_cast<size_t>(std::max(m_next - 1, 0)); i + 1 < m_nodes.size(); ++i) { // still to come
                const ImVec2 a = spot(m_nodes[i]), b = spot(m_nodes[i + 1]);
                const float far = std::hypot(b.x - a.x, b.y - a.y);
                for (float s = 12.0f * u; s < far * appear; s += 15.0f * u)
                    c.list->AddCircleFilled(ImVec2(a.x + (b.x - a.x) * s / far, a.y + (b.y - a.y) * s / far), 3.5f * u, hud::withAlpha(hud::kPaper, 0.9f), 8);
            }
            for (int i = 0; i + 1 < m_next; ++i) { // drawn: a few points between, for the wobble of the brush
                const ImVec2 a = spot(m_nodes[static_cast<size_t>(i)]), b = spot(m_nodes[static_cast<size_t>(i + 1)]);
                for (int k = 0; k <= 8; ++k)
                    line.push_back(ImVec2(a.x + 0.125f * static_cast<float>(k) * (b.x - a.x), a.y + 0.125f * static_cast<float>(k) * (b.y - a.y)));
            }
            strokeOnCanvas(c, line, 19.0f, m_step == 1 ? hud::kGold : hud::kOrange);
            if (m_next > 0 && m_drawing)
                strokeOnCanvas(c, {spot(m_nodes[static_cast<size_t>(m_next - 1)]), ImVec2(u * m_pointer.x, u * m_pointer.y)}, 24.0f, 0);
            for (size_t i = 0; i < m_nodes.size(); ++i) {
                if (m_step == 4 && i + 1 == m_nodes.size() && m_next + 1 < static_cast<int>(m_nodes.size()))
                    break; // the star ends where it began
                const ImVec2 p = spot(m_nodes[i]);
                const bool next = static_cast<int>(i) == m_next, lit = static_cast<int>(i) < m_next;
                const float r = (next ? 27.0f * pulse : 19.0f) * appear;
                if (next)
                    ringAt(c, p, 38.0f * pulse, hud::kGold, 4.0f);
                c.list->AddCircleFilled(p, (r + 4.0f) * u, hud::kInk, 28);
                c.list->AddCircleFilled(p, r * u, lit ? hud::kOrange : next ? hud::kGold : hud::kPaper, 28);
                const char number[2] = {static_cast<char>('1' + static_cast<int>(i)), 0};
                c.text(p.x, p.y - 0.62f * r * u, 1.24f * r * u, hud::kInk, number, Canvas::Align::Center);
            }
        }
        if (!m_drawing && m_lessonFor <= 0.0f) { // whoever only points at it
            size_t next = static_cast<size_t>(m_next);
            for (size_t i = 0; m_step == 9 && i < m_nodes.size(); ++i) {
                next = i;
                if (!m_lit[i])
                    break;
            }
            const ImVec2 p = spot(m_step == 7 ? spiralAt(m_spark) : m_nodes[std::min(next, m_nodes.size() - 1)]);
            const float w = c.keyLineWidth("[DRAG] HOLD", 30.0f * u);
            c.keyLine(p.x - 0.5f * w, p.y + 74.0f * u, 30.0f * u, hud::kGold, "[DRAG] HOLD", m_real);
        }
        if (m_lessonFor <= 0.0f)
            c.timeRing(ImVec2(0.5f * c.width, 34.0f * u), 20.0f * u, 1.0f - m_stepReal / timeAllowed(), m_fury > 0.65f ? hud::kRed : hud::kGold);
    }
    if (m_drawing && (m_step == 3 || m_step == 6)) { // the cut
        std::vector<ImVec2> line;
        for (const glm::vec2& p : m_stroke)
            line.push_back(spot(p));
        strokeOnCanvas(c, line, 22.0f, hud::kOrange);
    }
    for (const Bomb& b : m_bombs) {
        if (b.gone || b.t < 0.05f)
            continue;
        const ImVec2 p = c.project(stage.at(b.p + b.spot * (m_step == 6 ? 1.1f : 1.0f))).position;
        ringAt(c, p, 48.0f, hud::kDark, 3.0f);
        c.timeRing(p, 39.0f * u, 1.0f - b.t, b.t > 0.7f ? hud::kRed : hud::kGold);
        c.list->AddCircleFilled(p, 9.0f * pulse * u, hud::kInk, 18);
        c.list->AddCircleFilled(p, 6.0f * pulse * u, hud::kGold, 18);
    }
    if (m_blot > 0.0f) { // ink on the glass, which runs down
        const float a = std::min(2.5f * m_blot, 1.0f);
        constexpr std::array<glm::vec3, 7> kBlots{{{0.24f, 0.3f, 90.0f}, {0.3f, 0.42f, 60.0f}, {0.68f, 0.26f, 110.0f}, {0.77f, 0.38f, 64.0f}, {0.5f, 0.58f, 84.0f}, {0.14f, 0.62f, 56.0f}, {0.87f, 0.68f, 70.0f}}};
        for (const glm::vec3& blot : kBlots) {
            const ImVec2 p(blot.x * c.width, blot.y * c.height + 60.0f * (1.0f - m_blot) * u);
            c.list->AddCircleFilled(p, blot.z * u, hud::withAlpha(hud::kInk, 0.92f * a), 40);
            for (int k = 0; k < 9; ++k) {
                const float angle = 0.7f * static_cast<float>(k) + blot.x * 9.0f;
                c.list->AddCircleFilled(ImVec2(p.x + 1.05f * blot.z * u * std::cos(angle), p.y + 1.05f * blot.z * u * std::sin(angle)), 0.24f * blot.z * u, hud::withAlpha(hud::kInk, 0.92f * a), 16);
            }
        }
    }
    // The four signs at the bottom: which are done, which is next
    const int step = m_step == 12 ? m_after - 2 : m_step, now = step <= 2 ? 0 : step <= 5 ? 1 : step <= 8 ? 2 : 3;
    for (int i = 0; i < 4; ++i) {
        const ImVec2 p(0.5f * c.width + 58.0f * (static_cast<float>(i) - 1.5f) * u, c.height - 38.0f * u);
        const int state = m_done[static_cast<size_t>(i)];
        c.list->AddCircleFilled(p, 25.0f * u, hud::kInk, 28);
        c.list->AddCircleFilled(p, 21.0f * u, state == 1 ? hud::kGold : state == 2 ? IM_COL32(110, 92, 120, 255) : i == now ? hud::kPaper : IM_COL32(170, 150, 180, 255), 28);
        std::vector<ImVec2> sign;
        const auto add = [&](float x, float y) { sign.emplace_back(p.x + x * u, p.y + y * u); };
        if (i == 0) {
            add(4.0f, -14.0f), add(-6.0f, 1.0f), add(5.0f, 0.0f), add(-4.0f, 14.0f);
        } else if (i == 1) {
            for (int k = 0; k <= 5; ++k)
                add(14.0f * std::cos(-0.25f * kTau + 0.4f * kTau * static_cast<float>(k)), 14.0f * std::sin(-0.25f * kTau + 0.4f * kTau * static_cast<float>(k)));
        } else if (i == 2) {
            for (int k = 0; k <= 20; ++k)
                add((2.0f + 0.6f * static_cast<float>(k)) * std::cos(0.5f * static_cast<float>(k)), (2.0f + 0.6f * static_cast<float>(k)) * std::sin(0.5f * static_cast<float>(k)));
        } else {
            for (int k = 0; k <= 20; ++k)
                add(13.0f * std::cos(0.05f * kTau * static_cast<float>(k)), 13.0f * std::sin(0.05f * kTau * static_cast<float>(k)));
        }
        c.list->AddPolyline(sign.data(), static_cast<int>(sign.size()), hud::kInk, 4.0f * u);
    }
}

// ---- The good player ----

// The best loop: as many beasts as possible, no swimmer, within the ink.
std::vector<glm::vec2> InkCircle::planLoop(const Stage& stage) const
{
    std::vector<const Beast*> up;
    std::vector<glm::vec2> marks;
    for (const Beast& b : m_beasts) {
        if (b.there() && b.under < 0.15f) {
            up.push_back(&b);
            marks.push_back(outlineOf(stage, b)[0]);
        }
    }
    if (up.empty() || up.size() > 7)
        return {};
    const bool king = std::any_of(up.begin(), up.end(), [](const Beast* b) { return b->kind == Beast::Kind::King; });
    std::vector<glm::vec2> best;
    float bestValue = 0.0f;
    for (unsigned set = 1; set < (1u << up.size()); ++set) {
        std::vector<glm::vec2> loop, wide;
        float value = 0.0f;
        for (size_t i = 0; i < up.size(); ++i)
            if (set >> i & 1u)
                value += up[i]->kind == Beast::Kind::King ? 6.0f : up[i]->kind == Beast::Kind::Keg ? 0.7f : 1.0f;
        constexpr int kPoints = 40;
        for (int k = 0; k <= kPoints + 1; ++k) {
            const glm::vec2 way = onRing(-2.3f + kTau * static_cast<float>(k) / kPoints);
            glm::vec2 far(0.0f);
            float reach = -1e6f, size = 1.0f;
            for (size_t i = 0; i < up.size(); ++i) {
                if (!(set >> i & 1u))
                    continue;
                const float r = 1.1f + 2.1f * up[i]->size;
                if (const float d = glm::dot(marks[i], way) + r; d > reach) {
                    reach = d;
                    size = r;
                    far = marks[i];
                }
            }
            loop.push_back(far + size * way);
            wide.push_back(far + (size + 1.5f) * way);
        }
        for (int pass = 0; pass < 2; ++pass) // a hand draws no corners
            for (size_t i = 1; i + 1 < loop.size(); ++i)
                loop[i] = 0.5f * loop[i] + 0.25f * (loop[i - 1] + loop[i + 1]);
        const float length = lengthOf(loop);
        if (length > 0.93f * m_ink * kInkLength)
            continue;
        if (std::any_of(m_swimmers.begin(), m_swimmers.end(), [&](const Swimmer& s) { return s.hit < 0.0f && inside(wide, outlineOf(stage, s)[0]); }))
            continue;
        value -= 0.006f * length;
        if (value > bestValue) {
            bestValue = value;
            best = loop;
        }
    }
    if (king && bestValue < 5.0f) // wait for him
        return {};
    const float left = static_cast<float>(std::count_if(m_beasts.begin(), m_beasts.end(), [](const Beast& b) { return b.kind == Beast::Kind::Small && (b.state == Beast::State::Free || b.state == Beast::State::Charge); }));
    if (!king && bestValue < std::min(1.7f, left) - 0.45f && m_waveTime < 7.0f)
        return {};
    return best;
}

std::vector<glm::vec2> InkCircle::planLine(bool early) const
{
    // First what flies, then the boat.
    const Ball* danger = nullptr;
    for (const Ball& ball : m_balls) {
        if (ball.returned || (!early && (ball.wait > 0.0f || ball.age < 0.32f)))
            continue;
        const bool covered = std::any_of(m_walls.begin(), m_walls.end(), [&](const Wall& w) {
            const glm::vec2 middle = w.points[w.points.size() / 2];
            return glm::dot(middle - ball.p, ball.v) > 0.0f && std::abs(cross2(middle - ball.p, unit(ball.v))) < 2.0f;
        });
        if (!covered && (!danger || ball.age > danger->age))
            danger = &ball;
    }
    if (danger) {
        const glm::vec2 way = unit(danger->v), side(-way.y, way.x);
        const glm::vec2 goal = m_boat.sails() ? m_boat.p : glm::vec2(kPierEnd, kHarbour.y);
        const float ahead = std::min(danger->big ? 9.5f : 6.8f, glm::distance(goal, danger->p) - 2.2f);
        const glm::vec2 middle = danger->p + ahead * way;
        const float half = danger->big ? 4.4f : 3.0f;
        std::vector<glm::vec2> line;
        for (int i = 0; i <= 8; ++i) {
            const float t = -1.0f + 0.25f * static_cast<float>(i);
            line.push_back(middle + half * t * side + 0.5f * t * t * -way);
        }
        return line;
    }
    if (m_boat.sails() && m_boat.route.empty() && m_phaseTime > 0.75f && m_balls.empty()) {
        std::vector<glm::vec2> knots{m_boat.p};
        for (const glm::vec2& gate : m_gates)
            if (gate.x < m_boat.p.x - 2.0f)
                knots.push_back(gate);
        knots.push_back(kDock);
        std::vector<glm::vec2> line;
        for (size_t i = 0; i + 1 < knots.size(); ++i) { // Catmull-Rom
            const glm::vec2 a = knots[i > 0 ? i - 1 : 0], b = knots[i], d = knots[i + 1], e = knots[std::min(i + 2, knots.size() - 1)];
            for (int k = 0; k < 8; ++k) {
                const float t = 0.125f * static_cast<float>(k);
                line.push_back(0.5f * (2.0f * b + (d - a) * t + (2.0f * a - 5.0f * b + 4.0f * d - e) * t * t + (3.0f * b - 3.0f * d + e - a) * t * t * t));
            }
        }
        line.push_back(kDock);
        return line;
    }
    return {};
}

bool InkCircle::skyTarget(const Stage& stage, const PassView& view, glm::vec2& target, bool& hold) const
{
    const auto at = [&](const glm::vec3& p) { return onCanvas(view, stage.at(p)); };
    if (m_step == 3 || m_step == 6) {
        const Bomb* first = nullptr;
        for (const Bomb& b : m_bombs)
            if (!b.gone && b.t > 0.33f && (!first || b.p.x * m_bombs.front().to.x > first->p.x * m_bombs.front().to.x))
                first = &b;
        if (!first)
            return false;
        target = at(first->p + first->spot);
        if (!m_hand.down) { // the cut begins beside it
            const glm::vec2 start = target + glm::vec2(first->to.x < -1.0f ? -95.0f : first->to.x > 1.0f ? 95.0f : -80.0f, -70.0f);
            hold = glm::distance(m_hand.at, start) < 14.0f;
            target = start;
        } else {
            hold = true;
        }
        return true;
    }
    if (m_step == 7) {
        target = at(onSky(spiralAt(std::min(m_spark + 0.012f, 1.0f))));
    } else if (m_step == 9) {
        size_t next = m_nodes.size();
        for (size_t i = 0; i < m_nodes.size() && next == m_nodes.size(); ++i)
            if (!m_lit[i])
                next = i;
        if (next == m_nodes.size())
            return false;
        target = at(onSky(m_nodes[next]));
    } else if (!m_nodes.empty()) {
        target = at(onSky(m_nodes[static_cast<size_t>(m_next)]));
    } else {
        return false;
    }
    hold = m_hand.down || glm::distance(m_hand.at, target) < 12.0f;
    return m_stepReal > 0.45f;
}

Input InkCircle::autoplay(const Stage& stage, const PassView& view)
{
    Hand& hand = m_hand;
    const float dt = m_step60;
    const bool before = hand.down;
    // Fast in the middle of a move, slow at its ends.
    const auto move = [&](const glm::vec2& target, float most, bool brake) {
        const float far = glm::distance(target, hand.at);
        const float wish = brake ? std::min(most, 9.0f * far + 60.0f) : most;
        hand.speed += (wish - hand.speed) * std::min(14.0f * dt, 1.0f);
        const float step = std::min(hand.speed * dt, far);
        if (far > 1e-3f)
            hand.at += step / far * (target - hand.at);
        return far - step;
    };
    if (m_round == 2) {
        glm::vec2 target(0.0f);
        bool hold = false;
        if (skyTarget(stage, view, target, hold)) {
            hand.down = hold;
            const float pace = m_step == 3 || m_step == 6 ? 1250.0f : m_step == 7 ? 900.0f : m_step == 9 ? 1150.0f : 880.0f;
            move(target, pace, !hand.down || m_step == 7);
        } else {
            hand.down = false;
            hand.speed = 0.0f;
        }
    } else if (hand.wait > 0.0f) {
        hand.wait -= dt;
        hand.speed *= 0.9f;
    } else {
        const auto plan = [&] {
            std::vector<glm::vec3> points;
            for (const glm::vec2& p : m_round == 0 ? planLoop(stage) : planLine())
                points.push_back(onSea(p));
            return points;
        };
        const auto on = [&](const glm::vec3& p) { return onCanvas(view, stage.at(p)); };
        if (!hand.down) {
            const bool may = !m_drawing && (m_round == 0 ? (m_pool.t < 0.0f || m_pool.t > 0.8f) && !m_pool.last && m_waveTime > 0.85f && m_ending <= 0.0f : m_squidFlies < 0.0f);
            hand.plan = may ? plan() : std::vector<glm::vec3>();
            hand.next = 0;
            if (hand.plan.empty()) {
                hand.speed = 0.0f;
            } else if (move(on(hand.plan.front()), 1500.0f, true) < 9.0f) {
                hand.down = true;
                hand.began = false;
                hand.since = 0.0f;
                hand.next = 1;
                hand.speed = 250.0f;
            }
        } else {
            hand.since += dt;
            if (m_drawing && !hand.began && m_round == 0) { // the page stands still: now it is seen where they really are
                std::vector<glm::vec3> fresh = plan();
                if (!fresh.empty()) {
                    const auto nearest = std::min_element(fresh.begin(), fresh.end(), [&](const glm::vec3& a, const glm::vec3& b) { return glm::distance(on(a), hand.at) < glm::distance(on(b), hand.at); });
                    fresh.pop_back(); // it ends one step after its beginning
                    if (nearest < fresh.end())
                        std::rotate(fresh.begin(), nearest, fresh.end());
                    fresh.push_back(fresh[0]);
                    fresh.push_back(fresh[1]);
                    hand.plan = fresh;
                    hand.next = 0;
                }
            }
            hand.began |= m_drawing;
            if (m_round == 0 && !hand.began && hand.since < 0.6f) {
                // waits for its ink to show
            } else if ((!m_drawing && (hand.began || hand.since > 0.6f)) || hand.next >= hand.plan.size()) { // it snapped shut, or is finished
                hand.down = false;
                hand.wait = 0.28f;
            } else {
                const float pace = m_round == 0 ? 860.0f : m_phase == 1 || m_routing ? 900.0f : 1100.0f;
                while (hand.next < hand.plan.size() && glm::distance(on(hand.plan[hand.next]), hand.at) < 0.75f * hand.speed * dt + 3.0f)
                    ++hand.next;
                if (hand.next < hand.plan.size())
                    move(on(hand.plan[hand.next]), pace, false);
            }
        }
    }
    const float aspect = view.projection[1][1] / view.projection[0][0];
    Input input;
    input.pointer = hand.at + 1.6f * glm::vec2(std::sin(9.0f * m_real), std::cos(7.0f * m_real));
    input.aim = screenRay(input.pointer, {720.0f * aspect, 720.0f}, view.view, view.projection);
    input.held = hand.down;
    input.pressed = hand.down && !before;
    input.released = before && !hand.down;
    return input;
}

} // namespace

std::unique_ptr<Attraction> makeInkCircle() { return std::make_unique<InkCircle>(); }

} // namespace park
