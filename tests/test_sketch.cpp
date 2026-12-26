// Drawing a track with the mouse: every line gives a track that a train can ride, or says what to do.
#include "check.h"
#include "core/Assets.h"
#include "drawn_shapes.h"
#include "world/TrackHistory.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr float kDt = 1.0f / 60.0f;

bool samePoints(const std::vector<ControlPoint>& a, const std::vector<ControlPoint>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ControlPoint& p, const ControlPoint& q) { return p.position == q.position && p.up == q.up; });
}

glm::vec2 onMap(const glm::vec3& p)
{
    return {p.x, p.z};
}

// Above the waves, on the map, without steep parts and sharp bends, and with room for one train over the other.
void checkTrack(const std::string& name, const Track& track)
{
    constexpr float kLowest = 10.0f, kSteepest = 0.5f, kTightest = 12.0f;
    constexpr float kTrainHeight = 14.5f, kTrainWidth = 8.3f; // with raised hands, and what lies under the rails
    CHECK(track.points().size() >= 6 && track.points().size() <= 40);
    for (const ControlPoint& point : track.points()) {
        CHECK(point.position == Track::clampToEditArea(point.position) && point.position.y >= 5.0f); // where it can be dragged
        CHECK(std::abs(glm::length(point.up) - 1.0f) < 1e-3f);
    }
    const auto count = static_cast<size_t>(track.length() / 1.5f);
    const float step = track.length() / static_cast<float>(count);
    std::vector<Frame> frames;
    for (size_t i = 0; i < count; ++i)
        frames.push_back(track.frameAt(step * static_cast<float>(i)));
    float lowest = 1e9f, steepest = 0.0f, tightest = 1e9f, clearance = 1e9f;
    for (size_t i = 0; i < count; ++i) {
        const Frame& f = frames[i];
        lowest = std::min(lowest, f.position.y);
        steepest = std::max(steepest, std::abs(f.tangent.y));
        tightest = std::min(tightest, 4.0f * step / std::max(glm::distance(f.tangent, frames[(i + 4) % count].tangent), 1e-4f));
        for (size_t j = i + static_cast<size_t>(42.0f / step); j < count && static_cast<float>(count - (j - i)) * step > 42.0f; ++j) {
            if (glm::distance(onMap(f.position), onMap(frames[j].position)) < kTrainWidth)
                clearance = std::min(clearance, std::abs(f.position.y - frames[j].position.y));
        }
    }
    std::printf("%-20s %2d points, length %4.0f, lowest %4.1f, steepest %.2f, tightest bend %4.1f, clearance %.1f\n", name.c_str(), static_cast<int>(track.points().size()),
                static_cast<double>(track.length()), static_cast<double>(lowest), static_cast<double>(steepest), static_cast<double>(tightest), static_cast<double>(std::min(clearance, 99.0f)));
    CHECK(track.length() > 180.0f);
    CHECK(lowest >= kLowest);
    CHECK(steepest <= kSteepest);
    CHECK(tightest >= kTightest);
    CHECK(clearance >= kTrainHeight);
}

// With gravity, the train gets once around in a reasonable time.
void checkRide(const Track& track)
{
    Train train;
    train.usePhysics = true;
    train.running = true;
    train.place(track, 0.0f);
    float way = 0.0f, seconds = 0.0f;
    for (; way < track.length() && seconds < 200.0f; seconds += kDt) {
        train.update(track, kDt);
        way += kDt * train.speed();
    }
    CHECK(way / seconds > 10.0f);
}

void testShapes(World world)
{
    SketchTool tool;
    CHECK(!tool.active() && !tool.hidesTrack());
    for (const DrawnShape& shape : drawnShapes()) {
        const std::vector<ControlPoint> before = world.track.points();
        tool.start(world);
        CHECK(tool.active() && tool.hidesTrack() && tool.message().empty());
        const bool drawn = drawWith(tool, world, shape.line);
        if (!drawn) { // the pen waits for another line
            std::printf("%-20s %s\n", shape.name.c_str(), tool.message().c_str());
            CHECK(!shape.good && samePoints(world.track.points(), before));
            CHECK(tool.active() && !tool.flowing() && (!tool.message().empty() || shape.line.empty()));
            continue;
        }
        CHECK(world.track.curveType() == CurveType::BSpline);
        checkTrack(shape.name, world.track);
        checkRide(world.track);

        // The show takes less than a second. The points come up when the ink is the track.
        CHECK(tool.flowing() && tool.hidesTrack() && !tool.takeFinished());
        const std::vector<ControlPoint> track = world.track.points();
        float seconds = 0.0f, shown = 0.0f;
        for (; tool.active(); seconds += kDt) {
            world.time += kDt;
            CHECK(!tool.update(world, rayDown({200.0f, 0.0f}), true)); // the mouse means nothing now
            CHECK(tool.pointsShown() >= shown);
            shown = tool.pointsShown();
        }
        CHECK(seconds < 1.0f && shown == 1.0f && !tool.hidesTrack());
        CHECK(tool.takeFinished() && !tool.takeFinished());
        CHECK(samePoints(world.track.points(), track));
    }
}

