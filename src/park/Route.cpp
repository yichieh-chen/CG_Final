#include "park/Route.h"

#include "game/Terrain.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <memory>

namespace park {

namespace {

constexpr float kStopDistance = 44.0f; // of the railway from the middle of a ride
constexpr float kLeg = 800.0f;         // the best way between two stops: about 25 seconds
constexpr float kShortLeg = 620.0f;
constexpr float kLongLeg = 1080.0f;
constexpr float kBehindLast = 110.0f;  // from the last stop to where the train starts
constexpr float kEdge = 335.0f;        // of the park
constexpr std::array<glm::vec2, kStops> kPads{{{250.0f, -72.0f}, {165.0f, 262.0f}, {-72.0f, 255.0f}, {-300.0f, -8.0f},
                                              {-292.0f, 205.0f}, {-95.0f, -308.0f}, {292.0f, -285.0f}}};
constexpr std::array<glm::vec2, kStops> kFacing{{{-0.96f, 0.28f}, {-0.45f, -0.9f}, {0.3f, -0.95f}, {0.99f, -0.08f},
                                               {0.85f, -0.53f}, {0.3f, 0.95f}, {-0.75f, 0.66f}}};
// So high that they hide what is behind them.
constexpr std::array<float, kStops> kHeights{30.0f, 26.0f, 42.0f, 40.0f, 34.0f, 48.0f, 34.0f};

glm::vec2 padAt(RideId id) { return kPads[static_cast<size_t>(id)]; }
glm::vec2 facing(RideId id) { return glm::normalize(kFacing[static_cast<size_t>(id)]); }

// A soft closed curve through the places.
sketch::Line loopThrough(const std::vector<glm::vec2>& p)
{
    sketch::Line line;
    const size_t n = p.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n], d = p[(i + 2) % n];
        const int steps = std::max(static_cast<int>(glm::distance(b, c) / 5.0f), 2);
        for (int k = 0; k < steps; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(steps);
            line.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t));
        }
    }
    line.push_back(line.front());
    return line;
}

glm::vec2 direction(const glm::vec2& a, const glm::vec2& b) { return (b - a) / std::max(glm::distance(a, b), 1e-3f); }

float bendCost(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c)
{
    const float straight = glm::dot(direction(a, b), direction(b, c)); // -1: back the same way
    return 40.0f * std::max(0.3f - straight, 0.0f) + (straight < -0.5f ? 150.0f : 0.0f);
}

