#include "world/TrackSupports.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace {

const glm::vec3 kTimber(0.36f, 0.22f, 0.12f);
const glm::vec3 kThinTimber(0.31f, 0.185f, 0.105f);
const glm::vec3 kStone(0.40f, 0.31f, 0.27f);
const glm::vec3 kUp(0.0f, 1.0f, 0.0f);

constexpr float kBelow = 1.5f;      // from the top of the rails to the middle of the cap, which lies under the ties
constexpr float kMinUp = 0.5f;      // steeper track needs no support
constexpr float kOverhead = -0.7f;  // the top of a loop or a roll, which hangs from a frame
constexpr float kMinHeight = 2.0f;  // of the cap above the ground
constexpr float kStep = 2.0f;       // between the samples of the track
constexpr float kOwnTrack = 12.0f;  // arc length either side that belongs to a support
constexpr float kLean = 0.09f;      // outward run of a leg per unit of height
constexpr float kFree = 0.5f;       // left between a timber and the room of a train
constexpr float kNarrowest = 1.5f;  // offset of a leg from the middle of the track
constexpr float kWidest = 16.0f;
constexpr float kBuried = 0.9f;     // of a leg that stands on an island
constexpr float kLongestGap = 1.5f; // between supports, in units of their normal spacing

glm::vec2 planar(const glm::vec3& p)
{
    return {p.x, p.z};
}

float wrapped(float s, float length)
{
    s = std::fmod(s, length);
    return s < 0.0f ? s + length : s;
}

// A timber with a rectangular section. facing is the direction across which half.y is measured, half.x
// lies at right angles to it.
void addTimber(MeshData& mesh, const glm::vec3& from, const glm::vec3& to, const glm::vec3& facing, const glm::vec2& half, const glm::vec3& color)
{
    const glm::vec3 run = to - from;
    const float length = glm::length(run);
    const glm::vec3 across = glm::cross(facing, run);
    if (length < 0.05f || glm::length(across) < 1e-4f * length)
        return;
    const glm::vec3 axis = run / length;
    const glm::vec3 x = glm::normalize(across);
    const glm::vec3 y = glm::cross(axis, x);
    const auto face = [&](const glm::vec3& center, const glm::vec3& u, const glm::vec3& v, const glm::vec3& normal, const glm::vec2& size) {
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back({center - u - v, normal, {0.0f, 0.0f}, color});
        mesh.vertices.push_back({center + u - v, normal, {size.x, 0.0f}, color});
        mesh.vertices.push_back({center + u + v, normal, {size.x, size.y}, color});
        mesh.vertices.push_back({center - u + v, normal, {0.0f, size.y}, color});
        mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    };
    const glm::vec3 middle = 0.5f * (from + to), along = 0.5f * run, dx = half.x * x, dy = half.y * y;
    face(middle + dx, dy, along, x, {2.0f * half.y, length});
    face(middle - dx, -dy, along, -x, {2.0f * half.y, length});
    face(middle + dy, -dx, along, y, {2.0f * half.x, length});
    face(middle - dy, dx, along, -y, {2.0f * half.x, length});
    face(to, dx, dy, axis, 2.0f * half);
    face(from, -dx, dy, -axis, 2.0f * half);
}

} // namespace

bool ClearSpace::meets(const glm::vec3& from, const glm::vec3& to, float radius) const
{
    const auto local = [this](const glm::vec3& p) {
        const glm::vec3 d = p - frame.position;
        return glm::vec3(glm::dot(d, frame.right), glm::dot(d, frame.up), glm::dot(d, frame.tangent));
    };
    const glm::vec3 a = local(from), b = local(to);
    float begin = 0.0f, end = 1.0f; // the part of the bar that is inside all planes looked at so far
    const auto inside = [&](const glm::vec3& normal, float limit) {
        const float before = glm::dot(normal, a) - limit - radius, after = glm::dot(normal, b) - limit - radius;
        if (before > 0.0f && after > 0.0f)
            return false;
        if (before > 0.0f)
            begin = std::max(begin, before / (before - after));
        else if (after > 0.0f)
            end = std::min(end, before / (before - after));
        return begin < end;
    };
    if (!inside({0.0f, 0.0f, 1.0f}, halfLength) || !inside({0.0f, 0.0f, -1.0f}, halfLength) ||
        !inside({0.0f, -1.0f, 0.0f}, -section[0].y) || !inside({0.0f, 1.0f, 0.0f}, section[2].y))
        return false;
    for (size_t i = 0; i < 2; ++i) {
        const glm::vec2 edge = section[i + 1] - section[i];
        const glm::vec2 n = glm::normalize(glm::vec2(edge.y, -edge.x));
        const float limit = glm::dot(n, section[i]);
        if (!inside({n.x, n.y, 0.0f}, limit) || !inside({-n.x, n.y, 0.0f}, limit))
            return false;
    }
    return true;
}

