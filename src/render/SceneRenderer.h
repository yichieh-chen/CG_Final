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
    glm::ivec2 pictureSize{0};
};

// One projected-texture spotlight with a small shadow map of its own.
struct Headlight {
    glm::vec3 position{0.0f};
    glm::vec3 direction{0.0f, 0.0f, 1.0f}; // unit length
    glm::vec3 color{1.0f, 0.86f, 0.55f};
    float halfAngle = 0.42f;               // radians
    float range = 110.0f;
    float intensity = 0.0f;                // 0 = off
};

// Shadow map and opaque pass for a RenderList. No knowledge of what the items are.
class SceneRenderer {
public:
    SceneRenderer();

    bool frustumCulling = true;
    bool shadows = true;
    bool parallax = true; // of the rock in tunnels; off: only a normal map
    bool rockRelief = true; // normal maps of all rock; outside projected from three sides
    bool cacheStaticShadows = true; // off: draw every caster into the shadow map each frame
    // The water is opaque, so a main view from above needs nothing far below its surface.
    bool skipDeepWater = true;
    glm::vec3 dissolveGlow{5.0f, 1.6f, 0.35f};

    void setHeadlight(const Headlight& light) { m_headlight = light; }

    // The shadows of the sun and of the headlight. Leaves its own framebuffer bound.
    void renderShadowMap(const RenderList& items, const FrameContext& frame);
    // caustics may be null. Draws into the bound framebuffer.
    void draw(const RenderList& items, const PassView& view, const FrameContext& frame, const Texture* caustics);

    SceneStats& stats() { return m_stats; } // reset by the caller each frame

private:
    // The sun has two maps: one for all islands, and a finer one for the part that the camera looks at.
    struct SunShadow {
        void resize(int size); // does nothing when it has that size
        Framebuffer map;
        Framebuffer still; // only the casters that stand still
        glm::mat4 matrix{1.0f};
        glm::mat4 stillMatrix{0.0f}; // that `still` was drawn with
        float texelWorld = 0.0f;
    };

    void drawItem(const RenderItem& item);
    void drawCaster(const RenderItem& item, bool swaying = true);
    // Decides which casters stand still; true when that has changed.
    bool updateStillCasters(const std::vector<const RenderItem*>& casters);
    // finer may be null: another map in whose square this one is not read.
    void renderSunShadow(SunShadow& shadow, const SunShadow* finer, const std::vector<const RenderItem*>& casters, bool stillChanged);
    void updateHeadlightShadow(const std::vector<const RenderItem*>& casters, bool always);
    bool isCached(const RenderItem& item) const;

    Shader m_sceneShader;
    Shader m_shadowShader;
    SunShadow m_farShadow;
    SunShadow m_nearShadow;
    Framebuffer m_headlightShadow;
    glm::mat4 m_headlightShadowMatrix{0.0f}; // of the frame in which the map was drawn
    int m_headlightShadowAge = 0; // frames
    std::unordered_map<std::uint64_t, int> m_casterAges; // frames that a caster has stayed the same, by casterKey()
    std::unordered_set<std::uint64_t> m_cachedCasters;   // drawn into SunShadow::still
    bool m_windy = false;
    Texture m_rockNormal;
    Texture m_caveRelief;
    Texture m_headlightCookie;
    Texture m_noPicture; // for everything but stickers: some drivers want a texture for every sampler
    Headlight m_headlight;
    SceneStats m_stats;
};
