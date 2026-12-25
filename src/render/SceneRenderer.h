#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"
#include "render/RenderTypes.h"

struct SceneStats {
    int drawCalls = 0;
    int culled = 0;
    long long triangles = 0;
};

// Shadow map and opaque pass for a RenderList. No knowledge of what the items are.
class SceneRenderer {
public:
    SceneRenderer();

    bool frustumCulling = true;
    bool shadows = true;

    void renderShadowMap(const RenderList& items, const FrameContext& frame);
    // caustics may be null. Draws into the bound framebuffer.
    void draw(const RenderList& items, const PassView& view, const FrameContext& frame, const Texture* caustics);

    SceneStats& stats() { return m_stats; } // reset by the caller each frame

private:
    Shader m_sceneShader;
    Shader m_shadowShader;
    Framebuffer m_shadowMap;
    glm::mat4 m_lightMatrix{1.0f};
    SceneStats m_stats;
};
