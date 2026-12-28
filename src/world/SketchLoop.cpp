#include "world/SketchLoop.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace sketch {

namespace {

float cross(const glm::vec2& a, const glm::vec2& b)
{
    return a.x * b.y - a.y * b.x;
}

glm::vec2 left(const glm::vec2& v)
{
    return {-v.y, v.x};
}

glm::vec2 turned(const glm::vec2& v, float angle)
{
    return std::cos(angle) * v + std::sin(angle) * left(v);
}

glm::vec2 unit(const glm::vec2& v, const glm::vec2& otherwise)
{
    const float length = glm::length(v);
    return length > 1e-4f ? v / length : otherwise;
}

// Points at even distances, about kStep. A closed line does not repeat its first point.
Line even(const Line& line, bool closed)
{
    const float length = lengthOf(line, closed);
    if (line.empty() || length < 0.5f * kStep)
        return line.empty() ? Line() : Line{line.front()};
    const size_t steps = std::max<size_t>(static_cast<size_t>(std::lround(length / kStep)), closed ? 8 : 1);
    const float step = length / static_cast<float>(steps);
    Line result;
    float passed = 0.0f; // up to the point i
    for (size_t i = 0; i + (closed ? 0 : 1) < line.size(); ++i) {
        const glm::vec2& from = line[i];
        const glm::vec2& to = line[(i + 1) % line.size()];
        const float piece = glm::distance(from, to);
        for (float next = step * static_cast<float>(result.size()); next < passed + piece && result.size() < steps; next = step * static_cast<float>(result.size()))
            result.push_back(glm::mix(from, to, (next - passed) / piece));
        passed += piece;
    }
    if (!closed)
        result.push_back(line.back());
    return result;
}

// Of travel, over a few steps to both sides as far as the line goes.
glm::vec2 directionAt(const Line& line, size_t i)
{
    constexpr size_t kAround = 3;
    const size_t from = i > kAround ? i - kAround : 0;
    const size_t to = std::min(i + kAround, line.size() - 1);
    return unit(line[to] - line[from], {1.0f, 0.0f});
}

// The number of points after which the line only goes where it has been before.
size_t newPart(const Line& line)
{
    constexpr float kSame = 14.0f;
    size_t kept = line.size();
    size_t repeated = 0; // the last point that is passed again
    for (size_t k = line.size(); k-- > 0;) {
        size_t earlier = k;
        for (size_t m = 0; m < k && earlier == k; ++m) {
            const float apart = glm::distance(line[k], line[m]);
            const float walked = static_cast<float>(k - m) * kStep; // much more than the distance: it has turned back or gone round
            if (apart <= kSame && walked >= 2.0f * (apart + kStep))
                earlier = m;
        }
        if (earlier == k)
            break;
        repeated = std::max(repeated, earlier);
        if (repeated < k)
            kept = k;
    }
    return kept;
}

// The points near both ends where the line meets itself best: close, in the same direction and with
// little to cut away.
std::optional<std::pair<size_t, size_t>> meeting(const Line& line)
{
    const float length = static_cast<float>(line.size() - 1) * kStep;
    const float most = std::max(40.0f, 0.15f * length); // that may be cut away
    std::optional<std::pair<size_t, size_t>> best;
    float least = std::numeric_limits<float>::max();
    for (size_t i = 0; static_cast<float>(i) * kStep <= most; ++i) {
        for (size_t cut = i; static_cast<float>(cut) * kStep <= most; ++cut) {
            if (line.size() < cut + 2 || static_cast<float>(line.size() - 1 - cut) * kStep < 60.0f)
                break; // nothing would be left
            const size_t j = line.size() - 1 - (cut - i);
            const glm::vec2 gap = line[i] - line[j];
            const float apart = glm::length(gap);
            if (apart > kSnap)
                continue;
            const glm::vec2 before = directionAt(line, j), after = directionAt(line, i);
            const float sideways = apart - glm::dot(gap, unit(before + after, before));
            const float cost = apart + sideways + 25.0f * (1.0f - glm::dot(before, after)) + 0.5f * static_cast<float>(cut) * kStep;
            if (cost < least) {
                least = cost;
                best = std::make_pair(i, j);
            }
        }
    }
    return best;
}

// Shifts both ends sideways, more and more towards them, until the end points at the beginning.
void joinEnds(Line& line)
{
    const glm::vec2 gap = line.front() - line.back();
    const glm::vec2 along = unit(directionAt(line, line.size() - 1) + directionAt(line, 0), directionAt(line, 0));
    const glm::vec2 shift = 0.5f * (gap - std::max(glm::dot(gap, along), 0.0f) * along);
    const float reach = std::min(0.35f * lengthOf(line, false), 50.0f + 6.0f * glm::length(shift));
    const Line before = line;
    for (size_t i = 0; i < line.size(); ++i) {
        const auto near = [&](size_t steps) { return 1.0f - glm::smoothstep(0.0f, reach, static_cast<float>(steps) * kStep); };
        line[i] = before[i] + (near(line.size() - 1 - i) - near(i)) * shift;
    }
    if (line.size() > 8 && glm::distance(line.front(), line.back()) < 0.5f * kStep)
        line.pop_back();
}

// The shortest ways from one place and direction to another with bends of one radius: a bend, a straight
// line and a second bend (Dubins). Each bend goes either to the left (1) or to the right (-1).
std::optional<Line> wayWithBends(const glm::vec2& from, const glm::vec2& leaving, const glm::vec2& to, const glm::vec2& arriving,
                                 float first, float second, float radius, float& turning)
{
    const glm::vec2 center = from + first * radius * left(leaving);
    const glm::vec2 other = to + second * radius * left(arriving);
    const glm::vec2 between = other - center;
    const float distance = glm::length(between);
    glm::vec2 straight = unit(between, leaving);
    if (first != second) { // the line crosses over between the two circles
        if (distance < 2.0f * radius)
            return std::nullopt;
        straight = turned(straight, first * std::asin(2.0f * radius / distance));
    }
    const auto angle = [](const glm::vec2& a, const glm::vec2& b, float side) {
        float result = side * std::atan2(cross(a, b), glm::dot(a, b));
        if (result < 0.0f)
            result += glm::two_pi<float>();
        return result > glm::two_pi<float>() - 0.02f ? 0.0f : result;
    };
    Line way;
    const auto bend = [&](const glm::vec2& middle, const glm::vec2& direction, float side, float whole) {
        const int steps = std::max(1, static_cast<int>(std::ceil(whole * radius / kStep)));
        for (int i = 0; i <= steps; ++i)
            way.push_back(middle - side * radius * left(turned(direction, side * whole * static_cast<float>(i) / static_cast<float>(steps))));
    };
    const float before = angle(leaving, straight, first), after = angle(straight, arriving, second);
    bend(center, leaving, first, before);
    bend(other, straight, second, after);
    turning = before + after;
    return way;
}

int crossingsBetween(const Line& a, const Line& b)
{
    int count = 0;
    for (size_t i = 0; i + 1 < a.size(); ++i) {
        for (size_t j = 0; j + 1 < b.size(); ++j) {
            const glm::vec2 u = a[i + 1] - a[i], v = b[j + 1] - b[j], w = b[j] - a[i];
            const float d = cross(u, v);
            if (d == 0.0f)
                continue;
            const float x = cross(w, v) / d, y = cross(w, u) / d;
            count += x >= 0.0f && x < 1.0f && y >= 0.0f && y < 1.0f;
        }
    }
    return count;
}

// The nicest way back from the end of a line to its beginning.
Line wayBack(const Line& line)
{
    Line best;
    float least = std::numeric_limits<float>::max();
    const glm::vec2 leaving = directionAt(line, line.size() - 1), arriving = directionAt(line, 0);
    const Line middle(line.begin() + 1, line.end() - 1); // it starts and ends at the others
    for (const float radius : {1.15f * kBend, 38.0f, 56.0f, 80.0f}) {
        for (const float first : {1.0f, -1.0f}) {
            for (const float second : {1.0f, -1.0f}) {
                float turning = 0.0f;
                const std::optional<Line> way = wayWithBends(line.back(), leaving, line.front(), arriving, first, second, radius, turning);
                if (!way)
                    continue;
                constexpr float kSharp = 1600.0f; // what bends cost against length
                constexpr float kCrossing = 90.0f;
                float cost = lengthOf(*way, false) + kSharp * turning / radius;
                for (const glm::vec2& p : *way)
                    cost += 3.0f * glm::distance(p, glm::clamp(p, glm::vec2(-kReach), glm::vec2(kReach)));
                if (cost >= least)
                    continue;
                cost += kCrossing * static_cast<float>(crossingsBetween(*way, middle));
                if (cost < least) {
                    least = cost;
                    best = *way;
                }
            }
        }
    }
    return best;
}

// Lets sharp tips draw back until a bend has room in them. A curl stays: it turns by more than half a circle.
Line blunted(Line line)
{
    constexpr int kPasses = 45; // so a narrow loop keeps most of its length
    constexpr float kCurl = 3.6f;
    const auto window = static_cast<size_t>(0.5f * glm::pi<float>() * kBend / kStep);
    for (int pass = 0; pass < kPasses; ++pass) {
        if (pass % 9 == 8)
            line = even(line, true);
        const size_t n = line.size();
        if (n <= 2 * window)
            return line;
        const auto at = [&](size_t i, size_t ahead, size_t back) { return line[(i + ahead + n - back) % n]; };
        std::vector<float> turn(n);
        for (size_t i = 0; i < n; ++i) {
            const glm::vec2 a = line[i] - at(i, 0, 1), b = at(i, 1, 0) - line[i];
            turn[i] = std::atan2(cross(a, b), glm::dot(a, b));
        }
        Line next = line;
        for (size_t i = 0; i < n; ++i) {
            const glm::vec2 a = unit(line[i] - at(i, 0, 2), {1.0f, 0.0f}), b = unit(at(i, 2, 0) - line[i], {1.0f, 0.0f});
            if (glm::distance(a, b) * kBend < 2.0f * kStep)
                continue;
            float whole = 0.0f;
            for (size_t k = 0; k <= 2 * window; ++k)
                whole += turn[(i + n + k - window) % n];
            if (std::abs(whole) < kCurl)
                next[i] = 0.2f * (at(i, 0, 2) + at(i, 0, 1) + line[i] + at(i, 1, 0) + at(i, 2, 0));
        }
        line = std::move(next);
    }
    return line;
}

} // namespace

