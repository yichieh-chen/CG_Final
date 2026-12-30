#include "render/PostProcess.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace {
constexpr int kBloomDivisor = 4;
const glm::vec3 kPrintedLine{0.012f, 0.024f, 0.060f}; // dark blue instead of black
constexpr int kBloomIterations = 2;

// White wedges belong to a drawing, and the bent picture of a lens to a photograph.
DashStyle dashIn(ArtStyle style, DashStyle chosen)
{
    return style == ArtStyle::Realistic && chosen == DashStyle::SpeedLines ? DashStyle::RadialBlur : chosen;
}
}

glm::vec4 depthToViewConstants(const glm::mat4& projection)
{
    const glm::mat4 inverse = glm::inverse(projection);
    return {inverse[2][2], inverse[3][2], inverse[2][3], inverse[3][3]};
}

PostProcess::PostProcess()
    : m_outlineShader("fullscreen.vert", "post_outline.frag"), m_brightShader("fullscreen.vert", "post_bright.frag"),
      m_blurShader("fullscreen.vert", "post_blur.frag"), m_finalShader("fullscreen.vert", "post_final.frag"),
      m_fxaaShader("fullscreen.vert", "post_fxaa.frag"), m_enlargeShader("fullscreen.vert", "post_enlarge.frag"),
      m_pageShader("fullscreen.vert", "post_page.frag")
{
    glGenFramebuffers(1, &m_colorOnly);
}

PostProcess::~PostProcess()
{
    glDeleteFramebuffers(1, &m_colorOnly);
}

void PostProcess::begin(const FrameContext& frame)
{
    const int width = std::max(frame.width, 1); // a minimised window has size 0
    const int height = std::max(frame.height, 1);
    if (width != m_scene.width() || height != m_scene.height() || frame.budget.smallFormats != m_smallFormats) {
        m_smallFormats = frame.budget.smallFormats;
        const GLenum color = m_smallFormats ? GL_R11F_G11F_B10F : GL_RGBA16F;
        const GLenum normal = m_smallFormats ? GL_RGBA8 : GL_RGBA16F;
        m_scene = Framebuffer(width, height, {color, normal}, GL_DEPTH_COMPONENT24);
        for (Framebuffer& target : m_bloom)
            target = Framebuffer(std::max(width / kBloomDivisor, 1), std::max(height / kBloomDivisor, 1), {color}, 0);
        m_display = Framebuffer(width, height, {GL_RGB10_A2}, 0); // finer than the window, or it would bring stripes
        glBindFramebuffer(GL_FRAMEBUFFER, m_colorOnly);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_scene.color(0).id(), 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("particle framebuffer is incomplete");
    }
    m_particlesBegun = false;
    m_scene.bind();
    glDepthMask(GL_TRUE); // clears obey the mask
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float farthest = 1.0f;
    glClearBufferfv(GL_COLOR, 0, zero);
    glClearBufferfv(GL_COLOR, 1, zero);
    glClearBufferfv(GL_DEPTH, 0, &farthest);
}

void PostProcess::beginParticles(const FrameContext& frame, const PostSettings& settings)
{
    m_particlesBegun = true;
    glBindFramebuffer(GL_FRAMEBUFFER, m_colorOnly);
    glViewport(0, 0, m_scene.width(), m_scene.height());
    if (settings.look.paper > 0.0f || settings.look.page > 0.0f)
        drawPage(frame, settings.look);
    // A photograph has no lines, and those of the pencils are drawn with the strokes: see drawn.glsl.
    if (!settings.outline || frame.style == ArtStyle::Realistic || frame.style == ArtStyle::Pencil)
        return;
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const Shader& s = m_outlineShader;
    s.use();
    s.set("uDepth", 0);
    s.set("uNormal", 1);
    s.set("uDepthToView", depthToViewConstants(frame.camera.projection));
    s.set("uOrtho", frame.camera.projection[3][3] == 1.0f ? 1 : 0);
    const glm::vec3 ink = frame.style == ArtStyle::Woodblock ? kPrintedLine : settings.outlineColor;
    s.set("uColor", (1.0f - 0.9f * frame.flash) * ink); // not lighter than the silhouettes in front of lightning
    s.set("uStrength", settings.outlineStrength);
    const float width = static_cast<float>(settings.outlineWidth) * frame.pixelScale();
    s.set("uWidth", std::max(static_cast<int>(std::lround(width)), 1));
    s.set("uFade", glm::vec2(settings.outlineFadeStart, settings.outlineFadeEnd));
    m_scene.depth().bind(0);
    m_scene.color(1).bind(1);
    drawFullscreenTriangle();
    glDisable(GL_BLEND);
}

