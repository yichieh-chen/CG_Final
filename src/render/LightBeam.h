#pragma once

#include "gfx/Texture.h"
#include "render/RenderTypes.h"

#include <vector>

// The turning light cones of the lighthouses, drawn in halftone dots.
class LightBeam {
public:
    // Between PostProcess::beginParticles() and finish(), before the storm and the particles.
    void draw(const FrameContext& frame, const std::vector<glm::vec3>& lamps, const Texture& sceneDepth);
};
