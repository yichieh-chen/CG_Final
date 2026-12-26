#include "render/SampleMarks.h"

#include "core/Models.h"
#include "world/TrackMesh.h"

#include <algorithm>

namespace {

const glm::vec3 kInk(0.022f, 0.006f, 0.055f);
const glm::vec3 kDotColor(1.0f, 0.74f, 0.05f);
const glm::vec3 kEvenColor(0.02f, 0.85f, 0.95f);
constexpr float kDotRadius = 0.42f; // near the eye; a rail is 0.56 wide
constexpr float kRimWidth = 0.12f;
constexpr float kDotShare = 0.42f; // of the least size of a control point
constexpr float kRimShare = 0.17f;

} // namespace


void SampleMarks::measure(const Track& track, const CurveSamples& samples, bool compare)
{
    // The rails of a linear track are straight, but shifted at its corners.
    const float halfGauge = track.curveType() == CurveType::Linear ? 0.0f : 0.5f * TrackMeshOptions().gauge;
    m_rails.samples = samples;
    m_rails.deviation = track.deviation(samples, halfGauge);
    m_even = {};
    m_evenMesh = {};
    if (!compare)
        return;
    m_even.samples = track.sampleUniform(track.length() / static_cast<float>(samples.frames.size()));
    m_even.deviation = track.deviation(m_even.samples, halfGauge);
    m_evenMesh = Mesh(buildOtherRails(m_even.samples, 2.0f * halfGauge, kEvenColor));
}

void SampleMarks::clear()
{
    m_rails = {};
    m_even = {};
    m_evenMesh = {};
}

void SampleMarks::append(RenderList& items, const glm::vec3& eye, float minSize)
{
    RenderItem item;
    item.castShadow = false;
    item.reflected = false;
    if (!m_evenMesh.empty()) {
        item.mesh = &m_evenMesh;
        item.material = Material::Emissive;
        items.push_back(item);
    }

    // Two discs for each dot, the dark one a little behind the other.
    std::vector<Instance> discs;
    for (const Frame& f : m_rails.samples.frames) {
        for (const float side : {-0.5f, 0.5f}) {
            const glm::vec3 place = f.position + side * TrackMeshOptions().gauge * f.right;
            const float distance = std::max(glm::distance(eye, place), 1e-3f);
            const glm::vec3 forward = (eye - place) / distance;
            const glm::vec3 across = glm::normalize(glm::cross(std::abs(forward.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), forward));
            const float radius = std::max(kDotRadius, kDotShare * minSize * distance);
            const float rim = std::max(kRimWidth, kRimShare * minSize * distance);
            const auto disc = [&](float size, float before, const glm::vec3& color) {
                const glm::mat4 model(glm::vec4(size * across, 0.0f), glm::vec4(size * forward, 0.0f), glm::vec4(size * glm::cross(across, forward), 0.0f),
                                      glm::vec4(place + before * forward, 1.0f));
                discs.push_back({model, glm::vec4(color, 1.0f)});
            };
            disc(radius + rim, radius, kInk); // in front of the rail, which would cut it in two
            disc(radius, 1.3f * radius, kDotColor);
        }
    }
    if (m_disc.empty())
        m_disc = Mesh(models::lathe({{1.0f, 0.0f}, {0.0f, 0.0f}}, 20, glm::vec3(1.0f)));
    m_disc.setInstances(discs);
    item.mesh = &m_disc;
    item.material = Material::Marker;
    item.instanced = true;
    items.push_back(item);
}