float lengthOf(const Line& line, bool closed)
{
    float length = 0.0f;
    for (size_t i = 0; i + 1 < line.size(); ++i)
        length += glm::distance(line[i], line[i + 1]);
    return closed && !line.empty() ? length + glm::distance(line.back(), line.front()) : length;
}

Line cleaned(const Line& stroke, float reach)
{
    constexpr int kPasses = 4; // each one evens out what is about as long as two steps
    Line inside = stroke;
    for (glm::vec2& p : inside)
        p = glm::clamp(p, glm::vec2(-reach), glm::vec2(reach));
    Line line = even(inside, false);
    for (int pass = 0; pass < kPasses; ++pass) {
        const Line before = line;
        for (size_t i = 1; i + 1 < line.size(); ++i)
            line[i] = 0.25f * before[i - 1] + 0.5f * before[i] + 0.25f * before[i + 1];
    }
    return even(line, false);
}

Closing closed(const Line& line)
{
    Closing result;
    if (line.size() < 4)
        return result;
    result.drawn.assign(line.begin(), line.begin() + static_cast<std::ptrdiff_t>(std::max<size_t>(newPart(line), 4)));
    if (const auto ends = meeting(result.drawn)) {
        result.met = true;
        result.drawn = Line(result.drawn.begin() + static_cast<std::ptrdiff_t>(ends->first), result.drawn.begin() + static_cast<std::ptrdiff_t>(ends->second) + 1);
        joinEnds(result.drawn);
        result.added = {result.drawn.back(), result.drawn.front()};
    } else {
        result.added = wayBack(result.drawn);
    }
    return result;
}

