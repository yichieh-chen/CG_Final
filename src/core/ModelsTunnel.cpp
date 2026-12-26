#include "core/ModelKit.h"
#include "core/Models.h"
#include "core/Noise.h"
#include "core/Rng.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace models {

using namespace kit;

namespace {

const glm::vec3 kStone = srgb(0xA9958A); // as the cliffs of the islands
const glm::vec3 kDarkStone = srgb(0x7E6B70);
const glm::vec3 kBone = srgb(0xFFF1D6);
const glm::vec3 kOldBone = srgb(0xDDB793);
const glm::vec3 kGravel = srgb(0x6B5560);

constexpr float kBuried = 0.8f; // how deep the rock goes into the ground

// The curve of one rib, from the spine at the top over the side and down to the ground.
struct RibCurve {
    float radius = 0.0f; // of the half circle
    float centre = 0.0f; // its height
    float foot = 0.0f;
    float inward = 0.0f; // how far the foot returns towards the track
    float lean = 0.0f;   // how far the foot trails behind

    glm::vec3 at(float t) const
    {
        constexpr float kBend = 0.62f; // from here on the rib goes straight down
        if (t < kBend) {
            const float angle = glm::half_pi<float>() * (1.0f - t / kBend);
            return {radius * std::cos(angle), centre + radius * std::sin(angle), -lean * t * t};
        }
        const float u = (t - kBend) / (1.0f - kBend);
        return {radius - inward * u * u, glm::mix(centre, foot, u), -lean * t * t};
    }
};

// A joint of the spine, seen along +Z: a waisted body with a fin and two wings.
MeshData vertebra(float size)
{
    MeshData mesh = tube({{0.0f, 0.0f, -0.95f}, {0.0f, 0.0f, -0.6f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.6f}, {0.0f, 0.0f, 0.95f}},
                         {0.72f, 0.84f, 0.60f, 0.84f, 0.72f}, 9, kBone);
    mesh.append(prism({{-0.55f, 0.4f}, {0.45f, 0.4f}, {0.05f, 1.9f}, {-0.45f, 1.75f}}, 0.34f, kBone), place(glm::vec3(0.0f), {0.0f, 90.0f, 0.0f}));
    appendPair(mesh, bevelBox({0.62f, 0.16f, 0.32f}, 0.08f, kBone), place({1.05f, 0.18f, 0.0f}, {0.0f, 0.0f, 18.0f}));
    MeshData scaled;
    scaled.append(mesh, glm::scale(glm::mat4(1.0f), glm::vec3(size)));
    return scaled;
}

} // namespace

float portalReach(const TunnelShape& shape, const GroundAround& ground, float side)
{
    constexpr float kStep = 0.5f;
    float x = shape.halfWidth + shape.ring + 0.4f;
    while (x < shape.shoulder + (shape.parapet - shape.floor) / shape.rake && shape.wallTop(x) > ground(side * x, 0.0f) - 0.3f)
        x += kStep;
    return x;
}

