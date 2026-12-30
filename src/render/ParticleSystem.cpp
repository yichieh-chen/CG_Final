#include "render/ParticleSystem.h"

#include "render/PostProcess.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

constexpr float kGravity = 22.0f; // stronger than real: a small world reads better with quick drops

const glm::vec3 kSteam(1.0f, 0.80f, 0.68f);
const glm::vec3 kWaterDrop(1.0f, 0.62f, 0.42f);
const glm::vec3 kFoam(1.0f, 0.86f, 0.70f);
const glm::vec3 kFire(3.2f, 1.35f, 0.25f);
const glm::vec3 kDanger(3.0f, 0.42f, 0.22f);
const glm::vec3 kSmoke(0.16f, 0.07f, 0.17f);
const glm::vec3 kSpark(4.0f, 2.2f, 0.7f);

} // namespace

ParticleSystem::ParticleSystem()
    : m_shader("particle.vert", "particle.frag"), m_particles(kMaxParticles), m_gpu(kMaxParticles), m_order(kMaxParticles)
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_gpu.size() * sizeof(GpuParticle)), nullptr, GL_STREAM_DRAW);
    const auto attribute = [](GLuint index, GLint size, size_t offset) {
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(GpuParticle), reinterpret_cast<const void*>(offset));
        glVertexAttribDivisor(index, 1);
    };
    attribute(0, 4, offsetof(GpuParticle, positionSize));
    attribute(1, 4, offsetof(GpuParticle, color));
    attribute(2, 4, offsetof(GpuParticle, stretchGlow));
    attribute(3, 3, offsetof(GpuParticle, shape));
    glBindVertexArray(0);
}

ParticleSystem::~ParticleSystem()
{
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(1, &m_vbo);
}

float ParticleSystem::random(float lo, float hi)
{
    const float unit = static_cast<float>(m_random() - std::minstd_rand::min()) / static_cast<float>(std::minstd_rand::max() - std::minstd_rand::min());
    return lo + (hi - lo) * unit;
}

glm::vec3 ParticleSystem::randomInSphere()
{
    glm::vec3 p;
    do {
        p.x = random(-1.0f, 1.0f);
        p.y = random(-1.0f, 1.0f);
        p.z = random(-1.0f, 1.0f);
    } while (glm::dot(p, p) > 1.0f);
    return p;
}

ParticleSystem::Particle* ParticleSystem::spawn(Kind kind)
{
    if (m_count == kMaxParticles)
        return nullptr;
    Particle& p = m_particles[static_cast<size_t>(m_count++)];
    p = Particle();
    p.kind = kind;
    p.seed = random(0.0f, 1.0f);
    return &p;
}

void ParticleSystem::steamPuff(const glm::vec3& position, const glm::vec3& velocity, float size)
{
    for (int i = 0; i < 3; ++i) {
        Particle* p = spawn(Kind::Puff);
        if (!p)
            return;
        p->position = position + 0.4f * size * randomInSphere();
        p->velocity = velocity + 0.8f * size * randomInSphere();
        p->colorStart = kSteam;
        p->colorEnd = kSteam * 0.92f;
        p->life = random(1.2f, 2.2f);
        p->radius = size * random(0.7f, 1.2f);
        p->gravity = -1.5f;
        p->drag = 1.2f;
    }
}

