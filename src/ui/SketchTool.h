#pragma once

#include "core/Picking.h"
#include "render/RenderTypes.h"
#include "world/SketchTrack.h"
#include "world/World.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

// Draws a track by hand in the top view: a loop with the mouse becomes a B-spline track. The ink flows
// into its new form and the control points come up, while the train already rides on it.
// It lives on the time of the world, so the drawn hand of the tour gets the same track every time.
class SketchTool {
public:
    bool active() const { return m_phase != Phase::Off; }
    bool flowing() const { return m_phase == Phase::Flowing; } // the new track is there, only the show goes on
    void start(const World& world);
    void cancel();

    // Once per frame while it is active. down: the left button is held over the scene.
    // Returns true when a new track has been put into the world.
    bool update(World& world, const Ray& ray, bool down);
    bool takeFinished() { return std::exchange(m_finished, false); } // true once, when the ink has become the track

    // Over the top view. covered: so many pixels at the left are hidden by a panel. words: says what to do.
    void draw(const PassView& view, const glm::vec2& size, float covered, bool words) const;
    // Over every view: the message, for the first seconds. time: of the world.
    void drawMessage(const PassView& view, const glm::vec2& size, float covered, float time) const;
    // The line on the map stands for the track. Afterwards the control points come up: 0..1.
    bool hidesTrack() const;
    float pointsShown() const;

    const std::string& message() const { return m_message; } // why the last loop was refused, or what became of it

private:
    enum class Phase { Off, Waiting, Drawing, Flowing };
    struct InkPoint {
        glm::vec2 place{0.0f}; // on the map
        float width = 1.0f;    // a slow pen leaves more ink
    };
    using Ink = std::vector<InkPoint>;

    void stop();
    void addPoint(float time);
    void previewClosing();
    bool finish(World& world);
    void prepareFlow(const Track& track);
    float age() const { return m_now - m_since; } // of the phase
    bool showsMessage(float time) const;

    Phase m_phase = Phase::Off;
    bool m_finished = false;
    float m_now = 0.0f;
    float m_since = 0.0f;
    std::optional<sketch::Map> m_map;

    Ink m_ink;                // as it is drawn, or closed while it flows
    std::vector<glm::vec2> m_goal; // of every point of the ink
    glm::vec2 m_pen{0.0f};
    float m_inkTime = 0.0f;   // of the last point
    float m_length = 0.0f;
    sketch::Closing m_closing; // if the pen were lifted now
    Ink m_refused;            // fades away
    float m_refusedAt = 0.0f;
    std::string m_message;
    float m_messageAt = 0.0f;
};
