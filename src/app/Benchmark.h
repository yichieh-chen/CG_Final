#pragma once

#include "render/GpuTimer.h"
#include "render/Quality.h"
#include "render/RenderTypes.h"
#include "world/Track.h"

#include <string>
#include <vector>

// The pure parts of `SeaTrain --benchmark`: the camera path, the number of frames and the report.
// App::runBenchmark() draws the frames.
namespace benchmark {

// t from 0 to 1. The first half circles the islands, low over the sea and high above it; the second
// half rides above the track, where much of the scene is out of sight.
PassView cameraAt(float t, float aspect, const Track& track);

// Frames that a camera run needs before its averages count: the shadow cache must see what stands still.
constexpr int kWarmUpFrames = 24;

// As many frames per run as fit into the time limit.
int framesPerRun(double millisecondsPerFrame, int runs);

struct Run {
    std::string name;
    int frames = 0;
    // Averages per frame.
    double frameMilliseconds = 0.0; // from one picture to the next
    double cpuMilliseconds = 0.0;   // to simulate and to submit the frame
    PassTimes gpu{};                // all zero without a timer
    double drawCalls = 0.0;
    double triangles = 0.0;
};

struct Machine {
    std::string gpu;
    std::string driver;
    int width = 0;
    int height = 0;
};

// Text that is also a Markdown table. The first run is the one that the others are compared with, and the last
// one repeats it.
std::string report(const Machine& machine, const std::vector<Run>& runs);

struct LevelRun {
    Quality level = Quality::High;
    Run run;
};

// The second part of the report, from the highest level to the lowest: another table, and in words the best level
// that reaches 60 frames per second.
std::string levelReport(const Machine& machine, const std::vector<LevelRun>& levels);

} // namespace benchmark
