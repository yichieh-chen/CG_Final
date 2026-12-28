// Supports: every stretch of track that needs one has it, no timber is in the way of a train, a tunnel
// or a lighthouse, and nothing ends in the air.
#include "check.h"
#include "core/Assets.h"
#include "core/Models.h"
#include "core/Rng.h"
#include "drawn_shapes.h"
#include "game/Turret.h"
#include "world/Earthworks.h"
#include "world/TrackMesh.h"
#include "world/TrackSupports.h"
#include "world/TrainParts.h"
#include "world/World.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <string>
#include <vector>

namespace {

const std::vector<std::string> kTracks = {"archipelago", "big_drop", "corkscrew", "figure8", "loop0", "reset", "sea_loop", "spiral",
                                          "sqiggle", "three_tunnels", "uneven_flat"};
constexpr float kSeaFloor = -18.0f;

// The columns of halves go from the middle to three faces. A line is a box with only one of them.
struct Box {
    Box(const glm::vec3& m, const glm::mat3& h) : middle(m), halves(h), reach(glm::length(h[0]) + glm::length(h[1]) + glm::length(h[2])) {}
    glm::vec3 middle;
    glm::mat3 halves;
    float reach;
};

// Two boxes touch unless a plane fits between them.
bool touch(const Box& a, const Box& b)
{
    if (glm::length(b.middle - a.middle) > a.reach + b.reach)
        return false;
    const auto apart = [&](const glm::vec3& axis) {
        float reach = 0.0f;
        for (int i = 0; i < 3; ++i)
            reach += std::abs(glm::dot(axis, a.halves[i])) + std::abs(glm::dot(axis, b.halves[i]));
        return std::abs(glm::dot(axis, b.middle - a.middle)) > reach;
    };
    for (int i = 0; i < 3; ++i) {
        if (apart(a.halves[i]) || apart(b.halves[i]))
            return false;
        for (int k = 0; k < 3; ++k) {
            if (apart(glm::cross(a.halves[i], b.halves[k])))
                return false;
        }
    }
    return true;
}

// The supports are a list of boxes with six faces of four vertices, the ends last.
std::vector<Box> timbers(const MeshData& mesh)
{
    constexpr size_t kVertices = 24;
    CHECK(mesh.vertices.size() % kVertices == 0 && mesh.indices.size() == mesh.vertices.size() / 4 * 6);
    std::vector<Box> result;
    for (size_t first = 0; first < mesh.vertices.size(); first += kVertices) {
        const auto corner = [&](size_t i) { return mesh.vertices[first + i].position; };
        const glm::vec3 to = 0.5f * (corner(16) + corner(18)), from = 0.5f * (corner(20) + corner(22));
        result.push_back({0.5f * (from + to), glm::mat3(0.5f * (corner(17) - corner(16)), 0.5f * (corner(18) - corner(17)), 0.5f * (to - from))});
    }
    return result;
}

std::vector<Box> edges(const MeshData& mesh, const glm::mat4& place)
{
    std::vector<Box> result;
    const auto point = [&](size_t index) { return glm::vec3(place * glm::vec4(mesh.vertices[mesh.indices[index]].position, 1.0f)); };
    for (size_t t = 0; t < mesh.indices.size(); t += 3) {
        for (size_t k = 0; k < 3; ++k) {
            const glm::vec3 a = point(t + k), b = point(t + (k + 1) % 3);
            result.push_back({0.5f * (a + b), glm::mat3(0.5f * (b - a), glm::vec3(0.0f), glm::vec3(0.0f))});
        }
    }
    return result;
}

// What a car fills, as one box for every unit of its height.
class Outline {
public:
    void add(const MeshData& mesh, const glm::mat4& place = glm::mat4(1.0f))
    {
        for (const Box& edge : edges(mesh, place)) {
            glm::vec3 a = edge.middle - edge.halves[0], b = edge.middle + edge.halves[0];
            if (a.y > b.y)
                std::swap(a, b);
            for (int k = static_cast<int>(std::floor(a.y)); k <= static_cast<int>(std::floor(b.y)); ++k) {
                Slice& slice = m_slices[static_cast<size_t>(std::clamp(k + 2, 0, 19))];
                const float height = std::max(b.y - a.y, 1e-6f);
                for (const float t : {(static_cast<float>(k) - a.y) / height, (static_cast<float>(k) + 1.0f - a.y) / height}) {
                    const glm::vec3 p = glm::mix(a, b, std::clamp(t, 0.0f, 1.0f));
                    slice.lo = glm::min(slice.lo, p);
                    slice.hi = glm::max(slice.hi, p);
                }
            }
        }
    }

