// Railway tunnels: the ground is reshaped around the track, and portal, lining and floor fit into it.
#include "check.h"
#include "core/Assets.h"
#include "core/Models.h"
#include "core/Rng.h"
#include "game/Terrain.h"
#include "world/Earthworks.h"
#include "world/World.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace {

const std::vector<std::string> kTracks = {"archipelago", "big_drop", "corkscrew", "figure8", "loop0", "reset", "sea_loop", "spiral",
                                          "sqiggle", "three_tunnels", "uneven_flat"};

struct Site {
    models::Island island;
    glm::vec3 origin{0.0f};
};

glm::vec2 planar(const glm::vec3& p)
{
    return {p.x, p.z};
}

Track loaded(const std::string& name)
{
    Track track;
    track.load(assetPath("tracks/" + name + ".txt"));
    return track;
}

std::vector<glm::vec3> corners(const MeshData& mesh, size_t triangle)
{
    std::vector<glm::vec3> result;
    for (size_t k = 0; k < 3; ++k)
        result.push_back(mesh.vertices[mesh.indices[3 * triangle + k]].position);
    return result;
}

// Whether a convex polygon reaches into the box between lo and hi.
bool entersBox(std::vector<glm::vec3> polygon, const glm::vec3& lo, const glm::vec3& hi)
{
    for (int axis = 0; axis < 3; ++axis) {
        for (const float sign : {1.0f, -1.0f}) {
            const float limit = sign > 0.0f ? -lo[axis] : hi[axis]; // inside: sign * p + limit > 0
            std::vector<glm::vec3> kept;
            for (size_t i = 0; i < polygon.size(); ++i) {
                const glm::vec3& a = polygon[i];
                const glm::vec3& b = polygon[(i + 1) % polygon.size()];
                const float da = sign * a[axis] + limit, db = sign * b[axis] + limit;
                if (da > 0.0f)
                    kept.push_back(a);
                if ((da > 0.0f) != (db > 0.0f))
                    kept.push_back(glm::mix(a, b, da / (da - db)));
            }
            polygon = kept;
        }
    }
    return !polygon.empty();
}

// The train is 6 units wide and 9.3 units high. What is built is upright, but the train is not.
constexpr float kRoomBottom = -0.7f;
constexpr float kRoomTop = 9.3f;
constexpr float kRoomHalf = 4.2f;
constexpr float kRoomInTunnel = 3.1f;
constexpr unsigned kRockShapes = 8; // tried at every portal

int trianglesInRoom(const MeshData& mesh, const glm::vec3& origin, const TrackSamples& samples, const std::vector<size_t>& which, float half)
{
    int found = 0;
    std::vector<std::pair<glm::vec3, glm::vec3>> bounds;
    glm::vec3 lowest(1e9f), highest(-1e9f);
    for (size_t t = 0; t < mesh.indices.size() / 3; ++t) {
        const std::vector<glm::vec3> c = corners(mesh, t);
        bounds.push_back({glm::min(c[0], glm::min(c[1], c[2])), glm::max(c[0], glm::max(c[1], c[2]))});
        lowest = glm::min(lowest, bounds.back().first);
        highest = glm::max(highest, bounds.back().second);
    }
    for (const size_t i : which) {
        const Frame& f = samples.frames[i];
        const glm::vec3 position = f.position - origin;
        const float reach = glm::length(glm::vec2(half, kRoomTop)) + samples.spacing;
        if (glm::any(glm::greaterThan(lowest, position + reach)) || glm::any(glm::lessThan(highest, position - reach)))
            continue;
        for (size_t t = 0; t < bounds.size(); ++t) {
            if (glm::any(glm::greaterThan(bounds[t].first, position + reach)) || glm::any(glm::lessThan(bounds[t].second, position - reach)))
                continue;
            std::vector<glm::vec3> polygon = corners(mesh, t);
            for (glm::vec3& p : polygon) {
                const glm::vec3 d = p - position;
                p = {glm::dot(d, f.right), glm::dot(d, f.up), glm::dot(d, f.tangent)};
            }
            if (entersBox(polygon, {-half, kRoomBottom, 0.0f}, {half, kRoomTop, 0.7f * samples.spacing}))
                ++found;
        }
    }
    return found;
}

// Edges of a single triangle, away from the steps under the portals.
int cracks(const MeshData& mesh, const Earthworks& works)
{
    using Key = std::tuple<float, float, float>;
    const auto key = [](const glm::vec3& p) { return Key(p.x, p.y, p.z); };
    std::map<std::pair<Key, Key>, int> edges;
    for (size_t t = 0; t < mesh.indices.size() / 3; ++t) {
        const std::vector<glm::vec3> c = corners(mesh, t);
        for (size_t k = 0; k < 3; ++k) {
            const Key a = key(c[k]), b = key(c[(k + 1) % 3]);
            edges[std::minmax(a, b)] += a < b ? 1 : -1;
        }
    }
    float lowest = 0.0f;
    for (const Vertex& v : mesh.vertices)
        lowest = std::min(lowest, v.position.y);
    int count = 0;
    for (const auto& [edge, balance] : edges) {
        if (balance == 0)
            continue;
        const glm::vec2 a(std::get<0>(edge.first), std::get<2>(edge.first)), b(std::get<0>(edge.second), std::get<2>(edge.second));
        // The rim of the underside rests on the sea floor, where a split makes no gap.
        bool onFace = std::get<1>(edge.first) < lowest + 0.01f && std::get<1>(edge.second) < lowest + 0.01f;
        for (const models::GroundEdit::Line& face : works.faces()) {
            const glm::vec2 along = glm::normalize(face[1] - face[0]);
            const auto away = [&](const glm::vec2& p) { return std::abs(along.x * (p.y - face[0].y) - along.y * (p.x - face[0].x)); };
            onFace = onFace || (away(a) < 0.02f && away(b) < 0.02f);
        }
        count += onFace ? 0 : 1;
    }
    return count;
}

