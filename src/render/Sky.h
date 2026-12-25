#pragma once

#include "gfx/Shader.h"
#include "gfx/Texture.h"
#include "render/RenderTypes.h"

// Renders skyColor() from assets/shaders/sky.glsl into a cubemap, then draws it as a skybox.
class Sky {
public:
    Sky();
    void bake(const glm::vec3& sunDirection);
    void draw(const PassView& view) const; // call after opaque objects; depth test LEQUAL inside
    const Texture& cubemap() const { return m_cube; }

private:
    Texture m_cube;
    Shader m_bakeShader;
    Shader m_drawShader;
};