std::vector<ClearSpace> trainRooms(const std::vector<Frame>& frames, float spacing)
{
    // Measured on the models: the locomotive is widest at its cylinders, the gun when it points sideways,
    // and it is highest when it points up.
    constexpr float kHalf = 4.15f, kShoulder = 9.6f, kTopHalf = 2.7f, kTop = 13.35f, kBottom = -1.15f;
    constexpr float kEnd = 6.3f;       // from the middle of a car to its furthest point
    constexpr float kOverhang = 15.5f; // (6.3^2 - 3^2) / 2, with the bogies 3 from the middle
    const size_t n = frames.size();
    std::vector<glm::vec3> bends(n); // sideways, upwards and around the track, per unit
    for (size_t i = 0; i < n; ++i) {
        const Frame& before = frames[(i + n - 1) % n];
        const Frame& after = frames[(i + 1) % n];
        const glm::vec3 turn = (after.tangent - before.tangent) / (2.0f * spacing);
        bends[i] = {std::abs(glm::dot(turn, frames[i].right)), std::abs(glm::dot(turn, frames[i].up)),
                    std::abs(glm::dot(after.up - before.up, frames[i].right)) / (2.0f * spacing)};
    }
    std::vector<ClearSpace> rooms(n);
    const size_t reach = std::min(static_cast<size_t>(std::ceil(kEnd / spacing)), n);
    for (size_t i = 0; i < n; ++i) {
        glm::vec3 bend(0.0f); // a car that passes here also stands on the track next to it
        for (size_t k = 0; k <= 2 * reach; ++k)
            bend = glm::max(bend, bends[(i + n + k - reach) % n]);
        const auto wide = [&](float half, float height) { return half + kOverhang * bend.x + kEnd * bend.z * height; };
        ClearSpace& room = rooms[i];
        room.frame = frames[i];
        room.halfLength = 0.5f * spacing;
        room.section = {{{wide(kHalf, 2.0f), kBottom - 5.0f * bend.y},
                         {wide(kHalf, kShoulder), kShoulder},
                         {wide(kTopHalf, kTop), kTop + kOverhang * bend.y}}};
    }
    return rooms;
}

void SupportLand::add(const Earthworks& works, const glm::vec3& origin, float reach, float lighthouse)
{
    constexpr float kDeep = -30.0f; // under the ground everywhere
    m_islands.push_back({&works, origin, reach});
    if (lighthouse > 0.0f && works.leavesLighthouse(lighthouse)) {
        const float radius = 0.19f * lighthouse; // of its footing
        ClearSpace tower;
        tower.frame.position = origin + glm::vec3(0.0f, works.height(glm::vec2(0.0f)), 0.0f);
        tower.halfLength = radius;
        tower.section = {{{radius, kDeep}, {radius, 0.75f * lighthouse}, {0.5f * radius, 1.05f * lighthouse}}};
        m_buildings.push_back(tower);
    }
    const models::TunnelShape& shape = works.shape();
    for (const Earthworks::Tunnel& tunnel : works.tunnels()) {
        for (const Earthworks::Portal& portal : tunnel.portals) {
            ClearSpace rock;
            const glm::mat4 m = portal.matrix();
            rock.frame = {origin + portal.position, glm::vec3(m[2]), kUp, glm::vec3(m[0])};
            rock.halfLength = 2.5f;
            const float foot = shape.shoulder + shape.parapet - shape.floor + 0.6f; // its sides fall by one per unit
            rock.section = {{{foot, kDeep}, {foot, shape.floor}, {shape.shoulder + 0.6f, portal.stretch * shape.parapet + 0.6f}}};
            m_buildings.push_back(rock);
        }
        for (const models::RibSpot& rib : works.ribs(tunnel)) {
            if (rib.inside)
                continue;
            constexpr float kThick = 1.0f;
            const float half = (shape.halfWidth + 0.8f) * rib.size + kThick;
            const glm::vec3 along(rib.section[2]);
            ClearSpace arch;
            // The feet trail behind the crown.
            arch.frame = {origin + glm::vec3(rib.section[3]) - 0.7f * along, along, glm::normalize(glm::vec3(rib.section[1])), glm::vec3(rib.section[0])};
            arch.halfLength = 2.5f;
            arch.section = {{{half, std::min(rib.feet[0], rib.feet[1]) - 1.0f},
                             {half, shape.springing * rib.size + 3.0f},
                             {0.45f * half, shape.crown() * rib.size + 3.0f}}};
            m_buildings.push_back(arch);
        }
    }
}

float SupportLand::height(const glm::vec2& p) const
{
    float highest = -1000.0f;
    for (const Island& island : m_islands) {
        const glm::vec2 d = p - planar(island.origin);
        if (glm::dot(d, d) < island.reach * island.reach)
            highest = std::max(highest, island.origin.y + island.works->height(d));
    }
    return highest;
}

