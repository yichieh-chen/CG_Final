#include "render/Sky.h"

#include "gfx/Mesh.h"
#include "render/GlStateScope.h"

#include <cmath>
#include <utility>

namespace {

constexpr int kSides = 6;

Texture makeCube(int size)
{
    Texture cube = Texture::emptyCube(size, GL_RGBA16F);
    cube.bind(0);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP); // makes room for the smaller levels
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    return cube;
}

} // namespace

Sky::Sky()
    : m_bakeShader("fullscreen.vert", "sky_bake.frag"), m_drawShader("skybox.vert", "skybox.frag")
{
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glGenFramebuffers(2, m_framebuffers);
}

Sky::~Sky()
{
    glDeleteFramebuffers(2, m_framebuffers);
}

Sky::Moment Sky::momentOf(const FrameContext& frame)
{
    return {glm::normalize(frame.sunDirection), frame.dusk, frame.storm, frame.cloudsMove, frame.cloudsMove ? frame.time : 0.0f, frame.style};
}

bool Sky::same(const Moment& a, const Moment& b)
{
    return a.sunDirection == b.sunDirection && a.dusk == b.dusk && a.storm == b.storm && a.cloudsMove == b.cloudsMove && a.cloudTime == b.cloudTime
        && a.style == b.style;
}

bool Sky::jumped(const Moment& a, const Moment& b)
{
    return a.sunDirection != b.sunDirection || a.cloudsMove != b.cloudsMove || a.style != b.style || std::abs(a.cloudTime - b.cloudTime) > 3.0f
        || std::abs(a.dusk - b.dusk) + std::abs(a.storm - b.storm) > 0.3f;
}

void Sky::setUniforms(const Shader& shader, const Moment& moment, float flash, float pixelScale)
{
    shader.set("uSunDir", moment.sunDirection);
    shader.set("uMood", glm::vec4(moment.dusk, moment.storm, flash, 0.0f));
    shader.set("uStyle", static_cast<int>(moment.style));
    shader.set("uCloudsMove", moment.cloudsMove ? 1 : 0);
    shader.set("uCloudTime", moment.cloudTime);
    shader.set("uPixelScale", pixelScale);
}

void Sky::resize(int size)
{
    m_cube = makeCube(size);
    m_nextCube = makeCube(size);
    m_size = size;
}

void Sky::drawSide(int side) const
{
    // Right and up are the directions of growing s and t of each face, as the GL specification lays them out.
    struct Face {
        glm::vec3 forward, right, up;
    };
    static const Face faces[kSides] = {
        {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},   {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}},
        {{0, 0, 1}, {1, 0, 0}, {0, -1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, -1, 0}},
    };
    const GLenum target = static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + side);

    const GlStateScope restore;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_CLIP_DISTANCE0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffers[0]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, m_nextCube.id(), 0);
    glViewport(0, 0, m_size, m_size);
    m_bakeShader.use();
    setUniforms(m_bakeShader, m_next, 0.0f, 0.1f); // so small that dots become a tone
    m_bakeShader.set("uForward", faces[side].forward);
    m_bakeShader.set("uRight", faces[side].right);
    m_bakeShader.set("uUp", faces[side].up);
    drawFullscreenTriangle();

    // Far waves bend the rays wildly from pixel to pixel; mipmaps turn that into a calm colour.
    // glGenerateMipmap() would do all six sides.
    for (int level = 1; (m_size >> level) > 0; ++level) {
        const int from = m_size >> (level - 1);
        const int to = m_size >> level;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_framebuffers[(level - 1) % 2]);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_framebuffers[level % 2]);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, m_nextCube.id(), level);
        glBlitFramebuffer(0, 0, from, from, 0, 0, to, to, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
}

void Sky::showNext()
{
    std::swap(m_cube, m_nextCube);
    m_shown = m_next;
    m_side = 0;
}

void Sky::update(const FrameContext& frame)
{
    const Moment now = momentOf(frame);
    const bool empty = m_size != frame.budget.skySize;
    if (empty)
        resize(frame.budget.skySize);
    if (!empty && same(now, m_shown) && m_side == 0)
        return;
    if (empty || frame.complete || jumped(now, m_shown)) {
        m_next = now;
        for (int side = 0; side < kSides; ++side)
            drawSide(side);
        showNext();
        return;
    }
    // Slow changes: all sides show the same moment, so there are no seams, and by the time that they
    // are shown the clouds have moved by less than a texel.
    if (m_side == 0)
        m_next = now;
    drawSide(m_side);
    if (++m_side == kSides)
        showNext();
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
    m_drawShader.set("uClipPlane", view.wholeSky ? glm::vec4(0.0f, 0.0f, 0.0f, 1.0f) : glm::vec4(glm::vec3(view.clipPlane), 0.0f));
    setUniforms(m_drawShader, momentOf(frame), frame.glow, frame.pixelScale() * view.resolution);
    drawFullscreenTriangle();
}
