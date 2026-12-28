#include "gfx/Framebuffer.h"

#include <stdexcept>
#include <utility>

namespace {

GLuint g_default = 0;

} // namespace

Framebuffer::Framebuffer(int width, int height, const std::vector<GLenum>& colorFormats, GLenum depthFormat)
    : m_width(width), m_height(height)
{
    glGenFramebuffers(1, &m_id);
    glBindFramebuffer(GL_FRAMEBUFFER, m_id);
    std::vector<GLenum> drawBuffers;
    for (GLenum format : colorFormats) {
        const auto attachment = static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + m_colors.size());
        m_colors.push_back(Texture::empty2D(width, height, format, GL_LINEAR, GL_CLAMP_TO_EDGE));
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, m_colors.back().id(), 0);
        drawBuffers.push_back(attachment);
    }
    if (drawBuffers.empty()) {
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
    } else {
        glDrawBuffers(static_cast<GLsizei>(drawBuffers.size()), drawBuffers.data());
    }
    if (depthFormat) {
        m_depth = Texture::empty2D(width, height, depthFormat, GL_NEAREST, GL_CLAMP_TO_EDGE);
        const GLenum attachment = depthFormat == GL_DEPTH24_STENCIL8 ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, m_depth.id(), 0);
    }
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        glDeleteFramebuffers(1, &m_id);
        throw std::runtime_error("framebuffer is incomplete");
    }
}

Framebuffer::~Framebuffer()
{
    if (m_id)
        glDeleteFramebuffers(1, &m_id);
}

Framebuffer::Framebuffer(Framebuffer&& other) noexcept
    : m_id(std::exchange(other.m_id, 0)), m_width(other.m_width), m_height(other.m_height),
      m_colors(std::move(other.m_colors)), m_depth(std::move(other.m_depth))
{
}

Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept
{
    std::swap(m_id, other.m_id);
    std::swap(m_width, other.m_width);
    std::swap(m_height, other.m_height);
    std::swap(m_colors, other.m_colors);
    std::swap(m_depth, other.m_depth);
    return *this;
}

void Framebuffer::bind() const
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_id);
    glViewport(0, 0, m_width, m_height);
}

void Framebuffer::bindDefault(int width, int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, g_default);
    glViewport(0, 0, width, height);
}

void Framebuffer::replaceDefault(const Framebuffer* other)
{
    g_default = other ? other->id() : 0;
}
