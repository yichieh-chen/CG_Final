#pragma once

#include "gfx/Texture.h"

#include <vector>

// Colour attachments plus an optional depth texture, all sampleable.
class Framebuffer {
public:
    Framebuffer() = default;
    // depthFormat 0 means no depth. Colour textures use linear filtering and clamp to edge.
    Framebuffer(int width, int height, const std::vector<GLenum>& colorFormats, GLenum depthFormat);
    ~Framebuffer();
    Framebuffer(Framebuffer&& other) noexcept;
    Framebuffer& operator=(Framebuffer&& other) noexcept;
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    void bind() const; // also sets the viewport
    static void bindDefault(int width, int height); // the window, or what takes its place
    static void replaceDefault(const Framebuffer* other); // null: the window again

    const Texture& color(int index = 0) const { return m_colors[static_cast<size_t>(index)]; }
    const Texture& depth() const { return m_depth; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    GLuint id() const { return m_id; }

private:
    GLuint m_id = 0;
    int m_width = 0;
    int m_height = 0;
    std::vector<Texture> m_colors;
    Texture m_depth;
};
