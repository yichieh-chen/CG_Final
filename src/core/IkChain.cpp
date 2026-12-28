#include "core/IkChain.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

bool isFinite(const glm::vec3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

glm::vec3 directionOr(const glm::vec3& v, const glm::vec3& fallback)
{
    const float length = glm::length(v);
    return length > 1e-6f ? v / length : fallback;
}

glm::vec3 anyPerpendicular(const glm::vec3& v)
{
    return glm::normalize(glm::cross(v, std::abs(v.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
}

// The direction closest to wanted that is at most maxBend away from the previous one.
glm::vec3 limitBend(const glm::vec3& wanted, const glm::vec3& previous, float maxBend)
{
    const float along = glm::dot(wanted, previous);
    if (along >= std::cos(maxBend))
        return wanted;
    const glm::vec3 side = directionOr(wanted - along * previous, anyPerpendicular(previous));
    return std::cos(maxBend) * previous + std::sin(maxBend) * side;
}

// Puts the joints back at their distances one after the other, beginning at `from` in the given
// direction through the chain. The joint at `from` must already be where it belongs.
void pull(std::vector<glm::vec3>& joints, const std::vector<float>& lengths, bool fromRoot, float maxBend)
{
    const size_t n = joints.size();
    glm::vec3 previous(0.0f);
    for (size_t k = 0; k + 1 < n; ++k) {
        const size_t from = fromRoot ? k : n - 1 - k;
        const size_t to = fromRoot ? k + 1 : n - 2 - k;
        glm::vec3 direction = directionOr(joints[to] - joints[from], k > 0 ? previous : glm::vec3(0.0f, 1.0f, 0.0f));
        if (k > 0)
            direction = limitBend(direction, previous, maxBend);
        joints[to] = joints[from] + lengths[fromRoot ? from : to] * direction;
        previous = direction;
    }
}

float pullToTarget(std::vector<glm::vec3>& joints, const std::vector<float>& lengths, const glm::vec3& target, const IkSettings& settings)
{
    const glm::vec3 root = joints.front();
    pull(joints, lengths, true, settings.maxBend);
    for (int i = 0; i < settings.iterations && glm::distance(joints.back(), target) > settings.tolerance; ++i) {
        joints.back() = target;
        pull(joints, lengths, false, settings.maxBend);
        joints.front() = root;
        pull(joints, lengths, true, settings.maxBend);
    }
    return glm::distance(joints.back(), target);
}

} // namespace

float arcHalfAngle(float chordShare)
{
    // The chord of an arc with length a that turns by 2x is a sin(x) / x.
    float low = 0.0f;
    float high = 3.14159265f;
    for (int i = 0; i < 20; ++i) {
        const float x = 0.5f * (low + high);
        (std::sin(x) > chordShare * x ? low : high) = x;
    }
    return low;
}

float solveChain(std::vector<glm::vec3>& joints, const std::vector<float>& lengths, const glm::vec3& target,
                 const IkSettings& settings)
{
    if (joints.size() < 2 || lengths.size() + 1 != joints.size() || !isFinite(target))
        return 0.0f;
    const glm::vec3 root = joints.front();
    const float reach = std::accumulate(lengths.begin(), lengths.end(), 0.0f);
    const float distance = glm::distance(root, target);
    const glm::vec3 straight = directionOr(target - root, glm::vec3(0.0f, 1.0f, 0.0f));
    if (distance >= reach) {
        for (size_t i = 0; i < lengths.size(); ++i)
            joints[i + 1] = joints[i] + lengths[i] * straight;
        return distance - reach;
    }

    // To the side on which the arm already bulges.
    glm::vec3 bulge(0.0f);
    for (const glm::vec3& joint : joints)
        bulge += joint - root;
    bulge -= glm::dot(bulge, straight) * straight;
    bulge = glm::length(bulge) > 1e-3f * reach ? glm::normalize(bulge) : anyPerpendicular(straight);

    const float left = pullToTarget(joints, lengths, target, settings);
    if (left <= 10.0f * settings.tolerance)
        return left;
    // The bend limit can trap the arm, and a straight arm in line with the target never bends.
    std::vector<glm::vec3> again{root};
    const float half = arcHalfAngle(distance / reach);
    float along = 0.0f;
    for (const float length : lengths) {
        const float angle = half * (1.0f - (2.0f * along + length) / reach);
        again.push_back(again.back() + length * (std::cos(angle) * straight + std::sin(angle) * bulge));
        along += length;
    }
    const float leftAgain = pullToTarget(again, lengths, target, settings);
    if (leftAgain >= left)
        return left;
    joints = again;
    return leftAgain;
}
