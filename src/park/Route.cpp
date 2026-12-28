#include "park/Route.h"

#include "game/Terrain.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <memory>

namespace park {

namespace {

constexpr float kStopDistance = 44.0f; // of the railway from the middle of a ride
constexpr float kRunUp = 150.0f;       // before the first stop
constexpr std::array<glm::vec2, kStops> kPads{{{118.0f, -68.0f}, {78.0f, 118.0f}, {-52.0f, 132.0f}, {-98.0f, -72.0f},
                                              {-178.0f, 118.0f}, {-22.0f, -206.0f}, {178.0f, -150.0f}}};
constexpr std::array<glm::vec2, kStops> kFacing{{{-0.93f, 0.36f}, {-0.45f, -0.9f}, {0.5f, -0.87f}, {0.85f, 0.53f},
                                               {0.9f, -0.43f}, {0.12f, 0.99f}, {-0.8f, 0.6f}}};
// So high that they hide what is behind them.
constexpr std::array<float, kStops> kHeights{30.0f, 26.0f, 42.0f, 40.0f, 34.0f, 48.0f, 34.0f};
constexpr glm::vec2 kStation{62.0f, 26.0f};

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

Route RoutePlanner::plan(const std::vector<RideId>& rides) const
{
    Route route;
    if (rides.empty())
        return route;
    std::vector<glm::vec2> through{kStation};
    for (const RideId id : rides) {
        const glm::vec3 stop = stopOf(id);
        through.push_back({stop.x, stop.z});
    }
    if (rides.size() == 1) { // a loop needs some width
        const glm::vec2 way = through[1] - through[0];
        through.push_back(glm::mix(through[0], through[1], 0.55f) + 0.4f * glm::vec2(-way.y, way.x));
    }
    sketch::Map map = m_map;
    for (int i = 0; i < kStops; ++i)
        map.towers.push_back({kPads[static_cast<size_t>(i)], 28.0f});

    Track best;
    float worst = 1e9f;
    std::vector<std::vector<glm::vec2>> orders{through};
    std::vector<glm::vec2> around = through; // the simplest loop, when the wished one does not come close to all stops
    glm::vec2 middle(0.0f);
    for (const glm::vec2& p : around)
        middle += p / static_cast<float>(around.size());
    std::sort(around.begin(), around.end(), [&](const glm::vec2& a, const glm::vec2& b) { return std::atan2(a.y - middle.y, a.x - middle.x) < std::atan2(b.y - middle.y, b.x - middle.x); });
    orders.push_back(around);
    for (const std::vector<glm::vec2>& order : orders) {
        const sketch::Result result = sketch::trackAlong(loopThrough(order), map);
        if (result.points.empty())
            continue;
        Track track;
        track.setCurveType(CurveType::BSpline);
        track.setPoints(result.points);
        float farthest = 0.0f;
        for (const RideId id : rides) {
            float nearest = 1e9f;
            for (float s = 0.0f; s < track.length(); s += 6.0f) {
                const glm::vec3 p = track.frameAt(s).position;
                nearest = std::min(nearest, glm::distance(glm::vec2(p.x, p.z), glm::vec2(stopOf(id).x, stopOf(id).z)));
            }
            farthest = std::max(farthest, nearest);
        }
        if (farthest < worst) {
            worst = farthest;
            best = track;
            route.points = result.points;
        }
        if (worst < 30.0f)
            break;
    }
    if (route.points.empty())
        return route;

    const auto placeOf = [&](const Track& track, RideId id) {
        float at = 0.0f, nearest = 1e9f;
        for (float s = 0.0f; s < track.length(); s += 3.0f) {
            const glm::vec3 p = track.frameAt(s).position;
            const float d = glm::distance(glm::vec2(p.x, p.z), glm::vec2(stopOf(id).x, stopOf(id).z));
            if (d < nearest) {
                nearest = d;
                at = s;
            }
        }
        return at;
    };
    const auto wrap = [](float s, float length) { return s - length * std::floor(s / length); };
    // The train has to come to the stops in the order of the player, so it may have to run the other way round.
    if (rides.size() > 2) {
        const float first = placeOf(best, rides[0]);
        if (wrap(placeOf(best, rides[1]) - first, best.length()) > wrap(placeOf(best, rides[2]) - first, best.length())) {
            std::reverse(route.points.begin(), route.points.end());
            best.setPoints(route.points);
        }
    }
    route.length = best.length();
    route.start = wrap(placeOf(best, rides[0]) - std::min(kRunUp, 0.4f * route.length), route.length);
    for (const RideId id : rides)
        route.stops.push_back({id, wrap(placeOf(best, id) - route.start, route.length)});
    std::sort(route.stops.begin(), route.stops.end(), [](const Route::Stop& a, const Route::Stop& b) { return a.place < b.place; });
    return route;
}

} // namespace park
