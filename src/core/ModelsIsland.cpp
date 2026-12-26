#include "core/ModelKit.h"
#include "core/Models.h"
#include "core/Noise.h"
#include "core/Rng.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <tuple>
#include <utility>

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
const glm::vec3 kTrackBed = srgb(0xCBA777);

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

// A terrace around the middle, as high as the highest ground there, with steep sides and a ragged outline.
void levelMiddle(PolarField& field, const IslandParams& params)
{
    float level = 0.0f;
    const auto eachPoint = [&field](const auto& use) {
        for (size_t r = 0; r < field.rings.size(); ++r)
            for (size_t s = 0; s < field.rays; ++s)
                use(field.point(r, s), field.heights[field.index(r, s)]);
    };
    eachPoint([&](const glm::vec3& p, float y) {
        if (glm::length(glm::vec2(p.x, p.z)) < params.plateau)
            level = std::max(level, y);
    });
    eachPoint([&](const glm::vec3& p, float& y) {
        const float outline = params.plateau * (1.0f + 0.3f * fractalNoise(glm::vec3(p.x, 0.0f, p.z) * (1.6f / params.plateau), 2, params.seed + 61u));
        y = glm::mix(level, y, glm::smoothstep(0.0f, 0.45f * params.plateau, glm::length(glm::vec2(p.x, p.z)) - outline));
    });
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
    if (params.plateau > 0.0f)
        levelMiddle(field, params);
    return field;
}

// Terrain corner with the signed fields that decide its surface type.
struct Corner {
    glm::vec3 position;
    glm::vec3 normal;
    std::array<float, 4> masks; // positive: grass above sand, cliff, dark grass, track bed

    static Corner between(const Corner& a, const Corner& b, float t)
    {
        Corner c;
        c.position = glm::mix(a.position, b.position, t);
        c.normal = glm::normalize(glm::mix(a.normal, b.normal, t));
        for (size_t i = 0; i < c.masks.size(); ++i)
            c.masks[i] = glm::mix(a.masks[i], b.masks[i], t);
        return c;
    }
};
using Triangle = std::array<Corner, 3>;

// Splits triangles at the points that cut() finds on their edges: a fraction between
// 0 and 1, or a negative number for an edge that stays whole. The ends always come in the
// same order, so triangles with a common edge split it at the same point and stay joined.
template <class C, class Cut>
void splitTriangles(std::vector<std::array<C, 3>>& triangles, const Cut& cut)
{
    const size_t count = triangles.size();
    for (size_t t = 0; t < count; ++t) {
        const std::array<C, 3> tri = triangles[t];
        std::array<bool, 3> split{};
        std::array<C, 3> middle; // on the edge from corner i to the next
        size_t splits = 0;
        for (size_t i = 0; i < 3; ++i) {
            const C& p = tri[i];
            const C& q = tri[(i + 1) % 3];
            const bool ordered = std::tie(p.position.x, p.position.y, p.position.z) < std::tie(q.position.x, q.position.y, q.position.z);
            const C& a = ordered ? p : q;
            const C& b = ordered ? q : p;
            const float where = cut(a, b);
            split[i] = where > 0.0f;
            if (split[i]) {
                middle[i] = C::between(a, b, where);
                ++splits;
            }
        }
        if (splits == 0)
            continue;
        if (splits == 1) {
            const size_t i = split[0] ? 0 : split[1] ? 1 : 2;
            triangles[t] = {tri[i], middle[i], tri[(i + 2) % 3]};
            triangles.push_back({middle[i], tri[(i + 1) % 3], tri[(i + 2) % 3]});
        } else if (splits == 2) {
            size_t lone = 0; // both edges at this corner are split
            while (!split[lone] || !split[(lone + 2) % 3])
                ++lone;
            const C& b = tri[(lone + 1) % 3];
            const C& c = tri[(lone + 2) % 3];
            const C& ab = middle[lone];
            const C& ca = middle[(lone + 2) % 3];
            triangles[t] = {tri[lone], ab, ca};
            triangles.push_back({ab, b, c});
            triangles.push_back({ab, c, ca});
        } else {
            triangles[t] = {middle[0], middle[1], middle[2]};
            for (size_t i = 0; i < 3; ++i)
                triangles.push_back({tri[i], middle[i], middle[(i + 2) % 3]});
        }
    }
}

// Splits triangles where a mask changes sign, which gives the surface types
// clean outlines instead of the grid's zigzag.
void cutAlong(std::vector<Triangle>& triangles, size_t mask)
{
    splitTriangles(triangles, [mask](const Corner& a, const Corner& b) {
        const float from = a.masks[mask], to = b.masks[mask];
        return (from > 0.0f) == (to > 0.0f) ? -1.0f : std::clamp(from / (from - to), 0.12f, 0.88f);
    });
}

