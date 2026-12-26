#include "world/TrackHistory.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace {

constexpr size_t kMaxStates = 200;

bool samePoint(const ControlPoint& a, const ControlPoint& b)
{
    return a.position == b.position && a.up == b.up;
}

// The point in `now` that was moved, turned or added; -1 for a deleted one and for larger changes.
int changedPoint(const std::vector<ControlPoint>& before, const std::vector<ControlPoint>& now)
{
    const bool added = now.size() == before.size() + 1;
    if (!added && now.size() != before.size())
        return -1;
    const auto first = std::mismatch(before.begin(), before.end(), now.begin(), samePoint).second;
    if (first == now.end())
        return -1;
    const auto rest = before.begin() + (first - now.begin()) + (added ? 0 : 1);
    return std::equal(first + 1, now.end(), rest, before.end(), samePoint) ? static_cast<int>(first - now.begin()) : -1;
}

} // namespace

bool TrackHistory::same(const State& a, const State& b)
{
    return a.type == b.type && std::equal(a.points.begin(), a.points.end(), b.points.begin(), b.points.end(), samePoint);
}

void TrackHistory::commit(const Track& track)
{
    if (track.revision() == m_revision)
        return;
    m_revision = track.revision();
    State state = stateOf(track);
    if (same(state, m_states[m_current]))
        return;
    m_states.resize(m_current + 1); // a new edit ends the redo chain
    m_states.push_back(std::move(state));
    if (m_states.size() > kMaxStates)
        m_states.erase(m_states.begin());
    m_current = m_states.size() - 1;
}

int TrackHistory::undo(Track& track)
{
    commit(track);
    return canUndo() ? restore(track, m_current - 1) : -1;
}

int TrackHistory::redo(Track& track)
{
    commit(track);
    return canRedo() ? restore(track, m_current + 1) : -1;
}

int TrackHistory::restore(Track& track, size_t index)
{
    const std::vector<ControlPoint>& before = m_states[m_current].points;
    m_current = index;
    const State& state = m_states[index];
    track.setCurveType(state.type);
    track.setPoints(state.points);
    m_revision = track.revision();
    return changedPoint(before, state.points);
}