float distanceTo(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
{
    const glm::vec2 way = b - a;
    return glm::distance(a + glm::clamp(glm::dot(p - a, way) / std::max(glm::dot(way, way), 1e-3f), 0.0f, 1.0f) * way, p);
}

int crossings(const std::vector<glm::vec2>& a, const std::vector<glm::vec2>& b)
{
    const auto side = [](const glm::vec2& p, const glm::vec2& q, const glm::vec2& r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
    int count = 0;
    for (size_t i = 0; i + 1 < a.size(); ++i)
        for (size_t k = 0; k + 1 < b.size(); ++k)
            count += side(a[i], a[i + 1], b[k]) * side(a[i], a[i + 1], b[k + 1]) < 0.0f && side(b[k], b[k + 1], a[i]) * side(b[k], b[k + 1], a[i + 1]) < 0.0f;
    return count;
}

// From one stop to the next with up to three places of a grid in between, so that the way is as long as it should be.
struct Way {
    std::vector<glm::vec2> places;
    float cost = 0.0f;
};
std::vector<Way> waysBetween(RideId from, RideId to, float wanted)
{
    constexpr float kGrid = 95.0f;
    constexpr size_t kKept = 12;
    const auto flat = [](const glm::vec3& p) { return glm::vec2(p.x, p.z); };
    const glm::vec2 a = flat(stopOf(from)), b = flat(stopOf(to));
    std::vector<glm::vec2> grid;
    for (int x = -3; x <= 3; ++x) {
        for (int z = -3; z <= 3; ++z) {
            const glm::vec2 p = kGrid * glm::vec2(x, z);
            if (std::none_of(kPads.begin(), kPads.end(), [&](const glm::vec2& pad) { return glm::distance(p, pad) < 75.0f; }) && glm::length(p) > 1.0f)
                grid.push_back(p);
        }
    }
    std::vector<Way> ways;
    const auto edge = [&](const glm::vec2& p, const glm::vec2& q) {
        float cost = 0.0f;
        for (const glm::vec2& pad : kPads)
            cost += 6.0f * std::max(kStopDistance - 4.0f - distanceTo(p, q, pad), 0.0f);
        for (int k = 1; k < 12; ++k) {
            const glm::vec2 at = glm::mix(p, q, static_cast<float>(k) / 12.0f);
            for (const RideId id : {from, to})
                cost += inView(id, {at.x, 0.0f, at.y}) ? 12.0f : 0.0f;
        }
        return cost + 3.0f * std::max(24.0f - distanceTo(p, q, {0.0f, 0.0f}), 0.0f); // the tall lighthouse
    };
    const auto add = [&](std::vector<glm::vec2> places) {
        Way way{std::move(places), 0.0f};
        const std::vector<glm::vec2>& p = way.places;
        float length = 0.0f;
        for (size_t i = 0; i + 1 < p.size(); ++i)
            length += glm::distance(p[i], p[i + 1]);
        way.cost = 0.35f * std::abs(1.04f * length - wanted);
        if (way.cost > 90.0f)
            return;
        for (size_t i = 0; i + 1 < p.size(); ++i)
            way.cost += edge(p[i], p[i + 1]) + (i > 0 ? bendCost(p[i - 1], p[i], p[i + 1]) : 0.0f);
        if (p.size() == 5)
            way.cost += 45.0f * static_cast<float>(crossings({p[0], p[1]}, {p[2], p[3], p[4]}) + crossings({p[1], p[2]}, {p[3], p[4]}));
        ways.push_back(std::move(way));
    };
    if (from != to)
        add({a, b});
    for (const glm::vec2& p : grid) {
        if (from != to)
            add({a, p, b});
        for (const glm::vec2& q : grid) {
            if (p == q)
                continue;
            add({a, p, q, b});
            if (from != to)
                continue;
            for (const glm::vec2& r : grid)
                if (r != p && r != q)
                    add({a, p, q, r, b});
        }
    }
    const size_t kept = std::min(from == to ? 3 * kKept : kKept, ways.size());
    std::partial_sort(ways.begin(), ways.begin() + static_cast<std::ptrdiff_t>(kept), ways.end(), [](const Way& l, const Way& r) { return l.cost < r.cost; });
    ways.resize(kept);
    return ways;
}

} // namespace

glm::mat4 padOf(RideId id)
{
    const glm::vec2 at = padAt(id), z = facing(id);
    glm::mat4 pad(1.0f);
    pad[0] = glm::vec4(z.y, 0.0f, -z.x, 0.0f);
    pad[2] = glm::vec4(z.x, 0.0f, z.y, 0.0f);
    pad[3] = glm::vec4(at.x, 0.0f, at.y, 1.0f);
    return pad;
}

bool inView(RideId id, const glm::vec3& p)
{
    const glm::vec3 local = glm::transpose(glm::mat3(padOf(id))) * (p - glm::vec3(padOf(id)[3]));
    if (id == RideId::Coaster && local.x > 48.0f && local.x < 75.0f && std::abs(local.z) < 36.0f)
        return true;
    return std::abs(local.x) < 58.0f && local.z < -22.0f && local.z > (id == RideId::Dragon ? -104.0f : -70.0f);
}

std::vector<Building> buildings()
{
    std::vector<Building> all;
    for (size_t i = 0; i < kStops; ++i)
        all.push_back({kPads[i], 28.0f, 13.0f, kHeights[i]});
    return all;
}

glm::vec3 stopOf(RideId id)
{
    const glm::vec2 p = padAt(id) + kStopDistance * facing(id);
    return {p.x, 0.0f, p.y};
}

RoutePlanner::RoutePlanner(const World& world)
{
    const auto ground = std::make_shared<Terrain>(world.sites);
    m_map.height = [ground](const glm::vec2& p) { return ground->height(p.x, p.y); };
    for (const IslandSite& site : world.sites) {
        if (site.lighthouseHeight > 0.0f)
            m_map.towers.push_back({{site.position.x, site.position.z}, 9.0f + 0.2f * site.lighthouseHeight});
    }
}

Route RoutePlanner::through(const std::vector<glm::vec2>& places) const
{
    sketch::Map map = m_map;
    for (const glm::vec2& pad : kPads)
        map.towers.push_back({pad, 28.0f});
    Route route;
    route.points = sketch::trackAlong(loopThrough(places), map).points;
    if (!route.points.empty()) {
        Track track;
        track.setCurveType(CurveType::BSpline);
        track.setPoints(route.points);
        route.length = track.length();
    }
    return route;
}

Route RoutePlanner::lastRide() const
{
    return through({{120.0f, -10.0f}, {60.0f, 75.0f}, {-30.0f, 85.0f}, {-55.0f, 0.0f}, {-60.0f, -60.0f}, {-17.0f, -155.0f}, {80.0f, -130.0f}, {75.0f, -50.0f}});
}

namespace {

// Where a train on this track would stop. The cost tells how far it is from what was wanted.
Route routeAlong(std::vector<ControlPoint> points, const std::vector<RideId>& rides, float& cost)
{
    constexpr float kStep = 3.0f;
    constexpr float kClose = 45.0f;
    Route route;
    cost = 1e9f;
    if (points.empty())
        return route;
    Track track;
    track.setCurveType(CurveType::BSpline);
    track.setPoints(points);
    const float length = track.length();
    float crowded = 0.0f;
    // The track may come past a ride more than once.
    struct Pass {
        float at = 0.0f, off = 1e9f;
    };
    const size_t count = rides.size();
    std::vector<std::vector<Pass>> passes(count);
    std::vector<glm::vec2> line;
    for (float s = 0.0f; s < length; s += kStep) {
        const glm::vec3 p = track.frameAt(s).position;
        line.push_back({p.x, p.z});
        for (const glm::vec2& pad : kPads)
            crowded += glm::distance(line.back(), pad) < 26.0f ? 60.0f : 0.0f;
        for (const RideId id : rides)
            crowded += inView(id, p) ? 8.0f : glm::distance(line.back(), padAt(id)) < 37.0f ? 5.0f : 0.0f; // over the edge of the picture
    }
    const size_t n = line.size();
    for (size_t i = 0; i < count; ++i) {
        const glm::vec2 stop(stopOf(rides[i]).x, stopOf(rides[i]).z);
        for (size_t k = 0; k < n; ++k) {
            const float d = glm::distance(line[k], stop);
            if (d < kClose && d <= glm::distance(line[(k + n - 1) % n], stop) && d < glm::distance(line[(k + 1) % n], stop))
                passes[i].push_back({kStep * static_cast<float>(k), d});
        }
        if (passes[i].empty())
            return route;
        std::sort(passes[i].begin(), passes[i].end(), [](const Pass& a, const Pass& b) { return a.off < b.off; });
        passes[i].resize(std::min<size_t>(passes[i].size(), 4));
    }
    const auto wrap = [length](float s) { return s - length * std::floor(s / length); };
    std::array<size_t, 3> pick{};
    const auto size = [&](size_t i) { return i < count ? passes[i].size() : 1; };
    for (pick[0] = 0; pick[0] < size(0); ++pick[0]) {
        for (pick[1] = 0; pick[1] < size(1); ++pick[1]) {
            for (pick[2] = 0; pick[2] < size(2); ++pick[2]) {
                float now = crowded, way = 0.0f;
                std::vector<float> legs(count, 0.0f);
                for (size_t i = 0; i < count; ++i) {
                    const Pass& pass = passes[i][pick[i]];
                    now += 7.0f * std::max(pass.off - 12.0f, 0.0f);
                    if (i > 0)
                        way += legs[i] = wrap(pass.at - passes[i - 1][pick[i - 1]].at);
                }
                legs[0] = std::min(kLeg, length - way - kBehindLast); // less than 0: the wrong order
                for (const float leg : legs)
                    now += 0.5f * std::max(kShortLeg - leg, 0.0f) + 0.3f * std::max(leg - kLongLeg, 0.0f);
                if (now >= cost)
                    continue;
                cost = now;
                route.stops.clear();
                route.start = wrap(passes[0][pick[0]].at - legs[0]);
                float place = 0.0f;
                for (size_t i = 0; i < count; ++i)
                    route.stops.push_back({rides[i], place += legs[i]});
            }
        }
    }
    route.points = std::move(points);
    route.length = length;
    return route;
}

} // namespace

Route RoutePlanner::plan(const std::vector<RideId>& rides) const
{
    Route route;
    if (rides.empty())
        return route;
    sketch::Map map = m_map;
    map.reach = kEdge;
    map.longest = 4400.0f;
    map.mostPoints = 72;
    for (int i = 0; i < kStops; ++i) {
        const auto id = static_cast<RideId>(i);
        const bool stops = std::find(rides.begin(), rides.end(), id) != rides.end();
        map.towers.push_back({padAt(id), stops ? kStopDistance - 3.0f : 28.0f}); // nothing between the player and the ride
    }

    // The train drives to the first ride for as long as between two of them, so the way back has room for that.
    const size_t count = rides.size();
    std::vector<std::vector<Way>> ways;
    for (size_t i = 0; i < count; ++i) {
        const bool last = i + 1 == count;
        ways.push_back(waysBetween(rides[i], rides[(i + 1) % count], last ? kLeg + kBehindLast : kLeg));
    }
    struct Choice {
        std::array<size_t, 3> way{};
        float cost = 0.0f;
    };
    std::vector<Choice> choices;
    const auto option = [&](const Choice& c, size_t i) -> const Way& { return ways[i][c.way[i]]; };
    Choice c;
    for (c.way[0] = 0; c.way[0] < ways[0].size(); ++c.way[0]) {
        for (c.way[1] = 0; c.way[1] < (count > 1 ? ways[1].size() : 1); ++c.way[1]) {
            for (c.way[2] = 0; c.way[2] < (count > 2 ? ways[2].size() : 1); ++c.way[2]) {
                c.cost = 0.0f;
                for (size_t i = 0; i < count; ++i) {
                    const Way& in = option(c, (i + count - 1) % count);
                    const Way& out = option(c, i);
                    c.cost += out.cost;
                    // Past a ride and not towards it.
                    const glm::vec2 before = in.places[in.places.size() - 2], after = out.places[1], stop = out.places[0];
                    c.cost += 60.0f * std::abs(glm::dot(direction(before, after), facing(rides[i]))) + bendCost(before, stop, after);
                    for (size_t k = i + 1; k < count; ++k) {
                        const std::vector<glm::vec2>& other = option(c, k).places;
                        c.cost += 45.0f * static_cast<float>(crossings(out.places, other));
                        for (size_t m = 1; m + 1 < other.size(); ++m) // there would be two tracks side by side
                            c.cost += std::find(out.places.begin(), out.places.end(), other[m]) != out.places.end() ? 60.0f : 0.0f;
                    }
                }
                choices.push_back(c);
            }
        }
    }
    constexpr int kAttempts = 18;
    float least = 1e9f;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        const auto chosen = std::min_element(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) { return a.cost < b.cost; });
        std::vector<glm::vec2> places;
        for (size_t i = 0; i < count; ++i) {
            const Way& way = option(*chosen, i);
            places.insert(places.end(), way.places.begin(), way.places.end() - 1);
        }
        const Choice now = *chosen;
        chosen->cost = 1e6f;
        for (Choice& other : choices) { // the next attempt should be another one
            for (size_t i = 0; i < count; ++i)
                other.cost += other.way[i] == now.way[i] ? 14.0f : 0.0f;
        }
        float cost = 0.0f;
        Route next = routeAlong(sketch::trackAlong(loopThrough(places), map).points, rides, cost);
        if (cost < least) {
            least = cost;
            route = std::move(next);
        }
        if (least < 15.0f)
            break;
    }
    return route;
}

} // namespace park
