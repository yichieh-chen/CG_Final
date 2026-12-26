#pragma once

#include "gfx/Shader.h"
#include "gfx/Texture.h"
#include "render/RenderTypes.h"

// The sky is skyColor() in assets/shaders/sky.glsl. bake() renders it into a cubemap, in which the
// water looks up reflected and refracted rays; draw() evaluates it per pixel for sharp edges.
class Sky {
public:
    Sky();
    void bake(const glm::vec3& sunDirection);
    void update(const FrameContext& frame); // once per frame, before anything is drawn
    void draw(const PassView& view, const FrameContext& frame) const; // call after opaque objects; depth test LEQUAL inside
    const Texture& cubemap() const { return m_cube; }

private:
    Texture m_cube;
    glm::vec3 m_sunDirection{0.0f, 1.0f, 0.0f};
    Shader m_bakeShader;
    Shader m_drawShader;
};
