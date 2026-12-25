#include "core/ModelKit.h"
#include "core/Models.h"
#include "core/Noise.h"
#include "core/Rng.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <tuple>

namespace models {

using namespace kit;

namespace {

constexpr float kBeachTop = 1.4f;
constexpr float kGrassLevel = 2.6f; // a step up from the sand

const glm::vec3 kSand = srgb(0xF4DCA0);
const glm::vec3 kWetSand = srgb(0xC9A46C);
const glm::vec3 kDeepSand = srgb(0x7D8A72);
const glm::vec3 kGrass = srgb(0x7CC24A);
const glm::vec3 kGrassDark = srgb(0x4FA046);
const glm::vec3 kRock = srgb(0xA9958A);

// Heights on rings that follow the outline. Ring r crosses ray s at distance rings[r] * reach[s].
struct PolarField {
    size_t rays = 0;
    float outside = 0.0f;
    std::vector<float> rings;   // 0 (the centre) to 1
    std::vector<float> reach;   // outer edge, per ray
    std::vector<float> heights; // rings.size() * rays

    glm::vec2 direction(size_t ray) const
    {
        const float a = static_cast<float>(ray % rays) / static_cast<float>(rays) * glm::two_pi<float>();
        return {std::sin(a), std::cos(a)};
    }
    glm::vec3 point(size_t ring, size_t ray) const
    {
        const glm::vec2 xz = direction(ray) * (rings[ring] * reach[ray % rays]);
        return {xz.x, heights[index(ring, ray)], xz.y};
    }
    size_t index(size_t ring, size_t ray) const { return ring * rays + ray % rays; }

