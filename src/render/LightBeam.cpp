#include "render/LightBeam.h"

#include "render/PostProcess.h"

#include <glm/gtc/constants.hpp>

#include <array>
#include <cmath>

namespace {

constexpr float kStrength = 1.0f; // of cones, lamps and the light on things
constexpr float kTurnRate = glm::pi<float>() / 3.0f; // radians per second: every place is passed once in 3 s
constexpr float kSlope = -0.045f;
constexpr int kMaxLamps = 4;      // as in beam.glsl
constexpr int kConeSides = 12;    // as in beam.vert

} // namespace

LightBeam::LightBeam() : m_coneShader("beam.vert", "beam.frag"), m_lampShader("beam_lamp.vert", "beam_lamp.frag")
{
    glGenVertexArrays(1, &m_noVertices);
}

LightBeam::~LightBeam()
{
    glDeleteVertexArrays(1, &m_noVertices);
}

std::vector<Beam> LightBeam::turned(const std::vector<glm::vec3>& lamps, float time)
{
    std::vector<Beam> beams;
    for (size_t i = 0; i < lamps.size() && i < static_cast<size_t>(kMaxLamps); ++i) {
        // Every second one turns the other way and more slowly, so that no two keep step.
        const float rate = i % 2 == 0 ? kTurnRate : -0.77f * kTurnRate;
        const float angle = 2.05f + 2.4f * static_cast<float>(i) + rate * time;
        beams.push_back({lamps[i], glm::normalize(glm::vec3(std::cos(angle), kSlope, std::sin(angle)))});
    }
    return beams;
}

void LightBeam::setUniforms(const Shader& shader, const FrameContext& frame)
{
    static constexpr std::array<const char*, kMaxLamps> kLampNames{{"uLamps[0]", "uLamps[1]", "uLamps[2]", "uLamps[3]"}};
    static constexpr std::array<const char*, kMaxLamps> kAxisNames{{"uBeamAxes[0]", "uBeamAxes[1]", "uBeamAxes[2]", "uBeamAxes[3]"}};
    const float power = kStrength * glm::smoothstep(0.35f, 0.9f, frame.dusk);
    shader.set("uLampPower", power);
    shader.set("uLampCount", power > 0.0f ? static_cast<int>(frame.beams.size()) : 0);
    for (size_t i = 0; i < frame.beams.size(); ++i) {
        shader.set(kLampNames[i], frame.beams[i].lamp);
        shader.set(kAxisNames[i], frame.beams[i].axis);
    }
}

void LightBeam::draw(const FrameContext& frame, const Texture& sceneDepth)
{
    if (frame.beams.empty() || frame.dusk == 0.0f)
        return;
    const PassView& view = frame.camera;
    const auto begin = [&](const Shader& shader) {
        shader.use();
        setUniforms(shader, frame);
        shader.set("uEye", view.eye);
        shader.set("uDepthToView", depthToViewConstants(view.projection));
        shader.set("uStyle", static_cast<int>(frame.style));
        shader.set("uPixelScale", frame.pixelScale());
        shader.set("uSceneDepth", 0);
    };
    sceneDepth.bind(0);
    glBindVertexArray(m_noVertices);
    glDisable(GL_DEPTH_TEST); // the shaders compare with sceneDepth
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const int lamps = static_cast<int>(frame.beams.size());

    begin(m_coneShader);
    m_coneShader.set("uViewProjection", view.projection * view.view);
    m_coneShader.set("uForward", -glm::vec3(view.view[0][2], view.view[1][2], view.view[2][2]));
    m_coneShader.set("uOrtho", view.projection[3][3] == 1.0f ? 1 : 0);
    m_coneShader.set("uAim", frame.aim);
    m_coneShader.set("uGiveWay", frame.fromGun ? 1 : 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT); // the far side of each cone is there even when the eye is inside
    glDrawArraysInstanced(GL_TRIANGLES, 0, 12 * kConeSides, 2 * lamps);
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);

    begin(m_lampShader);
    m_lampShader.set("uView", view.view);
    m_lampShader.set("uProjection", view.projection);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, lamps);
    glDisable(GL_BLEND);
}