namespace {

// Plans the bents of a track and puts their timbers together. A bent is a frame of two legs across
// the track. Its plane has the coordinates x (sideways from the track) and y (height).
class Trestles {
public:
    Trestles(const Track& track, const TrackMeshOptions& options);
    TrackSupports build();

private:
    struct Leg {
        float offset = 0.0f; // from the middle at the height of the uppermost seat
        float lean = 0.0f;   // outwards per unit of height
        float foot = 0.0f;   // height
    };
    // Where a stretch of track rests on a bent.
    struct Seat {
        float s = 0.0f;
        float x = 0.0f;
        float y = 0.0f;      // of the cap under the ties
        float slope = 0.0f;  // of the cap
        float girder = 0.0f; // height of the beam from leg to leg that carries the cap, where the legs stand wide
    };
    struct Bent {
        glm::vec3 origin{0.0f}; // x = 0; its height is that of the uppermost seat
        glm::vec3 side{0.0f};
        glm::vec3 along{0.0f};
        std::array<Leg, 2> legs; // left, right
        bool wide = false;       // more than the cap alone can carry
        float strength = 0.4f;   // half the width of a leg
        std::vector<Seat> seats;         // from the top down
        std::vector<glm::vec2> openings; // heights (from, to) between the legs that a lower train needs, from the top down
        float cost = 0.0f;       // how far it is from the plain bent
    };
    // The room of a lower train or a building, seen in the plane of a bent.
    struct Obstacle {
        const ClearSpace* space = nullptr;
        float s = -1.0f; // on the track, negative for a building
        bool own = false; // it hangs from this bent
        std::array<glm::vec2, 12> corners;
        glm::vec2 lo{0.0f};
        glm::vec2 hi{0.0f};
    };
    struct Run { // a stretch that needs supports
        float begin = 0.0f;
        float length = 0.0f;
    };

    std::vector<Run> runs(const std::vector<char>& wanted) const;
    float apart(float a, float b) const; // along the track, the short way round
    float ground(const glm::vec2& p) const { return m_options.land ? std::max(m_options.land->height(p), m_options.supportBaseY) : m_options.supportBaseY; }
    bool missing(float s) const { return m_options.inGap(m_track, s, 1.0f); }

    std::optional<Bent> plan(float s);
    void findObstacles(const Bent& bent, float s);
    bool chooseLegs(Bent& bent) const;
    void findFoot(const Bent& bent, float sign, Leg& leg) const;
    void findSeats(Bent& bent) const;
    void findOpenings(Bent& bent) const;
    bool blocked(const glm::vec3& from, const glm::vec3& to, float radius, float ownS) const;
    void accept(const Bent& bent);

    static glm::vec3 at(const Bent& bent, float x, float y) { return {bent.origin.x + x * bent.side.x, y, bent.origin.z + x * bent.side.z}; }
    static float legX(const Bent& bent, size_t leg, float y);
    static glm::vec3 legPoint(const Bent& bent, size_t leg, float y) { return at(bent, legX(bent, leg, y), y); }
    void addBent(const Bent& bent);
    void addLeg(const Bent& bent, const glm::vec3& head, const glm::vec3& foot, float half);
    void addProps(const Bent& bent, float high);
    void addSeat(const Bent& bent, const Seat& seat);
    void brace(const Bent& bent, float low, float high, const Seat* seat, bool grounded);
    void addChecked(const Bent& bent, const glm::vec3& from, const glm::vec3& to, float half, const glm::vec3& color);

