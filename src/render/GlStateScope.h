#pragma once

#include <glad/gl.h>

// Restores the framebuffer, viewport and the fixed-function state that the
// off-screen passes change.
class GlStateScope {
public:
    GlStateScope()
    {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &m_drawFramebuffer);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &m_readFramebuffer);
        glGetIntegerv(GL_VIEWPORT, m_viewport);
        glGetIntegerv(GL_DEPTH_FUNC, &m_depthFunc);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &m_depthMask);
        glGetIntegerv(GL_BLEND_SRC_RGB, &m_blend[0]);
        glGetIntegerv(GL_BLEND_DST_RGB, &m_blend[1]);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &m_blend[2]);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &m_blend[3]);
        for (int i = 0; i < kCapCount; ++i)
            m_enabled[i] = glIsEnabled(caps()[i]);
    }
    ~GlStateScope()
    {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(m_drawFramebuffer));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(m_readFramebuffer));
        glViewport(m_viewport[0], m_viewport[1], m_viewport[2], m_viewport[3]);
        glDepthFunc(static_cast<GLenum>(m_depthFunc));
        glDepthMask(m_depthMask);
        glBlendFuncSeparate(static_cast<GLenum>(m_blend[0]), static_cast<GLenum>(m_blend[1]),
                            static_cast<GLenum>(m_blend[2]), static_cast<GLenum>(m_blend[3]));
        for (int i = 0; i < kCapCount; ++i)
            set(caps()[i], m_enabled[i] == GL_TRUE);
    }
    GlStateScope(const GlStateScope&) = delete;
    GlStateScope& operator=(const GlStateScope&) = delete;

    static void set(GLenum cap, bool on)
    {
        if (on)
            glEnable(cap);
        else
            glDisable(cap);
    }

private:
    static constexpr int kCapCount = 4;
    static const GLenum* caps()
    {
        static const GLenum list[kCapCount] = {GL_DEPTH_TEST, GL_CULL_FACE, GL_BLEND, GL_CLIP_DISTANCE0};
        return list;
    }

    GLint m_drawFramebuffer = 0;
    GLint m_readFramebuffer = 0;
    GLint m_viewport[4] = {};
    GLint m_depthFunc = GL_LESS;
    GLboolean m_depthMask = GL_TRUE;
    GLint m_blend[4] = {};
    GLboolean m_enabled[kCapCount] = {};
};