void ParticleSystem::splash(const glm::vec3& position, float size)
{
    const glm::vec3 surface(position.x, std::max(position.y, 0.05f), position.z);
    // A big splash is made of more drops, which grow less than the column does: otherwise they look like balls.
    const float dropSize = std::sqrt(size);
    const int drops = static_cast<int>(64.0f * dropSize);
    for (int i = 0; i < drops; ++i) {
        Particle* p = spawn(Kind::Drop);
        if (!p)
            return;
        // A tall thin jet inside a wide low crown.
        const bool jet = i % 3 == 0;
        const float angle = random(0.0f, 6.2832f);
        const float outward = (jet ? random(0.2f, 1.6f) : random(2.5f, 5.0f)) * std::sqrt(size);
        const float upward = (jet ? random(10.0f, 16.0f) : random(5.0f, 9.0f)) * std::sqrt(size);
        const glm::vec3 around(std::cos(angle), 0.0f, std::sin(angle));
        p->position = surface + around * random(0.1f, 0.6f) * size;
        p->velocity = around * outward + glm::vec3(0.0f, upward, 0.0f);
        p->colorStart = p->colorEnd = i % 2 ? kWaterDrop : kFoam;
        p->life = 6.0f; // until it lands
        const float share = random(0.0f, 1.0f);
        p->radius = dropSize * glm::mix(0.09f, 0.30f, share * share); // most of them are small
        p->gravity = kGravity;
        p->reportsWaterHit = i < 70; // each ring on the water costs a pass of the simulation
    }
    for (int i = 0; i < 14; ++i) {
        Particle* p = spawn(Kind::Puff);
        if (!p)
            return;
        const float angle = random(0.0f, 6.2832f);
        const glm::vec3 around(std::cos(angle), 0.0f, std::sin(angle));
        p->position = surface + around * 0.5f * size;
        p->velocity = around * random(1.5f, 3.5f) * size + glm::vec3(0.0f, random(1.0f, 3.0f) * size, 0.0f);
        p->colorStart = p->colorEnd = kFoam;
        p->life = random(0.5f, 0.9f);
        p->radius = size * random(0.5f, 0.9f);
        p->drag = 3.0f;
        p->gravity = 3.0f;
    }
}

void ParticleSystem::spray(const glm::vec3& position, const glm::vec3& velocity, int count)
{
    for (int i = 0; i < count; ++i) {
        Particle* p = spawn(Kind::Drop);
        if (!p)
            return;
        p->position = position + 0.8f * randomInSphere();
        p->velocity = velocity + 1.5f * randomInSphere();
        p->colorStart = p->colorEnd = i % 2 ? kWaterDrop : kFoam;
        p->life = 6.0f; // until it lands
        p->radius = random(0.16f, 0.36f);
        p->gravity = kGravity;
        p->reportsWaterHit = true;
    }
}

void ParticleSystem::foam(const glm::vec3& position, float size)
{
    Particle* p = spawn(Kind::Puff);
    if (!p)
        return;
    p->position = position + size * glm::vec3(random(-1.0f, 1.0f), 0.0f, random(-1.0f, 1.0f));
    p->colorStart = p->colorEnd = kFoam;
    p->life = random(0.4f, 1.1f);
    p->radius = size * random(0.4f, 1.2f);
}

void ParticleSystem::trail(const glm::vec3& position, float size)
{
    Particle* p = spawn(Kind::Puff);
    if (!p)
        return;
    p->position = position + 0.2f * size * randomInSphere();
    p->colorStart = kDanger;
    p->colorEnd = 0.45f * kDanger;
    p->glow = 1.0f;
    p->life = 0.8f;
    p->radius = size * random(0.8f, 1.2f);
}

void ParticleSystem::explosion(const glm::vec3& position, float size)
{
    for (int i = 0; i < 46; ++i) {
        Particle* p = spawn(Kind::Puff);
        if (!p)
            return;
        const bool core = i < 18;
        const glm::vec3 direction = randomInSphere();
        p->position = position + 0.4f * size * direction;
        p->velocity = size * (core ? 2.5f : 4.5f) * direction + glm::vec3(0.0f, 0.6f * size, 0.0f);
        p->colorStart = kFire * random(0.8f, 1.2f);
        p->colorEnd = kSmoke * random(0.8f, 1.6f);
        p->glow = 1.0f;
        p->age = core ? 0.0f : -random(0.0f, 0.08f);
        p->life = random(0.7f, 1.4f);
        p->radius = size * (core ? random(0.7f, 1.1f) : random(0.35f, 0.7f));
        p->drag = 2.8f;
        p->gravity = -2.5f;
    }
    for (int i = 0; i < 30; ++i) {
        Particle* p = spawn(Kind::Spark);
        if (!p)
            return;
        p->position = position;
        p->velocity = size * random(5.0f, 9.0f) * glm::normalize(randomInSphere() + glm::vec3(0.0f, 0.3f, 0.0f));
        p->colorStart = p->colorEnd = kSpark;
        p->life = random(0.4f, 0.9f);
        p->radius = 0.05f * size;
        p->gravity = kGravity;
        p->drag = 0.8f;
    }
}

