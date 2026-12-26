#include "gfx/Mesh.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace {

std::uint64_t nextRevision()
{
    static std::uint64_t last = 0;
    return ++last;
}

void setVertexLayout(GLuint vbo, GLuint ebo)
{
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    const auto attribute = [](GLuint index, GLint size, size_t offset) {
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offset));
    };
    attribute(0, 3, offsetof(Vertex, position));
    attribute(1, 3, offsetof(Vertex, normal));
    attribute(2, 2, offsetof(Vertex, uv));
    attribute(3, 3, offsetof(Vertex, color));
}

} // namespace

Mesh::Mesh(const MeshData& data) : m_indexCount(static_cast<int>(data.indices.size()))
{
    if (data.indices.empty())
        return;
    m_revision = nextRevision();

    glm::vec3 lo = data.vertices.front().position;
    glm::vec3 hi = lo;
    for (const Vertex& v : data.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    m_center = 0.5f * (lo + hi);
    for (const Vertex& v : data.vertices)
        m_radius = std::max(m_radius, glm::distance(m_center, v.position));

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ebo);
    glBindVertexArray(m_vao);
    setVertexLayout(m_vbo, m_ebo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)), data.vertices.data(), GL_STATIC_DRAW);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.indices.size() * sizeof(std::uint32_t)), data.indices.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
}

Mesh::~Mesh()
{
    if (!m_vao)
        return; // an empty mesh owns nothing and needs no window
    glDeleteVertexArrays(1, &m_vao);
    glDeleteVertexArrays(1, &m_instanceVao);
    glDeleteBuffers(1, &m_vbo);
    glDeleteBuffers(1, &m_ebo);
    glDeleteBuffers(1, &m_instanceVbo);
}

Mesh::Mesh(Mesh&& other) noexcept
{
    *this = std::move(other);
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    std::swap(m_vao, other.m_vao);
    std::swap(m_vbo, other.m_vbo);
    std::swap(m_ebo, other.m_ebo);
    std::swap(m_instanceVbo, other.m_instanceVbo);
    std::swap(m_instanceVao, other.m_instanceVao);
    std::swap(m_indexCount, other.m_indexCount);
    std::swap(m_instanceCount, other.m_instanceCount);
    std::swap(m_center, other.m_center);
    std::swap(m_radius, other.m_radius);
    std::swap(m_revision, other.m_revision);
    return *this;
}

void Mesh::setInstances(const std::vector<Instance>& instances)
{
    m_instanceCount = static_cast<int>(instances.size());
    if (empty())
        return;
    m_revision = nextRevision();
    if (!m_instanceVao) {
        glGenVertexArrays(1, &m_instanceVao);
        glGenBuffers(1, &m_instanceVbo);
        glBindVertexArray(m_instanceVao);
        setVertexLayout(m_vbo, m_ebo);
        glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
        for (GLuint i = 0; i < 5; ++i) { // four matrix columns, then the colour
            glEnableVertexAttribArray(4 + i);
            glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), reinterpret_cast<const void*>(i * sizeof(glm::vec4)));
            glVertexAttribDivisor(4 + i, 1);
        }
        glBindVertexArray(0);
    }
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(Instance)), instances.data(), GL_DYNAMIC_DRAW);
}

void Mesh::draw(const glm::mat4& model, const glm::vec4& color) const
{
    if (empty())
        return;
    glBindVertexArray(m_vao);
    for (int i = 0; i < 4; ++i)
        glVertexAttrib4fv(static_cast<GLuint>(4 + i), glm::value_ptr(model[i]));
    glVertexAttrib4fv(8, glm::value_ptr(color));
    glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
}

void Mesh::drawInstanced() const
{
    if (empty() || m_instanceCount == 0)
        return;
    glBindVertexArray(m_instanceVao);
    glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr, m_instanceCount);
}

void drawFullscreenTriangle()
{
    static GLuint vao = 0; // core profile needs a bound VAO even without attributes
    if (!vao)
        glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
