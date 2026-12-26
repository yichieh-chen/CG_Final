#pragma once

#include "core/MeshData.h"

#include <vector>

// Building blocks shared by the Models*.cpp files. Every solid is closed and
// has its winding facing out. Angles are in degrees.
namespace models::kit {

glm::vec3 srgb(unsigned hex); // 0xRRGGBB to linear RGB

// Index of the first vertex at the same position, for every vertex. first receives one vertex per position.
std::vector<std::uint32_t> weldByPosition(const std::vector<Vertex>& vertices, std::vector<std::uint32_t>& first);

// Rebuilds normals: edges bent by more than creaseDegrees stay hard, others are
// smoothed. Splits and merges vertices as needed and drops collapsed triangles.
void creaseNormals(MeshData& mesh, float creaseDegrees);

// Appends a flat convex polygon, corners counter-clockwise from the front.
void addPolygon(MeshData& mesh, const std::vector<glm::vec3>& corners, const glm::vec3& color);

MeshData bevelBox(const glm::vec3& halfExtents, float bevel, const glm::vec3& color);
// Extrudes a simple counter-clockwise (x, y) outline along Z, centred on z = 0.
MeshData prism(const std::vector<glm::vec2>& outline, float length, const glm::vec3& color, float creaseDegrees = 40.0f);
// Round tube through the points with one radius each; a zero radius makes a tip.
MeshData tube(const std::vector<glm::vec3>& points, const std::vector<float>& radii, int segments, const glm::vec3& color);
MeshData ellipsoid(const glm::vec3& radii, int segments, const glm::vec3& color);
MeshData icosphere(int level, const glm::vec3& color); // unit sphere

glm::mat4 place(const glm::vec3& position, const glm::vec3& eulerDegrees = glm::vec3(0.0f)); // rotates X, then Y, then Z
glm::mat4 alongZ();                   // turns a +Y model to point along +Z
MeshData mirroredX(MeshData mesh);
void appendPair(MeshData& mesh, const MeshData& part, const glm::mat4& transform); // the part and its mirror image in x

// Window panes glow after dark. Plain models have no texture, so their u tells it to scene.frag.
MeshData pane(MeshData mesh);

// Rays against triangles, both sides. Returns the nearest hit distance or a negative value.
float raycast(const MeshData& mesh, const glm::vec3& origin, const glm::vec3& direction);

} // namespace models::kit
