#include "check.h"
#include "core/LSystem.h"
#include "core/ModelKit.h"
#include "core/Models.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <string>

namespace {

struct Shape {
    std::string name;
    std::function<MeshData()> build;
    size_t maxTriangles;
};

size_t triangles(const MeshData& mesh)
{
    return mesh.indices.size() / 3;
}

float signedVolume(const MeshData& mesh)
{
    double sum = 0.0;
    for (size_t i = 0; i < mesh.indices.size(); i += 3)
        sum += glm::dot(glm::dvec3(mesh.vertices[mesh.indices[i]].position),
                        glm::cross(glm::dvec3(mesh.vertices[mesh.indices[i + 1]].position),
                                   glm::dvec3(mesh.vertices[mesh.indices[i + 2]].position)));
    return static_cast<float>(sum / 6.0);
}

void checkSound(const MeshData& mesh, bool terrain = false)
{
    CHECK(!mesh.indices.empty() && mesh.indices.size() % 3 == 0);
    for (const Vertex& v : mesh.vertices) {
        for (int k = 0; k < 3; ++k) {
            CHECK(std::isfinite(v.position[k]));
            CHECK(v.color[k] >= 0.0f && v.color[k] <= 1.0f);
        }
        CHECK(std::isfinite(v.uv.x) && std::isfinite(v.uv.y));
        CHECK(std::abs(glm::length(v.normal) - 1.0f) < 1e-3f);
    }
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        for (size_t k = 0; k < 3; ++k)
            CHECK(mesh.indices[i + k] < mesh.vertices.size());
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        CHECK(glm::length(n) > 1e-7f);
        const glm::vec3 shading = a.normal + b.normal + c.normal;
        // Smoothed normals may lean past a small face in a sharp crevice, but terrain never folds over.
        CHECK(terrain ? n.y * shading.y > 0.0f : glm::dot(n, shading) > 0.0f);
    }
}

// Every edge is walked equally often in both directions. Models are unions of
// closed parts, so parts that touch along an edge still pass.
void checkClosed(const MeshData& mesh, bool twoFacesPerEdge)
{
    std::vector<std::uint32_t> first;
    const auto ids = models::kit::weldByPosition(mesh.vertices, first);
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    for (size_t i = 0; i < mesh.indices.size(); i += 3)
        for (size_t k = 0; k < 3; ++k)
            ++edges[{ids[mesh.indices[i + k]], ids[mesh.indices[i + (k + 1) % 3]]}];
    for (const auto& [edge, count] : edges) {
        const auto twin = edges.find({edge.second, edge.first});
        CHECK(twin != edges.end() && twin->second == count);
        CHECK(!twoFacesPerEdge || count == 1);
    }
}

bool same(const MeshData& a, const MeshData& b)
{
    return a.indices == b.indices
        && std::equal(a.vertices.begin(), a.vertices.end(), b.vertices.begin(), b.vertices.end(), [](const Vertex& p, const Vertex& q) {
               return p.position == q.position && p.normal == q.normal && p.color == q.color && p.uv == q.uv;
           });
}

