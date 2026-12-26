#pragma once

#include "core/Rng.h"
#include "ui/SketchTool.h"
#include "world/SketchLoop.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

// Lines as people draw them, with a hand that shakes a little.
struct DrawnShape {
    std::string name;
    sketch::Line line;
    bool good = true; // it means a track; otherwise a message is all right as well
};

inline sketch::Line drawnBy(const std::function<glm::vec2(float)>& pen, int count, float shaking, std::uint32_t seed = 3)
{
    Rng rng(seed);
    sketch::Line line;
    glm::vec2 off(0.0f);
    for (int i = 0; i <= count; ++i) {
        off = 0.7f * off + shaking * glm::vec2(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f));
        line.push_back(pen(static_cast<float>(i) / static_cast<float>(count)) + off);
    }
    return line;
}

// Straight from corner to corner.
inline sketch::Line drawnAlong(const sketch::Line& corners, float shaking, std::uint32_t seed = 3)
{
    const float sides = static_cast<float>(corners.size() - 1);
    return drawnBy([&](float t) {
        const size_t i = std::min(static_cast<size_t>(t * sides), corners.size() - 2);
        return glm::mix(corners[i], corners[i + 1], t * sides - static_cast<float>(i));
    }, static_cast<int>(40.0f * sides), shaking, seed);
}

