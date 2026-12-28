#pragma once

#include <glm/glm.hpp>

// Orthonormal frame on a curve. right = cross(up, tangent), so a model that
// faces +Z with +Y up is placed by matrix().
struct Frame {
    glm::vec3 position{0.0f};
    glm::vec3 tangent{0.0f, 0.0f, 1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};

    glm::mat4 matrix() const
    {
        return glm::mat4(glm::vec4(right, 0.0f), glm::vec4(up, 0.0f), glm::vec4(tangent, 0.0f),
                         glm::vec4(position, 1.0f));
    }
};
