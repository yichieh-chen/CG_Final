#pragma once

#include "gfx/Texture.h"
#include "render/RenderTypes.h"

// Rain and lightning over the finished scene. How strong they are comes from the weather in the frame.
class Storm {
public:
    void update(const FrameContext& frame, float dt); // fixed step
    // Between PostProcess::beginParticles() and finish(), before the particles. sceneDepth must not
    // be attached to the bound framebuffer.
    void draw(const FrameContext& frame, const Texture& sceneDepth);
};
