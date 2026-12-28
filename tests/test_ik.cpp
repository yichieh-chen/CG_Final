#include "check.h"
#include "core/IkChain.h"
#include "core/Rng.h"
#include "game/Tentacle.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kTwoPi = 6.28318531f;

bool isFinite(const glm::vec3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Lengths, root and bend limit hold whatever the target is.
void checkChain(const std::vector<glm::vec3>& joints, const std::vector<float>& lengths, const glm::vec3& root, float maxBend)
{
    CHECK(joints.front() == root);
    for (size_t i = 0; i < lengths.size(); ++i) {
        CHECK(isFinite(joints[i + 1]));
        CHECK(std::abs(glm::distance(joints[i], joints[i + 1]) - lengths[i]) < 1e-3f);
        if (i > 0 && lengths[i] > 0.0f && lengths[i - 1] > 0.0f) {
            const glm::vec3 a = (joints[i] - joints[i - 1]) / lengths[i - 1];
            const glm::vec3 b = (joints[i + 1] - joints[i]) / lengths[i];
            CHECK(std::atan2(glm::length(glm::cross(a, b)), glm::dot(a, b)) < maxBend + 2e-3f);
        }
    }
}

std::vector<glm::vec3> arc(const glm::vec3& root, const std::vector<float>& lengths, float lean, float bend, float direction)
{
    std::vector<glm::vec3> joints{root};
    for (size_t i = 0; i < lengths.size(); ++i) {
        const float a = lean + bend * static_cast<float>(i) / static_cast<float>(lengths.size());
        joints.push_back(joints.back() + lengths[i] * glm::vec3(std::sin(a) * std::sin(direction), std::cos(a), std::sin(a) * std::cos(direction)));
    }
    return joints;
}

void testReachable()
{
    Rng random(3);
    for (const size_t segments : {3u, 10u, 25u}) {
        std::vector<float> lengths;
        float reach = 0.0f;
        for (size_t i = 0; i < segments; ++i) {
            lengths.push_back(random.range(1.4f, 2.2f));
            reach += lengths.back();
        }
        IkSettings settings;
        settings.maxBend = segments == 3 ? 1.4f : segments == 10 ? 0.6f : 0.23f;
        settings.iterations = 400;
        int quick = 0;
        int close = 0;
        constexpr int kTries = 1000;
        for (int i = 0; i < kTries; ++i) {
            const glm::vec3 root(random.range(-50.0f, 50.0f), random.range(-20.0f, 0.0f), random.range(-50.0f, 50.0f));
            const float direction = random.range(0.0f, kTwoPi);
            const std::vector<glm::vec3> start = arc(root, lengths, random.range(-0.4f, 0.8f), random.range(0.2f, 2.4f), direction);
            const float turn = direction + random.range(-0.8f, 0.8f);
            const float height = random.range(0.0f, 0.9f);
            const glm::vec3 target = root + random.range(0.5f, 0.96f) * reach *
                                                glm::vec3(std::cos(height) * std::sin(turn), std::sin(height), std::cos(height) * std::cos(turn));
            std::vector<glm::vec3> joints = start;
            const float left = solveChain(joints, lengths, target, settings);
            checkChain(joints, lengths, root, settings.maxBend);
            CHECK(std::abs(left - glm::distance(joints.back(), target)) < 1e-4f);
            CHECK(left < 0.11f);
            close += left < 0.05f;

            IkSettings hurried = settings;
            hurried.iterations = IkSettings().iterations;
            joints = start;
            quick += solveChain(joints, lengths, target, hurried) < 0.11f;
            checkChain(joints, lengths, root, settings.maxBend);
        }
        std::printf("%d segments: %d of %d within 0.05, %d in 60 rounds\n", static_cast<int>(segments), close, kTries, quick);
        CHECK(close > 97 * kTries / 100);
        CHECK(quick > 99 * kTries / 100);
    }
}

void testOutOfRange()
{
    const std::vector<float> lengths(20, 2.0f);
    const glm::vec3 root(3.0f, -10.0f, 5.0f);
    Rng random(9);
    for (int i = 0; i < 200; ++i) {
        const glm::vec3 way(random.range(-1.0f, 1.0f), random.range(-1.0f, 1.0f), random.range(-1.0f, 1.0f));
        const glm::vec3 direction = glm::normalize(way);
        const float distance = random.range(40.0f, 200.0f);
        std::vector<glm::vec3> joints = arc(root, lengths, 0.1f, 1.5f, 1.0f);
        const float left = solveChain(joints, lengths, root + distance * direction);
        CHECK(std::abs(left - (distance - 40.0f)) < 1e-3f);
        checkChain(joints, lengths, root, 0.0f);
        for (size_t j = 0; j < joints.size(); ++j)
            CHECK(glm::distance(joints[j], root + 2.0f * static_cast<float>(j) * direction) < 1e-3f);
    }
}

void testDegenerate()
{
    const std::vector<float> lengths(12, 1.5f);
    const glm::vec3 root(1.0f, 2.0f, 3.0f);
    const float maxBend = IkSettings().maxBend;
    const std::vector<glm::vec3> bent = arc(root, lengths, 0.0f, 1.0f, 0.0f);
    const std::vector<glm::vec3> straight = arc(root, lengths, 0.0f, 0.0f, 0.0f);

    // A straight arm that points at the target has to bend first.
    std::vector<glm::vec3> joints = straight;
    CHECK(solveChain(joints, lengths, root + glm::vec3(0.0f, 14.0f, 0.0f)) < 0.11f);
    checkChain(joints, lengths, root, maxBend);

    // The target on the root, behind a straight arm, or all joints in one place.
    for (const std::vector<glm::vec3>& start : {bent, straight, std::vector<glm::vec3>(13, root)}) {
        for (const glm::vec3& target : {root, root - glm::vec3(0.0f, 9.0f, 0.0f), root + glm::vec3(0.0f, 9.0f, 0.0f), root + glm::vec3(18.0f, 0.0f, 0.0f)}) {
            joints = start;
            CHECK(std::isfinite(solveChain(joints, lengths, target)));
            checkChain(joints, lengths, root, maxBend);
        }
    }

    // Segments without length.
    std::vector<float> gaps = lengths;
    gaps[0] = gaps[5] = gaps[11] = 0.0f;
    joints = arc(root, gaps, 0.0f, 1.0f, 0.0f);
    CHECK(solveChain(joints, gaps, root + glm::vec3(0.0f, 7.0f, 9.5f)) < 0.11f);
    checkChain(joints, gaps, root, maxBend);
    joints.assign(13, root);
    solveChain(joints, std::vector<float>(12, 0.0f), root);
    for (const glm::vec3& joint : joints)
        CHECK(joint == root);

    // Nonsense leaves the arm alone.
    const float bad = std::numeric_limits<float>::quiet_NaN();
    joints = bent;
    solveChain(joints, lengths, {bad, 0.0f, 0.0f});
    CHECK(joints == bent);
    solveChain(joints, std::vector<float>(3, 1.0f), root);
    CHECK(joints == bent);
    std::vector<glm::vec3> single{root};
    CHECK(solveChain(single, {}, root) == 0.0f && single[0] == root);
}

void checkPath(const Tentacle& arm, float length)
{
    const std::vector<Frame>& path = arm.path();
    CHECK(path.size() == static_cast<size_t>(Tentacle::kRings));
    for (size_t i = 0; i < path.size(); ++i) {
        const Frame& f = path[i];
        CHECK(std::abs(glm::determinant(glm::mat3(f.matrix())) - 1.0f) < 1e-3f);
        if (i == 0)
            continue;
        const Frame& before = path[i - 1];
        CHECK(std::abs(glm::distance(f.position, before.position) - length / static_cast<float>(Tentacle::kRings - 1)) < 1e-2f);
        // No twist: the change of the frame is a turn around an axis across the arm.
        const float around = 0.5f * (glm::dot(glm::cross(before.up, f.up), before.tangent) + glm::dot(glm::cross(before.right, f.right), before.tangent));
        CHECK(std::abs(around) < 2e-2f);
    }
}

// The hand of an arm gets to its goal and back while it waves, without a jump.
void testTentacle()
{
    constexpr float kLength = 60.0f;
    Rng random(21);
    for (int round = 0; round < 40; ++round) {
        const glm::vec3 root(random.range(-90.0f, 90.0f), -10.0f, random.range(-90.0f, 90.0f));
        const float direction = random.range(0.0f, kTwoPi);
        Tentacle arm(root, direction, kLength, 3.0f, random.range(0.0f, kTwoPi));
        for (int i = 0; i < 120; ++i)
            arm.update({}, direction, 3.0f, kDt);

        const float turn = direction + random.range(-0.9f, 0.9f);
        const float height = random.range(0.3f, 1.1f);
        const glm::vec3 goal = root + random.range(0.55f, 0.93f) * arm.reach() *
                                          glm::vec3(std::cos(height) * std::sin(turn), std::sin(height), std::cos(height) * std::cos(turn));
        const auto hand = [&arm] { return arm.path()[Tentacle::kHand].position; };
        std::vector<Frame> before = arm.path();
        std::vector<glm::vec3> steps(before.size(), glm::vec3(0.0f));
        for (int i = 0; i < 240; ++i) {
            const float t = static_cast<float>(i) * kDt;
            const float share = glm::smoothstep(0.0f, 0.8f, t) * (1.0f - glm::smoothstep(2.0f, 3.0f, t));
            arm.reachFor(goal, share);
            arm.update(t < 2.0f ? arm.archTo(goal) : TentaclePose{}, turn, 5.0f, kDt);
            checkPath(arm, kLength);
            if (share == 1.0f && t > 1.1f)
                CHECK(glm::distance(hand(), goal) < 0.1f);
            for (size_t ring = 0; ring < before.size(); ++ring) {
                const glm::vec3 step = arm.path()[ring].position - before[ring].position;
                CHECK(glm::length(step) < 3.5f);
                CHECK(i == 0 || glm::distance(step, steps[ring]) < 1.0f); // neither a jump nor a jerk
                steps[ring] = step;
            }
            before = arm.path();
        }
        for (const Vertex& v : arm.mesh().vertices)
            CHECK(isFinite(v.position) && std::abs(glm::length(v.normal) - 1.0f) < 1e-3f);
    }

    // The arch alone already ends close to the goal.
    Tentacle arm({0.0f, -10.0f, 0.0f}, 0.0f, kLength, 3.0f, 0.0f);
    const glm::vec3 goal(0.0f, 12.0f, 35.0f);
    TentaclePose pose = arm.archTo(goal);
    pose.sway = 0.0f;
    for (int i = 0; i < 300; ++i)
        arm.update(pose, 0.0f, 6.0f, kDt);
    CHECK(glm::distance(arm.path()[Tentacle::kHand].position, goal) < 0.5f);
}

} // namespace

int main()
{
    testReachable();
    testOutOfRange();
    testDegenerate();
    testTentacle();
    return 0;
}
