#include "core/LSystem.h"
#include "core/ModelKit.h"
#include "core/Models.h"
#include "core/Rng.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace models {

using namespace kit;

namespace {

constexpr int kTrunkSegments = 7;
constexpr int kLeafSections = 6;

// Table L-system: the trunk rule grows first, then the bud becomes a crown and
// the fronds unfold.
//   F  trunk segment     +  bend with the wind      O  coconut
//   /  next frond around the stem                   &  pitch out from the stem
//   {  start a frond     S  frond section           v  droop    }  finish the frond
std::string palmSymbols(int fronds)
{
    const LSystem trunk{"T", {{'T', "F+T"}}};
    std::string crown = "O/O/O/";
    for (int i = 0; i < fronds; ++i)
        crown += "[&{L}]/";
    const LSystem bud{trunk.expand(kTrunkSegments), {{'T', crown}}};
    const LSystem leaves{bud.expand(1), {{'L', "SvL"}}};
    const LSystem end{leaves.expand(kLeafSections), {{'L', ""}}};
    return end.expand(1);
}

struct LeafPoint {
    glm::vec3 position;
    glm::vec3 side;
    glm::vec3 up;
    float width;
};

// A thin folded blade with saw-tooth edges. Points of zero width are its two tips.
void appendBlade(MeshData& mesh, const std::vector<LeafPoint>& points, const glm::vec3& light, const glm::vec3& dark)
{
    const auto section = [](const LeafPoint& p) {
        const glm::vec3 drop = p.up * (-0.5f * p.width);
        return std::array<glm::vec3, 4>{p.position - p.side * p.width + drop, p.position - p.up * (0.4f * p.width),
                                        p.position + p.side * p.width + drop, p.position};
    };
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const auto from = section(points[i]);
        const auto to = section(points[i + 1]);
        for (size_t k = 0; k < 4; ++k) {
            const size_t n = (k + 1) % 4;
            const glm::vec3 color = k < 2 ? dark : light;
            if (points[i].width > 0.0f)
                addPolygon(mesh, {from[k], from[n], to[n]}, color);
            if (points[i + 1].width > 0.0f)
                addPolygon(mesh, {from[k], to[n], to[k]}, color);
        }
    }
}

// How the wind moves a frond, which is everything from this vertex on: see wind.glsl for the meaning of uv.
void weighFrond(MeshData& mesh, size_t first, const glm::vec3& stem)
{
    glm::vec3 tip = stem;
    for (size_t i = first; i < mesh.vertices.size(); ++i) {
        if (glm::distance(mesh.vertices[i].position, stem) > glm::distance(tip, stem))
            tip = mesh.vertices[i].position;
    }
    const float turn = std::atan2(tip.x - stem.x, tip.z - stem.z) / glm::two_pi<float>() + 0.5f;
    const float direction = std::floor(64.0f * turn) + 32.0f;
    for (size_t i = first; i < mesh.vertices.size(); ++i)
        mesh.vertices[i].uv = {1.0f, direction + 0.99f * glm::distance(mesh.vertices[i].position, stem) / glm::distance(tip, stem)};
}

struct Turtle {
    glm::vec3 position{0.0f};
    glm::mat3 axes{glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0)}; // side, up, heading

    void turn(float radians, const glm::vec3& localAxis)
    {
        axes = axes * glm::mat3(glm::rotate(glm::mat4(1.0f), radians, localAxis));
    }
};

const glm::vec3 kSide(1.0f, 0.0f, 0.0f);
const glm::vec3 kHeading(0.0f, 0.0f, 1.0f);

} // namespace