glm::vec3 surfaceColor(const Triangle& triangle, const Corner& corner, float baseDepth)
{
    std::array<float, 4> mask{};
    for (const Corner& c : triangle)
        for (size_t i = 0; i < mask.size(); ++i)
            mask[i] += c.masks[i];
    if (mask[3] > 0.0f)
        return kTrackBed;
    if (mask[1] > 0.0f)
        return kRock;
    if (mask[0] > 0.0f)
        return mask[2] > 0.0f ? kGrassDark : kGrass;
    const float y = corner.position.y;
    const glm::vec3 dry = glm::mix(kWetSand, kSand, glm::smoothstep(0.1f, 0.6f, y));
    return glm::mix(dry, kDeepSand, glm::clamp(-y / baseDepth, 0.0f, 1.0f));
}

// Numbers keys in the order in which they first appear. An open hash table, because the
// ground is built again for every step in which a control point is dragged.
template <size_t N>
class Numbering {
public:
    using Key = std::array<float, N>;

    Numbering() : m_slots(1024, kFree) {}

    // The number of the key, and whether it is a new one.
    std::pair<std::uint32_t, bool> add(const Key& key)
    {
        if (4 * m_keys.size() > 3 * m_slots.size())
            grow();
        size_t slot = slotOf(key);
        for (; m_slots[slot] != kFree; slot = (slot + 1) & (m_slots.size() - 1)) {
            if (m_keys[m_slots[slot]] == key)
                return {m_slots[slot], false};
        }
        m_slots[slot] = static_cast<std::uint32_t>(m_keys.size());
        m_keys.push_back(key);
        return {m_slots[slot], true};
    }

private:
    static constexpr std::uint32_t kFree = 0xFFFFFFFFu;

    size_t slotOf(const Key& key) const
    {
        std::uint32_t hash = 2166136261u;
        for (const float value : key) {
            const float number = value + 0.0f; // one kind of zero, as the comparison knows only one
            std::uint32_t bits = 0;
            std::memcpy(&bits, &number, sizeof(bits));
            hash = (hash ^ bits) * 16777619u;
            hash ^= hash >> 15;
        }
        return hash & (m_slots.size() - 1);
    }
    void grow()
    {
        m_slots.assign(2 * m_slots.size(), kFree);
        for (size_t i = 0; i < m_keys.size(); ++i) {
            size_t slot = slotOf(m_keys[i]);
            while (m_slots[slot] != kFree)
                slot = (slot + 1) & (m_slots.size() - 1);
            m_slots[slot] = static_cast<std::uint32_t>(i);
        }
    }

    std::vector<Key> m_keys;
    std::vector<std::uint32_t> m_slots; // their number is a power of two
};

// Turns triangles of ground into coloured mesh triangles.
class GroundPainter {
public:
    GroundPainter(const IslandParams& params, MeshData& mesh)
        : m_params(params), m_mesh(mesh), m_firstVertex(static_cast<std::uint32_t>(mesh.vertices.size()))
    {
    }

    // bed is positive on the track bed.
    Corner corner(const glm::vec3& p, const glm::vec3& normal, float bed) const
    {
        const float patch = fractalNoise(p * glm::vec3(1.0f, 0.4f, 1.0f) * (5.0f / m_params.radius), 1, m_params.seed + 41u);
        const float grass = p.y - 0.5f * (kBeachTop + kGrassLevel);
        // Cliffs and patches fade out before the beach, so their cuts never reach the sand.
        return Corner{p, normal, {grass, std::min(0.8f - normal.y, (p.y - kGrassLevel - 0.4f) * 0.2f),
                                  std::min(patch - 0.3f, (p.y - kGrassLevel) * 0.2f), bed}};
    }

    void paint(const Triangle& triangle)
    {
        m_pieces.assign(1, triangle);
        for (size_t mask = 0; mask < 3; ++mask)
            cutAlong(m_pieces, mask);
        for (const Triangle& piece : m_pieces)
            for (const Corner& c : piece)
                emit(c, surfaceColor(piece, c, m_params.baseDepth));
    }

private:
    void emit(const Corner& c, const glm::vec3& color)
    {
        const glm::vec3& p = c.position;
        const auto [number, isNew] = m_known.add({p.x, p.y, p.z, color.r, color.g, color.b});
        if (isNew)
            m_mesh.vertices.push_back({p, c.normal, glm::vec2(p.x, p.z) * 0.1f, color});
        m_mesh.indices.push_back(m_firstVertex + number);
    }

    const IslandParams& m_params;
    MeshData& m_mesh;
    std::vector<Triangle> m_pieces;
    Numbering<6> m_known;
    std::uint32_t m_firstVertex = 0;
};

// A corner of the ground while it is being reshaped.
struct Site {
    glm::vec3 position; // y is the natural height until the ground has been moved
    float bed = 0.0f;    // GroundEdit::Levels::bed
    float excess = 0.0f; // how much higher the raised ground is than the cut
    std::int64_t gridVertex = -1;

