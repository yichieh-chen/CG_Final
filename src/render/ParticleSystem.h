#pragma once

#include "gfx/Shader.h"
#include "gfx/Texture.h"
#include "render/RenderTypes.h"

#include <functional>
#include <random>
#include <utility>
#include <vector>

// CPU-simulated billboards. Storage is allocated once; emitters drop particles when it is full.
class ParticleSystem {
public:
    static constexpr int kMaxParticles = 20000;

    ParticleSystem();
    ~ParticleSystem();
    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;

    // Called from update() for each drop of splash() that falls back to y = 0. May emit particles.
    std::function<void(const glm::vec3& position, float dropRadius)> onWaterHit;

    // A whirl in the air, which carries steam and spray around, inwards and down.
    struct Whirl {
        glm::vec3 center{0.0f};
        float reach = 0.0f; // 0 = there is none
        float speed = 0.0f; // units per second, near the middle
    };
    Whirl whirl;

    void steamPuff(const glm::vec3& position, const glm::vec3& velocity, float size);
    void splash(const glm::vec3& position, float size); // size is about the height of the column / 6
    void spray(const glm::vec3& position, const glm::vec3& velocity, int count); // drops from something wet
    void foam(const glm::vec3& position, float size); // a blob that stays on the water for a moment
    void trail(const glm::vec3& position, float size); // a red-hot blob; many of them make the tail of a comet
    void explosion(const glm::vec3& position, float size);
    void sparks(const glm::vec3& position, const glm::vec3& direction, int count);
    void streak(const glm::vec3& from, const glm::vec3& to, float seconds); // a thin pale line that flies there
    // Square chips from a body that breaks into pixels; call every step with a small count.
    void shatter(const glm::vec3& center, float radius, int count, const glm::vec3& color, float chipSize = 1.0f);

    void update(float dt);
    // Between PostProcess::beginParticles() and finish(). sceneDepth must not be attached to
    // the bound framebuffer; it does the depth test and softens contact with geometry.
    void draw(const FrameContext& frame, const Texture& sceneDepth);

    void clear() { m_count = 0; m_random.seed(); } // what follows is the same every time
    int count() const { return m_count; }

private:
    enum class Kind { Puff, Drop, Spark, Chip };
    struct Particle {
        glm::vec3 position{0.0f};
        glm::vec3 velocity{0.0f};
        glm::vec3 colorStart{1.0f};
        glm::vec3 colorEnd{1.0f};
        float age = 0.0f;           // negative = not born yet
        float life = 1.0f;
        float radius = 1.0f;
        float gravity = 0.0f;       // downward acceleration
        float drag = 0.0f;          // per second
        float glow = 0.0f;          // unshaded share at birth, fades with age
        float seed = 0.0f;
        Kind kind = Kind::Puff;
        bool reportsWaterHit = false;
    };
    struct GpuParticle { // matches the attributes of particle.vert
        glm::vec4 positionSize;
        glm::vec4 color;
        glm::vec4 stretchGlow;
        glm::vec3 shape;
    };

    Particle* spawn(Kind kind); // null when full
    float random(float lo, float hi);
    glm::vec3 randomInSphere();
    void carry(Particle& p, float dt) const; // by the whirl
    static GpuParticle toGpu(const Particle& p);

    Shader m_shader;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    std::vector<Particle> m_particles;
    std::vector<GpuParticle> m_gpu;
    std::vector<std::pair<float, int>> m_order; // distance, particle index
    int m_count = 0;
    std::minstd_rand m_random;
};
