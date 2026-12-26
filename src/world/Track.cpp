#include "world/Track.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

constexpr int kSamplesPerSegment = 64;
constexpr float kStep = 1.0f / static_cast<float>(kSamplesPerSegment);
constexpr float kTwoPi = 6.28318531f;

// An up vector whose part perpendicular to the track is shorter than this is not trusted.
constexpr float kMinReliableUp = 0.3f;
constexpr float kMaxUpJump = 0.35f;   // radians between neighbouring table entries
constexpr float kMaxTwistRate = 0.2f; // radians per unit length when replacing untrusted ups

// Linear tracks get frames this far from each corner. Rails are offset sideways, so the inner one
// is cut short at the corner; a smaller margin would make it fold back.
constexpr float kCornerMargin = 4.0f;

constexpr float kMaxCoordinate = 2000.0f; // far outside the scene
constexpr float kEditReach = 300.0f;
constexpr float kEditLowest = -14.0f;
constexpr float kEditHighest = 150.0f;
constexpr int kMaxPoints = 65535;

float wrap(float value, float period)
{
    if (!(period > 0.0f))
        return 0.0f;
    value = std::fmod(value, period);
    if (value < 0.0f)
        value += period;
    return value < period ? value : 0.0f;
}

glm::vec3 reject(const glm::vec3& v, const glm::vec3& axis)
{
    return v - axis * glm::dot(v, axis);
}

glm::vec3 anyPerpendicular(const glm::vec3& axis)
{
    const glm::vec3 helper = std::abs(axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
    return glm::normalize(reject(helper, axis));
}

// Turns v, perpendicular to `from`, by the smallest rotation that takes `from` to `to`.
glm::vec3 transport(const glm::vec3& v, const glm::vec3& from, const glm::vec3& to)
{
    const float d = 1.0f + glm::dot(from, to);
    const glm::vec3 turned = d > 1e-4f ? v - (from + to) * (glm::dot(v, to) / d) : v;
    const glm::vec3 flat = reject(turned, to);
    const float len = glm::length(flat);
    return len > 1e-4f ? flat / len : anyPerpendicular(to);
}

float angleBetween(const glm::vec3& a, const glm::vec3& b)
{
    return 2.0f * std::asin(std::min(1.0f, 0.5f * glm::length(a - b)));
}

float signedAngle(const glm::vec3& from, const glm::vec3& to, const glm::vec3& axis)
{
    return std::atan2(glm::dot(glm::cross(from, to), axis), glm::dot(from, to));
}

Frame makeFrame(const glm::vec3& position, const glm::vec3& tangent, const glm::vec3& roughUp)
{
    Frame f;
    f.position = position;
    f.tangent = tangent;
    const glm::vec3 flat = reject(roughUp, tangent);
    const float len = glm::length(flat);
    f.up = len > 1e-4f ? flat / len : anyPerpendicular(tangent);
    f.right = glm::normalize(glm::cross(f.up, f.tangent));
    return f;
}

ControlPoint cleaned(ControlPoint p)
{
    const float len = glm::length(p.up);
    if (!(len > 1e-6f))
        p.up = {0.0f, 1.0f, 0.0f};
    else if (std::abs(len - 1.0f) > 1e-6f)
        p.up /= len;
    return p;
}

// Next line that holds something besides blanks and a comment, split into words.
bool nextLine(std::istream& in, std::vector<std::string>& words)
{
    std::string line;
    while (std::getline(in, line)) {
        words.clear();
        std::istringstream stream(line.substr(0, line.find('#')));
        for (std::string word; stream >> word;)
            words.push_back(word);
        if (!words.empty())
            return true;
    }
    return false;
}

template <typename T>
bool parse(const std::string& word, T& value)
{
    std::istringstream stream(word);
    stream.imbue(std::locale::classic());
    return (stream >> value) && stream.peek() == std::istringstream::traits_type::eof();
}

} // namespace

Track::Track()
{
    reset();
}