void ParticleSystem::sparks(const glm::vec3& position, const glm::vec3& direction, int count)
{
    for (int i = 0; i < count; ++i) {
        Particle* p = spawn(Kind::Spark);
        if (!p)
            return;
        p->position = position;
        p->velocity = random(9.0f, 20.0f) * (direction + 0.45f * randomInSphere());
        p->colorStart = p->colorEnd = kSpark;
        p->life = random(0.25f, 0.6f);
        p->radius = random(0.05f, 0.10f);
        p->gravity = kGravity;
        p->drag = 1.0f;
    }
}

void ParticleSystem::streak(const glm::vec3& from, const glm::vec3& to, float seconds)
{
    Particle* p = spawn(Kind::Spark);
    if (!p)
        return;
    p->position = from;
    p->velocity = (to - from) / seconds;
    p->colorStart = p->colorEnd = 0.8f * kFoam;
    p->life = seconds;
    p->radius = 0.12f;
}

void ParticleSystem::shatter(const glm::vec3& center, float radius, int count, const glm::vec3& color, float chipSize)
{
    for (int i = 0; i < count; ++i) {
        Particle* p = spawn(Kind::Chip);
        if (!p)
            return;
        const glm::vec3 offset = randomInSphere();
        p->position = center + radius * offset;
        p->velocity = radius * random(0.6f, 1.6f) * offset + glm::vec3(0.0f, random(4.0f, 12.0f), 0.0f);
        p->colorStart = color * random(0.8f, 1.5f);
        p->colorEnd = p->colorStart;
        p->glow = 1.0f;
        p->life = random(0.7f, 1.5f);
        p->radius = chipSize * random(0.35f, 0.6f);
        p->gravity = 0.7f * kGravity;
        p->drag = 0.5f;
        p->reportsWaterHit = i % 4 == 0;
    }
}

// Clockwise as seen from above, like the whirlpool in the water.
void ParticleSystem::carry(Particle& p, float dt) const
{
    const glm::vec3 way = whirl.center - p.position;
    const float distance = std::max(std::sqrt(way.x * way.x + way.z * way.z), 0.5f);
    const float near = 1.0f - distance / whirl.reach;
    if (near <= 0.0f)
        return;
    const glm::vec3 inwards = glm::vec3(way.x, 0.0f, way.z) / distance;
    const glm::vec3 around(-inwards.z, 0.0f, inwards.x);
    const glm::vec3 wanted = whirl.speed * ((0.4f + near) * around + 0.7f * inwards) + glm::vec3(0.0f, 1.2f * near * way.y, 0.0f);
    p.velocity += (wanted - p.velocity) * (1.0f - std::exp(-5.0f * near * dt));
}

void ParticleSystem::update(float dt)
{
    int i = 0;
    while (i < m_count) {
        Particle& p = m_particles[static_cast<size_t>(i)];
        p.age += dt;
        if (p.age < 0.0f) {
            ++i;
            continue;
        }
        const glm::vec3 previous = p.position;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::exp(-p.drag * dt);
        if (whirl.reach > 0.0f && (p.kind == Kind::Puff || p.kind == Kind::Drop))
            carry(p, dt);
        p.position += p.velocity * dt;

        const bool landed = p.kind != Kind::Puff && p.velocity.y < 0.0f && previous.y >= kWaterLevel && p.position.y < kWaterLevel;
        if (!landed && p.age < p.life) {
            ++i;
            continue;
        }
        const Particle dead = p;
        p = m_particles[static_cast<size_t>(--m_count)]; // before the callback, which may add particles
        if (landed && dead.reportsWaterHit && onWaterHit) {
            const float t = (previous.y - kWaterLevel) / (previous.y - dead.position.y);
            glm::vec3 hit = glm::mix(previous, dead.position, t);
            hit.y = kWaterLevel;
            onWaterHit(hit, dead.radius);
        }
    }
}

