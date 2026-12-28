#pragma once

#include "render/RenderTypes.h"
#include "render/WorldRenderer.h"
#include "world/World.h"

#include <vector>

struct ImDrawList;

// Flat drawing over the 3D picture, below the panels. In the top view: the track as a bright line
// with arrows in the direction of travel, the train on it, the samples of the rails and numbered
// control points of a constant size. In the world view: a label for the selected point and the one
// under the mouse.
class TrackOverlay {
public:
    // The control points of the top view whose discs contain the mouse position, the topmost first.
    static std::vector<int> pointsAt(const glm::vec2& mouse, const Track& track, const PassView& view, const glm::vec2& size, int selected);

    // shown: how many of the control points have come up already, 0..1.
    void drawTop(const World& world, const PassView& view, const glm::vec2& size, const WorldViewSettings& points, const SampleMarks& marks, float shown = 1.0f);
    void drawLabels(const World& world, const PassView& view, const glm::vec2& size, const WorldViewSettings& points) const;
    // While two samplings are compared: how far each leaves the curve, at the place where that is the most.
    static void drawDeviations(const Track& track, const PassView& view, const glm::vec2& size, const SampleMarks& marks);
    // Text on a dark plate, centred on a point of the scene.
    static void drawTag(const char* text, const glm::vec3& position, const PassView& view, const glm::vec2& size);

private:
    struct PathPoint {
        glm::vec3 position{0.0f};
        float s = 0.0f; // arc length
    };
    static float pointRadius(float viewportHeight, bool selected); // in pixels
    static std::vector<int> drawingOrder(const Track& track, int selected);
    void updatePath(const Track& track);
    void findBridges(); // needs the path
    void drawLine(ImDrawList& list, const Track& track, const PassView& view, const glm::vec2& size, const SampleMarks& marks) const;
    void drawArrows(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size) const;
    void drawTrain(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size) const;
    void drawPoints(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size,
                    const WorldViewSettings& points, float shown) const;

    std::vector<PathPoint> m_path;
    std::vector<float> m_bridges; // arc lengths where the track passes over a lower part of itself
    unsigned m_revision = 0;
};
