// Undo history, picking in the top view and the benchmark's report: editor logic without a window.
#include "app/Benchmark.h"
#include "check.h"
#include "core/Assets.h"
#include "core/Picking.h"
#include "game/Terrain.h"
#include "ui/TrackOverlay.h"
#include "world/TrackHistory.h"
#include "world/World.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace {

bool same(const Track& a, const Track& b)
{
    return a.curveType() == b.curveType() &&
           std::equal(a.points().begin(), a.points().end(), b.points().begin(), b.points().end(),
                      [](const ControlPoint& p, const ControlPoint& q) { return p.position == q.position && p.up == q.up; });
}

void moveTo(Track& track, int index, const glm::vec3& position)
{
    ControlPoint point = track.points()[static_cast<size_t>(index)];
    point.position = position;
    track.setPoint(index, point);
}

void testHistory()
{
    Track track;
    TrackHistory history(track);
    CHECK(!history.canUndo() && !history.canRedo());
    const Track start = track;

    // Many small moves without a commit in between are one step, as in a drag.
    for (int i = 1; i <= 20; ++i)
        moveTo(track, 2, {-50.0f, 5.0f, static_cast<float>(i)});
    history.commit(track);
    const Track moved = track;
    track.insertAfter(0);
    history.commit(track);
    const Track added = track;
    track.setCurveType(CurveType::Cardinal);
    history.commit(track);
    const Track changed = track;
    history.commit(track); // nothing new
    track.setCurveType(CurveType::Linear);
    track.setCurveType(CurveType::Cardinal); // back again: also nothing new
    history.commit(track);

    CHECK(history.undo(track) == -1 && same(track, added));
    CHECK(history.undo(track) == -1 && same(track, moved)); // the added point is gone
    CHECK(history.undo(track) == 2 && same(track, start));
    CHECK(!history.canUndo() && history.undo(track) == -1 && same(track, start));
    CHECK(history.redo(track) == 2 && same(track, moved));
    CHECK(history.redo(track) == 1 && same(track, added)); // the point that came back
    CHECK(history.redo(track) == -1 && same(track, changed));
    CHECK(!history.canRedo() && history.redo(track) == -1);

    // An edit that was not committed yet is not lost, and a new edit ends the redo chain.
    history.undo(track);
    moveTo(track, 0, {1.0f, 2.0f, 3.0f});
    CHECK(history.undo(track) == 0 && same(track, added));
    CHECK(history.redo(track) == 0 && track.points()[0].position == glm::vec3(1.0f, 2.0f, 3.0f));
    CHECK(!history.canRedo());

    // Whole tracks, as after a load or a reset; the last point can be added and removed too.
    track.reset();
    history.commit(track);
    CHECK(history.undo(track) == -1 && track.points().size() == 5);
    const int last = track.insertAfter(4);
    history.commit(track);
    CHECK(last == 5 && history.undo(track) == -1 && history.redo(track) == 5);

    for (int i = 0; i < 1000; ++i) {
        moveTo(track, 1, {0.0f, 5.0f, static_cast<float>(i)});
        history.commit(track);
    }
    int steps = 0;
    while (history.canUndo()) {
        history.undo(track);
        ++steps;
    }
    CHECK(steps > 100 && steps < 1000);
}

