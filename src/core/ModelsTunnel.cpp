#include "core/ModelKit.h"
#include "core/Models.h"
#include "core/Rng.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace models {

using namespace kit;

namespace {

const glm::vec3 kSandstone = srgb(0xDDB496);
const glm::vec3 kArchStone = srgb(0xEBC8A6);
const glm::vec3 kMortar = srgb(0x4A2D4E);
const glm::vec3 kGravel = srgb(0x6B5560);

constexpr float kJoint = 0.05f;   // half the gap between two stones
constexpr float kChamfer = 0.12f;
constexpr float kBuried = 0.8f;   // how deep the wall goes into the ground

using Polygon = std::vector<glm::vec2>; // convex, counter-clockwise

// The part of the polygon where dot(normal, p) <= limit.
Polygon clip(const Polygon& polygon, const glm::vec2& normal, float limit)
{
    Polygon result;
    for (size_t i = 0; i < polygon.size(); ++i) {
        const glm::vec2& a = polygon[i];
        const glm::vec2& b = polygon[(i + 1) % polygon.size()];
        const float da = glm::dot(normal, a) - limit, db = glm::dot(normal, b) - limit;
        if (da <= 0.0f)
            result.push_back(a);
        if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f))
            result.push_back(glm::mix(a, b, da / (da - db)));
    }
    return result;
}

float areaOf(const Polygon& polygon)
{
    float twice = 0.0f;
    for (size_t i = 0; i < polygon.size(); ++i) {
        const glm::vec2& a = polygon[i];
        const glm::vec2& b = polygon[(i + 1) % polygon.size()];
        twice += a.x * b.y - a.y * b.x;
    }
    return 0.5f * twice;
}

// Moves every side inwards by the distance.
Polygon inset(const Polygon& polygon, float distance)
{
    Polygon result = polygon;
    for (size_t i = 0; i < polygon.size(); ++i) {
        const glm::vec2 along = glm::normalize(polygon[(i + 1) % polygon.size()] - polygon[i]);
        const glm::vec2 outward(along.y, -along.x);
        result = clip(result, outward, glm::dot(outward, polygon[i]) - distance);
    }
    return result;
}

// Drops corners that lie so close together that a chamfer would turn inside out.
Polygon simplified(const Polygon& polygon)
{
    Polygon result;
    for (const glm::vec2& p : polygon) {
        if (result.empty() || glm::distance(result.back(), p) > 0.02f)
            result.push_back(p);
    }
    while (result.size() > 1 && glm::distance(result.front(), result.back()) <= 0.02f)
        result.pop_back();
    return result;
}

void addFace(MeshData& mesh, const Polygon& polygon, float z, bool front, const glm::vec3& color)
{
    std::vector<glm::vec3> corners;
    for (const glm::vec2& p : polygon)
        corners.emplace_back(p, z);
    if (!front)
        std::reverse(corners.begin(), corners.end());
    addPolygon(mesh, corners, color);
}

// A cut stone: the outline from z = back to z = front, with chamfered edges in front.
void addStone(MeshData& mesh, const Polygon& outline, float back, float front, const glm::vec3& color)
{
    const Polygon body = simplified(outline);
    if (body.size() < 3 || areaOf(body) < 0.15f)
        return;
    const Polygon face = simplified(inset(body, kChamfer));
    const bool chamfered = face.size() == body.size();
    const float edge = chamfered ? front - kChamfer : front;
    for (size_t i = 0; i < body.size(); ++i) {
        const size_t j = (i + 1) % body.size();
        addPolygon(mesh, {{body[i], back}, {body[j], back}, {body[j], edge}, {body[i], edge}}, color);
        if (chamfered)
            addPolygon(mesh, {{body[i], edge}, {body[j], edge}, {face[j], front}, {face[i], front}}, color);
    }
    addFace(mesh, chamfered ? face : body, front, true, color);
    addFace(mesh, body, back, false, color);
}

glm::vec3 varied(const glm::vec3& color, Rng& rng)
{
    return color * rng.range(0.86f, 1.08f) * glm::vec3(1.0f, rng.range(0.96f, 1.02f), rng.range(0.94f, 1.04f));
}

} // namespace

float portalReach(const TunnelShape& shape, const std::function<float(float x)>& ground, float side)
{
    constexpr float kStep = 0.5f;
    float x = shape.halfWidth + shape.ring + 0.4f;
    while (x < shape.shoulder + (shape.parapet - shape.floor) / shape.rake && shape.wallTop(x) > ground(side * x) - 0.3f)
        x += kStep;
    return x;
}