    const Track& m_track;
    const TrackMeshOptions& m_options;
    float m_spacing = 0.0f; // of the supports
    float m_step = 0.0f;    // of the samples
    float m_normal = 0.0f;  // offset of a leg of the plain bent
    std::vector<Frame> m_frames;
    std::vector<glm::vec2> m_spots; // the same seen from above
    std::vector<ClearSpace> m_rooms;
    std::vector<char> m_needy;   // wants a support
    std::vector<char> m_overhead;
    std::vector<char> m_covered; // by a hill: a tunnel
    // Of the bent that is planned or built at the moment.
    std::vector<float> m_depths; // of every sample behind its plane
    std::vector<Obstacle> m_obstacles;
    std::vector<float> m_places;
    MeshData m_mesh;
};

Trestles::Trestles(const Track& track, const TrackMeshOptions& options)
    : m_track(track), m_options(options), m_spacing(options.supportSpacing * coarseness(track)), m_normal(0.5f * options.gauge)
{
    constexpr float kHill = 9.0f; // so much ground above the rails means a tunnel
    const int count = evenCount(track.length(), kStep * coarseness(track));
    m_step = track.length() / static_cast<float>(count);
    for (int i = 0; i < count; ++i)
        m_frames.push_back(track.frameAt(static_cast<float>(i) * m_step));
    m_depths.resize(m_frames.size());
    m_rooms = trainRooms(m_frames, m_step);
    for (const Frame& f : m_frames) {
        m_spots.push_back(planar(f.position));
        const float land = ground(planar(f.position));
        const float lowest = f.position.y - kBelow * f.up.y - std::abs(f.right.y) * m_normal;
        m_covered.push_back(land > f.position.y + kHill);
        m_needy.push_back(f.up.y >= kMinUp && glm::length(planar(f.right)) >= 0.1f && lowest - land >= kMinHeight);
        m_overhead.push_back(f.up.y <= kOverhead && glm::length(planar(f.right)) >= 0.1f);
    }
}

float Trestles::apart(float a, float b) const
{
    const float d = std::abs(a - b);
    return std::min(d, m_track.length() - d);
}

std::vector<Trestles::Run> Trestles::runs(const std::vector<char>& wanted) const
{
    const size_t n = wanted.size();
    const auto gap = static_cast<size_t>(std::find(wanted.begin(), wanted.end(), char(0)) - wanted.begin());
    if (gap == n)
        return {{0.0f, m_track.length()}};
    std::vector<Run> result;
    for (size_t k = 1; k <= n; ++k) {
        size_t count = 0;
        while (k + count <= n && wanted[(gap + k + count) % n])
            ++count;
        if (count > 0)
            result.push_back({static_cast<float>(gap + k) * m_step, static_cast<float>(count - 1) * m_step});
        k += count;
    }
    return result;
}

float Trestles::legX(const Bent& bent, size_t leg, float y)
{
    const float x = bent.legs[leg].offset + bent.legs[leg].lean * (bent.origin.y - y);
    return leg == 0 ? -x : x;
}

bool Trestles::blocked(const glm::vec3& from, const glm::vec3& to, float radius, float ownS) const
{
    return std::any_of(m_obstacles.begin(), m_obstacles.end(), [&](const Obstacle& o) {
        return (o.s < 0.0f || ownS < 0.0f || apart(o.s, ownS) >= kOwnTrack) && o.space->meets(from, to, radius);
    });
}

// Everything that comes into the plane of the bent below its seat.
void Trestles::findObstacles(const Bent& bent, float s)
{
    constexpr float kThick = 0.8f; // half the depth of the plane
    m_obstacles.clear();
    const float widest = kWidest + kLean * (bent.origin.y - m_options.supportBaseY);
    const bool hanging = m_track.frameAt(s).up.y < 0.0f;
    const auto look = [&](const ClearSpace& space, float where, bool own) {
        const glm::vec3 d = space.frame.position - bent.origin;
        const float half = space.section[1].x, top = space.section[2].y;
        const float reach = space.halfLength + std::max(half, top);
        const float deepest = space.halfLength + half * std::abs(glm::dot(space.frame.right, bent.along)) + top * std::abs(glm::dot(space.frame.up, bent.along));
        if (std::abs(glm::dot(d, bent.along)) > deepest + kThick || std::abs(glm::dot(d, bent.side)) > widest + reach || d.y - reach > 1.0f)
            return;
        Obstacle o;
        o.space = &space;
        o.s = where;
        o.own = own;
        o.lo = glm::vec2(1e9f);
        o.hi = glm::vec2(-1e9f);
        glm::vec2 depth(1e9f, -1e9f);
        size_t k = 0;
        for (const glm::vec2& p : space.section) {
            for (const glm::vec2& c : {glm::vec2(-p.x, p.y), p}) {
                for (const float end : {-space.halfLength, space.halfLength}) {
                    const glm::vec3 corner = d + c.x * space.frame.right + c.y * space.frame.up + end * space.frame.tangent;
                    const glm::vec2 q(glm::dot(corner, bent.side), corner.y + bent.origin.y);
                    const float deep = glm::dot(corner, bent.along);
                    depth = {std::min(depth.x, deep), std::max(depth.y, deep)};
                    o.lo = glm::min(o.lo, q);
                    o.hi = glm::max(o.hi, q);
                    o.corners[k++] = q;
                }
            }
        }
        if (depth.x < kThick && depth.y > -kThick && o.lo.y < bent.origin.y + 0.5f)
            m_obstacles.push_back(o);
    };
    constexpr float kFar = 16.0f; // too far from the plane for the room of a train
    const glm::vec2 origin = planar(bent.origin), along = planar(bent.along);
    for (size_t i = 0; i < m_spots.size(); ++i)
        m_depths[i] = glm::dot(m_spots[i] - origin, along);
    for (size_t i = 0; i < m_rooms.size(); ++i) {
        if (std::abs(m_depths[i]) > kFar || m_covered[i])
            continue;
        const float where = static_cast<float>(i) * m_step;
        const bool own = apart(where, s) < kOwnTrack;
        if (!own || hanging)
            look(m_rooms[i], where, own);
    }
    if (m_options.land) {
        for (const ClearSpace& building : m_options.land->buildings())
            look(building, -1.0f, false);
    }
}

// Seen along a leaning leg, every obstacle hides a part of the line on which the legs begin. The legs go
// where nothing is hidden, as close to their normal places as they can. False when there is no such place.
bool Trestles::chooseLegs(Bent& bent) const
{
    const float top = bent.origin.y;
    const float height = top - m_options.supportBaseY;
    const float margin = 1.42f * bent.strength + kFree;
    // How far a beam at the height of the seat can reach to both sides.
    std::array<float, 2> limit{{kWidest, kWidest}};
    for (const Obstacle& o : m_obstacles) {
        if (o.hi.y < top - 2.5f || o.own)
            continue;
        if (o.lo.x < m_normal && o.hi.x > -m_normal)
            return false;
        float& side = limit[o.lo.x > 0.0f ? 1 : 0];
        side = std::min(side, (o.lo.x > 0.0f ? o.lo.x : -o.hi.x) - 1.0f);
    }

    const auto legCost = [&](const Leg& leg) {
        const float off = leg.offset - m_normal;
        return (off > 0.01f ? 1.5f + 0.5f * off : -5.0f * off) + 15.0f * (kLean - leg.lean);
    };
    std::vector<glm::vec2> hidden;
    const auto hide = [&](float sign, float lean) {
        for (const Obstacle& o : m_obstacles) {
            glm::vec2 part(1e9f, -1e9f);
            for (const glm::vec2& c : o.corners) {
                const float offset = sign * c.x - lean * (top - c.y);
                part = {std::min(part.x, offset), std::max(part.y, offset)};
            }
            hidden.push_back({part.x - margin, part.y + margin});
        }
    };
    // The nearest places outside and inside of the normal one that nothing in `hidden` covers.
    const auto consider = [&](float lean, float widest, std::optional<Leg>& best) {
        const auto offer = [&](float offset) {
            const Leg leg{offset, lean, 0.0f};
            if (offset >= kNarrowest && offset <= widest && (!best || legCost(leg) < legCost(*best)))
                best = leg;
        };
        float outside = m_normal;
        std::sort(hidden.begin(), hidden.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x; });
        for (const glm::vec2& h : hidden)
            outside = h.x < outside && h.y > outside ? h.y : outside;
        offer(outside);
        float inside = m_normal;
        std::sort(hidden.begin(), hidden.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.y > b.y; });
        for (const glm::vec2& h : hidden)
            inside = h.x < inside && h.y > inside ? h.x : inside;
        offer(inside);
    };

    std::array<std::optional<Leg>, 2> single;
    std::optional<Leg> both; // the same on both sides
    for (const float lean : {kLean, 0.5f * kLean, 0.0f}) {
        for (const size_t side : {size_t(0), size_t(1)}) {
            hidden.clear();
            hide(side == 0 ? -1.0f : 1.0f, lean);
            consider(lean, limit[side], single[side]);
        }
        hide(-1.0f, lean); // those of the right side are still there
        consider(lean, std::min(limit[0], limit[1]), both);
    }
    if (!single[0] || !single[1])
        return false;
    constexpr float kUneven = 2.0f; // legs that differ have to be worth it
    bent.legs = {{*single[0], *single[1]}};
    bent.cost = legCost(*single[0]) + legCost(*single[1]) + kUneven;
    if (both && 2.0f * legCost(*both) <= bent.cost) {
        bent.legs = {{*both, *both}};
        bent.cost = 2.0f * legCost(*both);
    }
    const float base = bent.legs[0].offset + bent.legs[1].offset + (bent.legs[0].lean + bent.legs[1].lean) * height;
    bent.cost += 40.0f * std::max(0.14f - base / height, 0.0f); // a high one needs a broad base
    bent.wide = std::max(bent.legs[0].offset, bent.legs[1].offset) > m_normal + 0.6f;
    return true;
}