MeshData palm(const PalmParams& params)
{
    const glm::vec3 bark = srgb(0xB98352), barkDark = srgb(0x94623C);
    const glm::vec3 nut = srgb(0x6B4128);
    const glm::vec3 leaf = srgb(0x5DB84A), leafYoung = srgb(0x86CF52), leafDark = srgb(0x2F7F45);
    const int fronds = std::max(params.fronds, 3);
    const float trunkStep = params.height / static_cast<float>(kTrunkSegments);
    const float trunkRadius = 0.055f * params.height;
    const float leafStep = 0.095f * params.height;
    const float leafWidth = 0.1f * params.height;
    const float tilt = params.lean * 1.7f;

    Rng rng(params.seed);
    MeshData mesh;
    Turtle turtle;
    turtle.turn(rng.uniform() * glm::two_pi<float>(), kHeading);
    turtle.position.y = -0.04f * params.height; // rooted below the ground
    turtle.turn(tilt, kSide); // starts tilted, then the trunk grows back towards the light
    std::vector<Turtle> stack;
    std::vector<LeafPoint> blade;
    int segment = 0, section = 0, frond = 0;
    size_t trunkVertices = 0;
    float droop = 0.0f, stretch = 1.0f;

    for (char symbol : palmSymbols(fronds)) {
        switch (symbol) {
        case '+':
            turtle.turn(-tilt / static_cast<float>(kTrunkSegments), kSide);
            break;
        case 'F': {
            // Every segment flares out at its top, as old leaf scars do.
            const float taper = 1.0f - 0.45f * static_cast<float>(segment) / kTrunkSegments;
            const glm::vec3 next = turtle.position + turtle.axes[2] * trunkStep;
            const float foot = segment == 0 ? 1.35f : 0.8f;
            mesh.append(tube({turtle.position - turtle.axes[2] * (0.12f * trunkStep), next},
                             {trunkRadius * taper * foot, trunkRadius * taper * 1.12f}, params.coarse ? 4 : 8, segment % 2 == 0 ? bark : barkDark));
            turtle.position = next;
            ++segment;
            trunkVertices = mesh.vertices.size();
            break;
        }
        case 'O': {
            if (params.coarse)
                break;
            const glm::vec3 out = -turtle.axes[1];
            const size_t first = mesh.vertices.size();
            mesh.append(ellipsoid(glm::vec3(0.036f * params.height), 7, nut),
                        place(turtle.position + (out * 0.045f - turtle.axes[2] * 0.025f) * params.height));
            for (size_t i = first; i < mesh.vertices.size(); ++i)
                mesh.vertices[i].uv = {1.0f, 0.0f};
            break;
        }
        case '/':
            turtle.turn(glm::two_pi<float>() / static_cast<float>(fronds) + rng.range(-0.06f, 0.06f), kHeading);
            break;
        case '&':
            turtle.turn(rng.range(0.75f, 1.15f), kSide);
            droop = rng.range(0.24f, 0.34f);
            stretch = rng.range(0.9f, 1.12f);
            break;
        case '[':
            stack.push_back(turtle);
            break;
        case ']':
            turtle = stack.back();
            stack.pop_back();
            break;
        case '{':
            blade.assign(1, {turtle.position, turtle.axes[0], turtle.axes[1], 0.0f});
            section = 0;
            break;
        case 'S': {
            // Each section widens towards its end and then snaps back: one tooth on each side.
            const float t = (static_cast<float>(section) + 0.6f) / kLeafSections;
            const float width = leafWidth * std::pow(std::sin(glm::pi<float>() * std::pow(t, 0.75f)), 0.7f) + 0.01f;
            const glm::vec3 step = turtle.axes[2] * (leafStep * stretch);
            if (section > 0 && !params.coarse)
                blade.push_back({turtle.position, turtle.axes[0], turtle.axes[1], width * 0.6f});
            if (!params.coarse || section % 2 == 1) // plain edges, half the sections
                blade.push_back({turtle.position + step * 0.8f, turtle.axes[0], turtle.axes[1], width});
            turtle.position += step;
            ++section;
            break;
        }
        case 'v':
            turtle.turn(droop, kSide);
            break;
        case '}': {
            blade.push_back({turtle.position + turtle.axes[2] * (0.5f * leafStep), turtle.axes[0], turtle.axes[1], 0.0f});
            const size_t first = mesh.vertices.size();
            appendBlade(mesh, blade, frond++ % 2 == 0 ? leaf : leafYoung, leafDark);
            weighFrond(mesh, first, blade.front().position);
            break;
        }
        default:
            break;
        }
    }
    for (size_t i = 0; i < trunkVertices; ++i)
        mesh.vertices[i].uv = {glm::clamp(mesh.vertices[i].position.y / turtle.position.y, 0.0f, 1.0f), 0.0f};
    return mesh;
}

glm::vec3 lighthouseLamp(const LighthouseParams& params)
{
    return {0.0f, params.height * 0.825f, 0.0f};
}

