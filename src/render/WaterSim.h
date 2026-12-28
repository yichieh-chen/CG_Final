#pragma once

#include "gfx/Framebuffer.h"
#include "gfx/Shader.h"

#include <glm/glm.hpp>

#include <deque>
#include <vector>

// Wave equation on the GPU: two float textures (height, previous height) that
// take turns as source and target, covering +-kRippleHalfSize around a middle that may move.
class WaterSim {
public:
    static constexpr int kSize = 512;
    static constexpr float kWaveSpeed = 14.0f; // units per second
    static constexpr float kCrestHalfLength = 70.0f; // of a wavefront

    WaterSim();

    void calm(); // no waves at all
    void addDrop(const glm::vec2& xz, float radius, float strength);
    void addWavefront(const glm::vec2& point, const glm::vec2& direction, float width, float strength);

    void moveTo(const glm::vec2& center) { m_goal = center; } // from the next step on; whole texels only, see kStride
    static const float kStride;
    const glm::vec2& center() const { return m_center; } // of what surface() shows

    void step(float dt, float damping); // is only noted down: time that nobody looks at costs nothing
    void catchUp();       // carries out the steps
    // When nobody has looked for longer than half a minute: by then less than a thousandth is left of a wave.
    void forgetOldSteps();
    void updateSurface(float part); // heights and slopes for drawing, when this part of the next step has gone by

    const Texture& state() const { return m_states[m_current].color(); }
    const Texture& surface() const { return m_surface.color(); } // height, dh/dx, dh/dz; mipmapped

private:
    struct Impulse {
        bool wavefront;
        glm::vec2 point;
        glm::vec2 direction;
        float size;
        float strength;
    };
    struct Step {
        float dt;
        float damping;
        std::vector<Impulse> impulses;
        glm::vec2 center{0.0f};
    };
    void run(const Step& step);
    void clearStates();

    Framebuffer m_states[2];
    Framebuffer m_surface;
    int m_current = 0;
    glm::vec2 m_center{0.0f};
    glm::vec2 m_goal{0.0f};
    std::vector<Impulse> m_impulses; // of the next step
    std::deque<Step> m_steps;        // since the last picture
    bool m_flat = false;             // the states have just been cleared
    Shader m_stepShader;
    Shader m_impulseShader;
    Shader m_surfaceShader;
};