ParticleSystem::GpuParticle ParticleSystem::toGpu(const Particle& p)
{
    const float t = p.age / p.life;
    float radius = p.radius;
    glm::vec3 stretch(0.0f);
    float wobble = 0.0f;
    if (p.kind == Kind::Puff) {
        // Pop open, then shrink away.
        const float grow = std::min(t / 0.18f, 1.0f);
        const float shrink = std::max((t - 0.3f) / 0.7f, 0.0f);
        radius *= (0.35f + 0.65f * grow * (2.0f - grow)) * (1.0f - shrink * shrink);
        wobble = 0.16f;
    } else if (p.kind == Kind::Chip) {
        radius *= std::ceil((1.0f - t) * 4.0f) / 4.0f; // shrinks in steps
        wobble = -1.0f;                                // tells the shader to draw a square
    } else if (p.kind == Kind::Drop) {
        radius *= std::min((1.0f - t) * 4.0f, 1.0f);
        stretch = 0.04f * p.velocity;
    } else {
        radius *= 1.0f - t * t;
        stretch = 0.06f * p.velocity;
    }
    const float cooling = glm::smoothstep(0.08f, 0.45f, t);
    const bool additive = p.kind == Kind::Spark;
    return {glm::vec4(p.position, radius), glm::vec4(glm::mix(p.colorStart, p.colorEnd, cooling), 1.0f),
            glm::vec4(stretch, additive ? 1.0f : p.glow * (1.0f - cooling)), glm::vec3(p.seed, wobble, additive ? 1.0f : 0.0f)};
}

void ParticleSystem::draw(const FrameContext& frame, const Texture& sceneDepth)
{
    // Sparks only add light, so they can be drawn last in any order. The rest goes back to front.
    const PassView& view = frame.camera;
    const glm::vec3 back(view.view[0][2], view.view[1][2], view.view[2][2]);
    int sorted = 0;
    int total = m_count;
    for (int i = 0; i < m_count; ++i) {
        const Particle& p = m_particles[static_cast<size_t>(i)];
        if (p.age < 0.0f)
            --total;
        else if (p.kind != Kind::Spark)
            m_order[static_cast<size_t>(sorted++)] = {glm::dot(p.position, back), i};
    }
    if (total == 0)
        return;
    std::sort(m_order.begin(), m_order.begin() + sorted);
    int used = 0;
    for (; used < sorted; ++used)
        m_gpu[static_cast<size_t>(used)] = toGpu(m_particles[static_cast<size_t>(m_order[static_cast<size_t>(used)].second)]);
    for (int i = 0; i < m_count; ++i) {
        const Particle& p = m_particles[static_cast<size_t>(i)];
        if (p.kind == Kind::Spark && p.age >= 0.0f)
            m_gpu[static_cast<size_t>(used++)] = toGpu(p);
    }

    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_gpu.size() * sizeof(GpuParticle)), nullptr, GL_STREAM_DRAW); // orphan the old data
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(static_cast<size_t>(used) * sizeof(GpuParticle)), m_gpu.data());

    glDisable(GL_DEPTH_TEST); // the shader compares with sceneDepth
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const Shader& s = m_shader;
    s.use();
    s.set("uView", view.view);
    s.set("uProjection", view.projection);
    s.set("uEye", view.eye);
    s.set("uViewBack", back);
    s.set("uOrtho", view.projection[3][3] == 1.0f ? 1 : 0);
    s.set("uDepthToView", depthToViewConstants(view.projection));
    s.set("uSunDirection", frame.sunDirection);
    s.set("uMood", frame.mood());
    s.set("uStyle", static_cast<int>(frame.style));
    s.set("uComic", frame.comic);
    s.set("uPixelScale", frame.pixelScale());
    s.set("uAim", frame.aim);
    s.set("uSceneDepth", 0);
    sceneDepth.bind(0);
    glBindVertexArray(m_vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, used);
    glDisable(GL_BLEND);
}
