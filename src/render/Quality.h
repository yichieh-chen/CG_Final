#pragma once

#include "render/PostProcess.h"
#include "render/SceneRenderer.h"
#include "render/Water.h"
#include "render/WorldRenderer.h"

// How much work a picture may cost. High is what the game looked like without this choice.
enum class Quality { Low, Medium, High };
constexpr int kQualityCount = 3;
const char* qualityName(Quality quality);

// Sets everything that the levels differ in. The switches of single effects stay as the user left them.
void applyQuality(Quality quality, SceneRenderer& scene, WaterSettings& water, PostSettings& post, WorldViewSettings& view);

// Draws fewer pixels than the window has while the machine cannot keep up.
class DynamicResolution {
public:
    bool enabled = false;

    float scale() const { return enabled ? m_scale : 1.0f; } // of width and height
    void update(double frameMilliseconds);                   // once per frame

private:
    float m_scale = 1.0f;
};