MeshData lighthouse(const LighthouseParams& params)
{
    const glm::vec3 white = srgb(0xFFF6E6), red = srgb(0xDE3F33), stone = srgb(0xA79A92), stoneDark = srgb(0x7F7472);
    const glm::vec3 iron = srgb(0x3A4250), glass = srgb(0x9FDCEB), wood = srgb(0x7B4A2E), pane = srgb(0x5C8FA6);
    const float h = params.height;
    const float r = params.radius;
    const float deck = 0.72f * h;
    const float foot = 0.06f * h;
    const float topRadius = 0.62f * r;
    const int stripes = std::max(params.stripes, 1);
    // Slightly concave, like a real tower.
    const auto wall = [&](float t) { return glm::mix(topRadius, r, std::pow(1.0f - t, 1.5f)); };

    MeshData mesh;
    // The footing reaches below the origin to stay buried on uneven ground.
    mesh.append(lathe({{1.45f * r, -0.1f * h}, {1.4f * r, 0.55f * foot}, {1.3f * r, 0.7f * foot}, {0.0f, 0.7f * foot}}, 12, stoneDark));
    mesh.append(lathe({{1.22f * r, 0.0f}, {1.18f * r, foot}, {0.0f, foot}}, 12, stone));
    for (int i = 0; i < stripes; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(stripes), t1 = static_cast<float>(i + 1) / static_cast<float>(stripes);
        const float tm = 0.5f * (t0 + t1);
        const auto y = [&](float t) { return glm::mix(foot, deck, t); };
        mesh.append(lathe({{wall(t0), y(t0)}, {wall(tm), y(tm)}, {wall(t1), y(t1)}}, 28, i % 2 == 0 ? red : white));
    }

    // Gallery with railing.
    const float gallery = topRadius * 1.55f;
    mesh.append(lathe({{topRadius, deck - 0.05f * h}, {gallery, deck - 0.01f * h}, {gallery, deck + 0.01f * h}, {0.0f, deck + 0.01f * h}}, 28, iron));
    constexpr int kPosts = 12;
    const float railHeight = 0.05f * h, rail = 0.05f * r;
    for (int i = 0; i < kPosts; ++i) {
        const float a = static_cast<float>(i) / kPosts * glm::two_pi<float>();
        mesh.append(cylinder(rail * 0.8f, rail * 0.8f, railHeight, 6, white), place({std::sin(a) * gallery * 0.94f, deck, std::cos(a) * gallery * 0.94f}));
    }
    const float ring = gallery * 0.94f;
    mesh.append(lathe({{ring - rail, -rail}, {ring + rail, -rail}, {ring + rail, rail}, {ring - rail, rail}, {ring - rail, -rail}}, 28, white),
                place({0.0f, deck + railHeight, 0.0f}));

    // Lamp room, bars and roof.
    const float room = topRadius * 0.82f, roomTop = 0.885f * h;
    mesh.append(glowing(cylinder(room, room, roomTop - deck, 12, glass), Glow::Window), place({0.0f, deck, 0.0f}));
    mesh.append(cylinder(room * 1.12f, room * 1.12f, 0.035f * h, 12, red), place({0.0f, deck, 0.0f}));
    for (int i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) / 6.0f * glm::two_pi<float>();
        mesh.append(cylinder(0.07f * r, 0.07f * r, roomTop - deck, 6, iron), place({std::sin(a) * room, deck, std::cos(a) * room}));
    }
    mesh.append(lathe({{1.1f * room, roomTop - 0.01f * h}, {1.35f * room, roomTop}, {1.0f * room, roomTop + 0.045f * h},
                       {0.4f * room, roomTop + 0.08f * h}, {0.0f, roomTop + 0.085f * h}}, 20, red));
    mesh.append(ellipsoid(glm::vec3(0.018f * h), 10, iron), place({0.0f, h - 0.02f * h, 0.0f}));

    // The door is on the front, the windows go up around the tower like the stairs inside.
    const auto arch = [](float halfWidth, float height) {
        std::vector<glm::vec2> outline{{-halfWidth, 0.0f}, {halfWidth, 0.0f}};
        for (int i = 0; i <= 8; ++i) {
            const float a = static_cast<float>(i) / 8.0f * glm::pi<float>();
            outline.emplace_back(std::cos(a) * halfWidth, height - halfWidth + std::sin(a) * halfWidth);
        }
        return outline;
    };
    const float doorHeight = 0.95f * r;
    mesh.append(prism(arch(0.4f * r, doorHeight + 0.1f * r), 0.5f * r, stone), place({0.0f, foot, 0.86f * r}));
    mesh.append(prism(arch(0.29f * r, doorHeight), 0.56f * r, wood), place({0.0f, foot, 0.86f * r}));
    mesh.append(bevelBox({0.5f * r, 0.35f * foot, 0.35f * r}, 0.02f * r, stone), place({0.0f, 0.65f * foot, 1.2f * r}));
    constexpr int kWindows = 6;
    for (int i = 0; i < kWindows; ++i) {
        const float t = 0.30f + 0.105f * static_cast<float>(i);
        const glm::mat4 side = glm::rotate(glm::mat4(1.0f), glm::two_pi<float>() * static_cast<float>(i) / 3.0f, glm::vec3(0.0f, 1.0f, 0.0f));
        const float z = wall(t) - 0.03f * r, y = glm::mix(foot, deck, t);
        mesh.append(prism(arch(0.21f * r, 0.58f * r), 0.3f * r, stone), side * place({0.0f, y - 0.05f * r, z}));
        mesh.append(glowing(prism(arch(0.13f * r, 0.45f * r), 0.36f * r, pane), Glow::Window), side * place({0.0f, y, z}));
    }
    return mesh;
}