void Track::reset()
{
    setPoints({{{50.0f, 5.0f, 0.0f}}, {{0.0f, 5.0f, 50.0f}}, {{-50.0f, 5.0f, 0.0f}}, {{0.0f, 5.0f, -50.0f}}});
}

void Track::setPoints(std::vector<ControlPoint> points)
{
    if (points.size() < static_cast<size_t>(kMinPoints))
        throw std::invalid_argument("a track needs at least 4 control points");
    for (ControlPoint& p : points)
        p = cleaned(p);
    m_points = std::move(points);
    rebuild();
}

void Track::setPoint(int index, const ControlPoint& point)
{
    m_points.at(static_cast<size_t>(index)) = cleaned(point);
    rebuild();
}

int Track::insertAfter(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size()))
        throw std::out_of_range("no such control point");
    const Frame middle = frameAtParam(static_cast<float>(index) + 0.5f);
    m_points.insert(m_points.begin() + index + 1, {middle.position, middle.up});
    rebuild();
    return index + 1;
}

bool Track::removePoint(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size()) || m_points.size() <= static_cast<size_t>(kMinPoints))
        return false;
    m_points.erase(m_points.begin() + index);
    rebuild();
    return true;
}

// Nine points on a circle, 45 degrees apart, between a way in and a way out along the old direction.
// The loop leans over sideways by kShift, half of it on each side of the old track.
int Track::insertLoop(int index)
{
    constexpr float kRadius = 16.0f;
    constexpr float kShift = 11.0f; // room for a train between the two ways
    constexpr float kFar = 30.0f;
    constexpr float kLead = 0.45f; // of the way to a distant neighbour
    constexpr float kEighth = 0.785398163f;
    if (index < 0 || index >= static_cast<int>(m_points.size()))
        throw std::out_of_range("no such control point");

    const float middle = static_cast<float>(index) + 0.5f;
    const Frame bottom = frameAtParam(middle);
    glm::vec3 forward(bottom.tangent.x, 0.0f, bottom.tangent.z);
    if (glm::length(forward) < 0.7f || bottom.up.y < 0.5f)
        return -1;
    forward = glm::normalize(forward);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // The way out lies on the inside of the bend, towards the next points.
    glm::vec3 side = glm::normalize(glm::cross(up, forward));
    if (glm::dot(side, frameAtParam(middle + 0.5f).tangent - frameAtParam(middle - 0.5f).tangent) < 0.0f)
        side = -side;

    // A B-spline stays inside its control points: a circle of eight shrinks by (4 + 2 cos 45) / 6.
    const float radius = m_type == CurveType::BSpline ? kRadius / 0.902369f : kRadius;
    const glm::vec3 center = bottom.position + kRadius * up;
    const float slope = bottom.tangent.y / glm::length(glm::vec2(bottom.tangent.x, bottom.tangent.z));
    std::vector<ControlPoint> loop;
    // Neighbours that are close show the way in and out themselves. For distant ones a point straight
    // ahead keeps the spacing from changing suddenly, which would make the curve swing out.
    const auto lead = [&](size_t neighbour, float across) {
        const float ahead = glm::dot(m_points[neighbour % m_points.size()].position - bottom.position, forward);
        if (std::abs(ahead) > kFar)
            loop.push_back({bottom.position + kLead * ahead * (forward + slope * up) + across * side, up});
    };
    lead(static_cast<size_t>(index), -0.5f * kShift);
    const int top = index + 1 + static_cast<int>(loop.size()) + 4;
    for (int i = 0; i <= 8; ++i) {
        const float angle = kEighth * static_cast<float>(i);
        const glm::vec3 outward = std::sin(angle) * forward - std::cos(angle) * up;
        loop.push_back({center + radius * outward + kShift * (static_cast<float>(i) / 8.0f - 0.5f) * side, -outward});
    }
    lead(static_cast<size_t>(index) + 1, 0.5f * kShift);
    m_points.insert(m_points.begin() + index + 1, loop.begin(), loop.end());
    rebuild();
    return top;
}

