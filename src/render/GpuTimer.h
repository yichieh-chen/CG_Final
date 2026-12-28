#pragma once

#include <glad/gl.h>

#include <array>
#include <deque>
#include <vector>

// The parts of a frame whose GPU time is measured.
enum class FramePass { Ripples, Shadows, WaterMaps, Reflection, Refraction, Scene, Water, Post, Interface, Count };
constexpr size_t kFramePassCount = static_cast<size_t>(FramePass::Count);
const char* framePassName(FramePass pass);

using PassTimes = std::array<double, kFramePassCount>; // milliseconds
double totalTime(const PassTimes& times);

// Measures passes with GL_TIME_ELAPSED queries. The results are fetched a few frames later, once
// the driver says that they are ready, so the CPU never waits for the GPU.
class GpuTimer {
public:
    GpuTimer();
    ~GpuTimer();
    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;

    bool available() const { return m_available; }

    // Such queries cannot be nested, so begin() also ends the pass before. A pass may come more
    // than once per frame; its times are added up.
    void begin(FramePass pass);
    void end();
    void endFrame();

    const PassTimes& smoothed() const { return m_smoothed; } // steady enough to read
    double lastFrame() const { return m_lastFrame; } // milliseconds of all passes together; 0 before the first result

    // For averages over a stretch of frames.
    void resetSum();
    void finish(); // waits for all results
    const PassTimes& sum() const { return m_sum; }
    int summedFrames() const { return m_summedFrames; }

private:
    struct Segment {
        GLuint query = 0;
        FramePass pass = FramePass::Scene;
    };
    void collect(bool wait);

    bool m_available = false;
    bool m_running = false;
    std::vector<GLuint> m_free;
    std::vector<Segment> m_current;
    std::deque<std::vector<Segment>> m_waiting; // finished frames, the oldest first
    PassTimes m_smoothed{};
    double m_lastFrame = 0.0;
    PassTimes m_sum{};
    int m_summedFrames = 0;
};