void testAllModels()
{
    const glm::vec3 color(0.5f);
    std::vector<Shape> shapes{
        {"locomotive", models::locomotive, 3000},
        {"passengerCar", [&] { return models::passengerCar(color); }, 3000},
        {"caboose", models::caboose, 3000},
        {"bogie", models::bogie, 2000},
        {"wheelset", models::wheelset, 1500},
        {"driveWheelset", models::driveWheelset, 2000},
        {"driveFrame", models::driveFrame, 1000},
        {"sideRod", models::sideRod, 200},
        {"mainRod", models::mainRod, 200},
        {"pistonRod", models::pistonRod, 200},
        {"riderBody", models::riderBody, 1000},
        {"riderUpperArms", models::riderUpperArms, 400},
        {"riderForearms", models::riderForearms, 400},
        {"gullBody", models::gullBody, 700},
        {"gullInnerWing", models::gullInnerWing, 100},
        {"gullOuterWing", models::gullOuterWing, 100},
        {"turretBase", models::turretBase, 1500},
        {"turretBarrel", models::turretBarrel, 1500},
        {"treasure", models::treasure, 1500},
        {"buoy", models::buoy, 1500},
        {"buoyLamp", models::buoyLamp, 200},
        {"sailboat", models::sailboat, 2000},
        {"sails", models::sails, 800},
        {"flyingFish", models::flyingFish, 1500},
        {"flyingFishWing", models::flyingFishWing, 300},
        {"repairKit", models::repairKit, 1500},
        {"spreadShot", models::spreadShot, 1500},
        {"doubleScore", models::doubleScore, 1500},
        {"bonusRing", models::bonusRing, 500},
        {"gunBarrels", models::gunBarrels, 1500},
        {"bullet", models::bullet, 500},
        {"bossEye", models::bossEye, 1000},
        {"bossPupil", models::bossPupil, 200},
        {"bossLid", models::bossLid, 500},
        {"bossBrow", models::bossBrow, 200},
        {"targetRing", models::targetRing, 600},
        {"vortexHeart", models::vortexHeart, 9000},
        {"waterSpout", models::waterSpout, 2500},
        {"barrel", models::barrel, 1500},
        {"planks", models::planks, 500},
        {"lifebuoy", models::lifebuoy, 1500},
        {"lighthouse", [] { return models::lighthouse({}); }, 3000},
        {"flag", models::flag, 200},
        {"short lighthouse", [] { return models::lighthouse({12.0f, 2.5f, 3}); }, 3000},
    };
    for (int level = 0; level <= 2; ++level) {
        shapes.push_back({"seaMonster", [level] { return models::seaMonster(level); }, 10000});
        shapes.push_back({"bossSkull", [level] { return models::bossSkull(level); }, 9000});
        shapes.push_back({"bossJaw", [level] { return models::bossJaw(level); }, 4000});
        shapes.push_back({"bossHead", [level] { return models::bossHead(level); }, 14000});
    }
    for (unsigned seed = 1; seed <= 12; ++seed) {
        shapes.push_back({"palm", [seed] { return models::palm({14.0f, 0.1f * static_cast<float>(seed % 6), 8, seed}).mesh; }, 1500});
        shapes.push_back({"coarse palm", [seed] { return models::palm({14.0f, 0.1f * static_cast<float>(seed % 6), 8, seed, true}).mesh; }, 500});
        shapes.push_back({"rock", [seed] { return models::rock({4.0f, 0.05f * static_cast<float>(seed), seed}); }, 500});
        shapes.push_back({"island", [seed] { return models::island({15.0f + 5.0f * static_cast<float>(seed), 14.0f, 18.0f, seed, 96}).mesh; }, 25000});
    }
    for (const Shape& shape : shapes) {
        const MeshData mesh = shape.build();
        std::printf("%-18s %6zu triangles\n", shape.name.c_str(), triangles(mesh));
        std::fflush(stdout);
        checkSound(mesh, shape.name == "island");
        checkClosed(mesh, false);
        CHECK(signedVolume(mesh) > 0.0f);
        CHECK(triangles(mesh) < shape.maxTriangles);
        CHECK(same(mesh, shape.build()));
    }
    CHECK(!same(models::palm({14.0f, 0.25f, 8, 1}).mesh, models::palm({14.0f, 0.25f, 8, 2}).mesh));
    CHECK(!same(models::rock({4.0f, 0.35f, 1}), models::rock({4.0f, 0.35f, 2})));
}

void testPrimitives()
{
    const glm::vec3 color(0.5f);
    const std::vector<std::pair<MeshData, float>> solids{
        {models::box({1.0f, 2.0f, 3.0f}, color), 48.0f},
        {models::sphere(2.0f, 48, color), 33.51f},
        {models::cylinder(1.0f, 1.0f, 2.0f, 64, color), 6.283f},
        {models::cylinder(1.0f, 0.0f, 3.0f, 64, color), 3.1416f},
        // Square ring with radii 1 and 2.
        {models::lathe({{1.0f, 0.0f}, {2.0f, 0.0f}, {2.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}}, 64, color), 9.425f},
        {models::kit::bevelBox({1.0f, 1.0f, 1.0f}, 0.001f, color), 8.0f},
        {models::kit::prism({{0.0f, 0.0f}, {2.0f, 0.0f}, {2.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 2.0f}, {0.0f, 2.0f}}, 2.0f, color), 6.0f},
    };
    for (const auto& [mesh, volume] : solids) {
        checkSound(mesh);
        checkClosed(mesh, true);
        CHECK(std::abs(signedVolume(mesh) - volume) < 0.02f * volume);
    }
    const MeshData floor = models::seaFloor(100.0f, -18.0f, 3);
    checkSound(floor);
    for (const Vertex& v : floor.vertices)
        CHECK(v.position.y >= -18.0f && v.position.y < -16.5f && v.normal.y > 0.5f);
}