glm::vec3 Track::clampToEditArea(const glm::vec3& position)
{
    return glm::clamp(position, glm::vec3(-kEditReach, kEditLowest, -kEditReach), glm::vec3(kEditReach, kEditHighest, kEditReach));
}

void Track::load(const std::string& path)
{
    std::ifstream in(path);
    if (!in)
        throw std::runtime_error("cannot open " + path);

    std::vector<std::string> words;
    int count = 0;
    if (!nextLine(in, words) || words.size() != 1 || !parse(words[0], count) || count < kMinPoints ||
        count > kMaxPoints)
        throw std::runtime_error(path + ": the first line must be the number of points, 4 or more");

    std::vector<ControlPoint> points;
    while (points.size() < static_cast<size_t>(count) && nextLine(in, words)) {
        const std::string where = path + ": point " + std::to_string(points.size() + 1);
        if (words.size() != 3 && words.size() != 6)
            throw std::runtime_error(where + " must have 3 or 6 numbers");
        float n[6] = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
        for (size_t i = 0; i < words.size(); ++i) {
            if (!parse(words[i], n[i]) || !(std::abs(n[i]) <= kMaxCoordinate))
                throw std::runtime_error(where + " has a bad number, or one beyond 2000: " + words[i]);
        }
        points.push_back({{n[0], n[1], n[2]}, {n[3], n[4], n[5]}});
    }
    if (points.size() < static_cast<size_t>(kMinPoints))
        throw std::runtime_error(path + ": fewer than 4 points");
    setPoints(std::move(points));
}

void Track::save(const std::string& path) const
{
    std::ofstream out(path);
    out.imbue(std::locale::classic());
    out.precision(std::numeric_limits<float>::max_digits10);
    out << m_points.size() << '\n';
    for (const ControlPoint& p : m_points) {
        out << p.position.x << ' ' << p.position.y << ' ' << p.position.z << ' ' << p.up.x << ' ' << p.up.y << ' '
            << p.up.z << '\n';
    }
    out.close();
    if (!out)
        throw std::runtime_error("cannot write " + path);
}

void Track::setCurveType(CurveType type)
{
    if (type == m_type)
        return;
    m_type = type;
    rebuild();
}

