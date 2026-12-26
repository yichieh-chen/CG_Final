#pragma once

#include <glad/gl.h>

#include <string>

// Owns one texture object of any target.
class Texture {
public:
    Texture() = default;
    ~Texture();
    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // An image from assets/, repeat-wrapped, mipmapped. srgb converts colour images to linear on sampling.
    static Texture fromFile(const std::string& asset, bool srgb);
    // RGBA with 8 bits, the lowest row first; clamped and mipmapped.
    static Texture fromPixels(const unsigned char* rgba, int width, int height);
    static Texture empty2D(int width, int height, GLenum internalFormat, GLenum filter, GLenum wrap);
    static Texture emptyCube(int size, GLenum internalFormat);

    void bind(int unit) const;
    GLuint id() const { return m_id; }
    GLenum target() const { return m_target; }
    int width() const { return m_width; }
    int height() const { return m_height; }

private:
    GLuint m_id = 0;
    GLenum m_target = GL_TEXTURE_2D;
    int m_width = 0;
    int m_height = 0;
};
