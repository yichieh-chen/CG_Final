#include "park/Sights.h"

#include "core/ModelKit.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace park {

namespace {

using models::kit::place;
using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kTwoPi = 6.28318531f;
constexpr float kArchHalf = 19.0f;    // the camera of a journey flies through
constexpr float kArchHeight = 29.0f;
constexpr float kFromRide = 64.0f;    // no sight stands in the picture of a ride
constexpr float kFromDragon = 100.0f;
const glm::vec3 kRed(0.86f, 0.06f, 0.05f), kCream(0.95f, 0.86f, 0.66f), kGold(1.0f, 0.62f, 0.08f), kTeal(0.03f, 0.55f, 0.5f), kDark(0.05f, 0.045f, 0.07f),
    kViolet(0.42f, 0.07f, 0.8f), kSand(0.85f, 0.62f, 0.32f), kOrange(1.0f, 0.3f, 0.04f), kPink(1.0f, 0.2f, 0.42f);

MeshPtr keep(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

MeshData lamp(float size, const glm::vec3& color) { return models::kit::glowing(models::sphere(size, 10, color), models::kit::Glow::Lamp); }

MeshData isle(float radius)
{
    return models::lathe({{0.0f, -7.0f}, {1.25f * radius, -7.0f}, {1.05f * radius, -1.0f}, {0.9f * radius, 1.0f}, {0.6f * radius, 1.9f}, {0.0f, 2.2f}}, 26, kSand);
}

// In bands of two colours.
MeshData column(float radius, float from, float to, float band, const glm::vec3& a, const glm::vec3& b)
{
    MeshData all;
    int i = 0;
    for (float y = from; y < to - 0.01f; y += band, ++i)
        all.append(models::cylinder(radius, radius, std::min(band, to - y), 12, i % 2 ? b : a), place({0.0f, y, 0.0f}));
    return all;
}

// A cone whose segments change colour.
MeshData stripedCone(float radius, float bottom, float top, float tip, int segments, const glm::vec3& a, const glm::vec3& b)
{
    MeshData all;
    for (int i = 0; i < segments; ++i) {
        const float from = kTwoPi * static_cast<float>(i) / static_cast<float>(segments), to = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segments);
        const glm::vec3 p(radius * std::cos(from), bottom, radius * std::sin(from)), q(radius * std::cos(to), bottom, radius * std::sin(to));
        const glm::vec3 r(tip * std::cos(from), top, tip * std::sin(from)), s(tip * std::cos(to), top, tip * std::sin(to));
        const glm::vec3& color = i % 2 ? b : a;
        models::kit::addPolygon(all, {r, s, q}, color);
        models::kit::addPolygon(all, {r, q, p}, color);
    }
    return all;
}

MeshData pennant(const glm::vec3& color) // on a pole of 6 units
{
    MeshData all = models::cylinder(0.18f, 0.12f, 6.0f, 6, kCream);
    all.append(models::kit::prism({{0.0f, 0.0f}, {3.6f, 1.0f}, {0.0f, 2.0f}}, 0.2f, color), place({0.15f, 3.9f, 0.0f}));
    return all;
}

MeshData gateMesh()
{
    MeshData all = isle(19.0f);
    for (const float side : {-1.0f, 1.0f}) {
        all.append(column(2.6f, 1.0f, 21.0f, 3.4f, kRed, kCream), place({11.0f * side, 0.0f, 0.0f}));
        all.append(stripedCone(4.0f, 21.0f, 28.0f, 0.1f, 12, kTeal, kGold), place({11.0f * side, 0.0f, 0.0f}));
        all.append(pennant(kOrange), place({11.0f * side, 27.0f, 0.0f}));
    }
    std::vector<glm::vec2> sign;
    for (int i = 0; i <= 12; ++i) {
        const float x = 9.6f * (1.0f - static_cast<float>(i) / 6.0f);
        sign.push_back({x, 19.5f + 4.5f * std::cos(0.16f * x)});
    }
    sign.push_back({-9.6f, 15.5f});
    sign.push_back({9.6f, 15.5f});
    all.append(models::kit::prism(sign, 1.8f, kViolet));
    for (int i = 0; i < 7; ++i)
        all.append(lamp(0.75f, kGold), place({2.6f * static_cast<float>(i - 3), 17.4f, 1.1f}));
    for (const float side : {-1.0f, 1.0f}) // the gate itself hangs open
        all.append(models::kit::bevelBox({3.4f, 5.0f, 0.3f}, 0.15f, kTeal), place({5.8f * side, 7.0f, 2.0f}, {0.0f, 38.0f * side, 0.0f}));
    return all;
}

MeshData duckMesh()
{
    const glm::vec3 yellow(1.0f, 0.55f, 0.02f);
    MeshData all;
    all.append(models::kit::ellipsoid({8.5f, 6.5f, 11.0f}, 22, yellow), place({0.0f, 3.0f, 0.0f}));
    all.append(models::kit::ellipsoid({3.6f, 2.4f, 4.6f}, 14, yellow), place({0.0f, 8.2f, -9.5f}, {-38.0f, 0.0f, 0.0f}));
    all.append(models::sphere(6.0f, 20, yellow), place({0.0f, 14.0f, 5.5f}));
    all.append(models::kit::ellipsoid({3.2f, 1.0f, 3.4f}, 14, kOrange), place({0.0f, 13.4f, 11.5f}));
    all.append(models::kit::ellipsoid({2.7f, 0.8f, 2.6f}, 14, kRed), place({0.0f, 12.3f, 11.0f}));
    for (const float side : {-1.0f, 1.0f}) {
        all.append(models::sphere(1.15f, 12, kDark), place({3.0f * side, 15.6f, 10.0f}));
        all.append(models::sphere(0.4f, 8, kCream), place({3.0f * side, 16.1f, 11.0f}));
        all.append(models::kit::ellipsoid({1.4f, 3.6f, 6.0f}, 14, 0.8f * yellow), place({8.0f * side, 4.4f, -1.0f}));
    }
    // A sailor's cap
    all.append(models::lathe({{0.0f, 0.0f}, {3.0f, 0.0f}, {3.0f, 1.3f}, {3.9f, 1.9f}, {3.4f, 3.0f}, {0.0f, 3.3f}}, 18, kCream), place({0.0f, 18.8f, 4.6f}, {-12.0f, 0.0f, 9.0f}));
    all.append(models::cylinder(3.1f, 3.1f, 0.7f, 18, kRed), place({0.0f, 18.9f, 4.6f}, {-12.0f, 0.0f, 9.0f}));
    return all;
}

MeshData balloonMesh()
{
    MeshData all;
    constexpr int kBands = 9;
    for (int i = 0; i < kBands; ++i) {
        const auto ring = [](int k) {
            const float a = 3.0f * static_cast<float>(k) / kBands;
            return glm::vec2(9.5f * std::sin(a) + (k == kBands ? 0.4f : 0.0f), 36.0f + 10.5f * std::cos(a));
        };
        all.append(models::lathe({ring(i + 1), ring(i)}, 20, i % 3 == 0 ? kRed : i % 3 == 1 ? kCream : kTeal));
    }
    all.append(models::cylinder(2.0f, 2.4f, 2.8f, 12, glm::vec3(0.5f, 0.24f, 0.08f)), place({0.0f, 18.0f, 0.0f}));
    for (int i = 0; i < 4; ++i) {
        const float a = kTwoPi * (static_cast<float>(i) + 0.5f) / 4.0f;
        all.append(models::kit::tube({{2.2f * std::cos(a), 20.6f, 2.2f * std::sin(a)}, {4.6f * std::cos(a), 28.5f, 4.6f * std::sin(a)}}, {0.13f, 0.13f}, 5, kDark));
    }
    all.append(models::kit::tube({{0.0f, 18.0f, 0.0f}, {0.8f, 9.0f, 0.4f}, {0.0f, 0.5f, 0.0f}}, {0.16f, 0.16f, 0.16f}, 5, kDark));
    all.append(models::lathe({{0.0f, -1.6f}, {2.6f, -1.6f}, {3.2f, 0.0f}, {2.4f, 1.4f}, {0.0f, 1.8f}}, 14, kOrange));
    return all;
}

MeshData wreckMesh()
{
    MeshData ship = models::sailboat();
    MeshData all;
    const glm::mat4 lies = glm::scale(place({0.0f, -1.5f, 0.0f}, {-17.0f, 0.0f, 24.0f}), glm::vec3(2.5f));
    all.append(ship, lies);
    all.append(models::kit::prism({{0.0f, 0.0f}, {6.5f, 1.5f}, {4.2f, 4.0f}, {5.4f, 7.0f}, {0.4f, 11.0f}}, 0.25f, kCream), lies * glm::translate(glm::mat4(1.0f), {0.2f, 5.5f, 2.2f}) * glm::rotate(glm::mat4(1.0f), 1.2f, {0.0f, 1.0f, 0.0f}));
    all.append(models::barrel(), glm::scale(place({13.0f, 0.0f, 5.0f}, {12.0f, 40.0f, 0.0f}), glm::vec3(1.3f)));
    all.append(models::planks(), glm::scale(place({-12.0f, 0.0f, -6.0f}, {0.0f, 70.0f, 0.0f}), glm::vec3(1.6f)));
    return all;
}

MeshData teacupMesh()
{
    MeshData all = models::lathe({{0.0f, -2.0f}, {7.0f, -2.0f}, {15.0f, 0.6f}, {15.6f, 1.5f}, {14.0f, 1.6f}, {7.0f, 0.6f}, {0.0f, 0.6f}}, 28, kCream);
    MeshData cup = models::lathe({{0.0f, 0.0f}, {5.0f, 0.0f}, {5.2f, 1.0f}, {8.4f, 4.5f}, {10.0f, 11.5f}, {9.2f, 11.5f}, {7.6f, 5.0f}, {0.0f, 3.0f}}, 28, kPink);
    cup.append(models::cylinder(9.75f, 10.1f, 1.2f, 28, kGold), place({0.0f, 9.4f, 0.0f}));
    for (int i = 0; i < 9; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / 9.0f;
        cup.append(models::sphere(1.1f, 10, kCream), place({8.9f * std::cos(a), 6.6f, 8.9f * std::sin(a)}));
    }
    std::vector<glm::vec3> handle;
    for (int i = 0; i <= 10; ++i) {
        const float a = -1.35f + 2.7f * static_cast<float>(i) / 10.0f;
        handle.push_back({8.6f + 5.0f * std::cos(a), 6.6f + 3.6f * std::sin(a), 0.0f});
    }
    cup.append(models::kit::tube(handle, std::vector<float>(handle.size(), 1.0f), 9, kPink));
    all.append(cup, place({0.0f, 0.8f, 0.0f}, {0.0f, 0.0f, 9.0f}));
    return all;
}

MeshData tentMesh()
{
    MeshData all = isle(20.0f);
    all.append(stripedCone(13.0f, 1.6f, 10.0f, 13.6f, 20, kRed, kCream));
    all.append(stripedCone(14.6f, 9.6f, 22.0f, 1.0f, 20, kTeal, kCream));
    all.append(pennant(kRed), place({0.0f, 21.0f, 0.0f}));
    all.append(models::kit::prism({{3.4f, 0.0f}, {0.0f, 7.6f}, {-3.4f, 0.0f}}, 0.6f, kDark), place({0.0f, 1.9f, 13.2f}));
    for (int i = 0; i < 10; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / 10.0f;
        all.append(lamp(0.7f, kGold), place({14.7f * std::cos(a), 9.4f, 14.7f * std::sin(a)}));
    }
    return all;
}

MeshData buoyMesh()
{
    MeshData all;
    const glm::mat4 larger = glm::scale(glm::mat4(1.0f), glm::vec3(2.1f));
    all.append(models::buoy(), larger);
    all.append(models::buoyLamp(), larger);
    return all;
}

const MeshPtr& meshOf(Sight::Kind kind)
{
    static const std::array<MeshPtr, 8> meshes{keep(gateMesh()), keep(duckMesh()), keep(balloonMesh()), keep(wreckMesh()), keep(teacupMesh()), keep(tentMesh()), keep(buoyMesh()),
                                               keep(arch(kArchHalf, kArchHeight, 46.0f))};
    return meshes[static_cast<size_t>(kind)];
}

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

bool besideRides(const glm::vec2& p, float reach)
{
    for (int i = 0; i < kStops; ++i) {
        if (glm::distance(p, flat(glm::vec3(padOf(static_cast<RideId>(i))[3]))) < reach + (static_cast<RideId>(i) == RideId::Dragon ? kFromDragon : kFromRide))
            return true;
    }
    return false;
}

} // namespace

