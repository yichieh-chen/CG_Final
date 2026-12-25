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
    float sineAmplitude = 0.8f;
    float heightMapStrength = 0.5f;
    float rippleDamping = 0.996f;
    float refractiveIndex = 1.33f;
};

// Swell height, shared with the GPU so that floating objects match the surface.
float sineWaveHeight(const WaterSettings& settings, const glm::vec2& xz, float time);

class Water {
public:
    Water();
    ~Water();

    WaterSettings settings;

    // Ripples: strength is a height impulse in world units, negative pushes down.
    void addDrop(const glm::vec2& xz, float radius, float strength);
    // A straight wavefront moving through the ripple field, for the boss wave.
    void addWavefront(const glm::vec2& point, const glm::vec2& direction, float width, float strength);

    void update(float dt); // fixed step; runs the ripple simulation on the GPU
    // Before the main pass: ripple normals, caustics, reflection and refraction views.
    void prepare(const FrameContext& frame, const DrawSceneFn& drawScene);
    // During the main pass, after opaque objects, into the bound framebuffer.
    void draw(const FrameContext& frame);

    // Bound by the scene shader; area is kRippleHalfSize around the origin.
    const Texture& causticsTexture() const;
    // Ripple state: r = height, g = previous height.
    const Texture& rippleTexture() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