const sketch::Line& lineOf(const std::vector<DrawnShape>& shapes, const char* name)
{
    const auto shape = std::find_if(shapes.begin(), shapes.end(), [&](const DrawnShape& s) { return s.name == name; });
    CHECK(shape != shapes.end());
    return shape->line;
}

// A clean line is followed closely, and the train is where the pen was.
void testFaithful(World world, const std::vector<DrawnShape>& shapes)
{
    SketchTool tool;
    for (const char* name : {"circle", "bean", "heart", "figure of eight"}) {
        const sketch::Line& line = lineOf(shapes, name);
        tool.start(world);
        CHECK(drawWith(tool, world, line) && tool.message().empty());
        const Track& track = world.track;
        float sum = 0.0f, most = 0.0f;
        for (const glm::vec2& place : line) {
            float nearest = 1e9f;
            for (float s = 0.0f; s < track.length(); s += 1.0f)
                nearest = std::min(nearest, glm::distance(onMap(track.frameAt(s).position), place));
            sum += nearest / static_cast<float>(line.size());
            most = std::max(most, nearest);
        }
        const float train = glm::distance(onMap(track.frameAt(world.train.position()).position), line.back());
        std::printf("%-20s %.1f from the line on average, %.1f at most; the train %.1f from the pen\n", name, static_cast<double>(sum), static_cast<double>(most), static_cast<double>(train));
        CHECK(sum < 8.0f && most < 36.0f); // the tip of the heart is the farthest: no train gets into it
        CHECK(train < 36.0f && world.train.running);
    }
}

void testSameAgain(const std::vector<DrawnShape>& shapes)
{
    std::vector<ControlPoint> first;
    for (int time = 0; time < 2; ++time) {
        World world;
        SketchTool tool;
        tool.start(world);
        CHECK(drawWith(tool, world, lineOf(shapes, "figure of eight")));
        if (time == 0)
            first = world.track.points();
        CHECK(samePoints(world.track.points(), first));
    }
}

// One step back brings the old track exactly, and one step forward the drawn one.
void testUndo(World world, const std::vector<DrawnShape>& shapes)
{
    world.track.load(assetPath("tracks/figure8.txt"));
    world.track.setCurveType(CurveType::Cardinal);
    const std::vector<ControlPoint> old = world.track.points();
    TrackHistory history(world.track);
    SketchTool tool;
    tool.start(world);
    for (const glm::vec2& place : lineOf(shapes, "bean")) { // the editor commits in every frame
        world.time += kDt;
        history.commit(world.track);
        tool.update(world, rayDown(place), true);
    }
    CHECK(!history.canUndo());
    CHECK(tool.update(world, rayDown({0.0f, 0.0f}), false));
    const std::vector<ControlPoint> drawn = world.track.points();
    while (tool.active()) {
        world.time += kDt;
        history.commit(world.track);
        tool.update(world, rayDown({0.0f, 0.0f}), false);
    }
    history.undo(world.track);
    CHECK(samePoints(world.track.points(), old) && world.track.curveType() == CurveType::Cardinal);
    CHECK(!history.canUndo());
    history.redo(world.track);
    CHECK(samePoints(world.track.points(), drawn) && world.track.curveType() == CurveType::BSpline);
}

void testCancel(World world, const std::vector<DrawnShape>& shapes)
{
    const std::vector<ControlPoint> old = world.track.points();
    const sketch::Line& line = lineOf(shapes, "circle");
    SketchTool tool;
    tool.start(world);
    tool.cancel();
    CHECK(!tool.active());
    CHECK(!tool.update(world, rayDown(line.front()), false));

    tool.start(world);
    for (size_t i = 0; i < line.size() / 2; ++i)
        tool.update(world, rayDown(line[i]), true);
    tool.cancel();
    CHECK(!tool.active() && !tool.hidesTrack() && !tool.takeFinished());
    CHECK(samePoints(world.track.points(), old));

    // Nothing is left of it in the next line.
    tool.start(world);
    CHECK(!drawWith(tool, world, lineOf(shapes, "dot")) && !tool.message().empty());
    CHECK(drawWith(tool, world, line) && tool.message().empty());
    checkTrack("after a cancel", world.track);
}

