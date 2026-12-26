#include "render/Quality.h"

const char* qualityName(Quality quality)
{
    constexpr const char* kNames[] = {"Low", "Medium", "High"};
    return kNames[static_cast<int>(quality)];
}

void applyQuality(Quality, SceneRenderer&, WaterSettings&, PostSettings&, WorldViewSettings&)
{
}

void DynamicResolution::update(double)
{
}
