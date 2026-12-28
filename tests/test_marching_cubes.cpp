#include "check.h"
#include "core/MarchingCubes.h"
#include "core/Rng.h"

#include <glm/gtc/constants.hpp>

#include <cmath>
#include <map>
#include <utility>

namespace {

const glm::vec3 kColor(0.4f, 0.1f, 0.8f);

// Every directed edge is used once and its opposite once: closed, and all triangles agree on the outside.
bool closedAndOriented(const MeshData& mesh)
{
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        for (size_t j = 0; j < 3; ++j)
            ++edges[{mesh.indices[i + j], mesh.indices[i + (j + 1) % 3]}];
    }
    for (const auto& [edge, uses] : edges) {
        const auto opposite = edges.find({edge.second, edge.first});
        if (edge.first == edge.second || uses != 1 || opposite == edges.end() || opposite->second != 1)
            return false;
    }
    return !edges.empty();
}

int components(const MeshData& mesh)
{
    std::vector<std::uint32_t> parent(mesh.vertices.size());
    for (std::uint32_t i = 0; i < parent.size(); ++i)
        parent[i] = i;
    const auto root = [&](std::uint32_t i) {
        while (parent[i] != i)
            i = parent[i] = parent[parent[i]];
        return i;
    };
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        parent[root(mesh.indices[i + 1])] = root(mesh.indices[i]);
        parent[root(mesh.indices[i + 2])] = root(mesh.indices[i]);
    }
    int count = 0;
    for (std::uint32_t i = 0; i < parent.size(); ++i)
        count += parent[i] == i;
    return count;
}

void measure(const MeshData& mesh, float& area, float& volume)
{
    area = volume = 0.0f;
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        const glm::vec3& a = mesh.vertices[mesh.indices[i]].position;
        const glm::vec3& b = mesh.vertices[mesh.indices[i + 1]].position;
        const glm::vec3& c = mesh.vertices[mesh.indices[i + 2]].position;
        area += 0.5f * glm::length(glm::cross(b - a, c - a));
        volume += glm::dot(a, glm::cross(b, c)) / 6.0f;
    }
}

void testCases()
{
    CHECK(MarchingCubes::caseTriangles(0).empty() && MarchingCubes::caseTriangles(255).empty());
    CHECK(MarchingCubes::caseTriangles(1).size() == 1);     // one corner: a triangle
    CHECK(MarchingCubes::caseTriangles(1 | 2).size() == 2); // two neighbours: a rectangle
    size_t most = 0;
    for (int i = 0; i < 256; ++i) {
        CHECK(i == 0 || i == 255 || !MarchingCubes::caseTriangles(i).empty());
        most = std::max(most, MarchingCubes::caseTriangles(i).size());
    }
    CHECK(most == 5); // as in the published table
}

void testSphere()
{
    MarchingCubes cubes;
    const glm::vec3 center(3.3f, -1.7f, 12.1f);
    const float radius = 2.5f;
    const MeshData& mesh = cubes.polygonise({{center, radius}}, 0.15f, kColor);
    CHECK(closedAndOriented(mesh) && components(mesh) == 1);
    float area = 0.0f;
    float volume = 0.0f;
    measure(mesh, area, volume);
    const float pi = glm::pi<float>();
    CHECK(std::abs(area / (4.0f * pi * radius * radius) - 1.0f) < 0.01f);
    CHECK(std::abs(volume / (4.0f / 3.0f * pi * radius * radius * radius) - 1.0f) < 0.01f); // positive: faces outward
    for (const Vertex& v : mesh.vertices) {
        const glm::vec3 d = v.position - center;
        CHECK(std::abs(glm::length(d) - radius) < 0.01f * radius);
        CHECK(glm::dot(v.normal, glm::normalize(d)) > 0.9999f && v.color == kColor);
    }
    CHECK(cubes.stats().crossed < cubes.stats().cells / 2);
}

void testMerging()
{
    MarchingCubes cubes;
    const auto pair = [&](float distance) { return cubes.polygonise({{{0.0f, 0.0f, 0.0f}, 1.5f}, {{distance, 0.4f, 0.2f}, 1.5f}}, 0.3f, kColor); };
    const MeshData apart = pair(9.0f);
    CHECK(closedAndOriented(apart) && components(apart) == 2 && cubes.stats().groups == 2);
    const MeshData facing = pair(4.2f); // the fields overlap, the surfaces do not touch yet
    CHECK(closedAndOriented(facing) && components(facing) == 2 && cubes.stats().groups == 1);
    const MeshData merged = pair(3.05f); // further than two radii: they reach for each other
    CHECK(closedAndOriented(merged) && components(merged) == 1);
}

void testEmpty()
{
    MarchingCubes cubes;
    CHECK(cubes.polygonise({{{0.0f, 0.0f, 0.0f}, 1.0f}}, 0.3f, kColor).indices.size() > 0);
    const MeshData& none = cubes.polygonise({}, 0.3f, kColor);
    CHECK(none.indices.empty() && none.vertices.empty() && cubes.stats().cells == 0);
    CHECK(cubes.polygonise({{{0.0f, 0.0f, 0.0f}, 0.0f}}, 0.3f, kColor).indices.empty());
}

// Coarse grids through crowds of balls reach the ambiguous cases as well.
void testCrowds()
{
    Rng rng(7);
    MarchingCubes cubes;
    for (int round = 0; round < 300; ++round) {
        std::vector<Metaball> balls;
        for (int i = 0; i < 24; ++i)
            balls.push_back({{rng.range(-5.0f, 5.0f), rng.range(-5.0f, 5.0f), rng.range(-5.0f, 5.0f)}, rng.range(0.5f, 1.3f)});
        const MeshData& mesh = cubes.polygonise(balls, rng.range(0.6f, 1.2f), kColor);
        CHECK(closedAndOriented(mesh));
        float area = 0.0f;
        float volume = 0.0f;
        measure(mesh, area, volume);
        CHECK(volume > 0.0f);
        for (const Vertex& v : mesh.vertices)
            CHECK(std::abs(glm::length(v.normal) - 1.0f) < 1e-3f);
    }
}

} // namespace

int main()
{
    testCases();
    testSphere();
    testMerging();
    testEmpty();
    testCrowds();
    return 0;
}
