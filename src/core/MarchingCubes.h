#pragma once

#include "core/MeshData.h"

#include <array>
#include <vector>

// A round charge of an implicit surface. Its field is (1 - d^2 / R^2)^3 up to the
// distance R and exactly zero beyond it, which makes far charges cost nothing.
struct Metaball {
    // R / radius. The surface runs where the summed fields equal kIso.
    static constexpr float kSupport = 1.75f;
    static constexpr float kIso = 0.3054595f; // (1 - 1 / kSupport^2)^3, so a lone ball has exactly its radius

    glm::vec3 center{0.0f};
    float radius = 1.0f;
};

float metaballField(const std::vector<Metaball>& balls, const glm::vec3& p);
glm::vec3 metaballGradient(const std::vector<Metaball>& balls, const glm::vec3& p);

// Turns metaballs into triangles with marching cubes (Lorensen and Cline 1987),
// with corners and edges numbered as in Paul Bourke's "Polygonising a scalar
// field". Keeps its buffers between calls, so use one object for every frame.
class MarchingCubes {
public:
    struct Stats {
        int groups = 0;  // sets of balls whose fields touch; each has its own small grid
        int nodes = 0;   // grid points reached, once for every ball that reaches them
        int cells = 0;   // cells looked at
        int crossed = 0; // cells that contain surface
    };

    // The surface is closed, its triangles are counter-clockwise from outside and
    // share their vertices; normals come from the gradient of the field.
    // The grid is fixed in the world, so balls glide through it. Its cells are half as large
    // again for a group without small balls.
    const MeshData& polygonise(const std::vector<Metaball>& balls, float cellSize, const glm::vec3& color);
    const Stats& stats() const { return m_stats; }

    // The triangles of one of the 256 cases, as edge numbers, three per triangle.
    static const std::vector<std::array<int, 3>>& caseTriangles(int insideCorners);

private:
    static constexpr std::uint32_t kNoVertex = 0xFFFFFFFFu;
    struct Node {
        float field = 0.0f;
        std::array<std::uint32_t, 3> vertices{kNoVertex, kNoVertex, kNoVertex}; // on its edges along +x, +y and +z
        bool marched = false; // the cell that starts at this node is done
    };

    void polygoniseGroup(const std::vector<Metaball>& balls, float cellSize, const glm::vec3& color);

    MeshData m_mesh;
    Stats m_stats;
    std::vector<Node> m_nodes; // of the current group; all clean between two groups
};
