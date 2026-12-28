#pragma once

#include "world/World.h"

#include <glm/glm.hpp>

#include <vector>

// Simple solids for the rules of the rides: something hurts only where the two really touch in the picture.
namespace park {

// A box with half its size along each axis. at may turn and move, but not scale.
struct Solid {
    glm::mat4 at{1.0f};
    glm::vec3 half{1.0f};
};

Solid ball(const glm::vec3& center, float radius); // as a box; prefer touches(ball) for round things
bool touch(const Solid& a, const Solid& b);        // edge to edge counts as well
bool touch(const Solid& a, const glm::vec3& center, float radius);
float distance(const Solid& a, const glm::vec3& point); // 0 inside
// Distance from the way that a point has taken in a step, so that nothing fast slips through.
float distance(const glm::vec3& from, const glm::vec3& to, const glm::vec3& point);

// The cars as they are drawn, with their lean: body and roof, without the wheels. Front to rear.
std::vector<Solid> trainSolids(const World& world);

} // namespace park
