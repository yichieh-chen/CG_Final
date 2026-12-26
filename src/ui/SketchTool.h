#pragma once

#include "core/Picking.h"
#include "render/RenderTypes.h"
#include "world/World.h"

#include <string>

// Draws a track by hand in the top view: a loop with the mouse becomes a B-spline track.
class SketchTool {
public:
    bool active() const { return m_active; } // waits for a loop or is drawing one
    void start() { m_active = true; }
    void cancel() { m_active = false; }

    // Once per frame while it is active. down: the left button is held over the scene.
    // Returns true when a new track has been put into the world.
    bool update(World& world, const Ray& ray, bool down);
    void draw(const PassView& view, const glm::vec2& size) const; // over the top view

    const std::string& message() const { return m_message; } // why the last loop was refused, or what to do

private:
    bool m_active = false;
    std::string m_message;
};
