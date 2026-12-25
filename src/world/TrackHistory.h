#pragma once

#include "world/Track.h"

#include <vector>

// Undo and redo for a track. Whole states are kept: even a long track has only a few kilobytes
// of control points, and no kind of edit can be forgotten.
class TrackHistory {
public:
    explicit TrackHistory(const Track& track) { m_states.push_back(stateOf(track)); }

    // Adds a step when the track differs from the current state. Call it whenever no edit is in
    // progress, so that a drag becomes a single step.
    void commit(const Track& track);

    bool canUndo() const { return m_current > 0; }
    bool canRedo() const { return m_current + 1 < m_states.size(); }
    // Return the control point that the step was about, or -1 when it changed several.
    int undo(Track& track);
    int redo(Track& track);

private:
    struct State {
        std::vector<ControlPoint> points;
        CurveType type = CurveType::BSpline;
    };
    static State stateOf(const Track& track) { return {track.points(), track.curveType()}; }
    static bool same(const State& a, const State& b);
    int restore(Track& track, size_t index);

    std::vector<State> m_states;
    size_t m_current = 0;
    unsigned m_revision = 0; // of the track when it was last compared
};
