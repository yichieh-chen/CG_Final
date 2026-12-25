#include "game/Tentacle.h"

#include "core/Frame.h"
#include "core/Sweep.h"

#include <algorithm>
#include <cmath>

namespace {

const glm::vec3 kSkin(0.014f, 0.160f, 0.260f);
const glm::vec3 kStripe(0.007f, 0.060f, 0.115f);
const glm::vec3 kBelly(0.880f, 0.690f, 0.350f);
const glm::vec3 kSucker(0.870f, 0.130f, 0.045f);
const glm::vec3 kSuckerHole(0.190f, 0.008f, 0.020f);
constexpr float kTwoPi = 6.28318531f;

float radiusShare(float along)
{
    return 0.10f + 0.90f * std::pow(1.0f - along, 0.85f);
}

std::vector<glm::vec2> circle(int sides)
{
    std::vector<glm::vec2> profile;
    for (int i = 0; i < sides; ++i) { // corners half a step off, so that the last face looks along +y
        const float a = kTwoPi * (static_cast<float>(i) + 0.5f) / static_cast<float>(sides) + 0.25f * kTwoPi;
        profile.push_back({std::cos(a), std::sin(a)});
    }
    return profile;
}

// A short cup: wall, rim and a dark hole.
void addSucker(MeshData& mesh, const glm::vec3& center, const glm::vec3& normal, const glm::vec3& along, float radius)
{
    constexpr int kCorners = 8;
    const glm::vec3 side = glm::cross(normal, along);
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    const auto ring = [&](float r, float height, const glm::vec3& n, float outward, const glm::vec3& color) {
        for (int i = 0; i < kCorners; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kCorners);
            const glm::vec3 around = std::cos(a) * along + std::sin(a) * side;
            mesh.vertices.push_back({center + r * radius * around + height * radius * normal,
                                     glm::normalize(n + outward * around), {0.0f, 0.0f}, color});
        }
    };
    ring(1.00f, -0.30f, normal * 0.2f, 1.0f, kSucker);
    ring(0.90f, 0.45f, normal * 0.8f, 1.0f, kSucker);
    ring(0.55f, 0.45f, normal, 0.0f, kSucker);
    ring(0.55f, 0.45f, normal, 0.0f, kSuckerHole);
    const auto join = [&](std::uint32_t low, std::uint32_t high) {
        for (std::uint32_t i = 0; i < kCorners; ++i) {
            const std::uint32_t j = (i + 1) % kCorners;
            mesh.indices.insert(mesh.indices.end(), {base + low + i, base + low + j, base + high + j,
                                                     base + low + i, base + high + j, base + high + i});
        }
    };
    join(0, kCorners);
    join(kCorners, 2 * kCorners);
    for (std::uint32_t i = 1; i + 1 < kCorners; ++i) {
        const std::uint32_t hole = base + 3 * kCorners;
        mesh.indices.insert(mesh.indices.end(), {hole, hole + i, hole + i + 1});
    }
}

} // namespace

Tentacle::Tentacle(const glm::vec3& root, float direction, float length, float radius, float phase)
    : m_root(root), m_direction(direction), m_length(length), m_radius(radius), m_phase(phase)
{
    m_pose.emerge = 0.0f;
    rebuildCurve();
}

void Tentacle::update(const TentaclePose& target, float direction, float rate, float dt)
{
    m_time += dt;
    const float blend = 1.0f - std::exp(-rate * dt);
    const auto approach = [blend](float& value, float goal) { value += (goal - value) * blend; };
    approach(m_pose.emerge, target.emerge);
    approach(m_pose.lean, target.lean);
    approach(m_pose.bend, target.bend);
    approach(m_pose.curl, target.curl);
    approach(m_pose.sway, target.sway);
    const float turn = std::remainder(direction - m_direction, kTwoPi);
    m_direction += turn * blend;
    rebuildCurve();
}

void Tentacle::rebuildCurve()
{
    const glm::vec3 outward(std::sin(m_direction), 0.0f, std::cos(m_direction));
    const glm::vec3 side(outward.z, 0.0f, -outward.x);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float step = m_length / static_cast<float>(kRings - 1);

    m_points.resize(kRings);
    m_inner.resize(kRings);
    // Sunk, the whole arm hangs below the surface.
    glm::vec3 position = m_root - up * (1.0f - m_pose.emerge) * (m_length + 4.0f);
    for (int i = 0; i < kRings; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kRings - 1);
        const float wave = m_pose.sway * (0.25f + 1.1f * t);
        const float angle = m_pose.lean + m_pose.bend * t + m_pose.curl * t * t * t +
                            wave * std::sin(6.0f * t - 2.1f * m_time + m_phase);
        const float yaw = 0.8f * wave * std::sin(4.5f * t - 1.6f * m_time + 1.7f * m_phase);
        const glm::vec3 heading = std::cos(yaw) * outward + std::sin(yaw) * side;
        const glm::vec3 tangent = std::cos(angle) * up + std::sin(angle) * heading;
        m_points[static_cast<size_t>(i)] = position;
        m_inner[static_cast<size_t>(i)] = std::cos(angle) * heading - std::sin(angle) * up;
        position += step * tangent;
    }
}

glm::vec3 Tentacle::point(float along) const
{
    const float x = glm::clamp(along, 0.0f, 1.0f) * static_cast<float>(kRings - 1);
    const size_t i = std::min(static_cast<size_t>(x), static_cast<size_t>(kRings - 2));
    return glm::mix(m_points[i], m_points[i + 1], x - static_cast<float>(i));
}

MeshData Tentacle::mesh() const
{
    std::vector<Frame> path(kRings);
    std::vector<float> scale(kRings);
    for (size_t i = 0; i < path.size(); ++i) {
        const size_t before = i > 0 ? i - 1 : 0;
        const size_t after = std::min(i + 1, path.size() - 1);
        Frame& f = path[i];
        f.position = m_points[i];
        f.tangent = glm::normalize(m_points[after] - m_points[before]);
        f.up = glm::normalize(m_inner[i] - glm::dot(m_inner[i], f.tangent) * f.tangent);
        f.right = glm::cross(f.up, f.tangent);
        scale[i] = m_radius * radiusShare(static_cast<float>(i) / static_cast<float>(kRings - 1));
    }
    MeshData mesh = sweep(circle(kSides), path, false, kSkin, scale);

    // Paint the belly and the stripes. The sweep stores two vertices per profile edge, ring by ring.
    constexpr size_t kStride = 2 * static_cast<size_t>(kSides);
    for (size_t i = 0; i < path.size() * kStride; ++i) {
        const float t = static_cast<float>(i / kStride) / static_cast<float>(kRings - 1);
        const size_t face = (i % kStride) / 2; // the last one looks along +y
        if (face <= 1 || face + 3 >= static_cast<size_t>(kSides))
            mesh.vertices[i].color = kBelly;
        else if (std::fmod(7.0f * t, 1.0f) < 0.36f)
            mesh.vertices[i].color = kStripe;
    }

    for (int i = 0; i < kSuckerPairs; ++i) {
        const float t = 0.10f + 0.82f * static_cast<float>(i) / static_cast<float>(kSuckerPairs - 1);
        const auto ring = static_cast<size_t>(t * static_cast<float>(kRings - 1));
        const Frame& f = path[ring];
        const float radius = scale[ring];
        for (const float turn : {-0.42f, 0.42f}) {
            const glm::vec3 normal = std::cos(turn) * f.up + std::sin(turn) * f.right;
            addSucker(mesh, f.position + 0.97f * radius * normal, normal, f.tangent, 0.30f * radius);
        }
    }
    return mesh;
}