Line rounded(const Line& loop, const std::vector<Post>& posts, float reach)
{
    constexpr int kPasses = 90;
    constexpr float kStiffness = 0.25f; // both points give way, and every point belongs to many pairs
    Line line = blunted(even(loop, true));
    const size_t most = line.size() + line.size() / 2 + 40;
    for (int pass = 0; pass < kPasses; ++pass) {
        if (pass % 10 == 9)
            line = even(line, true);
        const size_t n = line.size();
        if (n < 8 || n > most) // it only grows like this where its parts have no room for each other
            return {};
        const Line before = line;
        for (size_t i = 0; i < n; ++i)
            line[i] = 0.9f * before[i] + 0.05f * (before[(i + n - 1) % n] + before[(i + 1) % n]);

        const float step = lengthOf(line, true) / static_cast<float>(n);
        const size_t half = std::min(static_cast<size_t>(glm::pi<float>() * kBend / step), n / 2);
        // Side by side. Where they cross at an angle, one goes over the other instead.
        const auto along = [&](size_t i) { return unit(line[(i + 1) % n] - line[(i + n - 1) % n], {1.0f, 0.0f}); };
        for (size_t i = 0; i < n; ++i) {
            for (size_t j = i + half + 1; j < n && j - i + half < n; ++j) {
                const glm::vec2 gap = line[j] - line[i];
                if (glm::dot(gap, gap) > 1.01f * kBeside * kBeside) // nearly all of them
                    continue;
                const float apart = glm::length(gap);
                if (apart >= kBeside || std::abs(cross(along(i), along(j))) > 0.5f)
                    continue;
                const glm::vec2 push = kStiffness * (kBeside - apart) * unit(gap, left(along(i)));
                line[i] -= push;
                line[j] += push;
            }
        }
        for (const Post& post : posts) {
            for (size_t i = 0; i < n; ++i) {
                const glm::vec2 off = line[i] - post.place;
                line[i] += kStiffness * std::max(post.radius - glm::length(off), 0.0f) * unit(off, left(along(i)));
            }
        }
        // On an arc of the tightest bend, or a straighter one, two points are at least so far from each other.
        for (size_t lag = 2; lag <= half; ++lag) {
            const float least = 2.0f * kBend * std::sin(0.5f * static_cast<float>(lag) * step / kBend);
            for (size_t i = 0; i < n; ++i) {
                glm::vec2& a = line[i];
                glm::vec2& b = line[(i + lag) % n];
                const float apart = glm::distance(a, b);
                if (apart >= least)
                    continue;
                const glm::vec2 aside = left(line[(i + lag / 2) % n] - 0.5f * (a + b)); // out of the way of the tip
                const glm::vec2 push = kStiffness * (least - apart) * unit(b - a, unit(aside, {1.0f, 0.0f}));
                a -= push;
                b += push;
            }
        }
        for (glm::vec2& p : line)
            p = glm::clamp(p, glm::vec2(-reach), glm::vec2(reach));
    }
    return even(line, true);
}