MeshData grey(MeshData mesh)
{
    for (Vertex& v : mesh.vertices)
        v.color = glm::vec3(0.12f + 0.5f * glm::dot(v.color, glm::vec3(0.3f, 0.55f, 0.15f)));
    return mesh;
}

MeshData arch(float halfWidth, float height, float depth)
{
    MeshData all;
    for (const float side : {-1.0f, 1.0f}) {
        all.append(column(1.35f, -depth, height, 4.0f, kCream, kRed), place({halfWidth * side, 0.0f, 0.0f}));
        all.append(models::sphere(2.3f, 14, kGold), place({halfWidth * side, height + 0.6f, 0.0f}));
    }
    constexpr int kPieces = 14; // of the bow
    std::vector<glm::vec3> bow;
    for (int i = 0; i <= kPieces; ++i) {
        const float x = 2.0f * static_cast<float>(i) / kPieces - 1.0f;
        bow.push_back({halfWidth * x, height + 7.0f * (1.0f - x * x), 0.0f});
    }
    for (int i = 0; i < kPieces; ++i) {
        const size_t k = static_cast<size_t>(i);
        all.append(models::kit::tube({bow[k], bow[k + 1]}, {1.15f, 1.15f}, 10, i % 2 ? kCream : kTeal));
        if (i > 0)
            all.append(lamp(0.8f, i % 2 ? kGold : kPink), place(bow[k] - glm::vec3(0.0f, 1.9f, 0.0f)));
    }
    std::vector<glm::vec2> star;
    for (int i = 0; i < 10; ++i) {
        const float a = 1.5708f + 0.62832f * static_cast<float>(i), r = i % 2 ? 1.7f : 3.7f;
        star.push_back({r * std::cos(a), r * std::sin(a)});
    }
    all.append(models::kit::prism(star, 1.4f, kGold), place({0.0f, height + 10.0f, 0.0f}));
    return all;
}

