#include "render/Storm.h"

#include "core/Rng.h"
#include "render/GlStateScope.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

// Values match the constants in assets/shaders/bolt.vert and rain.vert.
constexpr int kBoltPieces = 1 + 2 * (13 + 4 * 4); // the glow, then all edges and all cores
constexpr int kDrops = 1500;
const glm::vec3 kRainBox(84.0f, 46.0f, 84.0f);

constexpr float kNearestStrike = 110.0f; // world units from the camera
constexpr float kFarthestStrike = 620.0f;
constexpr float kSpeedOfSound = 340.0f; // units per second
const glm::vec3 kRainVelocity(12.0f, -58.0f, 5.0f); // the wind slants it

constexpr int kShelterSize = 512;
constexpr float kShelterReach = 250.0f; // half the side of the square around the islands
constexpr float kShelterHeight = 90.0f; // above every hill

bool isOrtho(const PassView& view) { return view.projection[3][3] == 1.0f; }

// Looks at the islands along the falling rain.
glm::mat4 shelterMatrix()
{
    const glm::vec3 up = -glm::normalize(kRainVelocity);
    return glm::ortho(-kShelterReach, kShelterReach, -kShelterReach, kShelterReach, 0.0f, 3.0f * kShelterHeight)
         * glm::lookAt(2.0f * kShelterHeight * up, glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f));
}

} // namespace

Storm::Storm()
    : m_boltShader("bolt.vert", "bolt.frag"), m_rainShader("rain.vert", "rain.frag"), m_shelterShader("shadow.vert", "shadow.frag"),
      m_shelter(kShelterSize, kShelterSize, {}, GL_DEPTH_COMPONENT24)
{
    glGenVertexArrays(1, &m_vao);
}

Storm::~Storm()
{
    glDeleteVertexArrays(1, &m_vao);
}

void Storm::update(const FrameContext& frame, float dt)
{
    if (frame.strikes != m_strike) {
        m_strike = frame.strikes;
        aimBolt(frame);
    }
    const float arrival = glm::distance(m_ground, frame.camera.eye) / kSpeedOfSound;
    m_thunder.reset();
    if (frame.strikeAge >= arrival && frame.strikeAge - dt < arrival)
        m_thunder = m_ground;
}

// Somewhere in the view, on the sea in front of the horizon.
void Storm::aimBolt(const FrameContext& frame)
{
    Rng rng(static_cast<std::uint32_t>(m_strike));
    const glm::vec2 place(rng.range(-0.75f, 0.75f), rng.range(-0.1f, 0.3f)); // normalised device coordinates
    const glm::vec3& eye = frame.camera.eye;
    const glm::vec4 far = glm::inverse(frame.camera.projection * frame.camera.view) * glm::vec4(place, 1.0f, 1.0f);
    const glm::vec3 ray = glm::vec3(far) / far.w - eye;
    const float level = std::max(glm::length(glm::vec2(ray.x, ray.z)), 1e-3f);
    const float distance = ray.y < 0.0f && eye.y > 0.0f ? glm::clamp(level * eye.y / -ray.y, kNearestStrike, kFarthestStrike) : kFarthestStrike;
    const glm::vec3 ahead(ray.x / level, 0.0f, ray.z / level);
    m_ground = glm::vec3(eye.x, kWaterLevel, eye.z) + distance * ahead;
    m_across = glm::vec3(-ahead.z, 0.0f, ahead.x);
    m_height = std::max(1.5f * kNearestStrike, 0.75f * distance); // up to the clouds, above the edge of the picture
}

void Storm::updateShelter(const RenderList& items)
{
    const auto covers = [](const RenderItem& item) {
        return item.mesh && !item.mesh->empty() && !item.instanced && item.castShadow
            && (item.material == Material::Terrain || item.material == Material::Cave);
    };
    std::uint64_t key = 1;
    for (const RenderItem& item : items) {
        if (covers(item))
            key = key * 31 + item.mesh->revision();
    }
    if (key == m_shelterKey)
        return;
    m_shelterKey = key;

    const GlStateScope restore;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    m_shelter.bind();
    glClear(GL_DEPTH_BUFFER_BIT);
    m_shelterShader.use();
    m_shelterShader.set("uLightMatrix", shelterMatrix());
    m_shelterShader.set("uDissolve", 0.0f);
    for (const RenderItem& item : items) {
        if (covers(item))
            item.mesh->draw(item.model, item.tint);
    }
}

void Storm::draw(const FrameContext& frame, const Texture& sceneDepth)
{
    if (frame.storm <= 0.0f || isOrtho(frame.camera))
        return;
    glDisable(GL_DEPTH_TEST); // the shaders compare with sceneDepth
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(m_vao);
    sceneDepth.bind(0);
    const glm::mat4 viewProjection = frame.camera.projection * frame.camera.view;
    drawBolt(frame, viewProjection);
    if (frame.rain)
        drawRain(frame, viewProjection);
    glDisable(GL_BLEND);
}

void Storm::drawBolt(const FrameContext& frame, const glm::mat4& viewProjection) const
{
    // Without lightning the clouds only glow for a while, too slowly for a flash.
    const float calm = glm::smoothstep(0.0f, 0.9f, frame.strikeAge) * (1.0f - glm::smoothstep(0.9f, 2.6f, frame.strikeAge));
    const float strength = frame.lightning ? frame.flash : 0.45f * calm;
    if (m_strike == 0 || strength <= 0.0f)
        return;
    const Shader& s = m_boltShader;
    s.use();
    s.set("uViewProjection", viewProjection);
    s.set("uViewport", glm::vec2(static_cast<float>(frame.width), static_cast<float>(frame.height)));
    s.set("uGround", m_ground);
    s.set("uAcross", m_across);
    s.set("uHeight", m_height);
    s.set("uDistance", glm::distance(m_ground, frame.camera.eye));
    s.set("uSeed", static_cast<float>(m_strike % 97));
    s.set("uStrength", strength);
    s.set("uGrown", glm::clamp(frame.strikeAge / 0.05f, 0.0f, 1.0f));
    s.set("uSceneDepth", 0);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, frame.lightning ? kBoltPieces : 1);
}

void Storm::drawRain(const FrameContext& frame, const glm::mat4& viewProjection) const
{
    const float amount = glm::smoothstep(0.35f, 1.0f, frame.storm);
    const Shader& s = m_rainShader;
    s.use();
    s.set("uViewProjection", viewProjection);
    s.set("uViewport", glm::vec2(static_cast<float>(frame.width), static_cast<float>(frame.height)));
    s.set("uEye", frame.camera.eye);
    s.set("uAhead", -glm::vec3(frame.camera.view[0][2], frame.camera.view[1][2], frame.camera.view[2][2]));
    s.set("uBox", kRainBox);
    s.set("uFall", glm::normalize(kRainVelocity));
    glm::vec3 fallen; // within the box, so that the numbers stay small and exact
    for (int i = 0; i < 3; ++i)
        fallen[i] = static_cast<float>(std::fmod(static_cast<double>(kRainVelocity[i]) * frame.time, static_cast<double>(kRainBox[i])));
    s.set("uFallen", fallen);
    s.set("uMood", frame.mood());
    s.set("uShelterMatrix", shelterMatrix());
    s.set("uShelter", 1);
    m_shelter.depth().bind(1);
    s.set("uSceneDepth", 0);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<int>(amount * kDrops));
}
