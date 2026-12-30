#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"
#include "render/RenderTypes.h"

#include <vector>

// Values match the DASH_* constants in assets/shaders/post_final.frag.
enum class DashStyle { SpeedLines = 0, RadialBlur = 1, ChromaticWarp = 2 };

// How the lost park looks: see post_page.frag and the end of post_final.frag. All zero = as always.
struct PageLook {
    float paper = 0.0f;            // 0..1: the world has lost its colour ...
    std::vector<glm::vec3> spots;  // ... but here: x, z and radius; at most 48
    float skyInk = 0.0f;           // 0..1, how much of the sky has it back
    float page = 0.0f;             // 0..1: no colour at all, for a frozen moment
    float dark = 0.0f;             // 0..1: night, except for a round light
    glm::vec2 light{-10.0f};       // its middle, 0..1 across the picture and up
    float lightRadius = 0.0f;      // as a share of the height
    float impact = 0.0f;           // 1 = a frame in black, paper and red
    glm::vec4 flash{0.0f};         // colour and strength
};

struct PostSettings {
    PageLook look;
    bool bands = true;                        // flat steps of light and shade; both work while the scene is drawn
    bool dots = true;                         // halftone in the shade
    bool outline = true;
    int outlineWidth = 2;                     // pixels in a picture 720 pixels high
    glm::vec3 outlineColor{0.05f, 0.03f, 0.08f}; // linear
    float outlineStrength = 0.9f;
    float outlineFadeStart = 120.0f;          // distance from the eye
    float outlineFadeEnd = 450.0f;

    bool antialias = true;

    bool bloom = true;
    float bloomThreshold = 1.0f;
    float bloomStrength = 0.6f;

    bool dash = true;
    DashStyle dashStyle = DashStyle::SpeedLines;
    float dashStrength = 0.0f;                // 0..1

    bool tonemap = true;
    float exposure = 1.0f;
    bool dither = true;                       // against stripes in smooth gradients
};

// Owns the HDR scene framebuffer and turns it into the final picture:
//   begin(), sky + opaque + water, beginParticles(), particles, finish()
class PostProcess {
public:
    PostProcess();
    ~PostProcess();
    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;

    // Binds and clears the scene framebuffer. Colour 0 is linear HDR, colour 1 is the world
    // normal * 0.5 + 0.5 with a = outline strength, normally 1. Every shader that draws here must write both.
    void begin(const FrameContext& frame);
    // Draws the outlines, then leaves a framebuffer bound that has the scene colour but no
    // depth attachment, so that depth() may be sampled. Skip it when there are no particles.
    void beginParticles(const FrameContext& frame, const PostSettings& settings);
    // Draws the result into the default framebuffer.
    void finish(const FrameContext& frame, const PostSettings& settings);

    const Texture& depth() const { return m_scene.depth(); }
    const Texture& normals() const { return m_scene.color(1); }

private:
    void drawBloom(const PostSettings& settings);
    void drawPage(const FrameContext& frame, const PageLook& look);

    Shader m_outlineShader;
    Shader m_brightShader;
    Shader m_blurShader;
    Shader m_finalShader;
    Shader m_fxaaShader;
    Shader m_enlargeShader;
    Shader m_pageShader;
    Framebuffer m_colored; // the scene before the page is drawn
    Framebuffer m_scene;
    Framebuffer m_bloom[2];
    Framebuffer m_display; // finished picture before anti-aliasing
    Framebuffer m_smooth;  // and after it, only for a picture that gets enlarged
    GLuint m_colorOnly = 0;
    bool m_smallFormats = false;
    bool m_particlesBegun = false;
};

// Constants with which a shader turns window depth into distance along the view axis.
glm::vec4 depthToViewConstants(const glm::mat4& projection);
