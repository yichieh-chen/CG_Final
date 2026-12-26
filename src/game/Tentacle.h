#pragma once

#include "core/Frame.h"
#include "core/MeshData.h"

#include <vector>

// Shape of a tentacle at one moment. Angles are in radians from straight up, outwards positive.
struct TentaclePose {
    float emerge = 1.0f; // 0 = under water, 1 = fully out
    float lean = 0.15f;  // at the root
    float bend = 0.5f;   // added evenly along the length
    float curl = 1.5f;   // added near the tip
    float sway = 0.3f;   // size of the waves that travel towards the tip
};

// A tapered arm that grows out of the sea. The curve is computed anew every step from the pose.
// When the arm reaches for something, inverse kinematics bends that curve so that the hand, a ring
// a little below the tip, gets there; the rest keeps waving as far as it still can.
class Tentacle {
public:
    // direction is the horizontal angle it bends towards, as for atan2(x, z).
    Tentacle(const glm::vec3& root, float direction, float length, float radius, float phase);

    // For the next update(): share 0 leaves the hand where the pose puts it, 1 brings it to the goal.
    void reachFor(const glm::vec3& goal, float share);
    void moveRoot(const glm::vec3& to, float maxStep);
    // Moves towards the pose; a higher rate is quicker.
    void update(const TentaclePose& target, float direction, float rate, float dt);

    glm::vec3 point(float along) const; // 0 = root, 1 = tip
    MeshData mesh() const;

    const std::vector<Frame>& path() const { return m_path; } // one frame per ring; up is the side with the suckers
    const glm::vec3& root() const { return m_root; }
    const glm::vec3& goal() const { return m_goal; }
    float reaching() const { return m_share; } // how far the goal decides over the pose, 0..1
    float reach() const; // the hand cannot get further from the root
    // An arch that comes down on the goal by itself, as a start for the inverse kinematics.
    TentaclePose archTo(const glm::vec3& goal) const;

    static constexpr int kRings = 30;
    static constexpr int kSides = 12;
    static constexpr int kSuckerPairs = 11;
    static constexpr int kHand = 25; // ring

private:
    void rebuildCurve(float swing); // how far the arm gets from its last shape to the new one, 0..1
    void reachWith(std::vector<glm::vec3>& tangents, const glm::vec3& side); // bends m_path and tangents

    glm::vec3 m_root;
    float m_direction;
    float m_length;
    float m_radius;
    float m_phase;
    float m_time = 0.0f;
    TentaclePose m_pose;
    TentaclePose m_nextPose; // on the way to the target
    float m_nextDirection;
    glm::vec3 m_goal{0.0f};
    float m_share = 0.0f;
    std::vector<Frame> m_path;
    std::vector<glm::vec3> m_tangents; // from each ring to the next one
    std::vector<glm::vec3> m_nextTangents; // on the way to what the pose and the goal ask for
};