void testSubdivision()
{
    // On a closed surface the counts and the topology follow exactly.
    MeshData mesh = models::kit::icosphere(0, glm::vec3(0.5f));
    float previousVolume = signedVolume(mesh);
    float previousChange = previousVolume;
    for (int level = 0; level < 5; ++level) {
        const MeshData next = models::loopSubdivide(mesh);
        CHECK(triangles(next) == 4 * triangles(mesh));
        checkSound(next);
        checkClosed(next, true);
        const float volume = signedVolume(next);
        const float change = std::abs(volume - previousVolume);
        CHECK(change < 0.6f * previousChange);
        previousChange = change;
        previousVolume = volume;
        mesh = next;
    }
    // An icosahedron's limit surface is close to a sphere.
    float low = 1e9f, high = 0.0f;
    for (const Vertex& v : mesh.vertices) {
        low = std::min(low, glm::length(v.position));
        high = std::max(high, glm::length(v.position));
    }
    CHECK(high / low < 1.05f);

    // Interior masks on a regular fan: valence 6 keeps the centre at 5/8 of itself plus 1/16 per neighbour.
    MeshData fan;
    fan.vertices.push_back({{0.0f, 1.0f, 0.0f}, {}, {}, {}});
    for (int i = 0; i < 6; ++i) {
        const float a = glm::radians(60.0f * static_cast<float>(i));
        fan.vertices.push_back({{std::sin(a), 0.0f, std::cos(a)}, {}, {}, {}});
    }
    for (std::uint32_t i = 0; i < 6; ++i)
        fan.indices.insert(fan.indices.end(), {0u, 1u + i, 1u + (i + 1) % 6});
    const MeshData smooth = models::loopSubdivide(fan);
    const auto contains = [&](const glm::vec3& p) {
        return std::any_of(smooth.vertices.begin(), smooth.vertices.end(), [&](const Vertex& v) { return glm::length(v.position - p) < 1e-5f; });
    };
    CHECK(contains({0.0f, 0.625f, 0.0f}));
    const float s60 = std::sin(glm::radians(60.0f));
    CHECK(contains(glm::vec3(0.0f, 0.375f, 0.375f + 0.125f))); // 3/8 (a + b) + 1/8 (c + d)
    for (size_t i = 1; i < fan.vertices.size(); ++i)
        CHECK(contains(fan.vertices[i].position)); // the boundary stays put
    CHECK(contains({0.5f * s60, 0.0f, 0.75f}));

    // Split vertices are welded, and colours of flat-coloured faces do not bleed.
    MeshData cube = models::box(glm::vec3(1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    for (size_t i = 0; i < 4; ++i)
        cube.vertices[i].color = glm::vec3(0.0f, 0.0f, 1.0f);
    const MeshData round = models::loopSubdivide(models::loopSubdivide(cube));
    CHECK(triangles(round) == 12 * 16);
    checkClosed(round, true);
    for (const Vertex& v : round.vertices)
        CHECK(v.color.r + v.color.b == 1.0f && v.color.r * v.color.b == 0.0f);
}

void testIsland()
{
    for (unsigned seed = 1; seed <= 4; ++seed) {
        const models::IslandParams params{40.0f, 16.0f, 18.0f, seed, 64};
        const models::Island island = models::island(params);
        checkClosed(island.mesh, true);
        float highest = -100.0f;
        for (size_t i = 0; i < island.mesh.indices.size(); i += 3) {
            const Vertex& a = island.mesh.vertices[island.mesh.indices[i]];
            const Vertex& b = island.mesh.vertices[island.mesh.indices[i + 1]];
            const Vertex& c = island.mesh.vertices[island.mesh.indices[i + 2]];
            if (a.normal.y < 0.0f)
                continue; // underside
            for (const glm::vec3& w : {glm::vec3(1.0f, 1.0f, 1.0f) / 3.0f, glm::vec3(0.6f, 0.3f, 0.1f)}) {
                const glm::vec3 p = a.position * w.x + b.position * w.y + c.position * w.z;
                CHECK(std::abs(island.height(p.x, p.z) - p.y) < 0.02f);
                highest = std::max(highest, p.y);
            }
        }
        CHECK(std::abs(highest - params.height) < 1.0f);
        CHECK(island.height(0.0f, 0.0f) > 2.0f);
        CHECK(island.height(500.0f, -300.0f) == -params.baseDepth);
        for (int i = 0; i < 360; ++i) {
            const float a = glm::radians(static_cast<float>(i));
            CHECK(island.height(std::sin(a) * 75.0f, std::cos(a) * 75.0f) < 0.0f);
        }
    }
}

// The weights that wind.glsl moves a palm by.
void testWindWeights()
{
    for (unsigned seed = 1; seed <= 4; ++seed) {
        models::PalmParams params;
        params.seed = seed;
        const models::Palm fine = models::palm(params);
        params.coarse = true;
        const models::Palm coarse = models::palm(params);
        CHECK(glm::distance(fine.crown, coarse.crown) < 1e-3f); // or trees would jump when the level of detail changes
        for (const models::Palm* palm : {&fine, &coarse}) {
            std::vector<float> longest(static_cast<size_t>(params.fronds) + 1, 0.0f);
            for (const Vertex& v : palm->mesh.vertices) {
                CHECK(v.uv.x >= 0.0f && v.uv.x <= 1.0f);
                if (v.position.y < 0.0f)
                    CHECK(v.uv.x == 0.0f); // the foot stays in the ground
                if (v.uv.y < 1.0f)
                    continue; // of the trunk
                CHECK(v.uv.x == 1.0f);
                const auto number = static_cast<size_t>(v.uv.y);
                CHECK(number <= static_cast<size_t>(params.fronds));
                const float along = v.uv.y - static_cast<float>(number);
                longest[number] = std::max(longest[number], along);
                if (along < 0.01f)
                    CHECK(glm::distance(v.position, palm->crown) < 0.15f * params.height);
            }
            for (size_t i = 1; i < longest.size(); ++i)
                CHECK(longest[i] > 0.95f);
        }
    }
}

// Room for the foot of a lighthouse on level ground, without a change further away.
void testPlateau()
{
    for (unsigned seed = 1; seed <= 6; ++seed) {
        models::IslandParams params{40.0f, 16.0f, 18.0f, seed, 96};
        const models::Island plain = models::island(params);
        params.plateau = 7.0f;
        const models::Island island = models::island(params);
        checkClosed(island.mesh, true);
        const float level = island.height(0.0f, 0.0f);
        for (int i = 0; i < 64; ++i) {
            const glm::vec2 way(std::sin(0.1f * static_cast<float>(i)), std::cos(0.1f * static_cast<float>(i)));
            CHECK(std::abs(island.height(5.6f * way.x, 5.6f * way.y) - level) < 0.05f);
            CHECK(std::abs(island.height(16.5f * way.x, 16.5f * way.y) - plain.height(16.5f * way.x, 16.5f * way.y)) < 0.05f);
        }
    }
}

void testAnchors()
{
    CHECK((LSystem{"A", {{'A', "AB"}, {'B', "A"}}}.expand(4) == "ABAABABA"));

    // Anchors in the header match the geometry.
    const auto topAt = [](const MeshData& mesh, const glm::vec3& p) {
        return p.y + 5.0f - models::kit::raycast(mesh, p + glm::vec3(0.0f, 5.0f, 0.0f), {0.0f, -1.0f, 0.0f});
    };
    const MeshData engine = models::locomotive();
    CHECK(std::abs(topAt(engine, models::kFunnelTop + glm::vec3(0.85f, 0.0f, 0.03f)) - models::kFunnelTop.y) < 0.02f);
    const float ahead = models::kit::raycast(engine, models::kHeadlight + glm::vec3(0.02f, 0.01f, 5.0f), {0.0f, 0.0f, -1.0f});
    CHECK(std::abs(ahead - 5.0f) < 0.05f);
    const MeshData car = models::passengerCar(glm::vec3(0.5f));
    for (const glm::vec3& seat : models::kPassengerSeats)
        CHECK(std::abs(topAt(car, seat + glm::vec3(0.1f, 0.0f, 0.03f)) - seat.y) < 0.02f);
    CHECK(std::abs(topAt(models::caboose(), models::kCabooseTurret + glm::vec3(0.1f, 0.0f, 0.03f)) - models::kCabooseTurret.y) < 0.02f);
}

} // namespace

int main()
{
    testPrimitives();
    testSubdivision();
    testIsland();
    testWindWeights();
    testPlateau();
    testAnchors();
    testAllModels();
    return 0;
}