    std::vector<Box> boxes(const glm::mat4& pose) const
    {
        std::vector<Box> result;
        for (const Slice& slice : m_slices) {
            if (slice.lo.x > slice.hi.x)
                continue;
            const glm::vec3 half = 0.5f * (slice.hi - slice.lo);
            result.push_back({glm::vec3(pose * glm::vec4(0.5f * (slice.lo + slice.hi), 1.0f)),
                              glm::mat3(half.x * glm::vec3(pose[0]), half.y * glm::vec3(pose[1]), half.z * glm::vec3(pose[2]))});
        }
        return result;
    }

private:
    struct Slice {
        glm::vec3 lo{1e9f};
        glm::vec3 hi{-1e9f};
    };
    std::array<Slice, 20> m_slices;
};

// The four cars as they are drawn: riders with raised arms, wheels, and the gun in every direction.
std::array<Outline, 4> realCars()
{
    using glm::translate;
    const glm::mat4 one(1.0f);
    TrainCarPose pose;
    pose.frontBogie = translate(one, {0.0f, 0.0f, 3.0f});
    pose.rearBogie = translate(one, {0.0f, 0.0f, -3.0f});
    std::array<Outline, 4> cars;
    cars[0].add(models::locomotive());
    cars[0].add(models::driveFrame());
    for (int turn = 0; turn < 8; ++turn) {
        pose.frontRolled = pose.rearRolled = static_cast<float>(turn);
        const RunningGear gear = runningGear(pose, true);
        for (size_t i = 0; i < 2; ++i) {
            cars[0].add(models::sideRod(), gear.sideRods[i]);
            cars[0].add(models::mainRod(), gear.mainRods[i]);
            cars[0].add(models::pistonRod(), gear.pistonRods[i]);
        }
    }
    for (const size_t i : {size_t(1), size_t(2)}) {
        cars[i].add(models::passengerCar(glm::vec3(1.0f)));
        for (const glm::vec3& seat : models::kPassengerSeats) {
            const RiderPose rider = riderPose(translate(one, seat), 1.0f);
            cars[i].add(models::riderBody(), translate(one, seat));
            cars[i].add(models::riderUpperArms(), rider.upperArms);
            cars[i].add(models::riderForearms(), rider.forearms);
        }
    }
    cars[3].add(models::caboose());
    cars[3].add(models::turretBase(), translate(one, models::kCabooseTurret));
    for (int k = 0; k < 24; ++k) {
        const float yaw = 0.2618f * static_cast<float>(k) - 3.14f;
        for (const float pitch : {Turret::minPitch(yaw), 0.35f, 0.7f, Turret::kMaxPitch}) {
            const glm::mat4 turned = glm::rotate(translate(one, models::kCabooseTurret), yaw, {0.0f, 1.0f, 0.0f});
            const glm::mat4 gun = glm::rotate(translate(turned, models::kTurretPivot), -pitch, {1.0f, 0.0f, 0.0f});
            cars[3].add(models::turretBarrel(), gun);
            cars[3].add(models::gunBarrels(), gun);
        }
    }
    for (size_t i = 0; i < 4; ++i) {
        cars[i].add(models::bogie(), pose.frontBogie);
        if (i > 0)
            cars[i].add(models::bogie(), pose.rearBogie);
    }
    return cars;
}

struct Islands {
    explicit Islands(const World& world) : sites(world.sites)
    {
        for (const IslandSite& site : sites)
            shapes.push_back(models::island(site.params));
    }
    std::vector<IslandSite> sites;
    std::vector<models::Island> shapes;
};

// A track with its islands and supports, as the game builds them.
struct Built {
    Built(const Track& t, const Islands& islands) : track(t), samples(t)
    {
        for (size_t i = 0; i < islands.sites.size(); ++i) {
            const IslandSite& site = islands.sites[i];
            works.emplace_back(samples, islands.shapes[i], site.position);
            land.add(works.back(), site.position, islands.shapes[i].reach, site.lighthouseHeight);
        }
        TrackMeshOptions options;
        options.land = &land;
        const auto start = std::chrono::steady_clock::now();
        supports = buildTrackSupports(track, options);
        milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        parts = timbers(supports.mesh);
    }
    float ground(const glm::vec3& p) const { return std::max(land.height({p.x, p.z}), kSeaFloor); }

