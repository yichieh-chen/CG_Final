#pragma once

#include "render/SceneRenderer.h"
#include "render/Water.h"
#include "render/WorldRenderer.h"

#include <vector>

// A way to draw the same picture faster, and its switch.
struct PerformanceTrick {
    const char* name;
    const char* tip;
    bool* on;
};

// The list that the editor panel and the benchmark share. The switches must outlive it.
std::vector<PerformanceTrick> performanceTricks(SceneRenderer& scene, WaterSettings& water, WorldViewSettings& view);
