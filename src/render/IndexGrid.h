#pragma once

#include <glad/gl.h>

// Triangles of a cells x cells grid without vertex data: the vertex shader
// derives each position from gl_VertexID (row by row, cells + 1 per row).
class IndexGrid {
public:
    explicit IndexGrid(int cells);
    ~IndexGrid();
    IndexGrid(const IndexGrid&) = delete;
    IndexGrid& operator=(const IndexGrid&) = delete;

    void draw() const;
    int cells() const { return m_cells; }

private:
    int m_cells;
    GLuint m_vao = 0;
    GLuint m_ebo = 0;
};
