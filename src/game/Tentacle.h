#pragma once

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

// A tapered arm that grows out of the sea. The curve is computed anew every step from the pose,
// so it needs no bones and no simulation.
class Tentacle {
public:
    // direction is the horizontal angle it bends towards, as for atan2(x, z).
    Tentacle(const glm::vec3& root, float direction, float length, float radius, float phase);

    // Moves towards the pose; a higher rate is quicker.
    void update(const TentaclePose& target, float direction, float rate, float dt);

    glm::vec3 point(float along) const; // 0 = root, 1 = tip
    MeshData mesh() const;

    static constexpr int kRings = 30;
    static constexpr int kSides = 12;
    static constexpr int kSuckerPairs = 11;

private:
    void rebuildCurve();

    glm::vec3 m_root;
    float m_direction;
    float m_length;
    float m_radius;
    float m_phase;
    float m_time = 0.0f;
    TentaclePose m_pose;
    std::vector<glm::vec3> m_points;
    std::vector<glm::vec3> m_inner; // unit vectors to the side with the suckers
};
