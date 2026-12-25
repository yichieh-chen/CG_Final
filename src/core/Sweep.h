#pragma once

#include "core/Frame.h"
#include "core/MeshData.h"

// Sweeps a closed 2D profile (counter-clockwise, x = right, y = up) along a path.
// scale, when not empty, holds one profile scale per path frame.
// closedPath joins the last frame to the first; otherwise both ends are capped.
MeshData sweep(const std::vector<glm::vec2>& profile, const std::vector<Frame>& path, bool closedPath,
               const glm::vec3& color, const std::vector<float>& scale = {});