    static Site between(const Site& a, const Site& b, float t)
    {
        Site s;
        s.position = glm::mix(a.position, b.position, t);
        s.bed = glm::mix(a.bed, b.bed, t);
        s.excess = glm::mix(a.excess, b.excess, t);
        return s;
    }
};
using SiteTriangle = std::array<Site, 3>;

glm::vec2 planar(const glm::vec3& p)
{
    return {p.x, p.z};
}

// Where the edge from a to b crosses the line, as a fraction of the edge; negative when it does not.
float crossing(const glm::vec2& a, const glm::vec2& b, const GroundEdit::Line& line)
{
    const auto cross2 = [](const glm::vec2& u, const glm::vec2& v) { return u.x * v.y - u.y * v.x; };
    const glm::vec2 edge = b - a, along = line[1] - line[0];
    const float before = cross2(along, a - line[0]), after = cross2(along, b - line[0]);
    const float closest = 5e-5f * glm::dot(along, along); // a corner nearer than this lies on the line
    if (std::abs(before) < closest || std::abs(after) < closest || (before > 0.0f) == (after > 0.0f))
        return -1.0f;
    const float t = before / (before - after);
    const float s = glm::dot(a + t * edge - line[0], along) / glm::dot(along, along);
    return s > 0.0f && s < 1.0f ? t : -1.0f;
}

} // namespace

struct IslandGrid {
    IslandParams params;
    PolarField field;
    MeshData ground;                      // without surface types; the grid of the field
    std::vector<std::uint32_t> firstIndex; // of each ground triangle in the finished mesh, plus the end
};

Island island(const IslandParams& params)
{
    const auto shared = std::make_shared<IslandGrid>();
    shared->params = params;
    shared->field = buildField(params);
    const PolarField* field = &shared->field;
    const size_t rays = field->rays, ringCount = field->rings.size();

    MeshData& grid = shared->ground;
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

    Island result;
    MeshData& mesh = result.mesh;
    GroundPainter painter(params, mesh);
    for (size_t i = 0; i < grid.indices.size(); i += 3) {
        Triangle triangle;
        for (size_t j = 0; j < 3; ++j) {
            const Vertex& v = grid.vertices[grid.indices[i + j]];
            triangle[j] = painter.corner(v.position, v.normal, -1.0f);
        }
        shared->firstIndex.push_back(static_cast<std::uint32_t>(mesh.indices.size()));
        painter.paint(triangle);
    }
    shared->firstIndex.push_back(static_cast<std::uint32_t>(mesh.indices.size()));

    // Flat underside, which rests on the sea floor.
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    const glm::vec3 down(0.0f, -1.0f, 0.0f);
    mesh.vertices.push_back({{0.0f, -params.baseDepth, 0.0f}, down, {}, kDeepSand});
    for (size_t s = 0; s < rays; ++s)
        mesh.vertices.push_back({field->point(ringCount - 1, s), down, {}, kDeepSand});
    for (std::uint32_t s = 0; s < rays; ++s)
        mesh.indices.insert(mesh.indices.end(), {base, base + 1 + (s + 1) % static_cast<std::uint32_t>(rays), base + 1 + s});

    result.reach = *std::max_element(field->reach.begin(), field->reach.end());
    result.grid = shared;
    result.height = [shared](float x, float z) { return shared->field.sample(x, z); };
    return result;
}