inline std::vector<DrawnShape> drawnShapes()
{
    constexpr float kTurn = 6.28318531f;
    const auto round = [](float radius, float from, float turns, const glm::vec2& middle) {
        return [=](float t) { return middle + radius * glm::vec2(std::cos(kTurn * (from + turns * t)), std::sin(kTurn * (from + turns * t))); };
    };
    std::vector<DrawnShape> shapes;
    const auto add = [&](const char* name, sketch::Line line, bool good = true) { shapes.push_back({name, std::move(line), good}); };

    add("circle", drawnBy(round(105.0f, 0.1f, 0.97f, {10.0f, 5.0f}), 160, 0.8f));
    add("shaky circle", drawnBy(round(95.0f, 0.4f, 0.95f, {-20.0f, 10.0f}), 200, 2.2f));
    add("overshot", drawnBy([](float t) { return (90.0f + 12.0f * t) * glm::vec2(std::cos(kTurn * 1.12f * t), std::sin(kTurn * 1.12f * t)); }, 200, 0.8f));
    add("open ring", drawnBy(round(110.0f, 0.0f, 0.68f, {0.0f, 0.0f}), 150, 0.8f));
    add("bean", drawnBy([](float t) {
        const float a = kTurn * 0.98f * t;
        return (100.0f + 30.0f * std::cos(2.0f * a) + 18.0f * std::sin(3.0f * a)) * glm::vec2(1.4f * std::cos(a), std::sin(a));
    }, 200, 1.0f));
    add("heart", drawnBy([](float t) {
        const float a = kTurn * 0.985f * t;
        return glm::vec2(6.4f * 16.0f * std::pow(std::sin(a), 3.0f), -6.4f * (13.0f * std::cos(a) - 5.0f * std::cos(2.0f * a) - 2.0f * std::cos(3.0f * a) - std::cos(4.0f * a)));
    }, 200, 0.9f));
    add("figure of eight", drawnBy([](float t) { return glm::vec2(150.0f * std::sin(kTurn * 0.98f * t), 85.0f * std::sin(2.0f * kTurn * 0.98f * t)); }, 220, 0.9f));
    add("clover", drawnBy([](float t) {
        const float a = kTurn * 0.99f * t;
        return (75.0f + 60.0f * std::cos(3.0f * a)) * glm::vec2(1.2f * std::cos(2.0f * a), std::sin(2.0f * a));
    }, 320, 0.8f));
    add("spiral", drawnBy([](float t) { return (150.0f - 112.0f * t) * glm::vec2(std::cos(kTurn * 2.6f * t), std::sin(kTurn * 2.6f * t)); }, 320, 0.9f));
    add("tight spiral", drawnBy([](float t) { return (110.0f - 100.0f * t) * glm::vec2(std::cos(kTurn * 6.0f * t), std::sin(kTurn * 6.0f * t)); }, 400, 0.6f));
    add("box", drawnAlong({{-130, -80}, {130, -80}, {130, 85}, {-130, 85}, {-128, -76}}, 0.9f));
    add("star", drawnAlong({{0, -130}, {76, 105}, {-124, -40}, {124, -40}, {-76, 105}, {-4, -124}}, 0.9f));
    add("straight line", drawnAlong({{-140, 60}, {130, 40}}, 0.9f));
    add("there and back", drawnAlong({{-140, 60}, {130, 40}, {-130, 56}}, 1.2f));
    add("back and forth", drawnAlong({{-120, 20}, {120, 30}, {-110, 24}, {115, 20}, {-120, 30}, {100, 26}}, 1.6f));
    add("corner", drawnAlong({{-120, -90}, {-110, 90}, {130, 95}}, 0.9f));
    add("wave", drawnBy([](float t) { return glm::vec2(-190.0f + 380.0f * t, 45.0f * std::sin(3.0f * kTurn * t)); }, 220, 0.9f));
    add("zigzag", drawnAlong({{-150, -60}, {-110, 60}, {-70, -60}, {-30, 60}, {10, -60}, {50, 60}, {90, -60}, {130, 60}}, 0.9f));
    add("curls", drawnBy([](float t) {
        const float a = 5.0f * kTurn * t;
        return glm::vec2(-150.0f + 300.0f * t + 32.0f * std::sin(a), 40.0f - 32.0f * std::cos(a));
    }, 300, 0.6f));
    add("three times round", drawnBy([](float t) { return (100.0f + 7.0f * std::sin(9.0f * t)) * glm::vec2(1.2f * std::cos(kTurn * 3.1f * t), std::sin(kTurn * 3.1f * t)); }, 400, 1.0f));
    add("scribble", drawnBy([](float t) {
        return glm::vec2(120.0f * std::sin(31.0f * t) + 40.0f * std::sin(73.0f * t), 80.0f * std::sin(43.0f * t + 1.0f) + 35.0f * std::cos(91.0f * t));
    }, 500, 1.0f));
    add("hatching", drawnAlong({{-100, -70}, {-90, 70}, {-80, -70}, {-68, 72}, {-60, -66}, {-50, 70}, {-38, -70}, {-30, 70}, {-20, -68}, {-10, 70}, {0, -70}}, 1.0f));
    add("outside", drawnBy(round(330.0f, 0.2f, 0.98f, {60.0f, -20.0f}), 220, 1.0f));
    add("through the islands", drawnAlong({{-190, 30}, {-112, 30}, {0, 4}, {165, 72}, {180, -60}, {70, -170}, {-190, -120}, {-200, 20}}, 0.9f));
    add("small ring", drawnBy(round(18.0f, 0.0f, 0.98f, {120.0f, -60.0f}), 60, 0.3f));
    add("short line", drawnAlong({{10, 10}, {60, 20}}, 0.3f), false);
    add("dot", sketch::Line(20, glm::vec2(30.0f, 40.0f)), false);
    add("nothing", {}, false);
    return shapes;
}

// The ray under a mouse that stands over this place of the map.
inline Ray rayDown(const glm::vec2& place)
{
    return {{place.x, 300.0f, place.y}, {0.0f, -1.0f, 0.0f}};
}

// Draws the line as the mouse does, one point per step, and lifts the pen at its end.
// Returns whether it has become the track of the world.
inline bool drawWith(SketchTool& tool, World& world, const sketch::Line& line)
{
    constexpr float kStep = 1.0f / 60.0f;
    for (const glm::vec2& place : line) {
        world.time += kStep;
        if (tool.update(world, rayDown(place), true)) // the pen is empty
            return true;
    }
    world.time += kStep;
    return tool.update(world, rayDown(line.empty() ? glm::vec2(0.0f) : line.back()), false);
}
