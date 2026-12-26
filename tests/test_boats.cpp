// Boats and buoys: on every track they stay clear of the islands, of the track with its supports and of the
// places where chests, monsters and the boss come up, and they find another course after an edit.
#include "check.h"
#include "core/Assets.h"
#include "game/BossLogic.h"
#include "game/Terrain.h"
#include "render/Showcase.h"
#include "render/Water.h"
#include "world/TrackMesh.h"
#include "world/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace {

const std::vector<std::string> kTracks = {"archipelago", "big_drop", "corkscrew", "figure8", "loop0", "reset", "sea_loop", "spiral",
                                          "sqiggle", "three_tunnels", "uneven_flat"};
constexpr float kDt = 1.0f / 60.0f;
constexpr float kFar = std::numeric_limits<float>::max();
constexpr float kFromTrack = 35.0f;

glm::vec2 flat(const glm::vec3& p)
{
    return {p.x, p.z};
}

float nearest(const std::vector<glm::vec2>& places, const glm::vec2& p)
{
    float distance = kFar;
    for (const glm::vec2& place : places)
        distance = std::min(distance, glm::distance(place, p));
    return distance;
}

// The program without a window, as far as the boats know it.
class Sea {
public:
    Sea(const Terrain& terrain, const std::string& track) : m_terrain(terrain) { world.track.load(assetPath("tracks/" + track + ".txt")); }

    void step()
    {
        world.time += kDt;
        world.weather.update(kDt);
        m_water.storm = world.weather.storm();
        world.boats.update(world, [this](const glm::vec2& p) { return m_terrain.height(p.x, p.y); }, [this](const glm::vec2& p) { return surface(p); }, kDt);
    }

    void run(float seconds)
    {
        for (float t = 0.0f; t < seconds; t += kDt)
            step();
    }

    float surface(const glm::vec2& p) const { return sineWaveHeight(m_water, p, world.time); }
    const std::array<Boat, Boats::kCount>& boats() const { return world.boats.boats(); }
    const std::vector<Buoy>& buoys() const { return world.boats.buoys(); }

    World world;

private:
    const Terrain& m_terrain;
    WaterSettings m_water;
};

// What must have the sea for itself.
struct Obstacles {
    explicit Obstacles(const World& world)
    {
        for (float s = 0.0f; s < world.track.length(); s += 3.0f)
            track.push_back(flat(world.track.frameAt(s).position));
        for (const Vertex& vertex : buildTrackMesh(world.track).supports.vertices) {
            if (vertex.position.y < 20.0f) // masts are not higher
                supports.push_back(flat(vertex.position));
        }
        for (float delay = 0.0f; delay < 60.0f; delay += 7.0f)
            boss.push_back(flat(BossLogic::findHome(world, delay)));
        // Chests and monsters, as in SeaTrainRules::findSeaSpot().
        for (float s = 0.0f; s < world.track.length(); s += 7.0f) {
            const Frame frame = world.track.frameAt(s);
            const glm::vec2 side(frame.tangent.z, -frame.tangent.x);
            for (float lateral = -68.0f; glm::length(side) >= 0.4f && lateral <= 68.0f; lateral += 4.0f) {
                const float distance = lateral + std::copysign(1.3f * std::max(frame.position.y - 12.0f, 0.0f), lateral);
                const glm::vec2 p = flat(frame.position) + distance * glm::normalize(side);
                if (std::abs(distance) <= 150.0f && std::max(std::abs(p.x), std::abs(p.y)) <= 185.0f)
                    monsters.push_back(p);
            }
        }
    }
    std::vector<glm::vec2> track;
    std::vector<glm::vec2> supports;
    std::vector<glm::vec2> boss;
    std::vector<glm::vec2> monsters;
};

// It stands upright on the surface.
void checkAfloat(const Sea& sea, const glm::mat4& pose, const glm::vec2& p, float upright)
{
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 3; ++row)
            CHECK(std::isfinite(pose[column][row]));
    }
    CHECK(glm::distance(flat(glm::vec3(pose[3])), p) < 1e-3f);
    CHECK(std::abs(pose[3].y - sea.surface(p)) < 0.8f);
    CHECK(pose[1].y > upright);
}