float Sight::reach() const
{
    constexpr std::array<float, 8> kReach{23.0f, 14.0f, 10.0f, 25.0f, 16.0f, 24.0f, 5.0f, 22.0f};
    return kReach[static_cast<size_t>(kind)];
}

std::vector<Sight> fixedSights()
{
    using Kind = Sight::Kind;
    struct Spot {
        Kind kind;
        float x, z, turn;
    };
    constexpr Spot kSpots[] = {{Kind::Wreck, -205.0f, -225.0f, 0.6f}, {Kind::Duck, 45.0f, -295.0f, 2.6f},    {Kind::Gate, 178.0f, -205.0f, -0.6f}, {Kind::Duck, 325.0f, 55.0f, -1.9f},
                               {Kind::Tent, 292.0f, 172.0f, -2.2f},   {Kind::Balloon, 48.0f, 205.0f, 0.0f},  {Kind::Wreck, -182.0f, 305.0f, 2.2f}, {Kind::Teacup, -200.0f, 95.0f, 0.4f},
                               {Kind::Gate, -322.0f, -118.0f, 1.3f},  {Kind::Duck, -318.0f, -262.0f, 0.8f},  {Kind::Teacup, 338.0f, -168.0f, 0.0f}, {Kind::Tent, 40.0f, 335.0f, 3.0f},
                               {Kind::Balloon, -372.0f, 98.0f, 0.0f}, {Kind::Wreck, 285.0f, 318.0f, -0.9f},  {Kind::Balloon, 172.0f, -330.0f, 0.0f}, {Kind::Teacup, -5.0f, -372.0f, 0.0f},
                               {Kind::Buoy, 148.0f, -20.0f, 0.0f},    {Kind::Balloon, -285.0f, 325.0f, 0.0f}};
    std::vector<Sight> all;
    for (const Spot& s : kSpots)
        all.push_back({s.kind, {s.x, 0.0f, s.z}, s.turn, 0.01f * (s.x + 2.0f * s.z), true});
    return all;
}

