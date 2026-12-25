#pragma once

#include <glad/gl.h>

#include <functional>
#include <vector>

// Square grid of cells * cells quads without vertex data: the vertex shader
// derives everything from gl_VertexID = row * (cells + 1) + column.
// The indices are stored tile by tile. Short rows let the GPU reuse shaded
// vertices, and tiles outside the view can be left out.
class IndexGrid {
public:
    IndexGrid(int cells, int cellsPerTile); // cells must be a multiple of cellsPerTile
    ~IndexGrid();
    IndexGrid(const IndexGrid&) = delete;
    IndexGrid& operator=(const IndexGrid&) = delete;

    int tilesPerSide() const { return m_tilesPerSide; }
    void draw() const;
    // Draws the tiles for which the test is true and returns their number.
    int draw(const std::function<bool(int column, int row)>& visible);

private:
    int m_tilesPerSide;
    GLsizei m_indicesPerTile;
    GLuint m_vao = 0;
    GLuint m_ebo = 0;
    std::vector<GLsizei> m_counts;
    std::vector<const void*> m_offsets;
};
