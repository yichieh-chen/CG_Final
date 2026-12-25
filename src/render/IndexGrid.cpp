#include "render/IndexGrid.h"

#include <cstdint>
#include <vector>

IndexGrid::IndexGrid(int cells) : m_cells(cells)
{
    std::vector<std::uint32_t> indices;
    indices.reserve(static_cast<size_t>(cells) * static_cast<size_t>(cells) * 6);
    const auto stride = static_cast<std::uint32_t>(cells + 1);
    for (std::uint32_t row = 0; row + 1 < stride; ++row) {
        for (std::uint32_t column = 0; column + 1 < stride; ++column) {
            const std::uint32_t i = row * stride + column;
            for (std::uint32_t index : {i, i + stride, i + 1, i + 1, i + stride, i + stride + 1})
                indices.push_back(index);
        }
    }
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_ebo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)), indices.data(),
                 GL_STATIC_DRAW);
    glBindVertexArray(0);
}

IndexGrid::~IndexGrid()
{
    glDeleteBuffers(1, &m_ebo);
    glDeleteVertexArrays(1, &m_vao);
}

void IndexGrid::draw() const
{
    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, m_cells * m_cells * 6, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}
