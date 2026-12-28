#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace models {

namespace {

using Edge = std::pair<std::uint32_t, std::uint32_t>;

struct EdgeInfo {
    std::array<std::uint32_t, 2> opposite{};
    int faces = 0;
    std::uint32_t point = 0;
};

} // namespace

// Positions live on the welded mesh. Colour and uv belong to face corners, so a
// colour change between two faces stays a sharp line that follows the smoothed edge.
MeshData loopSubdivide(const MeshData& mesh)
{
    std::vector<std::uint32_t> first;
    const std::vector<std::uint32_t> ids = kit::weldByPosition(mesh.vertices, first);
    const auto position = [&](std::uint32_t id) { return mesh.vertices[first[id]].position; };

    std::vector<std::uint32_t> faces; // indices into mesh.vertices
    std::map<Edge, EdgeInfo> edges;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const std::array<std::uint32_t, 3> corner{mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]};
        const std::array<std::uint32_t, 3> id{ids[corner[0]], ids[corner[1]], ids[corner[2]]};
        if (id[0] == id[1] || id[1] == id[2] || id[2] == id[0])
            continue;
        faces.insert(faces.end(), corner.begin(), corner.end());
        for (size_t k = 0; k < 3; ++k) {
            EdgeInfo& edge = edges[std::minmax(id[k], id[(k + 1) % 3])];
            if (edge.faces < 2)
                edge.opposite[static_cast<size_t>(edge.faces)] = id[(k + 2) % 3];
            ++edge.faces;
        }
    }

    std::vector<glm::vec3> neighbourSum(first.size(), glm::vec3(0.0f));
    std::vector<int> valence(first.size(), 0);
    std::vector<bool> fixed(first.size(), false);
    std::vector<glm::vec3> points(first.size());
    for (auto& [ends, edge] : edges) {
        const glm::vec3 a = position(ends.first), b = position(ends.second);
        neighbourSum[ends.first] += b;
        neighbourSum[ends.second] += a;
        ++valence[ends.first];
        ++valence[ends.second];
        edge.point = static_cast<std::uint32_t>(points.size());
        if (edge.faces == 2) {
            points.push_back((a + b) * 0.375f + (position(edge.opposite[0]) + position(edge.opposite[1])) * 0.125f);
        } else { // boundary, or an edge shared by more than two faces
            fixed[ends.first] = true;
            fixed[ends.second] = true;
            points.push_back((a + b) * 0.5f);
        }
    }
    for (std::uint32_t i = 0; i < first.size(); ++i) {
        points[i] = position(i);
        if (fixed[i] || valence[i] == 0)
            continue;
        const auto n = static_cast<float>(valence[i]);
        const float c = 0.375f + 0.25f * std::cos(glm::two_pi<float>() / n);
        const float beta = (0.625f - c * c) / n;
        points[i] = points[i] * (1.0f - n * beta) + neighbourSum[i] * beta;
    }

    MeshData result;
    std::vector<std::uint32_t> welded;
    std::map<std::tuple<std::uint32_t, float, float, float, float, float>, std::uint32_t> merged;
    const auto emit = [&](std::uint32_t point, const glm::vec3& color, const glm::vec2& uv) {
        const auto [it, inserted] = merged.emplace(std::make_tuple(point, color.r, color.g, color.b, uv.x, uv.y),
                                                   static_cast<std::uint32_t>(result.vertices.size()));
        if (inserted) {
            result.vertices.push_back({points[point], {0.0f, 1.0f, 0.0f}, uv, color});
            welded.push_back(point);
        }
        result.indices.push_back(it->second);
    };
    for (size_t i = 0; i < faces.size(); i += 3) {
        std::array<std::uint32_t, 6> point{};
        std::array<glm::vec3, 6> color{};
        std::array<glm::vec2, 6> uv{};
        for (size_t k = 0; k < 3; ++k) { // 0..2 corners, 3..5 the points on edges k, k + 1
            const Vertex& a = mesh.vertices[faces[i + k]];
            const Vertex& b = mesh.vertices[faces[i + (k + 1) % 3]];
            const std::uint32_t ia = ids[faces[i + k]], ib = ids[faces[i + (k + 1) % 3]];
            point[k] = ia;
            color[k] = a.color;
            uv[k] = a.uv;
            point[k + 3] = edges.at(std::minmax(ia, ib)).point;
            color[k + 3] = (a.color + b.color) * 0.5f;
            uv[k + 3] = (a.uv + b.uv) * 0.5f;
        }
        for (size_t k : {0u, 3u, 5u, 1u, 4u, 3u, 2u, 5u, 4u, 3u, 4u, 5u})
            emit(point[k], color[k], uv[k]);
    }

    std::vector<glm::vec3> normals(points.size(), glm::vec3(0.0f));
    for (size_t i = 0; i < result.indices.size(); i += 3) {
        const std::uint32_t a = welded[result.indices[i]], b = welded[result.indices[i + 1]], c = welded[result.indices[i + 2]];
        const glm::vec3 n = glm::cross(points[b] - points[a], points[c] - points[a]);
        normals[a] += n;
        normals[b] += n;
        normals[c] += n;
    }
    for (size_t i = 0; i < result.vertices.size(); ++i) {
        const glm::vec3 n = normals[welded[i]];
        const float length = glm::length(n);
        if (length > 1e-12f)
            result.vertices[i].normal = n / length;
    }
    return result;
}

} // namespace models