namespace {

struct Basis {
    size_t index[4];
    float weight[4];
};

Basis basisAt(CurveType type, size_t count, float u, int derivative)
{
    const size_t i = std::min(static_cast<size_t>(u), count - 1);
    const float t = u - static_cast<float>(i);
    const float t2 = t * t;
    const float t3 = t2 * t;
    Basis b{{(i + count - 1) % count, i, (i + 1) % count, (i + 2) % count}, {0.0f, 0.0f, 0.0f, 0.0f}};
    const auto set = [&b](float w0, float w1, float w2, float w3) {
        b.weight[0] = w0;
        b.weight[1] = w1;
        b.weight[2] = w2;
        b.weight[3] = w3;
    };
    const bool slope = derivative == 1;
    switch (type) {
    case CurveType::Linear:
        slope ? set(0.0f, -1.0f, 1.0f, 0.0f) : set(0.0f, 1.0f - t, t, 0.0f);
        break;
    case CurveType::Cardinal:
        slope ? set(-1.5f * t2 + 2.0f * t - 0.5f, 4.5f * t2 - 5.0f * t, -4.5f * t2 + 4.0f * t + 0.5f, 1.5f * t2 - t)
              : set(-0.5f * t3 + t2 - 0.5f * t, 1.5f * t3 - 2.5f * t2 + 1.0f, -1.5f * t3 + 2.0f * t2 + 0.5f * t,
                    0.5f * t3 - 0.5f * t2);
        break;
    case CurveType::BSpline:
    case CurveType::Interpolating: // a B-spline as well, through other points
        slope ? set(-0.5f * (1.0f - t) * (1.0f - t), 1.5f * t2 - 2.0f * t, -1.5f * t2 + t + 0.5f, 0.5f * t2)
              : set((1.0f - t) * (1.0f - t) * (1.0f - t) / 6.0f, (3.0f * t3 - 6.0f * t2 + 4.0f) / 6.0f,
                    (-3.0f * t3 + 3.0f * t2 + 3.0f * t + 1.0f) / 6.0f, t3 / 6.0f);
        break;
    }
    return b;
}

// The control points of the B-spline that passes through the given points: at a joint its value is
// (B[i-1] + 4 B[i] + B[i+1]) / 6. This cyclic tridiagonal system is solved in linear time: without
// its two corner entries by elimination, which the Sherman-Morrison formula then corrects for them.
std::vector<ControlPoint> interpolating(const std::vector<ControlPoint>& points)
{
    struct Row {
        glm::dvec3 position;
        glm::dvec3 up;
        double corner;
    };
    const size_t n = points.size();
    std::vector<Row> x(n);
    for (size_t i = 0; i < n; ++i)
        x[i] = {6.0 * glm::dvec3(points[i].position), 6.0 * glm::dvec3(points[i].up), 0.0};
    // The matrix is T + u v^T with u = (-4, 0, ..., 0, 1) and v = (1, 0, ..., 0, -1/4).
    x[0].corner = -4.0;
    x[n - 1].corner = 1.0;
    std::vector<double> diagonal(n, 4.0);
    diagonal[0] = 8.0;
    diagonal[n - 1] = 4.25;
    const auto subtract = [](Row& a, const Row& b, double factor) {
        a.position -= factor * b.position;
        a.up -= factor * b.up;
        a.corner -= factor * b.corner;
    };
    for (size_t i = 1; i < n; ++i) {
        const double factor = 1.0 / diagonal[i - 1];
        diagonal[i] -= factor;
        subtract(x[i], x[i - 1], factor);
    }
    for (size_t i = n; i-- > 0;) {
        if (i + 1 < n)
            subtract(x[i], x[i + 1], 1.0);
        const double scale = 1.0 / diagonal[i];
        x[i] = {scale * x[i].position, scale * x[i].up, scale * x[i].corner};
    }
    const double share = 1.0 / (1.0 + x[0].corner - 0.25 * x[n - 1].corner);
    const Row correction = {share * (x[0].position - 0.25 * x[n - 1].position), share * (x[0].up - 0.25 * x[n - 1].up), 0.0};
    std::vector<ControlPoint> result(n);
    for (size_t i = 0; i < n; ++i)
        result[i] = {glm::vec3(x[i].position - x[i].corner * correction.position), glm::vec3(x[i].up - x[i].corner * correction.up)};
    return result;
}

} // namespace

glm::vec3 Track::evaluate(float u, int derivative) const
{
    const Basis b = basisAt(m_type, m_points.size(), wrap(u, static_cast<float>(m_points.size())), derivative);
    glm::vec3 sum(0.0f);
    for (int j = 0; j < 4; ++j)
        sum += m_weighted[b.index[j]].position * b.weight[j];
    return sum;
}

glm::vec3 Track::tangentAt(float u) const
{
    constexpr float kStill = 1e-3f;
    const glm::vec3 d = evaluate(u, 1);
    if (glm::length(d) > kStill)
        return glm::normalize(d);
    // The curve stands still here (coincident points): use the direction across a wider span.
    for (float h = kStep; h <= 2.0f; h *= 2.0f) {
        const glm::vec3 chord = evaluate(u + h, 0) - evaluate(u - h, 0);
        if (glm::length(chord) > kStill)
            return glm::normalize(chord);
    }
    return {0.0f, 0.0f, 1.0f};
}

// Three-point Gauss quadrature of the curve's speed. Only for spans inside one table step.
float Track::speedIntegral(float from, float to) const
{
    const float half = 0.5f * (to - from);
    const float mid = 0.5f * (from + to);
    const float offset = 0.774596669f * half;
    return half * (5.0f * (glm::length(evaluate(mid - offset, 1)) + glm::length(evaluate(mid + offset, 1))) +
                   8.0f * glm::length(evaluate(mid, 1))) / 9.0f;
}

