#include "render/PerformanceTricks.h"

std::vector<PerformanceTrick> performanceTricks(SceneRenderer& scene, WaterSettings& water, WorldViewSettings& view)
{
    return {
        {"Instancing", "One draw call for all palms, rocks or ties of a kind. Off: one call each.", &view.instancing},
        {"Frustum culling", "Skip objects outside the view of each pass.", &scene.frustumCulling},
        {"Level of detail", "Simpler palms beyond 130 units.", &view.levelOfDetail},
        {"Adaptive rails", "Fewer rail samples where the track is straight. Off: one sample per unit.", &view.adaptiveRails},
        {"Cached static shadows", "Draw what stands still into the shadow map once. Off: every caster in every frame.", &scene.cacheStaticShadows},
        {"Skip deep water", "The main view leaves out what the opaque water hides. Off: everything down to the sea floor.", &scene.skipDeepWater},
        {"Water tile culling", "Only the visible ones of the 22 x 22 tiles of the water surface.", &water.tileCulling},
        {"Half-size reflection", "The reflection has a quarter of the pixels.", &water.halfReflection},
        {"Caustics at 30 Hz", "Off: new caustics in every frame.", &water.throttleCaustics},
    };
}