void checkFaces(const MeshData& mesh)
{
    CHECK(!mesh.indices.empty());
    for (size_t t = 0; t < mesh.indices.size() / 3; ++t) {
        const std::vector<glm::vec3> c = corners(mesh, t);
        glm::vec3 shading(0.0f);
        for (size_t k = 0; k < 3; ++k)
            shading += mesh.vertices[mesh.indices[3 * t + k]].normal;
        CHECK(glm::dot(glm::cross(c[1] - c[0], c[2] - c[0]), shading) > 0.0f);
    }
}

struct Report {
    int tunnels = 0;
    int rocksInRoom = 0; // triangles of the portals, on any part of the track
    double milliseconds = 0.0;
};

// Everything that has to hold for one track on one island. allowedGap is for tracks with corners
// or wild curves, where a slit may open next to the last stone of the wall.
Report checkSite(const std::string& name, const TrackSamples& samples, const Site& site, float allowedGap)
{
    const auto start = std::chrono::steady_clock::now();
    const Earthworks works(samples, site.island, site.origin);
    const MeshData ground = models::reshapeIsland(site.island, works);
    Report report;
    report.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    report.tunnels = static_cast<int>(works.tunnels().size());

    std::vector<size_t> nearby;
    for (size_t i = 0; i < samples.frames.size(); ++i) {
        if (glm::length(planar(samples.frames[i].position - site.origin)) < site.island.reach + 8.0f)
            nearby.push_back(i);
    }
    if (nearby.empty())
        return report;

    const int inRoom = trianglesInRoom(ground, site.origin, samples, nearby, kRoomHalf);
    const int open = cracks(ground, works);
    if (inRoom || open)
        std::printf("%s: %d triangles in the way, %d open edges\n", name.c_str(), inRoom, open);
    CHECK(inRoom == 0);
    CHECK(open == 0);

    const models::TunnelShape& shape = works.shape();
    for (const Earthworks::Tunnel& tunnel : works.tunnels()) {
        // Ground covers the whole vault.
        const std::vector<glm::mat4> sections = works.sections(tunnel);
        float cover = 100.0f;
        for (size_t n = 1; n + 1 < sections.size(); ++n) {
            for (float x = -shape.halfWidth; x <= shape.halfWidth; x += 0.8f) {
                const float vault = shape.springing + std::sqrt(std::max(shape.halfWidth * shape.halfWidth - x * x, 0.0f));
                const glm::vec3 p(sections[n] * glm::vec4(x, vault, 0.0f, 1.0f));
                cover = std::min(cover, works.height(planar(p)) - p.y);
            }
        }
        // The rock around a portal hides the step in the ground.
        float highest = -100.0f, gap = 0.0f;
        for (const Earthworks::Portal& portal : tunnel.portals) {
            const auto around = [&](float x, float z) { return works.groundAround(portal, x, z); };
            for (float x = -16.0f; x <= 16.0f; x += 0.25f) {
                const float front = around(x, 0.0f), back = around(x, -1e-4f);
                const float reach = models::portalReach(shape, around, x < 0.0f ? -1.0f : 1.0f);
                if (std::abs(x) < 4.5f)
                    highest = std::max(highest, front);
                // The rock goes a unit further and higher.
                if (std::abs(back - front) > 0.12f) {
                    const float top = std::abs(x) > reach + 1.0f ? -100.0f : shape.wallTop(x) + 0.5f;
                    gap = std::max(gap, std::max(back, front) - top);
                }
            }
        }
        if (cover < 1.0f || highest > -1.0f || gap > allowedGap)
            std::printf("%s: tunnel cover %.2f, threshold %.2f, gap %.2f\n", name.c_str(), cover, highest, gap);
        CHECK(cover > 1.0f);
        CHECK(highest < -1.0f);
        CHECK(gap <= allowedGap);

        MeshData built = models::whaleBones(shape, works.ribs(tunnel));
        for (const Earthworks::Portal& portal : tunnel.portals) {
            const auto around = [&](float x, float z) { return works.groundAround(portal, x, z); };
            for (unsigned seed = 1; seed <= kRockShapes; ++seed) {
                MeshData rock;
                rock.append(models::tunnelPortal(shape, portal.roll, around, 17u * seed), portal.matrix());
                report.rocksInRoom += trianglesInRoom(rock, site.origin, samples, nearby, kRoomInTunnel);
                built.append(rock);
            }
        }
        built.append(models::tunnelLining(shape, sections));
        built.append(models::tunnelFloor(shape, sections));
        checkFaces(built);
        std::vector<size_t> inside;
        for (size_t n = 0; n < tunnel.count + 32; ++n) // and as far as the ribs go
            inside.push_back((tunnel.first + samples.frames.size() + n - 16) % samples.frames.size());
        CHECK(trianglesInRoom(built, site.origin, samples, inside, kRoomInTunnel) == 0);
    }

    // Where a palm may stand, it keeps clear of the train.
    Rng rng(3);
    for (int i = 0; i < 300; ++i) {
        const glm::vec2 p(rng.range(-site.island.reach, site.island.reach), rng.range(-site.island.reach, site.island.reach));
        if (!works.leavesRoom(p, 4.0f, 16.0f))
            continue;
        const float foot = works.height(p);
        for (const size_t k : nearby) {
            const glm::vec3 d = samples.frames[k].position - site.origin - glm::vec3(p.x, foot, p.y);
            CHECK(glm::length(planar(d)) > kRoomHalf + 2.0f || d.y > 15.0f || d.y < -kRoomTop);
        }
    }
    return report;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const World world;
    std::vector<Site> sites;
    for (const IslandSite& site : world.sites) {
        sites.push_back({models::island(site.params), site.position});
        if (site.lighthouseHeight == 0.0f)
            continue;
        const auto& height = sites.back().island.height;
        CHECK(site.lighthouseRadius > 0.0f && site.lighthouseRadius <= kWidestLighthouse * site.lighthouseHeight);
        const float foot = 1.55f * kWidestLighthouse * site.lighthouseHeight; // with the step in front of the door
        for (float a = 0.0f; a < 6.3f; a += 0.05f)
            CHECK(std::abs(height(foot * std::sin(a), foot * std::cos(a)) - height(0.0f, 0.0f)) < 0.05f);
    }

    const auto checkTrack = [&](const std::string& name, const Track& track, float allowedGap) {
        const TrackSamples samples(track);
        Report total;
        for (size_t i = 0; i < sites.size(); ++i) {
            const Report r = checkSite(name + " on island " + std::to_string(i), samples, sites[i], allowedGap);
            total.tunnels += r.tunnels;
            total.rocksInRoom += r.rocksInRoom;
            total.milliseconds += r.milliseconds;
        }
        return total;
    };
    std::map<std::string, int> tunnels;
    for (const std::string& name : kTracks) {
        Track track = loaded(name);
        for (const CurveType type : {CurveType::BSpline, CurveType::Cardinal, CurveType::Linear}) {
            track.setCurveType(type);
            const Report r = checkTrack(name + " " + std::to_string(static_cast<int>(type)), track, type == CurveType::Linear ? 0.5f : 0.0f);
            std::printf("%-14s curve %d: %d tunnels, ground of all islands rebuilt in %.1f ms\n", name.c_str(), static_cast<int>(type), r.tunnels, r.milliseconds);
            CHECK(r.rocksInRoom == 0);
            if (type == CurveType::BSpline)
                tunnels[name] = r.tunnels;
        }
    }
    CHECK(tunnels["archipelago"] == 1);
    CHECK(tunnels["figure8"] == 1);
    CHECK(tunnels["three_tunnels"] == 3);
    CHECK(tunnels["big_drop"] == 0); // passes high above the islands

    // The game sees the same hills, and no lighthouse where the track needs its place.
    World game;
    game.track.load(assetPath("tracks/figure8.txt"));
    Terrain terrain(game.sites);
    const float before = terrain.height(24.0f, -9.0f);
    const glm::vec3 inTower(0.0f, terrain.height(0.0f, 0.0f) + 10.0f, 0.0f);
    CHECK(terrain.solid(inTower));
    terrain.follow(game.track);
    CHECK(!terrain.solid(inTower));
    const Earthworks works(TrackSamples(game.track), sites[0].island, sites[0].origin);
    CHECK(terrain.height(24.0f, -9.0f) == works.height({24.0f, -9.0f}));
    CHECK(terrain.height(24.0f, -9.0f) != before);

    // Drag points of the track to places on the islands.
    Rng rng(5);
    for (int drag = 0; drag < 40; ++drag) {
        const std::string& name = kTracks[static_cast<size_t>(drag) % kTracks.size()];
        Track track = loaded(name);
        const size_t index = std::min(static_cast<size_t>(rng.uniform() * static_cast<float>(track.points().size())), track.points().size() - 1);
        ControlPoint point = track.points()[index];
        const Site& site = sites[static_cast<size_t>(drag) % sites.size()];
        point.position = site.origin + glm::vec3(rng.range(-30.0f, 30.0f), rng.range(2.0f, 25.0f), rng.range(-30.0f, 30.0f));
        track.setPoint(static_cast<int>(index), point);
        checkTrack("drag " + std::to_string(drag) + " " + name, track, 0.5f);
    }
    std::puts("tunnels ok");
}
