#pragma once

#include "render/RenderTypes.h"

// The square of sea that the camera looks at. Fine maps that cannot cover the whole
// scene (caustics, near shadows) are drawn for it. It is a function of the camera
// alone, so whoever draws a map and whoever reads it agree on the place, and it
// moves and grows in coarse steps, so most frames can keep what they have.
struct FocusArea {
    glm::vec2 center{0.0f}; // x, z
    float halfSize = 0.0f;

    bool operator==(const FocusArea& other) const { return center == other.center && halfSize == other.halfSize; }
    bool operator!=(const FocusArea& other) const { return !(*this == other); }
};

FocusArea focusArea(const PassView& camera);
