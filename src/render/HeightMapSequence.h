#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"

// The 200 wave images as a looping, tiling height field. One small pass per
// frame blends two neighbouring images, so users need a single texture lookup.
class HeightMapSequence {
public:
    HeightMapSequence();
    ~HeightMapSequence();
    HeightMapSequence(const HeightMapSequence&) = delete;
    HeightMapSequence& operator=(const HeightMapSequence&) = delete;

    void update(float time);
    const Texture& surface() const { return m_surface.color(); } // height, slopes per tile width; mipmapped

private:
    GLuint m_frames = 0; // GL_R8 texture array
    Framebuffer m_surface;
    Shader m_blendShader;
};
