#include "core/Models.h"

namespace models {

MeshData repairKit()
{
    return sphere(1.0f, 12, glm::vec3(0.2f, 0.8f, 0.4f));
}

MeshData spreadShot()
{
    return sphere(1.0f, 12, glm::vec3(0.9f, 0.4f, 0.1f));
}

MeshData doubleScore()
{
    return sphere(1.0f, 12, glm::vec3(1.0f, 0.8f, 0.1f));
}

} // namespace models