void PostProcess::drawPage(const FrameContext& frame, const PageLook& look)
{
    constexpr size_t kMostSpots = 96;
    if (m_colored.width() != m_scene.width() || m_colored.height() != m_scene.height())
        m_colored = Framebuffer(m_scene.width(), m_scene.height(), {GL_R11F_G11F_B10F}, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    m_colored.bind();
    m_enlargeShader.use(); // copies it
    m_enlargeShader.set("uPicture", 0);
    m_enlargeShader.set("uDither", 0);
    m_scene.color(0).bind(0);
    drawFullscreenTriangle();

    glBindFramebuffer(GL_FRAMEBUFFER, m_colorOnly);
    glViewport(0, 0, m_scene.width(), m_scene.height());
    const Shader& s = m_pageShader;
    s.use();
    s.set("uScene", 0);
    s.set("uDepth", 1);
    s.set("uToWorld", glm::inverse(frame.camera.projection * frame.camera.view));
    s.set("uEye", frame.camera.eye);
    s.set("uPaper", look.paper);
    s.set("uPage", look.page);
    s.set("uSkyInk", look.skyInk);
    const size_t count = std::min(look.spots.size(), kMostSpots);
    s.set("uSpotCount", static_cast<int>(count));
    for (size_t i = 0; i < count; ++i)
        s.set(("uSpots[" + std::to_string(i) + "]").c_str(), look.spots[i]);
    s.set("uDotScale", frame.pixelScale());
    s.set("uPageTime", frame.time);
    s.set("uStyle", static_cast<int>(frame.style));
    m_colored.color().bind(0);
    m_scene.depth().bind(1);
    drawFullscreenTriangle();
}

void PostProcess::drawBloom(const PostSettings& settings)
{
    m_bloom[0].bind();
    m_brightShader.use();
    m_brightShader.set("uScene", 0);
    m_brightShader.set("uThreshold", settings.bloomThreshold);
    m_scene.color(0).bind(0);
    drawFullscreenTriangle();

    const glm::vec2 texel(1.0f / static_cast<float>(m_bloom[0].width()), 1.0f / static_cast<float>(m_bloom[0].height()));
    m_blurShader.use();
    m_blurShader.set("uImage", 0);
    for (int pass = 0; pass < 2 * kBloomIterations; ++pass) {
        const int source = pass % 2;
        m_bloom[1 - source].bind();
        m_blurShader.set("uStep", source == 0 ? glm::vec2(texel.x, 0.0f) : glm::vec2(0.0f, texel.y));
        m_bloom[source].color().bind(0);
        drawFullscreenTriangle();
    }
}

void PostProcess::finish(const FrameContext& frame, const PostSettings& settings)
{
    if (!m_particlesBegun)
        beginParticles(frame, settings);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    if (settings.bloom)
        drawBloom(settings);

    // Up to three passes, of which only the last one may dither: see dither.glsl.
    const bool enlarge = m_scene.width() != frame.outputWidth || m_scene.height() != frame.outputHeight;
    if (enlarge && settings.antialias && (m_smooth.width() != m_scene.width() || m_smooth.height() != m_scene.height()))
        m_smooth = Framebuffer(m_scene.width(), m_scene.height(), {GL_RGB10_A2}, 0);
    if (settings.antialias || enlarge)
        m_display.bind();
    else
        Framebuffer::bindDefault(frame.outputWidth, frame.outputHeight);
    const Shader& s = m_finalShader;
    s.use();
    s.set("uScene", 0);
    s.set("uBloom", 1);
    s.set("uBloomStrength", settings.bloom ? settings.bloomStrength : 0.0f);
    s.set("uExposure", settings.exposure);
    s.set("uTonemap", settings.tonemap ? 1 : 0);
    s.set("uDither", settings.dither && !settings.antialias && !enlarge ? 1 : 0);
    s.set("uDashStyle", static_cast<int>(dashIn(frame.style, settings.dashStyle)));
    s.set("uDash", settings.dash ? glm::clamp(settings.dashStrength, 0.0f, 1.0f) : 0.0f);
    s.set("uTime", frame.time);
    s.set("uAspect", static_cast<float>(m_scene.width()) / static_cast<float>(m_scene.height()));
    s.set("uDark", settings.look.dark);
    s.set("uLight", glm::vec3(settings.look.light, settings.look.lightRadius));
    s.set("uImpact", settings.look.impact);
    s.set("uFlash", settings.look.flash);
    s.set("uDotScale", frame.pixelScale());
    s.set("uStyle", static_cast<int>(frame.style));
    s.set("uDepth", 2);
    s.set("uNormal", 3);
    s.set("uDepthToView", depthToViewConstants(frame.camera.projection));
    s.set("uOrtho", frame.camera.projection[3][3] == 1.0f ? 1 : 0);
    s.set("uPixelScale", frame.pixelScale());
    s.set("uFade", glm::vec2(settings.outlineFadeStart, settings.outlineFadeEnd));
    m_scene.color(0).bind(0);
    m_bloom[0].color().bind(1);
    m_scene.depth().bind(2);
    m_scene.color(1).bind(3);
    drawFullscreenTriangle();

    if (settings.antialias) {
        if (enlarge)
            m_smooth.bind();
        else
            Framebuffer::bindDefault(frame.outputWidth, frame.outputHeight);
        m_fxaaShader.use();
        m_fxaaShader.set("uPicture", 0);
        m_fxaaShader.set("uDither", settings.dither && !enlarge ? 1 : 0);
        m_display.color().bind(0);
        drawFullscreenTriangle();
    }
    if (enlarge) {
        Framebuffer::bindDefault(frame.outputWidth, frame.outputHeight);
        m_enlargeShader.use();
        m_enlargeShader.set("uPicture", 0);
        m_enlargeShader.set("uDither", settings.dither ? 1 : 0);
        (settings.antialias ? m_smooth : m_display).color().bind(0);
        drawFullscreenTriangle();
    }
}
