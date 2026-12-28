#include "render/IndexGrid.h"

#include <cstdint>

IndexGrid::IndexGrid(int cells, int cellsPerTile)
    : m_tilesPerSide(cells / cellsPerTile), m_indicesPerTile(cellsPerTile * cellsPerTile * 6)
{
    std::vector<std::uint32_t> indices;
    indices.reserve(static_cast<size_t>(cells) * static_cast<size_t>(cells) * 6);
    const auto stride = static_cast<std::uint32_t>(cells + 1);
    const auto size = static_cast<std::uint32_t>(cellsPerTile);
    const auto tiles = static_cast<std::uint32_t>(m_tilesPerSide);
    for (std::uint32_t tile = 0; tile < tiles * tiles; ++tile) {
        const std::uint32_t corner = tile / tiles * size * stride + tile % tiles * size;
        for (std::uint32_t cell = 0; cell < size * size; ++cell) {
            const std::uint32_t i = corner + cell / size * stride + cell % size;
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
    glDrawElements(GL_TRIANGLES, m_tilesPerSide * m_tilesPerSide * m_indicesPerTile, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

int IndexGrid::draw(const std::function<bool(int column, int row)>& visible)
{
    m_counts.clear();
    m_offsets.clear();
    for (int tile = 0; tile < m_tilesPerSide * m_tilesPerSide; ++tile) {
        if (!visible(tile % m_tilesPerSide, tile / m_tilesPerSide))
            continue;
        const size_t offset = static_cast<size_t>(tile) * static_cast<size_t>(m_indicesPerTile) * sizeof(std::uint32_t);
        m_counts.push_back(m_indicesPerTile);
        m_offsets.push_back(reinterpret_cast<const void*>(offset));
    }
    const auto count = static_cast<GLsizei>(m_counts.size());
    if (count > 0) {
        glBindVertexArray(m_vao);
        glMultiDrawElements(GL_TRIANGLES, m_counts.data(), GL_UNSIGNED_INT, m_offsets.data(), count);
        glBindVertexArray(0);
    }
    return count;
}