MeshData reshapeIsland(const Island& island, const GroundEdit& edit)
{
    const IslandGrid& grid = *island.grid;
    const MeshData& ground = grid.ground;
    const size_t triangleCount = ground.indices.size() / 3;

    // Every corner belongs to about six triangles, so the levels are kept. They are the same for all
    // triangles of a zone.
    Numbering<3> places;
    std::vector<GroundEdit::Levels> known;
    const auto levelsAt = [&](const glm::vec3& p, std::uint32_t zone) -> const GroundEdit::Levels& {
        const auto [number, isNew] = places.add({p.x, p.z, static_cast<float>(zone)});
        if (isNew)
            known.push_back(edit.levels(planar(p), p.y, zone));
        return known[number];
    };

    // Triangles with a changed corner get a new shape. Their neighbours are built again as well,
    // because their normals change; the corners beyond keep position and normal and join the old mesh.
    enum : char { kUntouched, kMoved, kBent };
    std::vector<char> state(ground.vertices.size(), kUntouched);
    bool any = false;
    for (size_t i = 0; i < state.size(); ++i) {
        const glm::vec3& p = ground.vertices[i].position;
        if (levelsAt(p, edit.zone(planar(p))).changed) {
            state[i] = kMoved;
            any = true;
        }
    }
    if (!any)
        return island.mesh;
    const auto corners = [&](size_t t) { return &ground.indices[3 * t]; };
    for (size_t t = 0; t < triangleCount; ++t) {
        const std::uint32_t* c = corners(t);
        if (state[c[0]] == kMoved || state[c[1]] == kMoved || state[c[2]] == kMoved) {
            for (size_t j = 0; j < 3; ++j)
                state[c[j]] = std::max(state[c[j]], static_cast<char>(state[c[j]] == kMoved ? kMoved : kBent));
        }
    }

    MeshData mesh;
    mesh.vertices = island.mesh.vertices;
    mesh.indices.reserve(island.mesh.indices.size());
    std::vector<SiteTriangle> moved;
    std::vector<SiteTriangle> pieces;
    const auto forLevels = [&](const auto& use) {
        for (SiteTriangle& piece : pieces) {
            const std::uint32_t zone = edit.zone(planar(piece[0].position + piece[1].position + piece[2].position) / 3.0f);
            for (Site& s : piece)
                use(s, levelsAt(s.position, zone));
        }
    };
    for (size_t t = 0; t < triangleCount; ++t) {
        const std::uint32_t* c = corners(t);
        if (state[c[0]] == kUntouched && state[c[1]] == kUntouched && state[c[2]] == kUntouched) {
            const auto first = island.mesh.indices.begin();
            mesh.indices.insert(mesh.indices.end(), first + grid.firstIndex[t], first + grid.firstIndex[t + 1]);
            continue;
        }
        SiteTriangle triangle;
        for (size_t j = 0; j < 3; ++j) {
            triangle[j].position = ground.vertices[c[j]].position;
            triangle[j].gridVertex = c[j];
        }
        // Clean edges along the steps in the ground, along the foot and along the top of the cuttings.
        pieces.assign(1, triangle);
        for (const GroundEdit::Line& face : edit.faces())
            splitTriangles(pieces, [&face](const Site& a, const Site& b) { return crossing(planar(a.position), planar(b.position), face); });
        forLevels([](Site& s, const GroundEdit::Levels& levels) { s.bed = levels.bed; });
        splitTriangles(pieces, [](const Site& a, const Site& b) {
            return (a.bed > 0.0f) == (b.bed > 0.0f) ? -1.0f : std::clamp(a.bed / (a.bed - b.bed), 0.05f, 0.95f);
        });
        forLevels([](Site& s, const GroundEdit::Levels& levels) { s.excess = levels.raised - levels.cut; });
        splitTriangles(pieces, [](const Site& a, const Site& b) {
            return (a.excess > 0.0f) == (b.excess > 0.0f) ? -1.0f : std::clamp(a.excess / (a.excess - b.excess), 0.05f, 0.95f);
        });
        forLevels([](Site& s, const GroundEdit::Levels& levels) {
            s.excess = levels.raised - levels.cut;
            s.position.y = std::min(levels.raised, levels.cut);
        });
        moved.insert(moved.end(), pieces.begin(), pieces.end());
    }

    // Smooth normals over the new ground. The two levels at a face have different positions, so it stays sharp.
    Numbering<3> points;
    std::vector<std::uint32_t> pointOf;
    std::vector<glm::vec3> normals;
    for (const SiteTriangle& piece : moved) {
        const glm::vec3 n = glm::cross(piece[1].position - piece[0].position, piece[2].position - piece[0].position);
        for (const Site& s : piece) {
            const auto [number, isNew] = points.add({s.position.x, s.position.y, s.position.z});
            if (isNew)
                normals.emplace_back(0.0f);
            normals[number] += n;
            pointOf.push_back(number);
        }
    }
    GroundPainter painter(grid.params, mesh);
    std::vector<Corner> finished(normals.size());
    std::vector<char> isFinished(normals.size(), 0);
    for (size_t t = 0; t < moved.size(); ++t) {
        Triangle triangle;
        for (size_t j = 0; j < 3; ++j) {
            const Site& s = moved[t][j];
            const std::uint32_t point = pointOf[3 * t + j];
            if (!isFinished[point]) {
                isFinished[point] = 1;
                glm::vec3 normal = normals[point];
                const float length = glm::length(normal);
                normal = length > 1e-12f ? normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
                if (s.gridVertex >= 0 && state[static_cast<size_t>(s.gridVertex)] == kUntouched)
                    normal = ground.vertices[static_cast<size_t>(s.gridVertex)].normal;
                finished[point] = painter.corner(s.position, normal, -1.0f);
            }
            triangle[j] = finished[point];
            triangle[j].masks[3] = s.excess > -0.3f ? -s.bed : -1.0f;
        }
        painter.paint(triangle);
    }

    // The underside does not change.
    mesh.indices.insert(mesh.indices.end(), island.mesh.indices.begin() + grid.firstIndex.back(), island.mesh.indices.end());
    return mesh;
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