PassView topView(float halfHeight)
{
    PassView view;
    view.view = glm::lookAt(glm::vec3(0.0f, 200.0f, 0.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
    view.projection = glm::ortho(-halfHeight * 1.5f, halfHeight * 1.5f, -halfHeight, halfHeight, 1.0f, 260.0f);
    return view;
}

// The discs keep their size on screen, and the one that is drawn on top is picked first.
void testTopViewPicking()
{
    const glm::vec2 size(900.0f, 600.0f);
    Track track;
    track.setPoints({{{0.0f, 5.0f, 0.0f}}, {{40.0f, 20.0f, 0.0f}}, {{40.5f, 60.0f, 0.0f}}, {{0.0f, 5.0f, -40.0f}}});
    for (const float halfHeight : {50.0f, 200.0f}) {
        const PassView view = topView(halfHeight);
        const float pixelsPerUnit = 300.0f / halfHeight;
        const auto at = [&](float x, float z, float dx) { return size * 0.5f + pixelsPerUnit * glm::vec2(x, z) + glm::vec2(dx, 0.0f); };
        const auto pick = [&](const glm::vec2& mouse, int selected) { return TrackOverlay::pointsAt(mouse, track, view, size, selected); };
        CHECK((pick(at(0.0f, 0.0f, -10.5f), -1) == std::vector<int>{0}));
        CHECK(pick(at(0.0f, 0.0f, -11.5f), -1).empty());
        CHECK((pick(at(0.0f, 0.0f, -13.5f), 0) == std::vector<int>{0})); // the selected one is drawn larger
        CHECK(pick(at(0.0f, 0.0f, -14.5f), 0).empty());
        CHECK((pick(at(40.2f, 0.0f, 0.0f), -1) == std::vector<int>{2, 1})); // the higher point covers the lower one
        CHECK((pick(at(40.2f, 0.0f, 0.0f), 1) == std::vector<int>{1, 2}));
    }
}

// The line of the top view runs through under the train, and every piece of it is drawn.
void testTopViewLine()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // there is no window that would load a font
    const glm::vec2 size(io.DisplaySize.x, io.DisplaySize.y);
    PassView view;
    view.view = glm::lookAt(glm::vec3(0.0f, 200.0f, 0.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
    view.projection = glm::ortho(-240.0f, 240.0f, -135.0f, 135.0f, 1.0f, 260.0f);
    WorldViewSettings settings;
    settings.controlPoints = false;

    World world;
    world.train.setCarCount(1); // the coaches have the colour of the line
    TrackOverlay overlay;
    for (const char* name : {"archipelago", "figure8", "corkscrew"}) {
        world.track.load(assetPath(std::string("tracks/") + name + ".txt"));
        for (const float place : {0.0f, 0.35f, 0.8f}) {
            world.train.place(world.track, place * world.track.length());
            ImGui::NewFrame();
            overlay.drawTop(world, view, size, settings, SampleMarks());
            std::vector<glm::vec2> line;
            for (const ImDrawVert& v : ImGui::GetBackgroundDrawList()->VtxBuffer) {
                if (v.col == IM_COL32(255, 244, 222, 255))
                    line.push_back({v.pos.x, v.pos.y});
            }
            for (float s = 0.0f; s < world.track.length(); s += 1.0f) {
                const auto p = toScreen(world.track.frameAt(s).position, size, view.view, view.projection);
                CHECK(p && std::any_of(line.begin(), line.end(), [&](const glm::vec2& q) { return glm::distance(q, *p) < 6.0f; }));
            }
            ImGui::EndFrame();
        }
    }
    ImGui::DestroyContext();
}

void testBenchmark()
{
    const World world;
    const Terrain terrain(world.sites);
    for (int i = 0; i < 400; ++i) {
        const PassView view = benchmark::cameraAt(static_cast<float>(i) / 400.0f, 16.0f / 9.0f, world.track);
        CHECK(std::isfinite(view.view[0][0]) && view.eye.y > 5.0f);
        // The second half follows the track, through the tunnel too.
        CHECK(i >= 200 || view.eye.y > terrain.height(view.eye.x, view.eye.z) + 2.0f);
    }

    CHECK(benchmark::framesPerRun(1.0, 11) == 360);
    CHECK(benchmark::framesPerRun(2000.0, 11) == 20);
    const int frames = benchmark::framesPerRun(40.0, 12);
    CHECK(40.0 * 12 * (frames + benchmark::kWarmUpFrames) <= 90000.0 && frames > 150);

    benchmark::Run on{"All tricks on", 100};
    on.gpu[0] = 4.0;
    on.drawCalls = 200.0;
    benchmark::Run off{"All tricks off", 100};
    off.gpu[0] = 6.0;
    off.triangles = 1234567.0;
    const std::string report = benchmark::report({"Some GPU", "4.1", 1280, 720}, {on, off, on});
    CHECK(report.find("Some GPU") != std::string::npos && report.find("1280 x 720") != std::string::npos);
    CHECK(report.find("+50.0 %") != std::string::npos && report.find("1234567") != std::string::npos && report.find("+0.0 %") != std::string::npos);
    // Every line of a table has the same width.
    size_t width = 0;
    for (size_t begin = 0; begin < report.size();) {
        const size_t end = report.find('\n', begin);
        const size_t length = end - begin;
        if (report[begin] != '|')
            width = 0;
        else if (width == 0)
            width = length;
        else
            CHECK(length == width);
        begin = end + 1;
    }
    on.gpu = off.gpu = {};
    CHECK(benchmark::report({"No timer", "4.1", 1, 1}, {on, off}).find('%') == std::string::npos);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testHistory();
    testTopViewPicking();
    testTopViewLine();
    testBenchmark();
    return 0;
}
