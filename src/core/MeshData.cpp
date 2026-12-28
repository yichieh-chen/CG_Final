#include "core/MeshData.h"

#include <glm/gtc/matrix_inverse.hpp>

void MeshData::append(const MeshData& other, const glm::mat4& transform)
{
    const auto base = static_cast<std::uint32_t>(vertices.size());
    const glm::mat3 normalMatrix = glm::inverseTranspose(glm::mat3(transform));
    for (Vertex v : other.vertices) {
        v.position = glm::vec3(transform * glm::vec4(v.position, 1.0f));
        v.normal = glm::normalize(normalMatrix * v.normal);
        vertices.push_back(v);
    }
    for (std::uint32_t index : other.indices)
        indices.push_back(base + index);
}

void MeshData::recomputeNormals()
{
    for (Vertex& v : vertices)
        v.normal = glm::vec3(0.0f);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        Vertex& a = vertices[indices[i]];
        Vertex& b = vertices[indices[i + 1]];
        Vertex& c = vertices[indices[i + 2]];
        const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        a.normal += n;
        b.normal += n;
        c.normal += n;
    }
    for (Vertex& v : vertices) {
        const float len = glm::length(v.normal);
        v.normal = len > 1e-12f ? v.normal / len : glm::vec3(0.0f, 1.0f, 0.0f);
    }
}