MeshData flag()
{
    const glm::vec3 red = srgb(0xDE3F33), cream = srgb(0xFFF0CF), pole = srgb(0x7B4A2E);
    constexpr int kSections = 7;
    constexpr float kHalfThickness = 0.012f;
    const auto corners = [](int section) { // around the cloth, as seen from its end
        const float t = static_cast<float>(section) / kSections;
        const float top = -0.04f - 0.08f * t, bottom = -0.46f + 0.24f * t;
        return std::array<glm::vec3, 4>{glm::vec3(-kHalfThickness, bottom, t), glm::vec3(kHalfThickness, bottom, t),
                                        glm::vec3(kHalfThickness, top, t), glm::vec3(-kHalfThickness, top, t)};
    };
    MeshData mesh;
    const auto from = corners(0), to = corners(kSections);
    addPolygon(mesh, {from[3], from[2], from[1], from[0]}, red);
    addPolygon(mesh, {to[0], to[1], to[2], to[3]}, red);
    for (int i = 0; i < kSections; ++i) {
        const auto a = corners(i), b = corners(i + 1);
        for (size_t k = 0; k < 4; ++k) {
            const size_t n = (k + 1) % 4;
            addPolygon(mesh, {a[k], a[n], b[n], b[k]}, i % 2 == 0 ? red : cream);
        }
    }
    for (Vertex& v : mesh.vertices)
        v.uv = {-1.0f, 0.99f * v.position.z}; // see wind.glsl
    MeshData mast = cylinder(0.028f, 0.02f, 1.1f, 6, pole);
    for (Vertex& v : mast.vertices)
        v.uv = {-1.0f, 0.0f};
    mesh.append(mast, place({0.0f, -1.1f, 0.0f}));
    return mesh;
}

MeshData rock(const RockParams& params)
{
    const glm::vec3 lit = srgb(0xC2B4A6), body = srgb(0x9A8B84), shade = srgb(0x70656B);
    Rng rng(params.seed);
    MeshData mesh;
    // Convex hull of jittered points on an ellipsoid: broad flat facets.
    const auto boulder = [&](const glm::vec3& center, float size, int count) {
        const glm::vec3 stretch = glm::vec3(rng.range(0.9f, 1.1f), rng.range(0.7f, 0.95f), rng.range(0.9f, 1.1f)) * size;
        std::vector<glm::vec3> points;
        for (int i = 0; i < count; ++i) {
            const float y = 1.0f - (2.0f * static_cast<float>(i) + 1.0f) / static_cast<float>(count);
            const float a = static_cast<float>(i) * 2.399963f + rng.range(-0.8f, 0.8f) * params.roughness; // golden angle
            const float s = std::sqrt(1.0f - y * y), r = 1.0f - params.roughness * rng.range(0.0f, 0.9f);
            points.push_back(center + glm::vec3(std::cos(a) * s, y, std::sin(a) * s) * r * stretch);
        }
        for (size_t i = 0; i < points.size(); ++i)
            for (size_t j = i + 1; j < points.size(); ++j)
                for (size_t k = j + 1; k < points.size(); ++k) {
                    const glm::vec3 n = glm::cross(points[j] - points[i], points[k] - points[i]);
                    int above = 0, below = 0;
                    for (size_t p = 0; p < points.size(); ++p)
                        if (p != i && p != j && p != k)
                            ++(glm::dot(n, points[p] - points[i]) > 0.0f ? above : below);
                    if (above > 0 && below > 0)
                        continue;
                    const float up = glm::normalize(n).y * (above > 0 ? -1.0f : 1.0f);
                    const glm::vec3 color = up > 0.5f ? lit : up < -0.3f ? shade : body;
                    if (above > 0)
                        addPolygon(mesh, {points[i], points[k], points[j]}, color);
                    else
                        addPolygon(mesh, {points[i], points[j], points[k]}, color);
                }
    };
    boulder(glm::vec3(0.0f), params.size, 22);
    const float a = rng.uniform() * glm::two_pi<float>();
    boulder(glm::vec3(std::sin(a) * 0.75f, -0.3f, std::cos(a) * 0.75f) * params.size, 0.5f * params.size, 14);
    return mesh;
}

} // namespace models
