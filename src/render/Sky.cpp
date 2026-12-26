#include "render/Sky.h"

#include "gfx/Mesh.h"
#include "render/GlStateScope.h"

namespace {
constexpr int kCubeSize = 1024;
}

Sky::Sky()
    : m_cube(Texture::emptyCube(kCubeSize, GL_RGBA16F)), m_bakeShader("fullscreen.vert", "sky_bake.frag"),
      m_drawShader("skybox.vert", "skybox.frag")
{
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
}

void Sky::bake(const glm::vec3& sunDirection)
{
    // Right and up are the directions of growing s and t of each face, as the GL specification lays them out.
    struct Face {
        glm::vec3 forward, right, up;
    };
    static const Face faces[6] = {
        {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},   {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}},
        {{0, 0, 1}, {1, 0, 0}, {0, -1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, -1, 0}},
    };

    m_sunDirection = glm::normalize(sunDirection);

    const GlStateScope restore;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_CLIP_DISTANCE0);

    GLuint framebuffer = 0;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, kCubeSize, kCubeSize);
    m_bakeShader.use();
    m_bakeShader.set("uSunDir", m_sunDirection);
    for (int i = 0; i < 6; ++i) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i),
                               m_cube.id(), 0);
        m_bakeShader.set("uForward", faces[i].forward);
        m_bakeShader.set("uRight", faces[i].right);
        m_bakeShader.set("uUp", faces[i].up);
        drawFullscreenTriangle();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &framebuffer);

    // Far waves bend the rays wildly from pixel to pixel; mipmaps turn that into a calm colour.
    m_cube.bind(0);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
}

void Sky::update(const FrameContext&)
{
}

void Sky::draw(const PassView& view, const FrameContext& frame) const
{
    const GlStateScope restore;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    m_drawShader.use();
    m_drawShader.set("uInvViewProjection", glm::inverse(view.projection * glm::mat4(glm::mat3(view.view))));
    m_drawShader.set("uSunDir", m_sunDirection);
    m_drawShader.set("uMood", frame.mood());
    drawFullscreenTriangle();
}