std::vector<Cross> crossings(const Line& loop)
{
    std::vector<Cross> result;
    const size_t n = loop.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2& a = loop[i];
        const glm::vec2 u = loop[(i + 1) % n] - a;
        for (size_t j = i + 2; j < n && j + 1 < n + i; ++j) {
            const glm::vec2 v = loop[(j + 1) % n] - loop[j], w = loop[j] - a;
            const float d = cross(u, v);
            if (d == 0.0f)
                continue;
            const float x = cross(w, v) / d, y = cross(w, u) / d;
            if (x >= 0.0f && x < 1.0f && y >= 0.0f && y < 1.0f)
                result.push_back({i, j});
        }
    }
    return result;
}

Line withoutCurls(Line loop, float shortest)
{
    loop = even(loop, true);
    while (true) {
        const size_t n = loop.size();
        const float step = lengthOf(loop, true) / static_cast<float>(std::max<size_t>(n, 1));
        const auto size = [n](const Cross& c) { return std::min(c.second - c.first, n - (c.second - c.first)); };
        const std::vector<Cross> all = crossings(loop);
        const auto least = std::min_element(all.begin(), all.end(), [&](const Cross& a, const Cross& b) { return size(a) < size(b); });
        if (least == all.end() || static_cast<float>(size(*least)) * step >= shortest)
            return loop;
        const auto first = loop.begin() + static_cast<std::ptrdiff_t>(least->first) + 1;
        const auto second = loop.begin() + static_cast<std::ptrdiff_t>(least->second) + 1;
        if (2 * (least->second - least->first) <= n)
            loop.erase(first, second);
        else
            loop = Line(first, second);
    }
}

