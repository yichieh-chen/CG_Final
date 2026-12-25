#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

// CPU-side triangle mesh. Counter-clockwise front faces, unit normals.
// Colour is linear RGB and is the albedo unless a material adds a texture.
struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::vec3 color{1.0f};
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;

    void append(const MeshData& other, const glm::mat4& transform = glm::mat4(1.0f));
    void recomputeNormals(); // area-weighted, for meshes with shared vertices
};