MeshData tunnelPortal(const TunnelShape& shape, float roll, const GroundAround& ground, unsigned seed)
{
    const glm::vec2 across(std::cos(roll), std::sin(roll)); // axes of the opening
    const glm::vec2 upward(-across.y, across.x);
    const auto leaning = [&](const glm::vec2& p) { return p.x * across + p.y * upward; };
    const float inner = shape.halfWidth - 0.12f; // covers the edge of the lining
    const float left = -portalReach(shape, ground, -1.0f), right = portalReach(shape, ground, 1.0f);
    constexpr float kStep = 0.5f;
    std::vector<float> before; // the ground along the foot of the rock face
    for (float x = left; x <= right + kStep; x += kStep)
        before.push_back(ground(x, 0.0f));
    const float lowest = std::min(shape.floor, *std::min_element(before.begin(), before.end())) - kBuried;

    // The rim of the opening from the left foot over the top to the right one, and the way outwards from each point.
    constexpr int kSideSteps = 5, kArcSteps = 18;
    std::vector<std::pair<glm::vec2, glm::vec2>> rim;
    for (int i = 0; i < kSideSteps; ++i)
        rim.push_back({{-inner, glm::mix(lowest, shape.springing, static_cast<float>(i) / static_cast<float>(kSideSteps))}, {-1.0f, 0.0f}});
    for (int i = 0; i <= kArcSteps; ++i) {
        const float angle = glm::pi<float>() * (1.0f - static_cast<float>(i) / static_cast<float>(kArcSteps));
        const glm::vec2 d(std::cos(angle), std::sin(angle));
        rim.push_back({glm::vec2(0.0f, shape.springing) + inner * d, d});
    }
    for (int i = kSideSteps - 1; i >= 0; --i)
        rim.push_back({{inner, rim[static_cast<size_t>(i)].first.y}, {1.0f, 0.0f}});

    // Rings of points around it, out to the top and the ends of the rock face. Its upper edge is broken: low over
    // the track, where the view has to stay free, and with crags of all sizes on both sides.
    const auto noise = [&](const glm::vec2& p, float scale, unsigned which) { return valueNoise(glm::vec3(p * scale, 0.0f), seed + which); };
    const auto crag = [&](float x) {
        const auto column = static_cast<size_t>(glm::clamp((x - left) / kStep, 0.0f, static_cast<float>(before.size() - 1)));
        const float aside = glm::smoothstep(3.0f, 8.0f, std::abs(x)) * glm::smoothstep(0.5f, 5.0f, shape.wallTop(x) - before[column]);
        return std::max((0.35f + 0.65f * aside) * (0.7f + 0.9f * noise({x, 0.0f}, 0.31f, 5) + 0.6f * noise({x, 0.0f}, 0.9f, 6)), 0.0f);
    };
    const auto covered = [&](const glm::vec2& p) {
        return p.y < shape.wallTop(p.x) + 0.55f + crag(p.x) && p.x > left - 1.0f && p.x < right + 1.0f;
    };
    struct Ring {
        float part;  // of the way from the rim to the border
        float depth; // of the front, before the noise
        bool front;
    };
    constexpr float kBack = -0.9f;
    const std::array<Ring, 8> rings = {{{0.0f, kBack, false}, {0.0f, 0.75f, true}, {0.10f, 1.35f, true}, {0.27f, 1.25f, true}, {0.46f, 1.0f, true},
                                        {0.68f, 0.9f, true}, {0.88f, 0.75f, true}, {1.0f, 0.45f, true}}};
    // From its edge the rock runs back over the hill and sinks into it, here sooner and there later.
    struct Row {
        float back; // share of the way
        float rise; // above the ground, as a share of the height of the edge
    };
    const std::array<Row, 3> rows = {{{0.3f, 0.8f}, {0.7f, 0.35f}, {1.0f, 0.0f}}};
    // Not where another part of the track cuts through the hill.
    const auto isWhole = [&](float x, float hill) { return hill > shape.wallTop(x) - 1.0f; };
    std::vector<std::vector<glm::vec3>> grid(rings.size() + rows.size());
    for (const auto& [local, direction] : rim) {
        const glm::vec2 from = leaning(local), way = leaning(direction);
        float near = 0.0f, far = 60.0f;
        for (int i = 0; i < 16; ++i) {
            const float middle = 0.5f * (near + far);
            (covered(from + middle * way) ? near : far) = middle;
        }
        for (size_t r = 0; r < rings.size(); ++r) {
            const Ring& ring = rings[r];
            glm::vec2 p = from + ring.part * near * way;
            float depth = ring.depth;
            if (ring.front) {
                const glm::vec2 sample = p + 7.0f * static_cast<float>(r);
                // Smoother around the opening, where the train passes close by.
                depth += std::min(0.4f + 2.0f * ring.part, 1.0f) * (0.75f * noise(p, 0.45f, 0) + 0.35f * noise(p, 1.3f, 1));
                const float room = ring.part < 1.0f ? 0.5f : 0.4f; // never into the opening, and never below the ground behind
                p += way * room * (0.5f + 0.5f * noise(sample, 0.9f, 2));
                if (ring.part > 0.0f && ring.part < 1.0f)
                    p += glm::vec2(-way.y, way.x) * 0.45f * noise(sample, 0.8f, 3);
            }
            grid[r].push_back({p, std::max(depth, kBack + 0.2f * (ring.front ? 1.0f : 0.0f))});
        }
        const glm::vec3 edge = grid[rings.size() - 1].back();
        const float height = std::max(edge.y - ground(edge.x, -0.1f), 0.3f);
        const float length = std::max(3.8f + 1.8f * noise(edge, 0.3f, 7) + 2.2f * noise(edge, 0.9f, 8), 1.2f);
        for (size_t r = 0; r < rows.size(); ++r) {
            const glm::vec2 sample = glm::vec2(edge) + 5.0f * static_cast<float>(r + 1);
            const float x = edge.x + 0.6f * noise(sample, 0.8f, 9), z = -length * rows[r].back;
            const float hill = ground(x, z);
            const float rise = r + 1 < rows.size() && isWhole(x, hill) ? rows[r].rise * height + 0.3f * noise(sample, 0.9f, 10) : -1.0f;
            // It runs into a cliff behind it but does not climb it.
            grid[rings.size() + r].push_back({x, std::min(hill + rise, edge.y - 0.25f * z), z});
        }
    }

    MeshData mesh;
    for (size_t r = 0; r + 1 < grid.size(); ++r) {
        for (size_t i = 0; i + 1 < rim.size(); ++i) {
            const glm::vec3 a = grid[r][i], b = grid[r][i + 1], c = grid[r + 1][i + 1], d = grid[r + 1][i];
            const float tone = 0.5f + 0.5f * noise(glm::vec2(0.25f * (a + b + c + d)), 0.55f, 4);
            const glm::vec3 color = glm::mix(kDarkStone, kStone, r < 2 ? 0.35f * tone : glm::smoothstep(0.1f, 0.6f, tone));
            addPolygon(mesh, {a, b, c}, color);
            addPolygon(mesh, {a, c, d}, color);
        }
    }
    // The threshold under the rails.
    const glm::vec2 sill[2] = {leaning({-inner, shape.floor - 0.1f}), leaning({inner, shape.floor - 0.1f})};
    addPolygon(mesh, {{sill[0].x, lowest, 0.6f}, {sill[1].x, lowest, 0.6f}, {sill[1], 0.6f}, {sill[0], 0.6f}}, kDarkStone);
    addPolygon(mesh, {{sill[0], 0.6f}, {sill[1], 0.6f}, {sill[1], kBack}, {sill[0], kBack}}, kDarkStone);
    creaseNormals(mesh, 22.0f);

    // Loose stones beside the rock, where the hill is flat enough for them. Not in the middle and not on a terrace
    // above it, where they would hide the train from the camera. Their shapes are made only once, because a portal
    // is built again for every step in which a control point is dragged.
    static const std::array<MeshData, 4> stones = {rock({1.0f, 0.35f, 1}), rock({1.0f, 0.35f, 2}), rock({1.0f, 0.35f, 3}), rock({1.0f, 0.35f, 4})};
    constexpr int kTries = 14;
    Rng rng(seed);
    for (int i = 0; i < kTries; ++i) {
        const float size = rng.range(0.4f, 1.1f), z = rng.range(-9.0f, -3.0f), turn = rng.range(0.0f, 360.0f);
        const float x = (i % 2 == 0 ? 1.0f : -1.0f) * rng.range(3.6f, 13.0f);
        const float y = ground(x, z);
        const glm::vec2 slope(ground(x + 1.0f, z) - y, ground(x, z - 1.0f) - y);
        const float above = y - shape.wallTop(x);
        if (glm::length(slope) < 0.5f && above > -1.0f && above < 2.0f)
            mesh.append(stones[static_cast<size_t>(i) % stones.size()], glm::scale(place({x, y + 0.2f * size, z}, {0.0f, turn, 0.0f}), glm::vec3(size)));
    }
    return mesh;
}

