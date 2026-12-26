#include "core/Models.h"

namespace models {

MeshData flyingFish()
{
    return sphere(1.0f, 12, glm::vec3(0.1f, 0.5f, 0.5f));
}

MeshData flyingFishWing()
{
    return sphere(0.4f, 8, glm::vec3(0.9f, 0.3f, 0.2f));
}

} // namespace models