    const Track& track;
    TrackSamples samples;
    std::deque<Earthworks> works;
    SupportLand land;
    TrackSupports supports;
    std::vector<Box> parts;
    double milliseconds = 0.0;
};

// The space of a tie and what is right under it, where the cap of a support has to be.
Box underRails(const Track& track, float s, float top, float bottom)
{
    const Frame f = track.frameAt(s);
    return {f.position - 0.5f * (top + bottom) * f.up, glm::mat3(2.5f * f.right, 0.5f * (bottom - top) * f.up, 0.4f * f.tangent)};
}

// A player can drag points into bends of less than 10 units, where a car cuts through its own rails.
bool drivable(const Track& track, float middleOfCar)
{
    for (float s = middleOfCar - 9.0f; s < middleOfCar + 8.0f; s += 2.0f) {
        if (glm::dot(track.frameAt(s).tangent, track.frameAt(s + 2.0f).tangent) < std::cos(0.2f))
            return false;
    }
    return true;
}

// Moves the real train round the track.
int partsInTheWay(const Built& built, const std::array<Outline, 4>& cars)
{
    struct Place {
        Box tie, cap;
    };
    std::vector<Place> places;
    for (const float s : built.supports.places)
        places.push_back({underRails(built.track, s, 0.6f, 1.1f), underRails(built.track, s, 1.2f, 1.8f)});

    int found = 0;
    Train train;
    const int steps = static_cast<int>(built.track.length() / 1.5f);
    for (int i = 0; i < steps; ++i) {
        train.place(built.track, built.track.length() * static_cast<float>(i) / static_cast<float>(steps));
        for (size_t k = 0; k < cars.size(); ++k) {
            const float behind = 0.5f * Train::kBogieSpacing + static_cast<float>(k) * (Train::kCarLength + Train::kCarGap);
            if (!drivable(built.track, train.position() - behind))
                continue;
            const glm::mat4 pose = train.carPose(built.track, static_cast<int>(k)).body;
            const std::vector<Box> car = cars[k].boxes(pose);
            const auto meetsCar = [&](const Box& box) { return std::any_of(car.begin(), car.end(), [&](const Box& slice) { return touch(slice, box); }); };
            const Box around{glm::vec3(pose * glm::vec4(0.0f, 6.0f, 0.0f, 1.0f)), glm::mat3(11.0f)};
            for (const Box& part : built.parts) {
                if (!touch(around, part) || !meetsCar(part))
                    continue;
                // Where the track bends or twists too much for a long car, its ends dip into the ties. Then
                // they also reach the cap under these, which is not the fault of the support.
                if (std::none_of(places.begin(), places.end(), [&](const Place& p) { return touch(p.cap, part) && meetsCar(p.tie); }))
                    ++found;
            }
        }
    }
    return found;
}

// Portals, whale ribs, the inside of the tunnels, and the lighthouses that stand.
int partsInBuildings(const Built& built, const Islands& islands)
{
    std::vector<Box> buildings;
    const auto add = [&](const MeshData& mesh, const glm::mat4& place) {
        const std::vector<Box> lines = edges(mesh, place);
        buildings.insert(buildings.end(), lines.begin(), lines.end());
    };
    for (size_t i = 0; i < islands.sites.size(); ++i) {
        const Earthworks& works = built.works[i];
        const models::TunnelShape& shape = works.shape();
        const glm::mat4 place = glm::translate(glm::mat4(1.0f), islands.sites[i].position);
        unsigned seed = 11u + 101u * static_cast<unsigned>(i); // as in WorldRenderer::rebuildGround()
        for (const Earthworks::Tunnel& tunnel : works.tunnels()) {
            add(models::whaleBones(shape, works.ribs(tunnel)), place);
            for (const Earthworks::Portal& portal : tunnel.portals) {
                add(models::tunnelPortal(shape, portal.roll, [&](float x, float z) { return works.groundAround(portal, x, z); }, seed), place * portal.matrix());
                seed += 17u;
            }
            for (const glm::mat4& section : works.sections(tunnel)) {
                const glm::mat4 m = place * section;
                buildings.push_back({glm::vec3(m * glm::vec4(0.0f, 4.0f, 0.0f, 1.0f)),
                                     glm::mat3(shape.halfWidth * glm::vec3(m[0]), 4.0f * glm::vec3(m[1]), 1.0f * glm::vec3(m[2]))});
            }
        }
        const float tower = islands.sites[i].lighthouseHeight;
        if (tower > 0.0f && works.leavesLighthouse(tower)) {
            models::LighthouseParams params;
            params.height = tower;
            params.radius = 0.13f * tower;
            add(models::lighthouse(params), glm::translate(place, {0.0f, works.height(glm::vec2(0.0f)), 0.0f}));
        }
    }
    int found = 0;
    for (const Box& part : built.parts)
        found += std::any_of(buildings.begin(), buildings.end(), [&](const Box& line) { return touch(line, part); });
    return found;
}

// Every end of a timber is in the ground or on another timber, and all of them hold each other up.
int loose(const Built& built)
{
    constexpr float kTip = 0.7f; // a beam may stand out by nearly twice as much
    const std::vector<Box>& parts = built.parts;
    const auto tip = [](const Box& part, float end) {
        const glm::vec3 axis = kTip * glm::normalize(part.halves[2]);
        return Box{part.middle + end * (part.halves[2] - 0.8f * axis), glm::mat3(part.halves[0], part.halves[1], axis)};
    };
    int found = 0;
    std::vector<size_t> held;
    std::vector<char> seen(parts.size(), 0);
    for (size_t i = 0; i < parts.size(); ++i) {
        for (const float end : {-1.0f, 1.0f}) {
            const glm::vec3 last = parts[i].middle + end * parts[i].halves[2];
            const Box t = tip(parts[i], end);
            if (last.y <= built.ground(last) + 0.01f) {
                if (!seen[i])
                    held.push_back(i);
                seen[i] = 1;
                continue;
            }
            bool rests = false;
            for (size_t k = 0; k < parts.size() && !rests; ++k)
                rests = k != i && touch(t, parts[k]);
            found += rests ? 0 : 1;
            if (!rests) std::printf("  loose end (%.1f %.1f %.1f) of a part %.1f long, half %.2f, slope %.2f\n", t.middle.x, t.middle.y, t.middle.z, 2 * glm::length(parts[i].halves[2]), glm::length(parts[i].halves[0]), std::abs(glm::normalize(parts[i].halves[2]).y));
        }
    }
    for (size_t next = 0; next < held.size(); ++next) {
        for (size_t k = 0; k < parts.size(); ++k) {
            if (!seen[k] && touch(parts[held[next]], parts[k])) {
                seen[k] = 1;
                held.push_back(k);
            }
        }
    }
    return found + static_cast<int>(std::count(seen.begin(), seen.end(), char(0)));
}

// The longest stretch without a support that is neither steep nor upside down, nor close to the ground
// or in it.
float longestWithout(const Built& built)
{
    const float length = built.track.length();
    const int count = static_cast<int>(length);
    const float step = length / static_cast<float>(count);
    std::vector<char> supported(static_cast<size_t>(count), 0);
    for (const float place : built.supports.places) {
        CHECK(place >= 0.0f && place < length);
        supported[std::min(static_cast<size_t>(place / step), supported.size() - 1)] = 1;
        // There is a timber under the ties.
        const Box cap = underRails(built.track, place, 1.4f, 1.6f);
        CHECK(std::any_of(built.parts.begin(), built.parts.end(), [&](const Box& part) { return touch(cap, part); }));
    }
    float longest = 0.0f, since = 0.0f;
    for (int i = 0; i < 2 * count; ++i) {
        const Frame f = built.track.frameAt(static_cast<float>(i % count) * step);
        const float under = f.position.y - 1.1f * f.up.y - 3.5f * std::abs(f.right.y); // the lowest corner of a tie
        const bool needs = f.up.y > 0.51f && under - built.ground(f.position) > 2.5f;
        since = needs && !supported[static_cast<size_t>(i % count)] ? since + step : 0.0f;
        longest = std::max(longest, since);
    }
    return longest;
}

// Returns the number of triangles.
size_t checkSupports(const std::string& name, const Track& track, const Islands& islands, const std::array<Outline, 4>& cars)
{
    const Built built(track, islands);
    const float longest = longestWithout(built);
    const size_t count = built.supports.mesh.indices.size() / 3;
    const int inTrain = partsInTheWay(built, cars), inBuildings = partsInBuildings(built, islands), inAir = loose(built);
    std::printf("%-18s length %5.0f, %3d supports, %5d triangles, %.2f ms, at most %4.1f without; in the way of a train %d, of a building %d, loose %d\n",
                name.c_str(), static_cast<double>(track.length()), static_cast<int>(built.supports.places.size()), static_cast<int>(count),
                built.milliseconds, static_cast<double>(longest), inTrain, inBuildings, inAir);
    CHECK(longest <= 1.5f * TrackMeshOptions().supportSpacing + 1.0f);
    CHECK(inTrain == 0);
    CHECK(inBuildings == 0);
    CHECK(inAir == 0);
    CHECK(static_cast<float>(count) < std::max(9000.0f, 8.0f * track.length()));
    return count;
}

void testAllTracks(const Islands& islands, const std::array<Outline, 4>& cars)
{
    size_t triangles = 0;
    for (const std::string& name : kTracks) {
        Track track;
        track.load(assetPath("tracks/" + name + ".txt"));
        triangles += checkSupports(name, track, islands, cars);
    }
    std::printf("supports of all tracks: %d triangles\n", static_cast<int>(triangles));
}

// Tracks that were drawn with the mouse.
void testDrawnTracks(World world, const Islands& islands, const std::array<Outline, 4>& cars)
{
    SketchTool tool;
    for (const DrawnShape& shape : drawnShapes()) {
        tool.start(world);
        if (drawWith(tool, world, shape.line))
            checkSupports(shape.name, world.track, islands, cars);
    }
}

// Wherever a player drags a point, no timber may come into the way of the train or hang in the air.
void testDrags(const Islands& islands, const std::array<Outline, 4>& cars)
{
    constexpr int kDrags = 40;
    Rng rng(9);
    int bare = 0;
    for (int drag = 0; drag < kDrags; ++drag) {
        Track track;
        track.load(assetPath("tracks/" + kTracks[static_cast<size_t>(drag) % kTracks.size()] + ".txt"));
        for (int moved = 0; moved < 1 + drag % 3; ++moved) {
            const int index = static_cast<int>(rng.uniform() * 0.999f * static_cast<float>(track.points().size()));
            ControlPoint point = track.points()[static_cast<size_t>(index)];
            point.position = Track::clampToEditArea(point.position + glm::vec3(rng.range(-60.0f, 60.0f), rng.range(-20.0f, 40.0f), rng.range(-60.0f, 60.0f)));
            track.setPoint(index, point);
        }
        const Built built(track, islands);
        const int inTrain = partsInTheWay(built, cars), inBuildings = partsInBuildings(built, islands), inAir = loose(built);
        if (inTrain || inBuildings || inAir)
            std::printf("drag %d: in the way of a train %d, of a building %d, loose %d\n", drag, inTrain, inBuildings, inAir);
        CHECK(inTrain == 0);
        CHECK(inBuildings == 0);
        CHECK(inAir == 0);
        bare += longestWithout(built) > 1.5f * TrackMeshOptions().supportSpacing + 1.0f ? 1 : 0;
    }
    std::printf("%d random drags: %d with a longer stretch without supports\n", kDrags, bare);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const Islands islands{World()};
    const std::array<Outline, 4> cars = realCars();
    testAllTracks(islands, cars);
    testDrags(islands, cars);
    testDrawnTracks(World(), islands, cars);
    std::puts("supports ok");
}