std::vector<Sight> sightsAlong(const Route& route, const Track& track, const Terrain& terrain)
{
    std::vector<Sight> all = fixedSights();
    if (route.points.empty())
        return all;
    constexpr float kFree = 12.0f; // between a car and a sight
    std::vector<glm::vec2> rails;
    for (float s = 0.0f; s < route.length; s += 5.0f)
        rails.push_back(flat(track.frameAt(s).position));
    const auto fromRails = [&](const glm::vec2& p) {
        float nearest = 1e9f;
        for (const glm::vec2& r : rails)
            nearest = std::min(nearest, glm::distance(p, r));
        return nearest;
    };
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Sight& s) { return fromRails(flat(s.place)) < s.reach() + kFree; }), all.end());

    const auto free = [&](const Sight& sight) {
        const glm::vec2 p = flat(sight.place);
        const float r = sight.reach();
        for (const glm::vec2& off : {glm::vec2(0.0f), glm::vec2(r, 0.0f), glm::vec2(-r, 0.0f), glm::vec2(0.0f, r), glm::vec2(0.0f, -r)}) {
            if (terrain.height(p.x + off.x, p.y + off.y) > -6.0f)
                return false;
        }
        return !besideRides(p, r) && std::none_of(all.begin(), all.end(), [&](const Sight& s) { return glm::distance(flat(s.place), p) < s.reach() + r + 12.0f; });
    };
    const float end = route.stops.empty() ? route.length : route.stops.back().place;
    constexpr std::array<Sight::Kind, 9> kTurns{Sight::Kind::Duck, Sight::Kind::Buoy, Sight::Kind::Balloon, Sight::Kind::Teacup, Sight::Kind::Buoy, Sight::Kind::Wreck,
                                                Sight::Kind::Balloon, Sight::Kind::Gate, Sight::Kind::Buoy};
    size_t next = 0;
    float side = 1.0f;
    for (float s = 60.0f; s < end - 70.0f; s += 62.0f) {
        const Frame frame = track.frameAt(route.start + s);
        const glm::vec3 right = glm::normalize(glm::cross(frame.tangent, glm::vec3(0.0f, 1.0f, 0.0f)));
        const float turn = std::atan2(-frame.tangent.x, -frame.tangent.z); // looks at the train that comes
        Sight sight{kTurns[next % kTurns.size()], {}, turn + 0.5f * side, 0.7f * s, false};
        for (const float where : {side, -side}) {
            sight.place = frame.position + where * (sight.reach() + 17.0f) * right;
            sight.place.y = 0.0f;
            sight.turn = turn + 0.6f * where;
            if (free(sight) && fromRails(flat(sight.place)) > sight.reach() + kFree) {
                all.push_back(sight);
                ++next;
                break;
            }
        }
        side = -side;
    }
    for (float s = 95.0f; s < end - 60.0f; s += 15.0f) { // over the rails, where they are straight and nothing else is near
        const Frame frame = track.frameAt(route.start + s);
        const glm::vec3 before = track.frameAt(route.start + s - 25.0f).tangent, after = track.frameAt(route.start + s + 25.0f).tangent;
        Sight gate{Sight::Kind::Arch, frame.position, std::atan2(frame.tangent.x, frame.tangent.z), 0.0f, false};
        const glm::vec3 right = glm::normalize(glm::cross(frame.tangent, glm::vec3(0.0f, 1.0f, 0.0f)));
        bool good = glm::dot(before, after) > 0.93f && std::abs(frame.tangent.y) < 0.2f && free(gate) && !besideRides({frame.position.x, frame.position.z}, 60.0f);
        for (const float foot : {-kArchHalf, kArchHalf})
            good = good && fromRails(flat(frame.position + foot * right)) > 14.0f;
        if (!good)
            continue;
        all.push_back(gate);
        s += 250.0f;
    }
    return all;
}

void addSight(World& world, const Sight& sight, float size, float time, float waterHeight)
{
    using Kind = Sight::Kind;
    glm::mat4 at = glm::translate(glm::mat4(1.0f), sight.place);
    const bool stands = sight.kind == Kind::Gate || sight.kind == Kind::Tent || sight.kind == Kind::Arch;
    if (!stands)
        at = glm::translate(at, {0.0f, 0.7f * waterHeight, 0.0f});
    at = glm::rotate(at, sight.turn + (sight.kind == Kind::Teacup ? 0.35f * time : 0.0f), {0.0f, 1.0f, 0.0f});
    if (!stands) {
        const float rocking = sight.kind == Kind::Balloon ? 0.05f : sight.kind == Kind::Wreck ? 0.03f : 0.07f;
        at = glm::rotate(at, rocking * std::sin(1.1f * time + sight.phase), {1.0f, 0.0f, 0.0f});
        at = glm::rotate(at, rocking * std::sin(0.9f * time + 2.0f * sight.phase), {0.0f, 0.0f, 1.0f});
    }
    world.props.push_back(meshProp(meshOf(sight.kind), size == 1.0f ? at : glm::scale(at, glm::vec3(size))));
}

} // namespace park