// Nobody can break it: a pen that never stops, wild jumps, and a mouse that points into the sky.
void testWildPens(World world)
{
    SketchTool tool;
    tool.start(world);
    CHECK(drawWith(tool, world, drawnBy([](float t) { return 120.0f * glm::vec2(std::cos(300.0f * t), std::sin(300.0f * t)); }, 6000, 0.5f)));
    checkTrack("fifty rounds", world.track);
    while (tool.active()) { // the button is still down, but that does not begin another line
        world.time += kDt;
        CHECK(!tool.update(world, rayDown({world.time, 0.0f}), true));
    }
    CHECK(tool.takeFinished());

    Rng rng(5);
    for (int i = 0; i < 24; ++i) {
        const float size = rng.range(40.0f, 400.0f);
        sketch::Line line;
        for (int k = 0; k < 3 + 2 * i; ++k)
            line.push_back({rng.range(-size, size), rng.range(-size, size)});
        tool.start(world);
        CHECK(drawWith(tool, world, line));
        checkTrack("jumps", world.track);
    }

    const std::vector<ControlPoint> old = world.track.points();
    tool.start(world);
    CHECK(!tool.update(world, {{0.0f, 10.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}, true));
    CHECK(!tool.update(world, {{0.0f, 10.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}, false));
    CHECK(samePoints(world.track.points(), old));
}

// Everything is drawn in every phase, and the words have room beside the panel.
void testPictures(World world, const std::vector<DrawnShape>& shapes)
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // no texture is ever made
    for (const glm::vec2& size : {glm::vec2(1280.0f, 720.0f), glm::vec2(1920.0f, 1080.0f), glm::vec2(1024.0f, 768.0f)}) {
        io.DisplaySize = ImVec2(size.x, size.y);
        PassView view;
        view.projection = glm::ortho(-200.0f * size.x / size.y, 200.0f * size.x / size.y, -200.0f, 200.0f, 1.0f, 1000.0f);
        view.view = glm::lookAt(glm::vec3(0.0f, 500.0f, 0.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
        const float covered = 0.33f * size.x;
        SketchTool tool;
        const auto picture = [&](bool words) {
            ImGui::NewFrame();
            tool.draw(view, size, covered, words);
            const ImDrawList& list = *ImGui::GetBackgroundDrawList();
            for (const ImDrawVert& v : list.VtxBuffer)
                CHECK(std::isfinite(v.pos.x) && std::isfinite(v.pos.y));
            const int vertices = list.VtxBuffer.Size;
            ImGui::EndFrame();
            return vertices;
        };
        tool.start(world);
        CHECK(picture(true) > picture(false));
        const auto messageShown = [&](float time) {
            ImGui::NewFrame();
            tool.drawMessage(view, size, covered, time);
            const ImDrawList& list = *ImGui::GetBackgroundDrawList();
            for (const ImDrawVert& v : list.VtxBuffer)
                CHECK(v.pos.x > covered && v.pos.x < size.x && v.pos.y > 0.5f * size.y && v.pos.y < size.y);
            const bool shown = list.VtxBuffer.Size > 0;
            ImGui::EndFrame();
            return shown;
        };
        CHECK(!messageShown(world.time));
        for (const char* name : {"short line", "dot", "scribble", "circle"}) {
            const sketch::Line& line = lineOf(shapes, name);
            tool.start(world);
            for (const glm::vec2& place : line) {
                world.time += kDt;
                tool.update(world, rayDown(place), true);
            }
            picture(true);
            tool.update(world, rayDown(line.back()), false);
            CHECK(messageShown(world.time) == !tool.message().empty() && !messageShown(world.time + 10.0f));
            for (int i = 0; i < 60 && tool.active(); i += 7) {
                picture(true);
                world.time += 7.0f * kDt;
                tool.update(world, rayDown(line.back()), false);
            }
        }
    }
    ImGui::DestroyContext();
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const World world;
    const std::vector<DrawnShape> shapes = drawnShapes();
    testShapes(world);
    testFaithful(world, shapes);
    testSameAgain(shapes);
    testUndo(world, shapes);
    testCancel(world, shapes);
    testWildPens(world);
    testPictures(world, shapes);
    std::puts("sketch ok");
    return 0;
}
