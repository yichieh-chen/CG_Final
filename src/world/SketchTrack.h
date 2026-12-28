#pragma once

#include "world/SketchLoop.h"
#include "world/Track.h"

#include <functional>
#include <string>
#include <vector>

namespace sketch {

// What there is on the map without any track.
struct Map {
    std::function<float(const glm::vec2&)> height; // of the ground; below the sea where there is no island
    std::vector<Post> towers;
    // The lost park is larger than the map of the editor.
    float reach = kReach;
    float longest = 2600.0f; // of a track; more than its control points can follow closely
    int mostPoints = 40;
};

// A track along a line that somebody has drawn: a closed cubic B-spline with gentle hills, high enough above
// the waves. Where it crosses itself, one part goes over the other. It runs through high islands and over low ones.
struct Result {
    std::vector<ControlPoint> points; // empty when there is no telling what the line means
    std::string message;              // then: what to do. Otherwise: what became of a line that is hard to read
};
Result trackAlong(const Line& stroke, const Map& map);

} // namespace sketch
