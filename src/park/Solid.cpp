#include "park/Solid.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace park {

namespace {

// Of the body with its roof and chimney; test_park_solid compares it with the models.
const glm::vec3 kCarMiddle(0.0f, 4.5f, 0.0f), kCarHalf(2.7f, 3.7f, 5.0f);

} // namespace

Solid ball(const glm::vec3& center, float radius) { return {glm::translate(glm::mat4(1.0f), center), glm::vec3(radius)}; }

// Separating axes: the faces of both boxes and the crosses of their edges.
bool touch(const Solid& a, const Solid& b)
{
    const glm::vec3 between(b.at[3] - a.at[3]);
    const auto apart = [&](const glm::vec3& axis) {
        const float size = glm::length(axis);
        if (size < 1e-4f)
            return false;
        float reach = 0.0f;
        for (int i = 0; i < 3; ++i)
            reach += a.half[i] * std::abs(glm::dot(glm::vec3(a.at[i]), axis)) + b.half[i] * std::abs(glm::dot(glm::vec3(b.at[i]), axis));
        return std::abs(glm::dot(between, axis)) > reach;
    };
    for (int i = 0; i < 3; ++i) {
        if (apart(glm::vec3(a.at[i])) || apart(glm::vec3(b.at[i])))
            return false;
    }
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) {
            if (apart(glm::cross(glm::vec3(a.at[i]), glm::vec3(b.at[k]))))
                return false;
        }
    }
    return true;
}

float distance(const Solid& a, const glm::vec3& point)
{
    const glm::vec3 local = glm::transpose(glm::mat3(a.at)) * (point - glm::vec3(a.at[3]));
    return glm::length(glm::max(glm::abs(local) - a.half, glm::vec3(0.0f)));
}

bool touch(const Solid& a, const glm::vec3& center, float radius) { return distance(a, center) <= radius; }

float distance(const glm::vec3& from, const glm::vec3& to, const glm::vec3& point)
{
    const glm::vec3 way = to - from;
    const float square = glm::dot(way, way);
    const float t = square > 1e-8f ? glm::clamp(glm::dot(point - from, way) / square, 0.0f, 1.0f) : 0.0f;
    return glm::distance(from + t * way, point);
}

std::vector<Solid> trainSolids(const World& world)
{
    std::vector<Solid> cars;
    for (int i = 0; i < world.train.carCount(); ++i) {
        const glm::mat4 body = world.train.carPose(world.track, i).body;
        cars.push_back({glm::translate(body, kCarMiddle), kCarHalf});
    }
    return cars;
}

} // namespace park
