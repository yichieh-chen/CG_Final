#include "game/Tentacle.h"

#include "core/IkChain.h"
#include "core/Sweep.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

const glm::vec3 kSkin(0.014f, 0.160f, 0.260f);
const glm::vec3 kStripe(0.007f, 0.060f, 0.115f);
const glm::vec3 kBelly(0.880f, 0.690f, 0.350f);
const glm::vec3 kSucker(0.870f, 0.130f, 0.045f);
const glm::vec3 kSuckerHole(0.190f, 0.008f, 0.020f);
constexpr float kTwoPi = 6.28318531f;
constexpr float kMaxBend = 0.23f; // between two rings while reaching; it keeps the arm round
constexpr float kFreeBend = 0.45f; // more than the poses ever have
constexpr float kGrip = 0.45f;    // extra bend per ring beyond the hand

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

// Turns v by the smallest rotation that takes one unit vector to the other.
glm::vec3 carried(const glm::vec3& v, const glm::vec3& from, const glm::vec3& to)
{
    const glm::vec3 axis = glm::cross(from, to);
    const float c = glm::dot(from, to);
    if (c < -0.999f)
        return v; // half a turn has no smallest rotation; it does not happen between two rings
    return v + glm::cross(axis, v) + glm::cross(axis, glm::cross(axis, v)) / (1.0f + c);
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
    m_pose.emerge = m_nextPose.emerge = 0.0f;
    m_nextDirection = direction;
    rebuildCurve(1.0f);
}

// The pose follows m_nextPose, and that one the target. Two steps instead of one let the arm set off gently.
void Tentacle::update(const TentaclePose& target, float direction, float rate, float dt)
{
    m_time += dt;
    constexpr float kTwoSteps = 1.7f; // they need as long together as one step with the plain rate
    const float blend = 1.0f - std::exp(-kTwoSteps * rate * dt);
    const auto follow = [blend](TentaclePose& pose, const TentaclePose& goal) {
        const auto approach = [blend](float& value, float wanted) { value += (wanted - value) * blend; };
        approach(pose.emerge, goal.emerge);
        approach(pose.lean, goal.lean);
        approach(pose.bend, goal.bend);
        approach(pose.curl, goal.curl);
        approach(pose.sway, goal.sway);
    };
    follow(m_nextPose, target);
    follow(m_pose, m_nextPose);
    m_nextDirection += blend * std::remainder(direction - m_nextDirection, kTwoPi);
    m_direction += blend * std::remainder(m_nextDirection - m_direction, kTwoPi);
    constexpr float kSwing = 30.0f; // per second
    rebuildCurve(1.0f - std::exp(-kSwing * dt));
}

void Tentacle::reachFor(const glm::vec3& goal, float share)
{
    m_goal = goal;
    m_share = share;
}

void Tentacle::moveRoot(const glm::vec3& to, float maxStep)
{
    const glm::vec3 way = to - m_root;
    const float distance = glm::length(way);
    m_root = distance > maxStep ? m_root + way * (maxStep / distance) : to;
}

float Tentacle::reach() const
{
    return m_length * static_cast<float>(kHand) / static_cast<float>(kRings - 1);
}

TentaclePose Tentacle::archTo(const glm::vec3& goal) const
{
    const glm::vec3 chord = goal - m_root;
    const float half = std::min(arcHalfAngle(glm::length(chord) / reach()), 2.4f);
    // The chord points halfway between the directions at the two ends of the arc. Each segment
    // takes the direction of the arc at its middle.
    const float angle = std::atan2(glm::length(glm::vec2(chord.x, chord.z)), chord.y);
    const float perRing = 2.0f * half / static_cast<float>(kHand);
    return {1.0f, angle - half + 0.5f * perRing, perRing * static_cast<float>(kRings - 1), 0.0f, 0.05f};
}