MeshData tunnelPortal(const TunnelShape& shape, float roll, const std::function<float(float x)>& ground, unsigned seed)
{
    MeshData mesh;
    Rng rng(seed);
    const glm::vec2 across(std::cos(roll), std::sin(roll)); // axes of the arch
    const glm::vec2 upward(-across.y, across.x);
    const auto onArch = [&](const glm::vec2& p) { return p.x * across + p.y * upward; };
    const glm::vec2 center = onArch({0.0f, shape.springing});
    const float inner = shape.halfWidth - 0.12f; // covers the edge of the brickwork
    const float outer = shape.halfWidth + shape.ring;
    const float left = -portalReach(shape, ground, -1.0f), right = portalReach(shape, ground, 1.0f);

    // The arch: wedges around the centre, the keystone longer and further out than the others.
    const int stones = std::max(shape.stones | 1, 3);
    const float turn = glm::pi<float>() / static_cast<float>(stones);
    for (int i = 0; i < stones; ++i) {
        const bool keystone = i == stones / 2;
        const float from = turn * static_cast<float>(i), to = from + turn;
        const float low = keystone ? inner - 0.3f : inner;
        const float high = keystone ? outer + 0.75f : outer;
        Polygon wedge;
        for (int k = 0; k <= 2; ++k)
            wedge.push_back(high * glm::vec2(std::cos(glm::mix(from, to, 0.5f * static_cast<float>(k))), std::sin(glm::mix(from, to, 0.5f * static_cast<float>(k)))));
        for (const float a : {to, from})
            wedge.push_back(low * glm::vec2(std::cos(a), std::sin(a)));
        for (glm::vec2& p : wedge)
            p = center + p.x * across + p.y * upward;
        addStone(mesh, inset(wedge, kJoint), keystone ? -1.0f : -0.9f, keystone ? 1.55f : 1.15f, varied(kArchStone, rng));
    }

    // Side blocks, long and short in turn, from below the floor up to the arch.
    const float foot = shape.floor - 0.4f;
    const int blocks = std::max(static_cast<int>(std::lround((shape.springing - foot) / shape.courseHeight)), 1);
    const float height = (shape.springing - foot) / static_cast<float>(blocks);
    for (const float side : {-1.0f, 1.0f}) {
        for (int i = 0; i < blocks; ++i) {
            const float y = foot + height * static_cast<float>(i);
            const float end = outer + ((i + blocks) % 2 == 0 ? 0.75f : 0.05f);
            Polygon block;
            for (const glm::vec2& p : {glm::vec2(inner, y), glm::vec2(end, y), glm::vec2(end, y + height), glm::vec2(inner, y + height)})
                block.push_back(onArch({side * p.x, p.y}));
            if (side < 0.0f)
                std::reverse(block.begin(), block.end());
            addStone(mesh, inset(block, kJoint), -0.9f, 1.15f, varied(kArchStone, rng));
        }
    }

    // The wall: courses of blocks, cut off along its sloping top and around the opening.
    float lowest = shape.floor;
    for (float x = left; x <= right; x += 0.5f)
        lowest = std::min(lowest, ground(x));
    lowest -= kBuried;
    const float slopeLength = std::sqrt(1.0f + shape.rake * shape.rake);
    const glm::vec2 slope = glm::vec2(shape.rake, 1.0f) / slopeLength;
    const float slopeLimit = (shape.parapet + shape.rake * shape.shoulder) / slopeLength;
    const float hidden = shape.halfWidth + 0.5f * shape.ring; // the arch covers the rough inner ends of the courses
    const int firstCourse = static_cast<int>(std::floor((lowest - shape.floor) / shape.courseHeight));
    for (int course = firstCourse; shape.floor + shape.courseHeight * static_cast<float>(course) < shape.parapet; ++course) {
        const float low = shape.floor + shape.courseHeight * static_cast<float>(course), high = low + shape.courseHeight;
        float x = left - rng.range(0.0f, shape.blockLength);
        while (x < right) {
            const float next = x + shape.blockLength * rng.range(0.75f, 1.25f);
            const float middle = 0.5f * (x + next);
            const float nearGround = std::min({ground(x), ground(middle), ground(next)});
            Polygon block = {{x, low}, {next, low}, {next, high}, {x, high}};
            x = next;
            if (high < nearGround - kBuried)
                continue;
            block = clip(block, {0.0f, 1.0f}, shape.parapet);
            block = clip(block, slope, slopeLimit);
            block = clip(block, {-slope.x, slope.y}, slopeLimit);
            if (high > shape.floor + 0.1f) {
                const glm::vec2 p = glm::vec2(middle, 0.5f * (low + high)) - center;
                const glm::vec2 local(glm::dot(p, across), glm::dot(p, upward));
                const glm::vec2 away = local.y > 0.0f ? glm::normalize(p) : (local.x < 0.0f ? -across : across);
                block = clip(block, -away, -glm::dot(away, center) - hidden);
            } else if (std::abs(middle) < hidden) { // the threshold leans with the track
                block = clip(block, upward, shape.floor - 0.1f);
            }
            block = simplified(block);
            if (block.size() < 3 || areaOf(block) < 0.1f)
                continue;
            addFace(mesh, block, 0.42f, true, kMortar);
            addFace(mesh, block, -0.45f, false, kSandstone);
            addStone(mesh, inset(block, kJoint), 0.3f, 0.7f + rng.range(-0.06f, 0.08f), varied(kSandstone, rng));
        }
    }

    // Coping stones along the top, and a larger one where each side of the wall ends.
    const auto cope = [&](const glm::vec2& from, const glm::vec2& to) {
        const float length = glm::distance(from, to);
        const glm::vec2 along = (to - from) / length;
        const glm::vec2 over(-along.y, along.x);
        const int count = std::max(static_cast<int>(std::lround(length / 2.4f)), 1);
        for (int i = 0; i < count; ++i) {
            const glm::vec2 a = from + along * (length * static_cast<float>(i) / static_cast<float>(count));
            const glm::vec2 b = from + along * (length * static_cast<float>(i + 1) / static_cast<float>(count));
            addStone(mesh, inset({a - 0.25f * over, b - 0.25f * over, b + 0.5f * over, a + 0.5f * over}, kJoint), -0.8f, 1.05f, varied(kArchStone, rng));
        }
    };
    cope({-shape.shoulder, shape.parapet}, {shape.shoulder, shape.parapet});
    cope({left, shape.wallTop(left)}, {-shape.shoulder, shape.parapet});
    cope({shape.shoulder, shape.parapet}, {right, shape.wallTop(right)});
    for (const float x : {left, right}) {
        const glm::vec2 p(x, shape.wallTop(x));
        addStone(mesh, {p + glm::vec2(-1.0f, -2.6f), p + glm::vec2(1.0f, -2.6f), p + glm::vec2(1.0f, 0.75f), p + glm::vec2(-1.0f, 0.75f)}, -1.0f, 1.3f, varied(kArchStone, rng));
    }
    return mesh;
}