void checkBoats(const Sea& sea, const Obstacles& obstacles, const Terrain& terrain)
{
    const auto& boats = sea.boats();
    for (size_t i = 0; i < boats.size(); ++i) {
        const Boat& boat = boats[i];
        CHECK(nearest(obstacles.track, boat.position) > kFromTrack);
        CHECK(nearest(obstacles.supports, boat.position) > 25.0f);
        CHECK(nearest(obstacles.boss, boat.position) > 32.0f);
        CHECK(nearest(obstacles.monsters, boat.position) > 8.0f);
        CHECK(glm::distance(flat(Showcase::kCenter), boat.position) > 46.0f);
        for (size_t k = 0; k < i; ++k)
            CHECK(glm::distance(boats[k].position, boat.position) > 7.5f); // they pass each other side by side
        checkAfloat(sea, boat.hull, boat.position, 0.85f);
        for (const float end : {-0.5f * models::kBoatLength, 0.5f * models::kBoatLength}) {
            const glm::vec3 p(boat.hull * glm::vec4(0.0f, 0.0f, end, 1.0f));
            CHECK(terrain.height(p.x, p.z) < -10.0f);
        }
    }
}

bool behindAnIsland(const World& world, const glm::vec2& p)
{
    return std::any_of(world.sites.begin(), world.sites.end(), [&](const IslandSite& site) {
        const glm::vec2 way = p - flat(site.position);
        const float behind = glm::dot(way, kWindDirection), beside = std::abs(way.x * kWindDirection.y - way.y * kWindDirection.x);
        return behind > 0.0f && behind < site.params.radius + 60.0f && beside < 1.2f * site.params.radius;
    });
}

// More than a lap in fine weather, and then a storm.
void testBoats(const Terrain& terrain)
{
    for (const std::string& name : kTracks) {
        Sea sea(terrain, name);
        const Obstacles obstacles(sea.world);
        float travelled = 0.0f;
        for (int i = 0; i < 60 * 320; ++i) {
            if (i == 60 * 210)
                sea.world.weather.goTo(Weather::Mood::Storm);
            const glm::vec2 before = sea.boats()[0].position;
            sea.step();
            if (i > 0 && i < 60 * 210)
                travelled += glm::distance(before, sea.boats()[0].position);
            if (i % 20 == 0)
                checkBoats(sea, obstacles, terrain);
        }
        CHECK(travelled > 1000.0f && travelled < 1300.0f);
        for (const Boat& boat : sea.boats()) {
            CHECK(std::abs(boat.speed) < 0.2f);
            CHECK(behindAnIsland(sea.world, boat.position));
        }
        sea.world.weather.goTo(Weather::Mood::Sunset);
        sea.run(10.0f);
        for (const Boat& boat : sea.boats())
            CHECK(std::abs(boat.speed) > 5.0f); // and off again
    }
}

void checkBuoys(const Sea& sea, const Obstacles& obstacles, const Terrain& terrain)
{
    const std::vector<Buoy>& buoys = sea.buoys();
    CHECK(buoys.size() == 8);
    for (size_t i = 0; i < buoys.size(); ++i) {
        const glm::vec2 p = buoys[i].position;
        CHECK(nearest(obstacles.track, p) > 23.5f);
        CHECK(nearest(obstacles.supports, p) > 10.0f);
        CHECK(nearest(obstacles.boss, p) > 15.0f);
        for (size_t k = 0; k < i; ++k)
            CHECK(glm::distance(buoys[k].position, p) >= 24.0f);
        CHECK(terrain.height(p.x, p.y) < -5.0f && terrain.height(p.x, p.y) > -17.0f); // off the beach, but not in deep water
        checkAfloat(sea, buoys[i].pose, p, 0.9f);
    }
}

void testBuoys(const Terrain& terrain)
{
    for (const std::string& name : kTracks) {
        Sea sea(terrain, name);
        const Obstacles obstacles(sea.world);
        std::array<int, 8> lit{};
        constexpr int kSteps = 60 * 26; // ten flashes
        for (int i = 0; i < kSteps; ++i) {
            sea.step();
            if (i % 60 == 0)
                checkBuoys(sea, obstacles, terrain);
            for (size_t k = 0; k < lit.size(); ++k)
                lit[k] += sea.buoys()[k].light > 0.5f;
        }
        for (const int steps : lit)
            CHECK(steps > kSteps / 6 && steps < kSteps / 3);
        CHECK(sea.world.boats.awayFromBuoys(sea.buoys()[3].position + glm::vec2(15.0f, 0.0f), 14.0f));
        CHECK(!sea.world.boats.awayFromBuoys(sea.buoys()[3].position + glm::vec2(9.0f, 9.0f), 14.0f));
    }
}