    // Interpolates on the triangles of the mesh, so that objects stand exactly on it.
    float sample(float x, float z) const
    {
        float turn = std::atan2(x, z) / glm::two_pi<float>();
        turn -= std::floor(turn);
        const size_t ray = std::min(static_cast<size_t>(turn * static_cast<float>(rays)), rays - 1);

        // Weights along the two rays; between them, every ring is a straight line of constant weight sum.
        const glm::vec2 a = direction(ray) * reach[ray], b = direction(ray + 1) * reach[(ray + 1) % rays];
        const float t = ((x * b.y - z * b.x) + (a.x * z - a.y * x)) / (a.x * b.y - a.y * b.x);
        if (!(t < 1.0f))
            return outside;
        size_t outer = 1;
        while (outer + 1 < rings.size() && rings[outer] < t)
            ++outer;

        const glm::vec3 corner = point(outer - 1, ray), opposite = point(outer, ray + 1);
        const auto plane = [&](const glm::vec3& p, const glm::vec3& q, const glm::vec3& r) {
            const glm::vec3 n = glm::cross(q - p, r - p);
            return p.y - (n.x * (x - p.x) + n.z * (z - p.z)) / n.y;
        };
        const float side = (opposite.x - corner.x) * (z - corner.z) - (opposite.z - corner.z) * (x - corner.x);
        // Clockwise of the diagonal seen from above is the triangle that touches the outer ring.
        const glm::vec3 lead = point(outer, ray);
        const float leadSide = (opposite.x - corner.x) * (lead.z - corner.z) - (opposite.z - corner.z) * (lead.x - corner.x);
        if (outer == 1 || side * leadSide >= 0.0f)
            return plane(corner, lead, opposite);
        return plane(corner, opposite, point(outer - 1, ray + 1));
    }
};

// Hills become a few flat steps with steep sides: grass on top, rock on the walls.
float terrace(float h, float steps)
{
    const float scaled = h * steps;
    const float base = std::floor(scaled);
    const float ramp = glm::smoothstep(0.3f, 0.75f, scaled - base);
    return (base + glm::mix(scaled - base, ramp, 0.85f)) / steps;
}

PolarField buildField(const IslandParams& params)
{
    Rng rng(params.seed);
    const float radius = params.radius;
    const int resolution = std::max(params.resolution, 12);

    PolarField field;
    field.outside = -params.baseDepth;
    field.rays = static_cast<size_t>(resolution * 5 / 4);
    const size_t ringCount = static_cast<size_t>(resolution * 2 / 3);
    for (size_t i = 0; i <= ringCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(ringCount);
        field.rings.push_back(std::pow(t, 0.8f)); // finer towards the coast
    }

    std::vector<float> shore(field.rays);
    for (size_t s = 0; s < field.rays; ++s) {
        const glm::vec2 d = field.direction(s);
        const float lobes = fractalNoise(glm::vec3(d * 1.6f, 0.5f), 3, params.seed + 11u);
        shore[s] = radius * (1.0f + 0.42f * lobes);
        field.reach.push_back(shore[s] + std::max(0.25f * radius, 0.65f * params.baseDepth));
    }

    struct Peak { glm::vec2 center; float radius; float height; };
    std::vector<Peak> peaks;
    const float heading = rng.uniform() * glm::two_pi<float>();
    for (int i = 0; i < 3; ++i) {
        const float a = heading + (static_cast<float>(i) + rng.range(-0.25f, 0.25f)) * glm::two_pi<float>() / 3.0f;
        const float distance = radius * (i == 0 ? 0.15f : rng.range(0.3f, 0.42f));
        peaks.push_back({glm::vec2(std::sin(a), std::cos(a)) * distance, radius * rng.range(0.6f, 0.75f), i == 0 ? 1.0f : rng.range(0.35f, 0.7f)});
    }

    const float beach = 0.13f * radius;
    std::vector<float> hills(field.rings.size() * field.rays);
    field.heights.assign(hills.size(), 0.0f);
    float highest = 1e-6f;
    for (size_t r = 0; r < field.rings.size(); ++r)
        for (size_t s = 0; s < field.rays; ++s) {
            const glm::vec3 p = field.point(r, s);
            const glm::vec2 xz(p.x, p.z);
            const float inland = shore[s] - glm::length(xz);
            const float detail = fractalNoise(glm::vec3(xz / radius * 3.5f, 1.5f), 4, params.seed + 23u);
            float h = 0.0f;
            for (const Peak& peak : peaks) {
                const float d = glm::length(xz - peak.center) / peak.radius * (1.0f + 0.9f * detail);
                h = std::max(h, peak.height * (1.0f - glm::smoothstep(0.0f, 1.0f, d)));
            }
            h = std::max(h + 0.2f * detail, 0.0f) * glm::smoothstep(beach * 1.2f, beach * 1.2f + 0.3f * radius, inland);
            hills[field.index(r, s)] = h;
            highest = std::max(highest, h);
        }

    const float top = std::max(params.height, kGrassLevel + 0.5f);
    for (size_t r = 0; r < field.rings.size(); ++r)
        for (size_t s = 0; s < field.rays; ++s) {
            const glm::vec3 p = field.point(r, s);
            const float inland = shore[s] - glm::length(glm::vec2(p.x, p.z));
            float y = 0.0f;
            if (inland < 0.0f) {
                const float t = std::min(-inland / (field.reach[s] - shore[s]), 1.0f);
                y = r + 1 == field.rings.size() ? -params.baseDepth : -params.baseDepth * std::pow(t, 1.4f);
            } else {
                const float wobble = 0.35f * beach * valueNoise(glm::vec3(p.x, 0.0f, p.z) * (5.0f / radius), params.seed + 5u);
                y = kBeachTop * std::min(inland / beach, 1.0f)
                  + (kGrassLevel - kBeachTop) * glm::smoothstep(beach * 0.9f, beach * 1.15f, inland + wobble);
                y += terrace(hills[field.index(r, s)] / highest, 3.0f) * (top - kGrassLevel);
            }
            field.heights[field.index(r, s)] = y;
        }
    return field;
}

// Terrain corner with the signed fields that decide its surface type.
struct Corner {
    glm::vec3 position;
    glm::vec3 normal;
    std::array<float, 3> masks; // positive: grass above sand, cliff, dark grass
};
using Triangle = std::array<Corner, 3>;

// Splits triangles where a mask changes sign, which gives the surface types
// clean outlines instead of the grid's zigzag. The cut point depends only on
// the edge, so neighbours stay joined.
std::vector<Triangle> cutAlong(const std::vector<Triangle>& input, size_t mask)
{
    const auto cut = [mask](const Corner& a, const Corner& b) {
        const auto key = [](const Corner& c) { return std::make_tuple(c.position.x, c.position.y, c.position.z); };
        const Corner& from = key(a) < key(b) ? a : b;
        const Corner& to = key(a) < key(b) ? b : a;
        const float t = std::clamp(from.masks[mask] / (from.masks[mask] - to.masks[mask]), 0.12f, 0.88f);
        Corner c;
        c.position = glm::mix(from.position, to.position, t);
        c.normal = glm::normalize(glm::mix(from.normal, to.normal, t));
        for (size_t i = 0; i < c.masks.size(); ++i)
            c.masks[i] = glm::mix(from.masks[i], to.masks[i], t);
        c.masks[mask] = 0.0f;
        return c;
    };
    std::vector<Triangle> output;
    output.reserve(input.size());
    for (const Triangle& tri : input) {
        std::array<bool, 3> above{};
        for (size_t i = 0; i < 3; ++i)
            above[i] = tri[i].masks[mask] > 0.0f;
        if (above[0] == above[1] && above[1] == above[2]) {
            output.push_back(tri);
            continue;
        }
        size_t lone = 0;
        while (above[lone] == above[(lone + 1) % 3] || above[lone] == above[(lone + 2) % 3])
            ++lone;
        const Corner& a = tri[lone];
        const Corner& b = tri[(lone + 1) % 3];
        const Corner& c = tri[(lone + 2) % 3];
        const Corner ab = cut(a, b), ac = cut(a, c);
        output.push_back({a, ab, ac});
        output.push_back({ab, b, c});
        output.push_back({ab, c, ac});
    }
    return output;
}

glm::vec3 surfaceColor(const Triangle& triangle, const Corner& corner, float baseDepth)
{
    std::array<float, 3> mask{};
    for (const Corner& c : triangle)
        for (size_t i = 0; i < mask.size(); ++i)
            mask[i] += c.masks[i];
    if (mask[1] > 0.0f)
        return kRock;
    if (mask[0] > 0.0f)
        return mask[2] > 0.0f ? kGrassDark : kGrass;
    const float y = corner.position.y;
    const glm::vec3 dry = glm::mix(kWetSand, kSand, glm::smoothstep(0.1f, 0.6f, y));
    return glm::mix(dry, kDeepSand, glm::clamp(-y / baseDepth, 0.0f, 1.0f));
}

} // namespace

Island island(const IslandParams& params)
{
    const auto field = std::make_shared<const PolarField>(buildField(params));
    const size_t rays = field->rays, ringCount = field->rings.size();

    MeshData grid;
    for (size_t r = 0; r < ringCount; ++r)
        for (size_t s = 0; s < rays; ++s)
            grid.vertices.push_back({field->point(r, r == 0 ? 0 : s), {}, {}, {}});
    const auto vertex = [&](size_t r, size_t s) { return static_cast<std::uint32_t>(r == 0 ? 0 : field->index(r, s)); };
    for (size_t r = 0; r + 1 < ringCount; ++r)
        for (size_t s = 0; s < rays; ++s) {
            grid.indices.insert(grid.indices.end(), {vertex(r, s), vertex(r + 1, s), vertex(r + 1, s + 1)});
            if (r > 0)
                grid.indices.insert(grid.indices.end(), {vertex(r, s), vertex(r + 1, s + 1), vertex(r, s + 1)});
        }
    grid.recomputeNormals();

    const auto corner = [&](std::uint32_t index) {
        const Vertex& v = grid.vertices[index];
        const glm::vec3 p = v.position;
        const float patch = fractalNoise(p * glm::vec3(1.0f, 0.4f, 1.0f) * (5.0f / params.radius), 1, params.seed + 41u);
        const float grass = p.y - 0.5f * (kBeachTop + kGrassLevel);
        // Cliffs and patches fade out before the beach, so their cuts never reach the sand.
        return Corner{p, v.normal, {grass, std::min(0.8f - v.normal.y, (p.y - kGrassLevel - 0.4f) * 0.2f),
                                    std::min(patch - 0.3f, (p.y - kGrassLevel) * 0.2f)}};
    };
    std::vector<Triangle> triangles;
    for (size_t i = 0; i < grid.indices.size(); i += 3)
        triangles.push_back({corner(grid.indices[i]), corner(grid.indices[i + 1]), corner(grid.indices[i + 2])});
    for (size_t mask = 0; mask < 3; ++mask)
        triangles = cutAlong(triangles, mask);

    Island result;
    MeshData& mesh = result.mesh;
    std::map<std::tuple<float, float, float, float, float, float>, std::uint32_t> merged;
    const auto emit = [&](const glm::vec3& position, const glm::vec3& normal, const glm::vec3& color) {
        const auto [it, inserted] = merged.emplace(std::make_tuple(position.x, position.y, position.z, color.r, color.g, color.b),
                                                   static_cast<std::uint32_t>(mesh.vertices.size()));
        if (inserted)
            mesh.vertices.push_back({position, normal, glm::vec2(position.x, position.z) * 0.1f, color});
        mesh.indices.push_back(it->second);
    };
    for (const Triangle& tri : triangles)
        for (const Corner& c : tri)
            emit(c.position, c.normal, surfaceColor(tri, c, params.baseDepth));

    // Flat underside, which rests on the sea floor.
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    const glm::vec3 down(0.0f, -1.0f, 0.0f);
    mesh.vertices.push_back({{0.0f, -params.baseDepth, 0.0f}, down, {}, kDeepSand});
    for (size_t s = 0; s < rays; ++s)
        mesh.vertices.push_back({field->point(ringCount - 1, s), down, {}, kDeepSand});
    for (std::uint32_t s = 0; s < rays; ++s)
        mesh.indices.insert(mesh.indices.end(), {base, base + 1 + (s + 1) % static_cast<std::uint32_t>(rays), base + 1 + s});

    result.height = [field](float x, float z) { return field->sample(x, z); };
    return result;
}

MeshData seaFloor(float halfSize, float y, unsigned seed)
{
    constexpr std::uint32_t kCells = 96;
    const glm::vec3 light = srgb(0xD9C08A);
    const glm::vec3 dark = srgb(0xB59A6C);
    MeshData mesh;
    for (std::uint32_t j = 0; j <= kCells; ++j)
        for (std::uint32_t i = 0; i <= kCells; ++i) {
            const glm::vec2 t = glm::vec2(static_cast<float>(i), static_cast<float>(j)) / static_cast<float>(kCells);
            const glm::vec2 p = (t * 2.0f - 1.0f) * halfSize;
            const float dune = 0.5f + 0.5f * fractalNoise({p.x * 0.03f, p.y * 0.05f, 0.5f}, 3, seed);
            mesh.vertices.push_back({{p.x, y + dune * 1.2f, p.y}, {}, p * 0.1f, glm::mix(dark, light, glm::smoothstep(0.35f, 0.65f, dune))});
        }
    for (std::uint32_t j = 0; j < kCells; ++j)
        for (std::uint32_t i = 0; i < kCells; ++i) {
            const std::uint32_t a = j * (kCells + 1) + i, b = a + 1, c = b + kCells + 1, d = a + kCells + 1;
            mesh.indices.insert(mesh.indices.end(), {a, d, c, a, c, b});
        }
    mesh.recomputeNormals();
    return mesh;
}

} // namespace models
