#pragma once

#include "gfx/Shader.h"
#include "gfx/Texture.h"
#include "render/RenderTypes.h"

// The sky is skyColor() in assets/shaders/sky.glsl. draw() evaluates it per pixel for sharp edges.
// The water looks up reflected and refracted rays in a cube map, which update() keeps close to it.
class Sky {
public:
    Sky();
    ~Sky();
    Sky(const Sky&) = delete;
    Sky& operator=(const Sky&) = delete;

    void update(const FrameContext& frame); // once per frame, before anything is drawn
    void draw(const PassView& view, const FrameContext& frame) const; // call after opaque objects; depth test LEQUAL inside
    const Texture& cubemap() const { return m_cube; }

private:
    // All that a picture of the sky depends on.
    struct Moment {
        glm::vec3 sunDirection{0.0f};
        float dusk = 0.0f;
        float storm = 0.0f;
        bool cloudsMove = false;
        float cloudTime = 0.0f;
        ArtStyle style = ArtStyle::Comic;
    };
    static Moment momentOf(const FrameContext& frame);
    static bool same(const Moment& a, const Moment& b);
    static bool jumped(const Moment& a, const Moment& b); // no smooth change from one to the other
    static void setUniforms(const Shader& shader, const Moment& moment, float flash, float pixelScale);
    void resize(int size);         // of a side; both cube maps are empty then
    void drawSide(int side) const; // of the next cube map
    void showNext();

    Texture m_cube;
    Texture m_nextCube; // drawn one side per frame and then shown in place of the other
    Moment m_shown;     // in m_cube
    Moment m_next;
    int m_side = 0;     // of m_nextCube, still to be drawn
    int m_size = 0;     // of a side in texels
    GLuint m_framebuffers[2] = {};
    Shader m_bakeShader;
    Shader m_drawShader;
};