MeshData tunnelLining(const TunnelShape& shape, const std::vector<glm::mat4>& sections)
{
    constexpr int kArcSegments = 24;
    constexpr float kDaylight = 13.0f; // reaches this far in, roughly
    struct Point {
        glm::vec2 position;
        glm::vec2 normal;
        float up; // length of the profile up to here
    };
    std::vector<Point> profile;
    const float wall = shape.springing - shape.floor;
    const float arc = glm::pi<float>() * shape.halfWidth;
    profile.push_back({{shape.halfWidth, shape.floor}, {-1.0f, 0.0f}, 0.0f});
    for (int i = 0; i <= kArcSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kArcSegments);
        const glm::vec2 d(std::cos(t * glm::pi<float>()), std::sin(t * glm::pi<float>()));
        profile.push_back({glm::vec2(0.0f, shape.springing) + shape.halfWidth * d, -d, wall + t * arc});
    }
    profile.push_back({{-shape.halfWidth, shape.floor}, {1.0f, 0.0f}, 2.0f * wall + arc});

    std::vector<float> along(sections.size(), 0.0f);
    for (size_t i = 1; i < sections.size(); ++i)
        along[i] = along[i - 1] + glm::distance(glm::vec3(sections[i - 1][3]), glm::vec3(sections[i][3]));

    MeshData mesh;
    const auto stride = static_cast<std::uint32_t>(profile.size());
    for (size_t i = 0; i < sections.size(); ++i) {
        const glm::vec3 before(sections[i > 0 ? i - 1 : 0][3]);
        const glm::vec3 after(sections[std::min(i + 1, sections.size() - 1)][3]);
        const glm::vec3 direction = glm::normalize(after - before);
        const float depth = std::min(along[i], along.back() - along[i]);
        const float daylight = std::exp(-depth / kDaylight);
        for (const Point& p : profile) {
            Vertex v;
            v.position = glm::vec3(sections[i] * glm::vec4(p.position, 0.0f, 1.0f));
            const glm::vec3 normal(sections[i] * glm::vec4(p.normal, 0.0f, 0.0f));
            v.normal = glm::normalize(normal - glm::dot(normal, direction) * direction);
            v.uv = {along[i], p.up};
            v.color = direction * (1.0f + daylight);
            mesh.vertices.push_back(v);
        }
        if (i == 0)
            continue;
        const auto here = static_cast<std::uint32_t>(i) * stride, last = here - stride;
        for (std::uint32_t j = 0; j + 1 < stride; ++j)
            mesh.indices.insert(mesh.indices.end(), {last + j, here + j, here + j + 1, last + j, here + j + 1, last + j + 1});
    }
    return mesh;
}

MeshData tunnelFloor(const TunnelShape& shape, const std::vector<glm::mat4>& sections)
{
    // Gravel, a little higher in the middle.
    constexpr float kTop = 0.2f;
    const std::array<glm::vec2, 4> profile = {{{-shape.halfWidth - 0.2f, shape.floor}, {-3.6f, shape.floor + kTop}, {3.6f, shape.floor + kTop}, {shape.halfWidth + 0.2f, shape.floor}}};
    MeshData mesh;
    for (size_t i = 0; i < sections.size(); ++i) {
        for (const glm::vec2& p : profile)
            mesh.vertices.push_back({glm::vec3(sections[i] * glm::vec4(p, 0.0f, 1.0f)), {}, p, kGravel});
        if (i == 0)
            continue;
        const auto here = static_cast<std::uint32_t>(4 * i), last = here - 4;
        for (std::uint32_t j = 0; j < 3; ++j)
            mesh.indices.insert(mesh.indices.end(), {last + j, here + j, here + j + 1, last + j, here + j + 1, last + j + 1});
    }
    mesh.recomputeNormals();
    return mesh;
}

} // namespace models
