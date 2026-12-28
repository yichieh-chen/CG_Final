#pragma once

#include <glm/glm.hpp>

#include <vector>

struct IkSettings {
    float maxBend = 0.3f;     // radians between neighbouring segments
    float tolerance = 0.01f;  // distance at which the target counts as reached
    int iterations = 60;
};

// Half the angle by which a circular arc turns whose chord is this share of its length.
float arcHalfAngle(float chordShare);

// Inverse kinematics for a chain of joints with FABRIK (forward and backward reaching, Aristidou
// and Lasenby 2011) and a bend limit. Moves the joints so that the last one gets to the target; the
// first one stays, and segment i between joints i and i + 1 is lengths[i] long afterwards. The given
// joints are the starting shape, which the result stays close to. When that shape leads nowhere, the
// arm starts again from an arc over the target. A target out of range gives a straight arm towards
// it. Returns the distance that is left.
float solveChain(std::vector<glm::vec3>& joints, const std::vector<float>& lengths, const glm::vec3& target,
                 const IkSettings& settings = {});
