#pragma once

#include "render/RenderTypes.h"

#include <array>
#include <optional>

// How much work a picture may cost. High is what the game looked like without this choice.
enum class Quality { Low, Medium, High };
constexpr int kQualityCount = 3;
const char* qualityName(Quality quality);

// Everything that the levels differ in. It is a value beside the settings of the user and never changes them: a
// switch that is off stays off, and a level is the same no matter which one was chosen before.
RenderBudget budgetOf(Quality quality);

// Size of the picture for a window: as large as the budget allows, times the scale of DynamicResolution.
glm::ivec2 pictureSize(const RenderBudget& budget, float scale, const glm::ivec2& window);

// Draws fewer pixels than the window has while the machine cannot keep up with 60 pictures a second.
class DynamicResolution {
public:
    bool enabled = false;

    float scale() const { return enabled ? kScales[static_cast<size_t>(m_step)] : 1.0f; } // of width and height
    // Once per frame: how long the GPU worked on a picture, and the time since the last call. The time from one
    // picture to the next says little: the display rounds it up to 16.7 ms, however much room is left.
    void update(double workMilliseconds, double seconds);
    void reset(); // back to the full size

    // For machines that cannot measure the GPU: a guess from the time between two pictures and the shortest time
    // that the display allows.
    static double workWithoutTimer(double intervalMilliseconds, double periodMilliseconds);

private:
    static constexpr std::array<float, 5> kScales{{1.0f, 0.9f, 0.8f, 0.7f, 0.6f}};
    static constexpr double kShortestWait = 4.0; // seconds before a step up

    void change(int step);
    double typicalWork(int pictures) const; // of the last ones, without the few slowest

    int m_step = 0;
    std::array<double, 64> m_work{}; // ring of the last pictures
    int m_pictures = 0;              // since the last change
    double m_seconds = 0.0;          // the same
    double m_wait = kShortestWait;
    bool m_wentUp = false; // with the last change
};

// Finds the level that suits a machine: tries them from High downwards until one is fast enough.
class QualityTrial {
public:
    Quality level() const { return m_level; } // to draw with now
    // Once per frame on the title page, with the time that the GPU worked on a picture; 0 = it cannot be measured.
    // The answer comes after two or three seconds, without a measurement never.
    std::optional<Quality> update(double workMilliseconds, double seconds);

private:
    Quality m_level = Quality::High;
    double m_seconds = 0.0; // with this level
    double m_work = 0.0;    // sum of the measured pictures
    int m_pictures = 0;
};