MeshData whaleBones(const TunnelShape& shape, const std::vector<RibSpot>& spots)
{
    constexpr int kPoints = 17;
    constexpr int kSides = 8;
    MeshData mesh;
    std::vector<glm::vec3> spine;
    std::vector<float> sizes;
    for (const RibSpot& spot : spots) {
        RibCurve curve;
        curve.radius = spot.inside ? shape.halfWidth - 0.2f : (shape.halfWidth + 0.8f) * spot.size;
        curve.centre = shape.springing * (spot.inside ? 1.0f : spot.size);
        curve.inward = spot.inside ? 0.0f : 1.1f;
        curve.lean = spot.inside ? 0.6f : 2.4f;
        const float thick = 0.62f * spot.size;
        for (int side = 0; side < 2; ++side) {
            curve.foot = spot.feet[side] - kBuried;
            std::vector<glm::vec3> points;
            std::vector<float> radii;
            for (int i = 0; i < kPoints; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kPoints - 1);
                glm::vec3 p = curve.at(t);
                p.x *= side == 0 ? -1.0f : 1.0f;
                points.emplace_back(spot.section * glm::vec4(p, 1.0f));
                // Thick and rounded at the spine, slim in the middle, a little wider at the end.
                radii.push_back(thick * (0.62f + 0.42f * std::exp(-14.0f * t) + 0.26f * std::sin(glm::pi<float>() * std::min(1.25f * t, 1.0f)) + 0.12f * t * t));
            }
            MeshData rib = tube(points, radii, kSides, kBone);
            for (Vertex& v : rib.vertices)
                v.color = glm::mix(kBone, kOldBone, glm::smoothstep(0.45f, 1.0f, v.uv.y / (3.2f * curve.radius))); // stained near the ground
            mesh.append(rib);
        }
        spine.emplace_back(spot.section * glm::vec4(0.0f, curve.centre + curve.radius + (spot.inside ? -0.1f : 0.35f), 0.0f, 1.0f));
        sizes.push_back(spot.size);
    }

    // The spine: a joint over every pair of ribs and smaller ones between them.
    constexpr float kJointLength = 2.35f;
    for (size_t i = 0; i < spine.size(); ++i) {
        const glm::vec3 along = glm::normalize(spine[std::min(i + 1, spine.size() - 1)] - spine[i > 0 ? i - 1 : 0] + glm::vec3(0.0f, 1e-4f, 0.0f));
        const auto put = [&](const glm::vec3& p, const glm::vec3& direction, float size) {
            const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), direction));
            mesh.append(vertebra(size), glm::mat4(glm::vec4(right, 0.0f), glm::vec4(glm::cross(direction, right), 0.0f), glm::vec4(direction, 0.0f), glm::vec4(p, 1.0f)));
        };
        put(spine[i], along, 1.05f * sizes[i]);
        if (i + 1 == spine.size())
            break;
        const float length = glm::distance(spine[i], spine[i + 1]);
        const int between = std::max(static_cast<int>(std::lround(length / kJointLength)) - 1, 0);
        for (int k = 1; k <= between; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(between + 1);
            put(glm::mix(spine[i], spine[i + 1], t), glm::normalize(spine[i + 1] - spine[i]), 0.85f * glm::mix(sizes[i], sizes[i + 1], t));
        }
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
