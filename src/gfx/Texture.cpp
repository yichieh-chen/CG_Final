#include "gfx/Texture.h"

#include "core/Assets.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <stdexcept>
#include <utility>

namespace {

// glTexImage2D needs a client format that matches the internal one even without data.
void clientFormat(GLenum internalFormat, GLenum& format, GLenum& type)
{
    switch (internalFormat) {
    case GL_DEPTH_COMPONENT24:
    case GL_DEPTH_COMPONENT32F:
        format = GL_DEPTH_COMPONENT;
        type = GL_FLOAT;
        break;
    case GL_DEPTH24_STENCIL8:
        format = GL_DEPTH_STENCIL;
        type = GL_UNSIGNED_INT_24_8;
        break;
    default:
        format = GL_RGBA;
        type = GL_FLOAT;
    }
}

} // namespace

Texture::~Texture()
{
    if (m_id)
        glDeleteTextures(1, &m_id);
}

Texture::Texture(Texture&& other) noexcept
    : m_id(std::exchange(other.m_id, 0)), m_target(other.m_target), m_width(other.m_width), m_height(other.m_height)
{
}

Texture& Texture::operator=(Texture&& other) noexcept
{
    std::swap(m_id, other.m_id);
    std::swap(m_target, other.m_target);
    std::swap(m_width, other.m_width);
    std::swap(m_height, other.m_height);
    return *this;
}

Texture Texture::fromFile(const std::string& asset, bool srgb)
{
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(1);
    unsigned char* pixels = stbi_load(assetPath(asset).c_str(), &width, &height, &channels, 4);
    if (!pixels)
        throw std::runtime_error("cannot load " + asset + ": " + stbi_failure_reason());

    Texture texture;
    texture.m_width = width;
    texture.m_height = height;
    glGenTextures(1, &texture.m_id);
    glBindTexture(GL_TEXTURE_2D, texture.m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    stbi_image_free(pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (GLAD_GL_EXT_texture_filter_anisotropic)
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8.0f);
    return texture;
}

Texture Texture::fromPixels(const unsigned char* rgba, int width, int height)
{
    Texture texture = empty2D(width, height, GL_RGBA8, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    if (GLAD_GL_EXT_texture_filter_anisotropic)
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8.0f);
    return texture;
}

Texture Texture::empty2D(int width, int height, GLenum internalFormat, GLenum filter, GLenum wrap)
{
    Texture texture;
    texture.m_width = width;
    texture.m_height = height;
    GLenum format = 0;
    GLenum type = 0;
    clientFormat(internalFormat, format, type);
    glGenTextures(1, &texture.m_id);
    glBindTexture(GL_TEXTURE_2D, texture.m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat), width, height, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, static_cast<GLint>(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(wrap));
    return texture;
}

Texture Texture::emptyCube(int size, GLenum internalFormat)
{
    Texture texture;
    texture.m_target = GL_TEXTURE_CUBE_MAP;
    texture.m_width = size;
    texture.m_height = size;
    GLenum format = 0;
    GLenum type = 0;
    clientFormat(internalFormat, format, type);
    glGenTextures(1, &texture.m_id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, texture.m_id);
    for (int face = 0; face < 6; ++face)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, static_cast<GLint>(internalFormat), size, size, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    return texture;
}

void Texture::bind(int unit) const
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(m_target, m_id);
}