void Track::rebuild()
{
    m_weighted = m_type == CurveType::Interpolating ? interpolating(m_points) : m_points;
    const size_t steps = m_points.size() * kSamplesPerSegment;
    m_arcTable.assign(steps + 1, 0.0f);
    double total = 0.0;
    for (size_t k = 0; k < steps; ++k) {
        const float u = static_cast<float>(k) * kStep;
        total += static_cast<double>(speedIntegral(u, u + kStep));
        m_arcTable[k + 1] = static_cast<float>(total);
    }
    m_length = m_arcTable.back();
    rebuildUps();
    ++m_revision;
}

// Up vectors follow the interpolated control points. Where that direction is nearly parallel to
// the track, or would flip, the last good up is carried along the curve and turned gradually so
// that it meets the next good one.
void Track::rebuildUps()
{
    const size_t steps = m_arcTable.size() - 1;
    std::vector<glm::vec3> tangents(steps);
    std::vector<char> good(steps);
    std::vector<float> reliability(steps);
    m_upTable.assign(steps, glm::vec3(0.0f, 1.0f, 0.0f));

    for (size_t k = 0; k < steps; ++k) {
        const float u = static_cast<float>(k) * kStep;
        tangents[k] = tangentAt(u);
        const Basis b = basisAt(m_type, m_points.size(), u, 0);
        glm::vec3 up(0.0f);
        for (int j = 0; j < 4; ++j)
            up += m_weighted[b.index[j]].up * b.weight[j];
        up = reject(up, tangents[k]);
        reliability[k] = glm::length(up);
        good[k] = reliability[k] >= kMinReliableUp;
        m_upTable[k] = reliability[k] > 1e-4f ? up / reliability[k] : anyPerpendicular(tangents[k]);
    }
    for (size_t k = 0; k < steps; ++k) {
        const size_t next = (k + 1) % steps;
        if (good[k] && good[next] &&
            angleBetween(transport(m_upTable[k], tangents[k], tangents[next]), m_upTable[next]) > kMaxUpJump)
            good[next] = false;
    }
    const auto best = static_cast<size_t>(
        std::max_element(reliability.begin(), reliability.end()) - reliability.begin());
    if (std::none_of(good.begin(), good.end(), [](char g) { return g != 0; }))
        good[best] = true;

    struct Run {
        size_t begin; // good entry before the gap
        size_t count; // steps to the good entry after it
        float twist;
        float length;
    };
    const auto findRuns = [&] {
        size_t start = 0;
        while (!good[start])
            ++start;
        std::vector<Run> runs;
        for (size_t k = 0; k < steps;) {
            const size_t begin = (start + k) % steps;
            size_t count = 1;
            while (!good[(begin + count) % steps])
                ++count;
            k += count;
            if (count == 1)
                continue;
            glm::vec3 carried = m_upTable[begin];
            for (size_t j = 0; j < count; ++j)
                carried = transport(carried, tangents[(begin + j) % steps], tangents[(begin + j + 1) % steps]);
            const size_t end = (begin + count) % steps;
            const float span = m_arcTable[end] - m_arcTable[begin];
            runs.push_back({begin, count, signedAngle(carried, m_upTable[end], tangents[end]),
                            end > begin ? span : span + m_length});
        }
        return runs;
    };

    std::vector<Run> runs = findRuns();
    for (bool widened = true; widened;) {
        widened = false;
        for (const Run& run : runs) {
            if (std::abs(run.twist) <= kMaxTwistRate * run.length || run.count > steps / 4)
                continue;
            // Entry `best` always stays good, so there is something to hold on to.
            for (const size_t k : {run.begin, (run.begin + run.count) % steps}) {
                if (k != best) {
                    good[k] = false;
                    widened = true;
                }
            }
        }
        if (widened)
            runs = findRuns();
    }

    for (const Run& run : runs) {
        glm::vec3 carried = m_upTable[run.begin];
        for (size_t j = 1; j < run.count; ++j) {
            const size_t previous = (run.begin + j - 1) % steps;
            const size_t k = (run.begin + j) % steps;
            carried = transport(carried, tangents[previous], tangents[k]);
            const float walked = wrap(m_arcTable[k] - m_arcTable[run.begin], m_length);
            const float x = run.length > 0.0f ? std::min(walked / run.length, 1.0f) : 0.0f;
            const float angle = run.twist * glm::smoothstep(0.0f, 1.0f, x);
            m_upTable[k] = carried * std::cos(angle) + glm::cross(tangents[k], carried) * std::sin(angle);
        }
    }
}

