#pragma once

#include "core/MeshData.h"

#include <glad/gl.h>

#include <cstdint>

struct Instance {
    glm::mat4 model{1.0f};
    glm::vec4 color{1.0f}; // multiplies the vertex colour
};

// Uploaded mesh. Vertex attributes: 0 position, 1 normal, 2 uv, 3 colour,
// 4-7 instance model matrix, 8 instance colour. draw() feeds the instance
// attributes as constants, so one vertex shader serves both paths.
class Mesh {
public:
    Mesh() = default;
    explicit Mesh(const MeshData& data);
    ~Mesh();
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void setInstances(const std::vector<Instance>& instances); // may be called every frame
    void draw(const glm::mat4& model, const glm::vec4& color = glm::vec4(1.0f)) const;
    void drawInstanced() const;

    bool empty() const { return m_indexCount == 0; }
    int triangleCount() const { return m_indexCount / 3; }
    int instanceCount() const { return m_instanceCount; }
    const glm::vec3& boundsCenter() const { return m_center; } // bounding sphere, model space
    float boundsRadius() const { return m_radius; }
    // Unique per content: changes with every new mesh and every setInstances(), 0 only when empty.
    std::uint64_t revision() const { return m_revision; }

private:
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;
    GLuint m_instanceVbo = 0;
    GLuint m_instanceVao = 0;
    int m_indexCount = 0;
    int m_instanceCount = 0;
    glm::vec3 m_center{0.0f};
    float m_radius = 0.0f;
    std::uint64_t m_revision = 0;
};

// Draws one triangle that covers the viewport; use with fullscreen.vert.
void drawFullscreenTriangle();