// Follows a leg down to the ground.
void Trestles::findFoot(const Bent& bent, float sign, Leg& leg) const
{
    const auto below = [&](float y) { return planar(at(bent, sign * (leg.offset + leg.lean * (bent.origin.y - y)), y)); };
    float y = bent.origin.y;
    for (int i = 0; i < 24; ++i) {
        const float space = y - ground(below(y));
        if (space < 0.1f)
            break;
        y -= std::max(0.7f * space, 0.1f);
    }
    if (y <= m_options.supportBaseY + 0.5f) {
        leg.foot = m_options.supportBaseY;
        return;
    }
    // On a slope the lowest corner of the foot counts.
    const glm::vec2 p = below(y);
    for (const glm::vec2& d : {glm::vec2(0.9f, 0.0f), glm::vec2(-0.9f, 0.0f), glm::vec2(0.0f, 0.9f), glm::vec2(0.0f, -0.9f)})
        y = std::min(y, std::max(ground(p + d), y - 2.0f));
    leg.foot = std::max(y - kBuried, m_options.supportBaseY);
}

// The lower stretches that the bent can carry as well: those that pass between its legs and more or less
// at right angles to it.
void Trestles::findSeats(Bent& bent) const
{
    constexpr float kLeastAcross = 0.8f; // cosine of the angle between track and bent
    const float lowest = std::max(bent.legs[0].foot, bent.legs[1].foot);
    const size_t n = m_frames.size();
    for (size_t i = 0; i < n; ++i) {
        const float before = m_depths[i], after = m_depths[i + 1 < n ? i + 1 : 0];
        if ((before > 0.0f) == (after > 0.0f) || std::abs(before) > 2.0f * m_step || !m_needy[i] || !m_needy[(i + 1) % n])
            continue;
        const float s = (static_cast<float>(i) + before / (before - after)) * m_step;
        if (apart(s, bent.seats.front().s) < kOwnTrack)
            continue;
        const Frame f = m_track.frameAt(s);
        const float across = std::abs(glm::dot(f.tangent, bent.along)) / glm::length(planar(f.tangent));
        const float x = glm::dot(f.position - kBelow * f.up - bent.origin, bent.side);
        if (across < kLeastAcross || f.position.y > bent.origin.y - 8.0f || f.position.y < lowest + 3.0f || x < legX(bent, 0, f.position.y) ||
            x > legX(bent, 1, f.position.y))
            continue;
        bent.seats.push_back({s, x, f.position.y, 0.0f, 0.0f});
    }
    for (Seat& seat : bent.seats) {
        const Frame f = m_track.frameAt(seat.s);
        seat.slope = -glm::dot(f.up, bent.side) / f.up.y;
        // Right below the cap, and below the lower side of a train that leans.
        const float lean = std::abs(f.right.y);
        seat.girder = f.position.y - std::max(2.3f * f.up.y + m_normal * lean, 1.7f * f.up.y + 4.6f * lean);
        seat.y = f.position.y - kBelow * f.up.y;
        if (f.up.y > 0.0f)
            continue;
        // Where the track hangs upside down, right above the cap and the train.
        seat.girder = f.position.y - 2.3f * f.up.y + m_normal * lean;
        for (const Obstacle& o : m_obstacles)
            seat.girder = o.own ? std::max(seat.girder, o.hi.y + 1.1f) : seat.girder;
    }
    const auto reaches = [&](const Seat& seat) {
        return !blocked(legPoint(bent, 0, seat.girder), legPoint(bent, 1, seat.girder), 0.6f, seat.s);
    };
    bent.seats.erase(std::remove_if(bent.seats.begin() + 1, bent.seats.end(), [&](const Seat& seat) { return !reaches(seat); }), bent.seats.end());
    std::sort(bent.seats.begin() + 1, bent.seats.end(), [](const Seat& a, const Seat& b) { return a.y > b.y; });
}