float Track::paramAt(float s) const
{
    s = wrap(s, m_length);
    const auto after = std::upper_bound(m_arcTable.begin() + 1, m_arcTable.end() - 1, s);
    const auto k = static_cast<size_t>(after - m_arcTable.begin()) - 1;
    const float begin = static_cast<float>(k) * kStep;
    const float target = s - m_arcTable[k];
    const float span = m_arcTable[k + 1] - m_arcTable[k];
    if (!(span > 1e-6f))
        return begin;

    float low = 0.0f;
    float high = kStep;
    float x = kStep * glm::clamp(target / span, 0.0f, 1.0f);
    if (m_type != CurveType::Linear) {
        for (int i = 0; i < 4; ++i) {
            const float error = speedIntegral(begin, begin + x) - target;
            (error > 0.0f ? high : low) = x;
            const float speed = glm::length(evaluate(begin + x, 1));
            const float newton = speed > 1e-4f ? x - error / speed : -1.0f;
            x = newton >= low && newton <= high ? newton : 0.5f * (low + high);
        }
    }
    return wrap(begin + x, static_cast<float>(m_points.size()));
}

float Track::arcLengthAt(float u) const
{
    u = wrap(u, static_cast<float>(m_points.size()));
    const size_t k = std::min(static_cast<size_t>(u / kStep), m_arcTable.size() - 2);
    return wrap(m_arcTable[k] + speedIntegral(static_cast<float>(k) * kStep, u), m_length);
}

Frame Track::frameAtParam(float u) const
{
    u = wrap(u, static_cast<float>(m_points.size()));
    const float x = u / kStep;
    const size_t k = std::min(static_cast<size_t>(x), m_upTable.size() - 1);
    const glm::vec3 up = glm::mix(m_upTable[k], m_upTable[(k + 1) % m_upTable.size()], x - static_cast<float>(k));
    return makeFrame(evaluate(u, 0), tangentAt(u), up);
}

CurveSamples Track::sampleUniform(float spacing) const
{
    return sample(std::numeric_limits<float>::infinity(), spacing, 0.0f);
}

CurveSamples Track::sampleAdaptive(float tolerance, float maxSpacing, float halfWidth) const
{
    return sample(tolerance, maxSpacing, halfWidth);
}

