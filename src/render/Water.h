#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"
#include "render/RenderTypes.h"

#include <memory>

struct WaterSettings {
    bool sineWaves = true;
    bool heightMap = true;
    bool waveEquation = true;
    bool sceneReflection = true; // off: sky cubemap only
    bool sceneRefraction = true;
    bool caustics = true;
    float sineAmplitude = 1.3f;
    float heightMapStrength = 0.8f;
    float rippleDamping = 0.996f;
    float refractiveIndex = 1.33f;
    glm::vec2 center{0.0f}; // of the detailed sea; see Water::moveTo()
    float storm = 0.0f; // 0..1, from the weather; it raises the waves

    // Performance tricks, with switches for comparison.
    bool tileCulling = true;
    bool halfReflection = true;
    bool throttleCaustics = true;

    float swell() const { return sineWaves ? sineAmplitude * (1.0f + 0.3f * storm) : 0.0f; } // where all sine waves meet
    float chop() const { return heightMap ? heightMapStrength * (1.0f + 0.15f * storm) : 0.0f; }
};

// Swell height, shared with the GPU so that floating objects match the surface.
// Without height map and ripples, which only exist on the GPU.
float sineWaveHeight(const WaterSettings& settings, const glm::vec2& xz, float time);

// A vortex in the surface; there is at most one.
struct Whirlpool {
    glm::vec2 center{0.0f};
    float radius = 17.0f;
    float strength = 0.0f; // 0 = none, 1 = fully open; in between it is smaller and less deep
    float turn = 0.0f;     // radians that it has turned so far
    float glow = 0.0f;     // light of its heart on the water around it, 0..1

    float rim() const { return radius * (0.45f + 0.55f * strength); }
    // What it adds to the surface, shared with the GPU like the swell.
    float height(const glm::vec2& xz) const;
};

class Water {
public:
    Water();
    ~Water();

    WaterSettings settings;
    Whirlpool whirlpool;

    // Required before the first draw(). The texture must outlive the water.
    void setSky(const Texture& cubemap);

    // Ripples: strength is a height impulse in world units, negative pushes down.
    void addDrop(const glm::vec2& xz, float radius, float strength);
    // Launches one straight crest that then runs along direction by itself, at
    // WaterSim::kWaveSpeed. Call it once per wave: every call adds another crest.
    // The last one is drawn as a wall of water, which breaks at the end of its reach.
    void addWavefront(const glm::vec2& point, const glm::vec2& direction, float width, float strength, float reach = 90.0f);
    // How much that wall lifts something afloat: its shape without the small peaks of the crest.
    float bigWaveHeight(const glm::vec2& xz) const;
    // The point of its crest next to a place, and how much of it stands: 0 when there is none, 1 between rising and breaking.
    struct Crest {
        glm::vec2 nearest{0.0f};
        float stands = 0.0f;
    };
    Crest bigWave(const glm::vec2& xz) const;

    // The fine grid, the swell and the ripples lie around this place: the origin, or where something goes on in
    // the lost park, which is larger. In coarse steps; ripples keep their places. Returns the new middle.
    glm::vec2 moveTo(const glm::vec2& xz);
    void calm(); // no ripples, no wall of water and no whirlpool

    void update(float dt);
    // Runs the ripple simulation on the GPU, all steps since the last picture. prepare() does it too;
    // this is for measuring it alone.
    void catchUp();
    // Of a time that was skipped, only the last half minute matters. Water that is not exact forgets
    // the rest by itself; a recording has to do it at the same steps every time.
    void forgetOldRipples();
    bool exact = false;
    // Before the main pass: ripple normals, caustics, reflection and refraction views.
    void prepare(const FrameContext& frame, const DrawSceneFn& drawScene);
    // During the main pass, after opaque objects, into the bound framebuffer.
    void draw(const FrameContext& frame);

    // Triangles that the water itself has drawn since prepare(), in one draw call per grid.
    long long triangles() const;
    int drawCalls() const;

    // Bound by the scene shader; covers focusArea() of the camera, u along x and v along z.
    // Red = light relative to a flat surface: 1 everywhere when caustics are off, up to about 8 where
    // rays meet. It is stored where the light enters the water, so a point below the surface first
    // follows the refracted sun ray up.
    const Texture& causticsTexture() const;
    // Ripple state: r = height, g = previous height.
    const Texture& rippleTexture() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
