// Undo history and picking in the top view: editor logic without a window.
#include "check.h"
#include "core/Assets.h"
#include "ui/TrackOverlay.h"
#include "world/TrackHistory.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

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

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testHistory();
    testTopViewPicking();
    return 0;
}