void Trestles::findOpenings(Bent& bent) const
{
    constexpr float kCamera = 21.5f; // above the ties, so that the view from behind the gun is free as well
    constexpr float kGirder = 6.0f;  // needs this much height above it
    std::vector<glm::vec2> spans;
    for (const Obstacle& o : m_obstacles) {
        const float middle = 0.5f * (o.lo.y + o.hi.y), x = 0.5f * (o.lo.x + o.hi.x);
        if (x > legX(bent, 0, middle) && x < legX(bent, 1, middle))
            spans.push_back({o.own ? std::min(o.lo.y, bent.origin.y - kCamera) : o.lo.y - 0.2f, o.hi.y + 0.4f});
    }
    std::sort(spans.begin(), spans.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x > b.x; });
    for (const glm::vec2& span : spans) { // from the highest beginning down
        if (!bent.openings.empty() && span.y > bent.openings.back().x - 1.5f) {
            bent.openings.back().x = span.x;
            bent.openings.back().y = std::max(bent.openings.back().y, span.y);
        } else {
            bent.openings.push_back(span);
        }
    }
    float above = bent.seats.front().girder;
    for (glm::vec2& opening : bent.openings) {
        opening.y = std::max(opening.y, std::min(opening.x + kCamera, above - kGirder));
        above = opening.x;
    }
}

// The best bent at this place; nothing when all are in the way of a train.
std::optional<Trestles::Bent> Trestles::plan(float s)
{
    const Frame f = m_track.frameAt(s);
    Bent bent;
    bent.side = glm::normalize(glm::vec3(f.right.x, 0.0f, f.right.z));
    bent.along = glm::cross(bent.side, kUp);
    bent.origin = f.position - kBelow * f.up;
    const float height = bent.origin.y - m_options.supportBaseY;
    bent.strength = 0.4f + 0.3f * glm::smoothstep(35.0f, 110.0f, height);
    findObstacles(bent, s);
    if (!chooseLegs(bent))
        return std::nullopt;
    for (const size_t side : {size_t(0), size_t(1)}) {
        findFoot(bent, side == 0 ? -1.0f : 1.0f, bent.legs[side]);
        if (blocked(legPoint(bent, side, bent.origin.y), legPoint(bent, side, bent.legs[side].foot), bent.strength + 0.2f, -1.0f))
            return std::nullopt;
    }
    bent.seats.push_back({s, 0.0f, 0.0f, 0.0f, 0.0f});
    findSeats(bent);
    const float girder = bent.seats.front().girder;
    if (bent.wide && blocked(legPoint(bent, 0, girder), legPoint(bent, 1, girder), 0.6f, -1.0f))
        return std::nullopt;
    findOpenings(bent);
    return bent;
}

void Trestles::accept(const Bent& bent)
{
    for (const Seat& seat : bent.seats)
        m_places.push_back(seat.s);
    findObstacles(bent, bent.seats.front().s); // others were planned after it
    addBent(bent);
}

