#include "render/WaterSim.h"

#include "gfx/Mesh.h"
#include "render/GlStateScope.h"
#include "render/RenderTypes.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace {

constexpr float kTexelSize = 2.0f * kRippleHalfSize / static_cast<float>(WaterSim::kSize);
// Narrower shapes would fall between the texels.
constexpr float kMinImpulseSize = 1.5f * kTexelSize;
// The scheme diverges when (c dt / dx)^2 exceeds 0.75; it is 0.09 at 60 Hz.
constexpr float kMaxCourant2 = 0.5f;

} // namespace

const float WaterSim::kStride = 32.0f * kTexelSize;

WaterSim::WaterSim()
    : m_surface(kSize, kSize, {GL_RGBA16F}, 0), m_stepShader("fullscreen.vert", "ripple_step.frag"),
      m_impulseShader("ripple_impulse.vert", "ripple_impulse.frag"),
      m_surfaceShader("fullscreen.vert", "ripple_gradient.frag")
{
    const GlStateScope restore;
    for (Framebuffer& state : m_states)
        state = Framebuffer(kSize, kSize, {GL_RG32F}, 0);
    calm();
    m_surface.color().bind(0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
}

void WaterSim::calm()
{
    clearStates();
    m_impulses.clear();
    m_steps.clear();
}

void WaterSim::clearStates()
{
    if (std::exchange(m_flat, true))
        return;
    const GlStateScope restore;
    const float flat[4] = {};
    for (const Framebuffer& state : m_states) {
        state.bind();
        glClearBufferfv(GL_COLOR, 0, flat);
    }
}

void WaterSim::addDrop(const glm::vec2& xz, float radius, float strength)
{
    m_impulses.push_back({false, xz, glm::vec2(1.0f, 0.0f), std::max(radius, kMinImpulseSize), strength});
}

void WaterSim::addWavefront(const glm::vec2& point, const glm::vec2& direction, float width, float strength)
{
    if (glm::dot(direction, direction) < 1e-12f)
        return;
    m_impulses.push_back({true, point, glm::normalize(direction), std::max(width, kMinImpulseSize), strength});
}

void WaterSim::step(float dt, float damping)
{
    if (dt <= 0.0f)
        return;
    m_steps.push_back({dt, damping, std::move(m_impulses), m_goal});
    m_impulses.clear();
}

void WaterSim::forgetOldSteps()
{
    constexpr std::ptrdiff_t kKept = 1800;
    const std::ptrdiff_t old = static_cast<std::ptrdiff_t>(m_steps.size()) - kKept;
    if (old <= 0)
        return;
    clearStates();
    m_steps.erase(m_steps.begin(), m_steps.begin() + old);
}

void WaterSim::catchUp()
{
    for (const Step& step : m_steps)
        run(step);
    m_steps.clear();
}

void WaterSim::run(const Step& step)
{
    m_flat = false;
    const GlStateScope restore;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    const float courant = kWaveSpeed * step.dt / kTexelSize;
    m_states[1 - m_current].bind();
    m_stepShader.use();
    m_stepShader.set("uState", 0);
    m_stepShader.set("uShift", glm::ivec2(glm::round((step.center - m_center) / kTexelSize)));
    m_center = step.center;
    m_stepShader.set("uCourant2", std::min(courant * courant, kMaxCourant2));
    m_stepShader.set("uDamping", std::clamp(step.damping, 0.0f, 1.0f));
    m_states[m_current].color().bind(0);
    drawFullscreenTriangle();
    m_current = 1 - m_current;

    if (step.impulses.empty())
        return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    m_impulseShader.use();
    m_impulseShader.set("uHalfSize", kRippleHalfSize);
    m_impulseShader.set("uTravel", kWaveSpeed * step.dt);
    for (const Impulse& impulse : step.impulses) {
        m_impulseShader.set("uShape", impulse.wavefront ? 1 : 0);
        m_impulseShader.set("uCenter", impulse.wavefront ? glm::vec2(0.0f) : impulse.point - m_center);
        m_impulseShader.set("uExtent", impulse.wavefront ? kRippleHalfSize : 3.5f * impulse.size);
        m_impulseShader.set("uPoint", impulse.point - m_center);
        m_impulseShader.set("uDirection", impulse.direction);
        m_impulseShader.set("uSize", impulse.size);
        m_impulseShader.set("uLength", kCrestHalfLength);
        m_impulseShader.set("uStrength", impulse.strength);
        drawFullscreenTriangle();
    }
}

void WaterSim::updateSurface(float part)
{
    catchUp();
    const GlStateScope restore;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    m_surface.bind();
    m_surfaceShader.use();
    m_surfaceShader.set("uState", 0);
    m_surfaceShader.set("uTexelSize", kTexelSize);
    m_surfaceShader.set("uPart", part);
    state().bind(0);
    drawFullscreenTriangle();
    m_surface.color().bind(0);
    glGenerateMipmap(GL_TEXTURE_2D);
}