// A thick pen draws the line on squares. Then a walk goes round what cannot be reached from outside.
Line silhouette(const Line& line)
{
    constexpr float kThick = 12.0f; // half the width
    constexpr float kCell = 4.0f;
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const glm::vec2& p : line) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    lo -= kThick + 2.0f * kCell;
    const glm::ivec2 size = glm::ivec2(glm::ceil((hi + kThick + 2.0f * kCell - lo) / kCell)) + 1;
    enum : char { Unknown, Ink, Outside };
    std::vector<char> cells(static_cast<size_t>(size.x * size.y), Unknown);
    const auto at = [&](const glm::ivec2& c) -> char& { return cells[static_cast<size_t>(c.y * size.x + c.x)]; };
    const auto place = [&](const glm::ivec2& c) { return lo + kCell * glm::vec2(c); };
    const int reach = static_cast<int>(kThick / kCell) + 1;
    for (const glm::vec2& p : line) {
        const glm::ivec2 middle(glm::round((p - lo) / kCell));
        for (int y = -reach; y <= reach; ++y) {
            for (int x = -reach; x <= reach; ++x) {
                if (glm::distance(place(middle + glm::ivec2(x, y)), p) <= kThick)
                    at(middle + glm::ivec2(x, y)) = Ink;
            }
        }
    }
    std::vector<glm::ivec2> open{glm::ivec2(0)};
    at(open.front()) = Outside;
    while (!open.empty()) {
        const glm::ivec2 c = open.back();
        open.pop_back();
        for (const glm::ivec2 next : {c + glm::ivec2(1, 0), c - glm::ivec2(1, 0), c + glm::ivec2(0, 1), c - glm::ivec2(0, 1)}) {
            if (next.x >= 0 && next.y >= 0 && next.x < size.x && next.y < size.y && at(next) == Unknown) {
                at(next) = Outside;
                open.push_back(next);
            }
        }
    }
    // Always along the first free side, seen from where it came from.
    const std::array<glm::ivec2, 8> kAround{{{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}};
    const auto first = static_cast<int>(std::find(cells.begin(), cells.end(), static_cast<char>(Ink)) - cells.begin());
    const glm::ivec2 start(first % size.x, first / size.x);
    Line result;
    glm::ivec2 here = start;
    size_t came = 0; // it lies in the top row, so nothing is behind it
    do {
        result.push_back(place(here));
        size_t turn = came + 5; // just right of the way back
        while (at(here + kAround[turn % 8]) == Outside)
            ++turn;
        came = turn % 8;
        here += kAround[came];
    } while (here != start && result.size() < cells.size());
    return result;
}

// The convex hull with a margin, and never narrower than two bends.
Line hull(const Line& line)
{
    constexpr float kMargin = 8.0f;
    Line points = line;
    std::sort(points.begin(), points.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    Line chain;
    for (int half = 0; half < 2; ++half) { // the lower and the upper chain
        const size_t begin = chain.size();
        for (const glm::vec2& p : points) {
            while (chain.size() >= begin + 2 && cross(chain.back() - chain[chain.size() - 2], p - chain.back()) <= 0.0f)
                chain.pop_back();
            chain.push_back(p);
        }
        if (chain.size() > begin + 1)
            chain.pop_back(); // the other chain begins with it
        std::reverse(points.begin(), points.end());
    }
    const size_t n = chain.size();
    float width = std::numeric_limits<float>::max();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 along = unit(chain[(i + 1) % n] - chain[i], {1.0f, 0.0f});
        float widest = 0.0f;
        for (const glm::vec2& p : chain)
            widest = std::max(widest, std::abs(cross(along, p - chain[i])));
        width = std::min(width, widest);
    }
    const float margin = std::max(kMargin, 1.4f * kBend - 0.5f * width);
    Line result;
    for (size_t i = 0; i < n; ++i) { // counterclockwise: out is to the right
        const glm::vec2 before = unit(chain[i] - chain[(i + n - 1) % n], {1.0f, 0.0f}), after = unit(chain[(i + 1) % n] - chain[i], -before);
        float turn = std::atan2(cross(before, after), glm::dot(before, after));
        if (turn < -0.01f || n < 3)
            turn = n == 1 ? glm::two_pi<float>() : glm::pi<float>();
        const int steps = std::max(1, static_cast<int>(std::ceil(turn * margin / kStep)));
        for (int k = 0; k <= steps; ++k)
            result.push_back(chain[i] - margin * left(turned(before, turn * static_cast<float>(k) / static_cast<float>(steps))));
    }
    return even(result, true);
}

} // namespace sketch