// Every table step costs its share of the longest piece that may start there. Samples at equal cost
// therefore respect both limits and spread the error evenly.
CurveSamples Track::sample(float tolerance, float maxSpacing, float halfWidth) const
{
    tolerance = std::max(tolerance, 1e-5f);
    maxSpacing = std::max(maxSpacing, 1e-2f);
    const size_t steps = m_upTable.size();
    const bool linear = m_type == CurveType::Linear;

    std::vector<float> cost(steps + 1, 0.0f);
    double total = 0.0;
    glm::vec3 tangent = tangentAt(0.0f);
    for (size_t k = 0; k < steps; ++k) {
        const size_t next = (k + 1) % steps;
        const float length = m_arcTable[k + 1] - m_arcTable[k];
        const glm::vec3 nextTangent = tangentAt(static_cast<float>(next) * kStep);
        const bool corner = linear && next % kSamplesPerSegment == 0; // gets its own frames
        const float turn = corner ? 0.0f : angleBetween(tangent, nextTangent);
        const float twist = corner ? 0.0f : angleBetween(m_upTable[k], m_upTable[next]);
        // The chord of an arc of length h that turns by a leaves it by h a / 8. The outer line of a bend
        // is longer than its middle, and where the track twists, the lines run in a helix around it.
        const float error = ((length + halfWidth * turn) * turn + halfWidth * twist * twist) / 8.0f;
        // The error grows with the square of the length, so its root is what adds up.
        total += static_cast<double>(std::max(std::sqrt(error / tolerance), length / maxSpacing));
        cost[k + 1] = static_cast<float>(total);
        tangent = nextTangent;
    }

    const auto convert = [](const std::vector<float>& from, const std::vector<float>& to, float value) {
        const auto after = std::upper_bound(from.begin() + 1, from.end() - 1, value);
        const auto k = static_cast<size_t>(after - from.begin()) - 1;
        const float span = from[k + 1] - from[k];
        const float x = span > 0.0f ? glm::clamp((value - from[k]) / span, 0.0f, 1.0f) : 0.0f;
        return glm::mix(to[k], to[k + 1], x);
    };
    const auto intervals = [](float total) { return static_cast<int>(std::ceil(total - 1e-3f)); };

    CurveSamples samples;
    const auto add = [&samples](float place, const Frame& frame) {
        samples.places.push_back(place);
        samples.frames.push_back(frame);
    };
    if (!linear) {
        const int count = std::max(8, intervals(cost.back()));
        for (int i = 0; i < count; ++i) {
            const float s = convert(cost, m_arcTable, cost.back() * static_cast<float>(i) / static_cast<float>(count));
            add(s, frameAt(s));
        }
        return samples;
    }

    struct Side {
        float begin;
        float end;
    };
    std::vector<Side> sides;
    for (size_t k = 0; k < steps; k += kSamplesPerSegment) {
        if (m_arcTable[k + kSamplesPerSegment] - m_arcTable[k] > 1e-3f)
            sides.push_back({m_arcTable[k], m_arcTable[k + kSamplesPerSegment]});
    }
    for (size_t i = 0; i < sides.size(); ++i) {
        const Side& side = sides[i];
        const float margin = std::min(kCornerMargin, 0.25f * (side.end - side.begin));
        const float from = convert(m_arcTable, cost, side.begin + margin);
        const float to = convert(m_arcTable, cost, side.end - margin);
        const int count = std::max(1, intervals(to - from));
        for (int j = 0; j <= count; ++j) {
            const float s = convert(cost, m_arcTable, glm::mix(from, to, static_cast<float>(j) / static_cast<float>(count)));
            add(s, frameAt(s));
        }
        const Frame arriving = samples.frames.back();
        const Frame leaving = frameAt(sides[(i + 1) % sides.size()].begin + 1e-3f);
        const glm::vec3 halfway = arriving.tangent + leaving.tangent;
        add(side.end, makeFrame(evaluate(paramAt(side.end), 0),
                                glm::length(halfway) > 1e-2f ? glm::normalize(halfway) : arriving.tangent,
                                arriving.up + leaving.up));
    }
    return samples;
}

Track::Deviation Track::deviation(const CurveSamples& samples, float halfWidth) const
{
    constexpr int kChecks = 16; // per piece
    const auto toPiece = [](const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) {
        const glm::vec3 along = b - a;
        const float square = glm::dot(along, along);
        const float x = square > 0.0f ? glm::clamp(glm::dot(p - a, along) / square, 0.0f, 1.0f) : 0.0f;
        return glm::distance(p, a + x * along);
    };
    Deviation worst;
    const size_t n = samples.frames.size();
    for (size_t i = 0; i < n; ++i) {
        const Frame& a = samples.frames[i];
        const Frame& b = samples.frames[(i + 1) % n];
        const float length = wrap(samples.places[(i + 1) % n] - samples.places[i], m_length);
        for (int k = 1; k < kChecks; ++k) {
            const float s = samples.places[i] + length * static_cast<float>(k) / static_cast<float>(kChecks);
            const Frame f = frameAt(s);
            for (const float side : {-halfWidth, halfWidth}) {
                const float distance = toPiece(f.position + side * f.right, a.position + side * a.right, b.position + side * b.right);
                if (distance > worst.distance)
                    worst = {distance, s};
            }
        }
    }
    worst.place = wrap(worst.place, m_length);
    return worst;
}