TrackSupports Trestles::build()
{
    const std::vector<Run> stretches = runs(m_needy), overhead = runs(m_overhead);
    const auto rested = [&](float s, float reach) {
        return std::any_of(m_places.begin(), m_places.end(), [&](float place) { return apart(place, s) < reach; });
    };
    const auto bestNear = [&](float s, const std::vector<float>& shifts, const Run& run) {
        constexpr float kShiftCost = 0.35f; // per unit
        std::optional<Bent> best;
        for (const float shift : shifts) {
            const float moved = wrapped(s + shift, m_track.length());
            if (wrapped(moved - run.begin, m_track.length()) > run.length + 0.01f || (best && best->cost <= kShiftCost * std::abs(shift)))
                continue;
            std::optional<Bent> bent = plan(moved);
            if (!bent)
                continue;
            bent->cost += kShiftCost * std::abs(shift);
            if (!best || bent->cost < best->cost)
                best = std::move(bent);
        }
        return best;
    };

    // Evenly along every stretch, the highest places first: what they carry on their way down needs no
    // support of its own.
    struct Place {
        float s;
        float height;
        const Run* run;
    };
    std::vector<Place> places;
    for (const std::vector<Run>* group : {&stretches, &overhead}) {
        for (const Run& run : *group) {
            const int count = evenCount(run.length, m_spacing);
            for (int i = 0; i < count; ++i) {
                const float s = wrapped(run.begin + run.length * (static_cast<float>(i) + 0.5f) / static_cast<float>(count), m_track.length());
                places.push_back({s, m_track.frameAt(s).position.y, &run});
            }
        }
    }
    std::stable_sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.height > b.height; });
    const float unit = m_spacing / 18.0f;
    const std::vector<float> shifts = {0.0f, 2.0f * unit, -2.0f * unit, 4.0f * unit, -4.0f * unit, 6.0f * unit, -6.0f * unit};
    for (const Place& place : places) {
        if (rested(place.s, 0.5f * m_spacing))
            continue;
        if (const std::optional<Bent> bent = bestNear(place.s, shifts, *place.run))
            accept(*bent);
    }

    // Where the places left too much track without support, look for any other one in between.
    for (const Run& run : stretches) {
        for (int attempt = 0; attempt < 32; ++attempt) {
            std::vector<float> along = {0.0f, run.length};
            for (const float place : m_places) {
                const float s = wrapped(place - run.begin, m_track.length());
                if (s < run.length)
                    along.push_back(s);
            }
            std::sort(along.begin(), along.end());
            bool added = false;
            for (size_t i = 0; i + 1 < along.size() && !added; ++i) {
                const float gap = along[i + 1] - along[i];
                const bool atEnd = i == 0 || i + 2 == along.size();
                if (gap <= (atEnd ? 0.75f : 1.0f) * kLongestGap * m_spacing)
                    continue;
                std::vector<float> tries = {0.0f};
                for (float shift = 1.5f * unit; shift < 0.5f * gap - 4.0f * unit; shift += 1.5f * unit)
                    tries.insert(tries.end(), {shift, -shift});
                if (const std::optional<Bent> bent = bestNear(run.begin + 0.5f * (along[i] + along[i + 1]), tries, run)) {
                    accept(*bent);
                    added = true;
                }
            }
            if (!added)
                break;
        }
    }
    std::sort(m_places.begin(), m_places.end());
    return {std::move(m_mesh), std::move(m_places)};
}

void Trestles::addChecked(const Bent& bent, const glm::vec3& from, const glm::vec3& to, float half, const glm::vec3& color)
{
    if (!blocked(from, to, 1.2f * half, -1.0f))
        addTimber(m_mesh, from, to, bent.along, glm::vec2(half), color);
}

void Trestles::addLeg(const Bent& bent, const glm::vec3& head, const glm::vec3& foot, float half)
{
    addTimber(m_mesh, head, foot, bent.along, glm::vec2(half), kTimber);
    if (foot.y > -3.0f) // on an island, where one can see it
        addTimber(m_mesh, foot, foot + glm::vec3(0.0f, kBuried + 0.55f, 0.0f), bent.along, glm::vec2(half + 0.5f), kStone);
}

// A frame that has to leave its middle free gets a prop on the outside of either leg.
void Trestles::addProps(const Bent& bent, float high)
{
    constexpr float kSpread = 0.2f; // per unit of height
    for (const size_t side : {size_t(0), size_t(1)}) {
        const float sign = side == 0 ? -1.0f : 1.0f;
        const float head = glm::mix(bent.legs[side].foot, high, 0.72f);
        Leg prop = bent.legs[side];
        prop.offset -= kSpread * (bent.origin.y - head);
        prop.lean += kSpread;
        findFoot(bent, sign, prop);
        const auto point = [&](float y) { return at(bent, sign * (prop.offset + prop.lean * (bent.origin.y - y)), y); };
        if (head - prop.foot < 12.0f || blocked(point(head), point(prop.foot), bent.strength + kFree, -1.0f))
            continue;
        addLeg(bent, point(head), point(prop.foot), 0.85f * bent.strength);
        for (const float part : {0.33f, 0.66f}) {
            const float y = glm::mix(prop.foot, head, part);
            if (y > bent.legs[side].foot)
                addChecked(bent, legPoint(bent, side, y), point(y), 0.28f, kTimber);
        }
    }
}

// The cap under the ties. Between wide legs it stands on a girder.
void Trestles::addSeat(const Bent& bent, const Seat& seat)
{
    const auto onCap = [&](float x) { return at(bent, seat.x + x, seat.y + seat.slope * x); };
    const float half = m_normal / std::sqrt(1.0f + seat.slope * seat.slope);
    const float over = 0.6f / m_normal * half;
    addTimber(m_mesh, onCap(-half - over), onCap(half + over), bent.along, glm::vec2(0.4f), kTimber);
    if (!bent.wide && &seat == &bent.seats.front())
        return;
    const glm::vec3 left = legPoint(bent, 0, seat.girder), right = legPoint(bent, 1, seat.girder);
    addTimber(m_mesh, left - 0.7f * bent.side, right + 0.7f * bent.side, bent.along, {0.5f, 0.45f}, kTimber);
    for (const float x : {-half, half}) { // posts under a cap that leans
        const glm::vec3 head = onCap(x);
        if (std::abs(head.y - seat.girder) > 0.9f)
            addTimber(m_mesh, {head.x, seat.girder, head.z}, head, bent.along, glm::vec2(0.35f), kTimber);
    }
}

