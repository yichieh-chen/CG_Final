#include "world/SketchTrack.h"

#include "world/CurveFit.h"
#include "world/TrackMesh.h"
#include "world/TrackSupports.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace sketch {

namespace {

constexpr float kLowest = 12.0f;     // of the rails: above every wave
constexpr float kHighest = 85.0f;
constexpr float kHillRise = 0.30f;   // of the hills, per unit of the way
constexpr float kMostRise = 0.40f;   // of the ramps to a bridge or over an island
constexpr float kHighHill = 13.0f;   // half the height of the highest hill
constexpr float kClearance = 17.5f;  // from rail to rail: a train with its gun up, and what lies under the upper track
constexpr float kNear = 11.0f;       // on the map: two trains side by side do not have room
constexpr float kOwnTrack = 60.0f;   // along the track that belongs to one place
constexpr size_t kSoft = 4;          // points to either side over which corners of the profile are evened out

using Row = std::vector<float>; // a height for every point of a loop

// The lowest row above this one that rises and falls no faster than the slope, in height per step.
Row gentleAbove(Row row, float slope)
{
    const size_t n = row.size();
    for (size_t k = 1; k < 2 * n; ++k)
        row[k % n] = std::max(row[k % n], row[k - 1 < n ? k - 1 : k - 1 - n] - slope);
    for (size_t k = 2 * n - 1; k-- > 0;)
        row[k % n] = std::max(row[k % n], row[(k + 1) % n] - slope);
    return row;
}

Row gentleBelow(Row row, float slope)
{
    for (float& h : row)
        h = -h;
    row = gentleAbove(std::move(row), slope);
    for (float& h : row)
        h = -h;
    return row;
}

// Over all places within reach of each one: the highest value, or the mean.
Row widest(const Row& row)
{
    const size_t n = row.size();
    Row result = row;
    for (size_t i = 0; i < n; ++i) {
        for (size_t k = 1; k <= kSoft; ++k)
            result[i] = std::max(result[i], std::max(row[(i + k) % n], row[(i + n - k) % n]));
    }
    return result;
}

Row evened(const Row& row)
{
    const size_t n = row.size();
    Row result = row;
    for (size_t i = 0; i < n; ++i) {
        for (size_t k = 1; k <= kSoft; ++k)
            result[i] += row[(i + k) % n] + row[(i + n - k) % n];
        result[i] /= static_cast<float>(2 * kSoft + 1);
    }
    return result;
}

// Where a loop crosses or touches itself: pairs of places that are too close for two trains at one height.
struct Meeting {
    std::vector<std::pair<size_t, size_t>> pairs;
    bool secondOnTop = false;
};

// Nothing when a stretch would have to go over itself.
std::optional<std::vector<Meeting>> meetingsOf(const Line& loop)
{
    const size_t n = loop.size();
    const size_t own = static_cast<size_t>(kOwnTrack / kStep);
    enum : char { Free, Near, Taken, Mirrored };
    std::vector<char> state(n * n, Free);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + own; j < n && j - i + own <= n; ++j) {
            if (glm::distance(loop[i], loop[j]) < kNear)
                state[i * n + j] = state[j * n + i] = Near;
        }
    }
    std::vector<Meeting> result;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            if (state[i * n + j] != Near)
                continue;
            Meeting meeting;
            meeting.pairs.push_back({i, j});
            state[i * n + j] = Taken;
            for (size_t k = 0; k < meeting.pairs.size(); ++k) {
                const auto [a, b] = meeting.pairs[k];
                if (state[b * n + a] == Taken)
                    return std::nullopt;
                state[b * n + a] = Mirrored;
                for (size_t da : {n - 1, size_t(0), size_t(1)}) {
                    for (size_t db : {n - 1, size_t(0), size_t(1)}) {
                        const size_t next = (a + da) % n * n + (b + db) % n;
                        if (state[next] == Near) {
                            state[next] = Taken;
                            meeting.pairs.push_back({(a + da) % n, (b + db) % n});
                        }
                    }
                }
            }
            for (const auto& [a, b] : meeting.pairs) // the next ones are others
                state[a * n + b] = Mirrored;
            result.push_back(std::move(meeting));
        }
    }
    return result;
}

// The heights of a loop: hills like slow waves, lifted or pressed down by as little as islands and
// crossings need. All bounds spread along the loop with a limited slope and are widened by the
// reach of the evening out at the end, so that it breaks none of them.
class Profile {
public:
    Profile(const Line& loop, const Map& map, std::vector<Meeting> meetings) : m_loop(loop), m_meetings(std::move(meetings))
    {
        m_step = lengthOf(loop, true) / static_cast<float>(loop.size());
        readGround(map);
    }

