#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"
#include "render/RenderTypes.h"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct SceneStats {
    int drawCalls = 0;
    int culled = 0;
    long long triangles = 0;
};

// One projected-texture spotlight. It has no shadow map.
struct Headlight {
    glm::vec3 position{0.0f};
    glm::vec3 direction{0.0f, 0.0f, 1.0f}; // unit length
    glm::vec3 color{1.0f, 0.86f, 0.55f};
    float halfAngle = 0.35f;               // radians
    float range = 110.0f;
    float intensity = 0.0f;                // 0 = off
};

// Shadow map and opaque pass for a RenderList. No knowledge of what the items are.
class SceneRenderer {
public:
    SceneRenderer();

    bool frustumCulling = true;
    bool shadows = true;
    bool cacheStaticShadows = true; // off: draw every caster into the shadow map each frame
    // The water is opaque, so a main view from above needs nothing far below its surface.
    bool skipDeepWater = true;
    glm::vec3 dissolveGlow{5.0f, 1.6f, 0.35f};

    void setHeadlight(const Headlight& light) { m_headlight = light; }

    // Leaves its own framebuffer bound.
    void renderShadowMap(const RenderList& items, const FrameContext& frame);
    // caustics may be null. Draws into the bound framebuffer.
    void draw(const RenderList& items, const PassView& view, const FrameContext& frame, const Texture* caustics);

    // Sorts instances into one list per level of detail, ready for Mesh::setInstances.
    // Level i goes up to maxDistances[i] from the eye; anything beyond the last one is dropped.
    // bounds is any level of the mesh. The result only suits this view: the shadow and reflection
    // passes see other instances, so give them their own selection or the full list.
    void selectInstances(const std::vector<Instance>& all, const Mesh& bounds, const PassView& view,
                         const std::vector<float>& maxDistances, std::vector<std::vector<Instance>>& levels);

    SceneStats& stats() { return m_stats; } // reset by the caller each frame

private:
    void drawItem(const RenderItem& item);
    void drawCaster(const RenderItem& item);
    // Brings the picture of the casters that stand still up to date.
    void updateStaticShadows(const std::vector<const RenderItem*>& casters);
    bool isCached(const RenderItem& item) const;

    Shader m_sceneShader;
    Shader m_shadowShader;
    Framebuffer m_shadowMap;
    Framebuffer m_staticShadowMap;
    glm::mat4 m_staticLightMatrix{0.0f};
    std::unordered_map<std::uint64_t, int> m_casterAges; // frames that a caster has stayed the same, by casterKey()
    std::unordered_set<std::uint64_t> m_cachedCasters;   // drawn into m_staticShadowMap
    Texture m_rockNormal;
    Texture m_headlightCookie;
    Headlight m_headlight;
    glm::mat4 m_lightMatrix{1.0f};
    float m_shadowTexelWorld = 0.0f;
    SceneStats m_stats;
};
