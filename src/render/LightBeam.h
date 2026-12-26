#pragma once

#include "gfx/Shader.h"
#include "gfx/Texture.h"
#include "render/RenderTypes.h"

#include <vector>

// The turning light cones of the lighthouses, drawn in halftone dots. The light on what they
// sweep over is added by the scene and the water shader, see beam.glsl.
class LightBeam {
public:
    LightBeam();
    ~LightBeam();
    LightBeam(const LightBeam&) = delete;
    LightBeam& operator=(const LightBeam&) = delete;

    // Where the light of these lamps points at a time. No two of them keep step.
    static std::vector<Beam> turned(const std::vector<glm::vec3>& lamps, float time);
    // For a shader in use that includes beam.glsl.
    static void setUniforms(const Shader& shader, const FrameContext& frame);

    // Between PostProcess::beginParticles() and finish(), before the storm and the particles.
    void draw(const FrameContext& frame, const Texture& sceneDepth);

private:
    Shader m_coneShader;
    Shader m_lampShader;
    GLuint m_noVertices = 0; // a vertex array; the shaders make the corners themselves
};