    std::optional<Row> best(); // nothing when the crossings are too many or too close to each other

private:
    struct Attempt {
        Row heights;
        float cost = 0.0f;
        bool solved = false;
    };

    void readGround(const Map& map);
    Row hills(int count, float phase) const;
    Attempt attempt(const Row& base) const;
    Attempt withFewestDetours(const Row& base);

    const Line& m_loop;
    std::vector<Meeting> m_meetings;
    float m_step = 0.0f;
    Row m_floor;
    Row m_ceiling;
};

void Profile::readGround(const Map& map)
{
    constexpr float kThrough = kLowest + 5.0f; // so much ground is a roof for a tunnel, see Earthworks
    constexpr float kPeak = kLowest + 7.5f;
    constexpr float kLongEnough = 14.0f;
    constexpr float kOver = 6.0f; // from the ground to the rails, where there is no tunnel
    const size_t n = m_loop.size();
    m_floor.assign(n, kLowest);
    m_ceiling.assign(n, kHighest);
    Row land(n);
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 along = m_loop[(i + 1) % n] - m_loop[(i + n - 1) % n];
        const glm::vec2 side = 5.0f / std::max(glm::length(along), 1e-3f) * glm::vec2(-along.y, along.x);
        land[i] = std::max(map.height(m_loop[i]), std::max(map.height(m_loop[i] + side), map.height(m_loop[i] - side)));
    }
    const auto dry = [&](size_t i) { return land[i % n] > 0.0f; };
    size_t start = 0;
    while (start < n && dry(start))
        ++start;
    for (size_t k = 0; k < n; ++k) {
        if (!dry(start + k))
            continue;
        size_t end = k, high = 0;
        float peak = 0.0f;
        for (; end < n && dry(start + end); ++end) {
            high += land[(start + end) % n] > kThrough;
            peak = std::max(peak, land[(start + end) % n]);
        }
        const bool tunnel = peak > kPeak && static_cast<float>(high) * m_step > kLongEnough;
        for (; k < end; ++k) {
            const size_t i = (start + k) % n;
            if (tunnel)
                m_ceiling[i] = kLowest;
            else
                m_floor[i] = std::max(kLowest, land[i] + kOver);
        }
    }
    m_floor = widest(m_floor);
    for (float& h : m_ceiling)
        h = -h;
    m_ceiling = widest(m_ceiling);
    for (float& h : m_ceiling)
        h = -h;
    m_ceiling = gentleBelow(m_ceiling, kMostRise * m_step);
}

Row Profile::hills(int count, float phase) const
{
    const size_t n = m_loop.size();
    const float turns = glm::two_pi<float>() * static_cast<float>(count);
    const float half = std::min(kHillRise * m_step * static_cast<float>(n) / turns, kHighHill);
    Row row(n);
    for (size_t i = 0; i < n; ++i) {
        const float x = static_cast<float>(i) / static_cast<float>(n);
        const float size = half * (0.8f + 0.2f * std::cos(glm::two_pi<float>() * x + phase)); // not all of the same height
        row[i] = kLowest + size * (1.0f - std::cos(turns * x + phase));
    }
    return row;
}

Profile::Attempt Profile::attempt(const Row& base) const
{
    const size_t n = base.size();
    Row floor = m_floor;
    Attempt result;
    for (int round = 0; round < 12 && !result.solved; ++round) {
        result.heights = gentleAbove(floor, kMostRise * m_step);
        for (size_t i = 0; i < n; ++i)
            result.heights[i] = std::max(result.heights[i], std::min(base[i], m_ceiling[i]));
        const Row highest = widest(result.heights);
        Row needed(n, 0.0f);
        for (const Meeting& meeting : m_meetings) {
            for (auto [upper, lower] : meeting.pairs) {
                if (meeting.secondOnTop)
                    std::swap(upper, lower);
                needed[upper] = std::max(needed[upper], highest[lower] + kClearance);
            }
        }
        needed = widest(needed);
        if (*std::max_element(needed.begin(), needed.end()) > kHighest)
            break; // two parts lift each other again and again
        result.solved = true;
        for (size_t i = 0; i < n; ++i) {
            if (needed[i] > result.heights[i] + 0.01f) {
                floor[i] = needed[i];
                result.solved = false;
            }
        }
    }
    for (size_t i = 0; i < n; ++i)
        result.cost += (std::abs(result.heights[i] - base[i]) + std::max(result.heights[i] - 45.0f, 0.0f)) / static_cast<float>(n);
    if (!result.solved)
        result.cost += 100.0f;
    return result;
}