void Tentacle::rebuildCurve(float swing)
{
    const glm::vec3 outward(std::sin(m_direction), 0.0f, std::cos(m_direction));
    const glm::vec3 side(outward.z, 0.0f, -outward.x);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float step = m_length / static_cast<float>(kRings - 1);

    m_path.resize(kRings);
    std::vector<glm::vec3> tangents(kRings);
    // Sunk, the whole arm hangs below the surface.
    glm::vec3 position = m_root - up * (1.0f - m_pose.emerge) * (m_length + 4.0f);
    for (int i = 0; i < kRings; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kRings - 1);
        const float wave = m_pose.sway * (0.25f + 1.1f * t);
        const float angle = m_pose.lean + m_pose.bend * t + m_pose.curl * t * t * t +
                            wave * std::sin(6.0f * t - 2.1f * m_time + m_phase);
        const float yaw = 0.8f * wave * std::sin(4.5f * t - 1.6f * m_time + 1.7f * m_phase);
        const glm::vec3 heading = std::cos(yaw) * outward + std::sin(yaw) * side;
        tangents[static_cast<size_t>(i)] = std::cos(angle) * up + std::sin(angle) * heading;
        m_path[static_cast<size_t>(i)].position = position;
        position += step * tangents[static_cast<size_t>(i)];
    }
    if (m_share > 0.0f)
        reachWith(tangents, side);
    // The inverse kinematics can find quite another way for a slightly different goal; the arm swings over to it,
    // in two steps like the pose.
    if (swing < 1.0f) {
        for (size_t i = 0; i < tangents.size(); ++i) {
            m_nextTangents[i] = glm::normalize(glm::mix(m_nextTangents[i], tangents[i], swing));
            tangents[i] = glm::normalize(glm::mix(m_tangents[i], m_nextTangents[i], swing));
            if (i + 1 < tangents.size())
                m_path[i + 1].position = m_path[i].position + step * tangents[i];
        }
    } else {
        m_nextTangents = tangents;
    }
    m_tangents = tangents;

    // The suckers start on the outer side and are carried along without any twist.
    for (size_t i = 0; i < m_path.size(); ++i) {
        Frame& f = m_path[i];
        f.tangent = glm::normalize(i == 0 ? tangents[0] : i + 1 == m_path.size() ? tangents[i - 1] : tangents[i - 1] + tangents[i]);
        const glm::vec3 inner = i == 0 ? glm::cross(side, f.tangent) : carried(m_path[i - 1].up, m_path[i - 1].tangent, f.tangent);
        f.up = glm::normalize(inner - glm::dot(inner, f.tangent) * f.tangent);
        f.right = glm::cross(f.up, f.tangent);
    }
}

void Tentacle::reachWith(std::vector<glm::vec3>& tangents, const glm::vec3& side)
{
    std::vector<glm::vec3> joints(kHand + 1);
    for (size_t i = 0; i < joints.size(); ++i)
        joints[i] = m_path[i].position;
    const float step = m_length / static_cast<float>(kRings - 1);
    // Moving the goal instead of mixing two curves keeps the length of the arm in between.
    const glm::vec3 goal = glm::mix(joints.back(), m_goal, m_share);
    IkSettings settings;
    settings.maxBend = glm::mix(kFreeBend, kMaxBend, m_share); // so that it takes hold without a jolt
    solveChain(joints, std::vector<float>(kHand, step), goal, settings);

    const glm::vec3 wasLast = tangents[kHand - 1];
    glm::vec3 inner = glm::cross(side, glm::normalize(joints[1] - joints[0]));
    for (size_t i = 0; i < kHand; ++i) {
        const glm::vec3 tangent = glm::normalize(joints[i + 1] - joints[i]);
        if (i > 0)
            inner = carried(inner, tangents[i - 1], tangent);
        tangents[i] = tangent;
        m_path[i + 1].position = joints[i + 1];
    }
    // What is beyond the hand stays attached in its own shape and closes around the goal.
    const glm::vec3 hinge = glm::normalize(glm::cross(tangents[kHand - 1], inner));
    for (size_t i = kHand; i < static_cast<size_t>(kRings); ++i) {
        const float grip = m_share * kGrip * static_cast<float>(i + 1 - kHand);
        const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), grip, hinge);
        tangents[i] = glm::vec3(turn * glm::vec4(carried(tangents[i], wasLast, tangents[kHand - 1]), 0.0f));
        if (i + 1 < static_cast<size_t>(kRings))
            m_path[i + 1].position = m_path[i].position + step * tangents[i];
    }
}

glm::vec3 Tentacle::point(float along) const
{
    const float x = glm::clamp(along, 0.0f, 1.0f) * static_cast<float>(kRings - 1);
    const size_t i = std::min(static_cast<size_t>(x), static_cast<size_t>(kRings - 2));
    return glm::mix(m_path[i].position, m_path[i + 1].position, x - static_cast<float>(i));
}

MeshData Tentacle::mesh() const
{
    std::vector<float> scale(kRings);
    for (size_t i = 0; i < scale.size(); ++i)
        scale[i] = m_radius * radiusShare(static_cast<float>(i) / static_cast<float>(kRings - 1));
    MeshData mesh = sweep(circle(kSides), m_path, false, kSkin, scale);

    // Paint the belly and the stripes. The sweep stores two vertices per profile edge, ring by ring.
    constexpr size_t kStride = 2 * static_cast<size_t>(kSides);
    for (size_t i = 0; i < m_path.size() * kStride; ++i) {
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
        const Frame& f = m_path[ring];
        const float radius = scale[ring];
        for (const float turn : {-0.42f, 0.42f}) {
            const glm::vec3 normal = std::cos(turn) * f.up + std::sin(turn) * f.right;
            addSucker(mesh, f.position + 0.97f * radius * normal, normal, f.tangent, 0.30f * radius);
        }
    }
    return mesh;
}