// Crossed braces and level beams between the legs. Under a seat between legs that stand wide, the
// first pair meets right below the track.
void Trestles::brace(const Bent& bent, float low, float high, const Seat* seat, bool grounded)
{
    constexpr float kPanel = 12.0f;
    constexpr int kMostPanels = 16; // enough for every height that the editor allows
    constexpr float kKnee = 3.5f;
    const float height = high - low;
    if (height < 1.2f)
        return;
    const auto width = [&](float y) { return legX(bent, 1, y) - legX(bent, 0, y); };
    const glm::vec3 aside = 0.35f * bent.along; // so that the braces do not cut through each other
    const float thin = 0.18f + 0.35f * (bent.strength - 0.4f), level = 0.28f + 0.35f * (bent.strength - 0.4f);
    if (height < 5.0f) {
        for (const size_t leg : {size_t(0), size_t(1)}) {
            const float reach = std::min(kKnee, 0.4f * width(high));
            const float x = legX(bent, leg, high) + (leg == 0 ? reach : -reach);
            const float head = seat && !bent.wide ? seat->y + seat->slope * (x - seat->x) : high;
            addChecked(bent, legPoint(bent, leg, high - std::min(kKnee, height - 0.3f)), at(bent, x, head), thin, kThinTimber);
        }
        return;
    }
    const float panelHeight = std::clamp(0.8f * width(0.5f * (low + high)), kPanel, 1.4f * kPanel);
    const int panels = std::clamp(static_cast<int>(std::round(height / panelHeight)), 1, kMostPanels);
    const float panel = height / static_cast<float>(panels);
    for (int i = 0; i < panels; ++i) {
        const float top = high - panel * static_cast<float>(i);
        const float bottom = top - panel;
        if (i + 1 < panels || !grounded)
            addChecked(bent, legPoint(bent, 0, bottom), legPoint(bent, 1, bottom), level, kTimber);
        if (i == 0 && seat && width(top) > 9.0f) {
            for (const size_t leg : {size_t(0), size_t(1)})
                addChecked(bent, legPoint(bent, leg, bottom), at(bent, seat->x, top), thin + 0.06f, kThinTimber);
            continue;
        }
        addChecked(bent, legPoint(bent, 0, bottom) + aside, legPoint(bent, 1, top) + aside, thin, kThinTimber);
        addChecked(bent, legPoint(bent, 1, bottom) - aside, legPoint(bent, 0, top) - aside, thin, kThinTimber);
    }
}

void Trestles::addBent(const Bent& bent)
{
    // Of a bent under a broken stretch only the part that carries lower track is left.
    const auto first = std::find_if(bent.seats.begin(), bent.seats.end(), [&](const Seat& seat) { return !missing(seat.s); });
    if (first == bent.seats.end())
        return;
    const bool plain = !bent.wide && first == bent.seats.begin();
    float high = plain ? first->y : first->girder;
    for (const size_t leg : {size_t(0), size_t(1)}) {
        const float head = plain ? first->y + first->slope * legX(bent, leg, first->y) : high;
        addLeg(bent, legPoint(bent, leg, head), legPoint(bent, leg, bent.legs[leg].foot), bent.strength);
    }
    if (first->girder > first->y)
        addProps(bent, high);
    for (auto seat = first; seat != bent.seats.end(); ++seat) {
        if (!missing(seat->s))
            addSeat(bent, *seat);
    }

    if (plain)
        high -= std::abs(first->slope) * m_normal;
    const auto seatAt = [&](float y) -> const Seat* {
        for (auto seat = first; seat != bent.seats.end(); ++seat) {
            if (std::abs(seat->girder - y) < 4.0f && !missing(seat->s))
                return &*seat;
        }
        return nullptr;
    };
    const auto braceBelow = [&](float low, float top, bool grounded) {
        const Seat* seat = seatAt(top);
        if (!seat && top - low < 5.0f)
            return;
        if (!seat)
            addChecked(bent, legPoint(bent, 0, top), legPoint(bent, 1, top), 0.35f, kTimber);
        brace(bent, low, seat && !plain ? seat->girder : top, seat, grounded);
    };
    const float lowest = std::max(bent.legs[0].foot, bent.legs[1].foot);
    for (const glm::vec2& opening : bent.openings) {
        if (opening.x > high)
            continue;
        braceBelow(std::max(opening.y, lowest), high, opening.y <= lowest);
        high = opening.x;
    }
    braceBelow(lowest, high, true);
}

} // namespace

TrackSupports buildTrackSupports(const Track& track, const TrackMeshOptions& options)
{
    return Trestles(track, options).build();
}