// At every crossing the part that is higher anyway begins on top. Then each one tries the other way.
Profile::Attempt Profile::withFewestDetours(const Row& base)
{
    for (Meeting& meeting : m_meetings) {
        float above = 0.0f;
        for (const auto& [a, b] : meeting.pairs)
            above += base[b] - base[a];
        meeting.secondOnTop = above > 0.0f;
    }
    Attempt best = attempt(base);
    for (bool better = true; better;) {
        better = false;
        for (Meeting& meeting : m_meetings) {
            meeting.secondOnTop = !meeting.secondOnTop;
            Attempt other = attempt(base);
            if (other.cost < best.cost - 0.01f) {
                best = std::move(other);
                better = true;
            } else {
                meeting.secondOnTop = !meeting.secondOnTop;
            }
        }
    }
    return best;
}

std::optional<Row> Profile::best()
{
    constexpr float kHillLength = 190.0f;
    constexpr int kPhases = 8;
    const float length = m_step * static_cast<float>(m_loop.size());
    const int usual = std::max(static_cast<int>(std::lround(length / kHillLength)), 1);
    Attempt best;
    best.cost = std::numeric_limits<float>::max();
    for (const int count : {usual, usual + 1, std::max(usual - 1, 1)}) {
        for (int k = 0; k < kPhases && !(best.solved && count != usual); ++k) {
            const Row base = hills(count, glm::two_pi<float>() * static_cast<float>(k) / static_cast<float>(kPhases));
            Attempt now = withFewestDetours(base);
            now.cost += 0.01f * base.front(); // the train starts low
            if (now.cost < best.cost)
                best = std::move(now);
        }
    }
    if (!best.solved || *std::max_element(best.heights.begin(), best.heights.end()) > kHighest)
        return std::nullopt;
    return evened(best.heights);
}

// Whether a train can ride there: no part runs into another one, and nothing is too low, steep or tight.
bool rideable(const Track& track)
{
    constexpr float kSpacing = 3.0f;
    constexpr float kSteep = 0.5f; // vertical part of the direction
    constexpr float kTight = 13.0f; // radius
    const int count = evenCount(track.length(), kSpacing);
    const float spacing = track.length() / static_cast<float>(count);
    std::vector<Frame> frames;
    for (int i = 0; i < count; ++i)
        frames.push_back(track.frameAt(spacing * static_cast<float>(i)));
    const size_t n = frames.size();
    for (size_t i = 0; i < n; ++i) {
        const Frame& f = frames[i];
        const float turn = glm::distance(f.tangent, frames[(i + 1) % n].tangent);
        if (f.position.y < kLowest - 2.0f || std::abs(f.tangent.y) > kSteep || turn * kTight > spacing)
            return false;
    }
    const std::vector<ClearSpace> rooms = trainRooms(frames, spacing);
    const auto own = static_cast<size_t>(0.7f * kOwnTrack / spacing);
    for (size_t i = 0; i < n; ++i) {
        const Frame& f = frames[i];
        for (size_t j = 0; j < n; ++j) {
            const size_t apart = i > j ? i - j : j - i;
            const glm::vec2 gap(f.position.x - frames[j].position.x, f.position.z - frames[j].position.z);
            if (std::min(apart, n - apart) < own || glm::dot(gap, gap) > 200.0f)
                continue;
            for (const float height : {-1.8f, 3.0f}) { // the ties with their beams, and the middle of a car
                const glm::vec3 middle = f.position + height * f.up;
                if (rooms[j].meets(middle - 4.3f * f.right, middle + 4.3f * f.right, 0.7f))
                    return false;
            }
        }
    }
    return true;
}

// Tracks lean into their bends, but less than a real one would at this speed.
void bank(std::vector<ControlPoint>& points)
{
    constexpr float kLean = 9.0f; // radians times the radius of the bend
    constexpr float kMost = 0.28f;
    Track track;
    track.setPoints(points);
    for (size_t i = 0; i < points.size(); ++i) {
        const float place = track.arcLengthAt(static_cast<float>(i));
        constexpr float kAround = 8.0f;
        glm::vec3 inwards = (track.frameAt(place + kAround).tangent - track.frameAt(place - kAround).tangent) / (2.0f * kAround);
        inwards.y = 0.0f;
        const float bend = glm::length(inwards);
        if (bend < 1e-4f)
            continue;
        const float angle = std::min(kLean * bend, kMost);
        points[i].up = std::cos(angle) * glm::vec3(0.0f, 1.0f, 0.0f) + std::sin(angle) / bend * inwards;
    }
}