// Somebody pulls the outermost point of the track into the course.
void testEdit(const Terrain& terrain)
{
    Sea sea(terrain, "archipelago"), untouched(terrain, "archipelago");
    sea.run(5.0f);
    untouched.run(5.0f);
    const std::vector<ControlPoint>& points = sea.world.track.points();
    size_t outermost = 0;
    for (size_t i = 0; i < points.size(); ++i) {
        if (glm::length(flat(points[i].position)) > glm::length(flat(points[outermost].position)))
            outermost = i;
    }
    ControlPoint point = points[outermost];
    const glm::vec2 out = glm::normalize(flat(point.position));
    for (int i = 0; i < 120; ++i) {
        point.position += 1.2f * glm::vec3(out.x, 0.0f, out.y);
        sea.world.track.setPoint(static_cast<int>(outermost), point);
        sea.step();
        untouched.step();
        checkBuoys(sea, Obstacles(sea.world), terrain);
    }
    sea.run(4.0f);
    untouched.run(4.0f);
    const Obstacles obstacles(sea.world);
    float oldCourse = kFar;
    for (int i = 0; i < 220; ++i) {
        checkBoats(sea, obstacles, terrain);
        for (const Boat& boat : untouched.boats())
            oldCourse = std::min(oldCourse, nearest(obstacles.track, boat.position));
        sea.run(1.0f);
        untouched.run(1.0f);
    }
    CHECK(oldCourse < 0.6f * kFromTrack); // so it was worth while

    // A point right above a buoy drives it away, and back in its old place it lets the buoy return.
    Sea other(terrain, "archipelago");
    other.world.track.setCurveType(CurveType::Interpolating); // it goes through its points
    other.step();
    const glm::vec2 buoy = other.buoys()[0].position;
    const ControlPoint old = other.world.track.points()[0];
    other.world.track.setPoint(0, {{buoy.x, old.position.y, buoy.y}, old.up});
    other.step();
    CHECK(other.buoys()[0].position != buoy);
    checkBuoys(other, Obstacles(other.world), terrain);
    other.world.track.setPoint(0, old);
    other.step();
    CHECK(other.buoys()[0].position == buoy);
}

// The boss throws a point of the track out for a while. No buoy jumps to another place and back because of that.
void testBrokenTrack(const Terrain& terrain)
{
    for (const std::string& name : kTracks) {
        Sea sea(terrain, name);
        sea.step();
        const std::vector<Buoy> before = sea.world.boats.buoys();
        const auto same = [&] {
            const std::vector<Buoy>& now = sea.world.boats.buoys();
            return std::equal(now.begin(), now.end(), before.begin(), before.end(), [](const Buoy& a, const Buoy& b) { return a.position == b.position; });
        };
        Track& track = sea.world.track;
        for (int i = 0; i < static_cast<int>(track.points().size()); ++i) {
            const ControlPoint old = track.points()[static_cast<size_t>(i)];
            for (const glm::vec3& away : {glm::vec3(16.0f, 15.0f, 0.0f), glm::vec3(-16.0f, 15.0f, 0.0f)}) {
                track.setPoint(i, {old.position + away, old.up});
                sea.world.gapEnd = 24.0f;
                sea.step();
                CHECK(same());
                track.setPoint(i, old);
                sea.world.gapEnd = 0.0f;
                sea.step();
                CHECK(same());
            }
        }
    }
}

void testDeterminism(const Terrain& terrain)
{
    Sea a(terrain, "spiral"), b(terrain, "spiral");
    for (Sea* sea : {&a, &b}) {
        sea->run(20.0f);
        sea->world.weather.goTo(Weather::Mood::Storm);
        sea->run(25.0f);
    }
    for (size_t i = 0; i < a.boats().size(); ++i)
        CHECK(a.boats()[i].hull == b.boats()[i].hull && a.boats()[i].sails == b.boats()[i].sails);
    for (size_t i = 0; i < a.buoys().size(); ++i)
        CHECK(a.buoys()[i].pose == b.buoys()[i].pose && a.buoys()[i].light == b.buoys()[i].light);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const Terrain terrain(World().sites);
    testBoats(terrain);
    testBuoys(terrain);
    testEdit(terrain);
    testBrokenTrack(terrain);
    testDeterminism(terrain);
    return 0;
}
