#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"
#include "gfx/Texture.h"
#include "render/RenderTypes.h"

#include <cstdint>
#include <optional>

// Rain and lightning over the finished scene. How strong they are comes from the weather in the frame.
class Storm {
public:
    Storm();
    ~Storm();
    Storm(const Storm&) = delete;
    Storm& operator=(const Storm&) = delete;

    void update(const FrameContext& frame); // once in every step
    // Remembers which places the hills cover, so that no rain falls in tunnels. Draws only when they have changed.
    void updateShelter(const RenderList& items);
    // Between PostProcess::beginParticles() and finish(), before the particles. sceneDepth must not
    // be attached to the bound framebuffer.
    void draw(const FrameContext& frame, const Texture& sceneDepth);

    glm::vec4 bolt() const { return {m_ground, m_height}; } // FrameContext::bolt
    // Where the thunder of the last strike comes from, in the step in which it arrives at the camera.
    const std::optional<glm::vec3>& thunder() const { return m_thunder; }

private:
    void aimBolt(const FrameContext& frame);
    void drawBolt(const FrameContext& frame, const glm::mat4& viewProjection) const;
    void drawRain(const FrameContext& frame, const glm::mat4& viewProjection) const;

    Shader m_boltShader;
    Shader m_rainShader;
    Shader m_shelterShader;
    Framebuffer m_shelter; // depth along the falling rain
    std::uint64_t m_shelterKey = 0;
    GLuint m_vao = 0; // without attributes: the shaders make every corner from its number
    int m_strike = 0; // number of the one that the bolt was made for
    glm::vec3 m_ground{0.0f}; // where it hits the sea
    glm::vec3 m_across{1.0f, 0.0f, 0.0f}; // its zigzag runs in this direction
    float m_height = 0.0f;
    bool m_silent = false; // its thunder is still on the way
    std::optional<glm::vec3> m_thunder;
};