// Nothing when no train could ride there.
std::vector<ControlPoint> trackOn(const Line& loop, const Map& map)
{
    constexpr float kTolerance = 1.6f;
    constexpr float kLowestPoint = 5.0f; // few points have to swing far for a hill, but nobody can grab one under water
    constexpr int kLeast = 6;
    if (loop.empty() || lengthOf(loop, true) > map.longest)
        return {};
    std::optional<std::vector<Meeting>> meetings = meetingsOf(loop);
    constexpr size_t kTooMany = 8;
    if (!meetings || meetings->size() > kTooMany)
        return {};
    const std::optional<Row> heights = Profile(loop, map, std::move(*meetings)).best();
    if (!heights)
        return {};
    std::vector<glm::vec3> line;
    for (size_t i = 0; i < loop.size(); ++i)
        line.push_back({loop[i].x, (*heights)[i], loop[i].y});
    for (float tolerance = kTolerance; tolerance > 0.3f; tolerance *= 0.6f) { // the closer, the more points to drag
        const CurveFit fit = fitClosedBSpline(line, tolerance, kLeast, map.mostPoints);
        std::vector<ControlPoint> points;
        for (const glm::vec3& p : fit.controls)
            points.push_back({map.reach > kReach ? glm::max(p, glm::vec3(-map.reach - 40.0f, kLowestPoint, -map.reach - 40.0f)) : Track::clampToEditArea({p.x, std::max(p.y, kLowestPoint), p.z})});
        bank(points);
        Track track;
        track.setPoints(points);
        if (rideable(track))
            return points;
        if (fit.worst > tolerance)
            break;
    }
    return {};
}

glm::vec2 extentOf(const Line& line)
{
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const glm::vec2& p : line) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return hi - lo;
}

// A loop that is too short for a train grows around its middle, and stays on the map.
Line bigEnough(Line loop, float reach)
{
    constexpr float kLeast = 240.0f;
    const float grow = kLeast / std::max(lengthOf(loop, true), 1.0f);
    if (grow <= 1.0f)
        return loop;
    glm::vec2 middle(0.0f);
    for (const glm::vec2& p : loop)
        middle += p / static_cast<float>(loop.size());
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (glm::vec2& p : loop) {
        p = middle + grow * (p - middle);
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const glm::vec2 shift = glm::max(-reach - lo, glm::vec2(0.0f)) + glm::min(reach - hi, glm::vec2(0.0f));
    for (glm::vec2& p : loop)
        p += shift;
    return loop;
}

} // namespace

Result trackAlong(const Line& stroke, const Map& map)
{
    constexpr float kShortest = 80.0f;
    constexpr float kSmallest = 30.0f;
    constexpr float kKnot = 45.0f; // a curl that is no more than a slip of the hand
    constexpr float kFaithful = 0.6f; // of the line has to be left
    constexpr size_t kMostCrossings = 12; // some of them vanish with the tightest bends
    const Line line = cleaned(stroke, map.reach);
    if (lengthOf(line, false) < kShortest || glm::length(extentOf(line)) < kSmallest)
        return {{}, "Too short! Draw a big loop."};

    // Around the lighthouses if that is possible.
    const auto build = [&](const Line& loop) {
        const Line big = bigEnough(loop, map.reach);
        const bool atTower = std::any_of(map.towers.begin(), map.towers.end(), [&](const Post& tower) {
            return std::any_of(big.begin(), big.end(), [&](const glm::vec2& p) { return glm::distance(p, tower.place) < tower.radius + kBend; });
        });
        const std::vector<ControlPoint> points = trackOn(rounded(big, map.towers, map.reach), map);
        return points.empty() && atTower ? trackOn(rounded(big, {}, map.reach), map) : points;
    };
    const Closing closing = closed(line);
    Line loop = closing.drawn;
    loop.insert(loop.end(), closing.added.begin(), closing.added.end());
    loop = withoutCurls(std::move(loop), kKnot);
    const float whole = lengthOf(loop, true);
    while (lengthOf(loop, true) > kFaithful * whole) {
        const std::vector<Cross> all = crossings(loop);
        if (all.size() <= kMostCrossings && lengthOf(loop, true) < 1.15f * map.longest) { // rounding makes it shorter
            Result result{build(loop), ""};
            if (!result.points.empty())
                return result;
        }
        // Without its shortest curl it may be a track.
        size_t shortest = loop.size();
        for (const Cross& c : all)
            shortest = std::min(shortest, std::min(c.second - c.first, loop.size() - (c.second - c.first)));
        if (shortest == loop.size())
            break;
        loop = withoutCurls(std::move(loop), kStep * (static_cast<float>(shortest) + 1.5f));
    }
    for (const Line& around : {silhouette(closing.drawn), hull(line)}) {
        Result result{build(around), "What a tangle! The track goes around it."};
        if (!result.points.empty())
            return result;
    }
    return {{}, "That is too wild. Draw one big loop."};
}

} // namespace sketch
