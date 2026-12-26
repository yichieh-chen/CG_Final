#include "world/CurveFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {

using Points = std::vector<glm::dvec3>;

// What the four control points around a place count there. Places wrap around after the last one.
struct Basis {
    std::array<size_t, 4> index{};
    std::array<double, 4> weight{};
};

Basis basisAt(double place, size_t count, int derivative)
{
    const double whole = std::floor(place);
    const double t = place - whole;
    const double r = 1.0 - t;
    const auto n = static_cast<long long>(count);
    const auto before = static_cast<size_t>(((static_cast<long long>(whole) - 1) % n + n) % n);
    Basis b;
    for (size_t k = 0; k < 4; ++k)
        b.index[k] = (before + k) % count;
    if (derivative == 0)
        b.weight = {r * r * r / 6.0, (3.0 * t * t * t - 6.0 * t * t + 4.0) / 6.0, (3.0 * r * r * r - 6.0 * r * r + 4.0) / 6.0, t * t * t / 6.0};
    else if (derivative == 1)
        b.weight = {-0.5 * r * r, 1.5 * t * t - 2.0 * t, 2.0 * r - 1.5 * r * r, 0.5 * t * t};
    else
        b.weight = {r, 3.0 * t - 2.0, 3.0 * r - 2.0, t};
    return b;
}

glm::dvec3 evaluate(const Points& controls, double place, int derivative)
{
    const Basis b = basisAt(place, controls.size(), derivative);
    glm::dvec3 sum(0.0);
    for (size_t k = 0; k < 4; ++k)
        sum += b.weight[k] * controls[b.index[k]];
    return sum;
}

// The control points with the least sum of squared distances between the curve and the points at their places.
// slack is how much a distance along the curve counts: 1 = like any other. Close to the solution it should count
// little, because the places slide there anyway; this is the step of Gauss and Newton. The normal equations are
// a banded matrix that wraps around, and small enough for a plain Cholesky factorisation.
Points leastSquares(const Points& points, const std::vector<double>& places, const Points& controls, double slack, size_t count)
{
    const size_t size = 3 * count;
    std::vector<double> matrix(size * size, 0.0);
    const auto entry = [&](size_t row, size_t column) -> double& { return matrix[row * size + column]; };
    std::vector<double> x(size, 0.0);
    for (size_t i = 0; i < points.size(); ++i) {
        glm::dmat3 metric(1.0);
        if (slack < 1.0) {
            const glm::dvec3 along = evaluate(controls, places[i], 1);
            metric -= (1.0 - slack) / std::max(glm::dot(along, along), 1e-12) * glm::outerProduct(along, along);
        }
        const glm::dvec3 goal = metric * points[i];
        const Basis b = basisAt(places[i], count, 0);
        for (size_t j = 0; j < 4; ++j) {
            for (size_t row = 0; row < 3; ++row) {
                const auto r = static_cast<glm::length_t>(row);
                x[3 * b.index[j] + row] += b.weight[j] * goal[r];
                for (size_t k = 0; k < 4; ++k) {
                    for (size_t column = 0; column < 3; ++column)
                        entry(3 * b.index[j] + row, 3 * b.index[k] + column) += b.weight[j] * b.weight[k] * metric[static_cast<glm::length_t>(column)][r];
                }
            }
        }
    }
    // A trace of stiffness decides where there is no point, and is too weak to matter elsewhere.
    const double stiffness = 1e-8 * static_cast<double>(points.size()) / static_cast<double>(count);
    constexpr std::array<double, 3> kBend{1.0, -2.0, 1.0};
    for (size_t i = 0; i < size; ++i) {
        for (size_t j = 0; j < 3; ++j) {
            for (size_t k = 0; k < 3; ++k)
                entry((i + 3 * j) % size, (i + 3 * k) % size) += stiffness * kBend[j] * kBend[k];
        }
    }

    for (size_t row = 0; row < size; ++row) {
        for (size_t column = 0; column <= row; ++column) {
            double rest = entry(row, column);
            for (size_t k = 0; k < column; ++k)
                rest -= entry(row, k) * entry(column, k);
            entry(row, column) = row == column ? std::sqrt(std::max(rest, 1e-14)) : rest / entry(column, column);
        }
    }
    for (size_t row = 0; row < size; ++row) {
        for (size_t k = 0; k < row; ++k)
            x[row] -= entry(row, k) * x[k];
        x[row] /= entry(row, row);
    }
    for (size_t row = size; row-- > 0;) {
        for (size_t k = row + 1; k < size; ++k)
            x[row] -= entry(k, row) * x[k];
        x[row] /= entry(row, row);
    }
    Points result(count);
    for (size_t i = 0; i < count; ++i)
        result[i] = {x[3 * i], x[3 * i + 1], x[3 * i + 2]};
    return result;
}

// Slides a place along the curve to where it is closest to its point. Short Newton steps keep it on its
// own stretch, also where another one crosses.
double projected(const Points& controls, const glm::dvec3& point, double place)
{
    for (int i = 0; i < 3; ++i) {
        const glm::dvec3 off = evaluate(controls, place, 0) - point;
        const glm::dvec3 along = evaluate(controls, place, 1);
        const double square = glm::dot(along, along);
        if (square < 1e-12)
            break;
        const double bend = std::max(square + glm::dot(off, evaluate(controls, place, 2)), 0.5 * square);
        place -= std::clamp(glm::dot(off, along) / bend, -0.5, 0.5);
    }
    return place;
}

// Fits and moves the places in turns, until the error is small enough or does not get much smaller.
CurveFit fitted(const std::vector<glm::vec3>& loop, int controlCount, float enough)
{
    constexpr int kMostRounds = 12;
    constexpr double kWorthIt = 0.9;
    constexpr double kSlack = 0.001;
    CurveFit fit;
    if (loop.empty())
        return fit;
    const auto count = static_cast<size_t>(std::max(controlCount, 4));
    const Points points(loop.begin(), loop.end());

    // The first places are at the distances between the points.
    std::vector<double> places(points.size(), 0.0);
    double length = 0.0;
    for (size_t i = 0; i < points.size(); ++i) {
        places[i] = length;
        length += glm::distance(points[i], points[(i + 1) % points.size()]);
    }
    for (double& place : places)
        place *= length > 0.0 ? static_cast<double>(count) / length : 0.0;

    Points controls;
    double worst = 0.0;
    for (int round = 0; round < kMostRounds; ++round) {
        controls = leastSquares(points, places, controls, round == 0 ? 1.0 : kSlack, count);
        const double before = worst;
        worst = 0.0;
        for (size_t i = 0; i < points.size(); ++i) {
            places[i] = projected(controls, points[i], places[i]);
            worst = std::max(worst, glm::distance(evaluate(controls, places[i], 0), points[i]));
        }
        if (worst <= static_cast<double>(enough) || (round > 1 && worst > kWorthIt * before))
            break;
    }
    fit.controls.assign(controls.begin(), controls.end());
    fit.places.assign(places.begin(), places.end());
    fit.worst = static_cast<float>(worst);
    return fit;
}

} // namespace

CurveFit fitClosedBSpline(const std::vector<glm::vec3>& loop, int controlCount)
{
    return fitted(loop, controlCount, 0.0f);
}

CurveFit fitClosedBSpline(const std::vector<glm::vec3>& loop, float tolerance, int least, int most)
{
    CurveFit best;
    for (int count = least; count <= most && (best.controls.empty() || best.worst > tolerance); ++count) {
        CurveFit fit = fitted(loop, count, tolerance);
        if (best.controls.empty() || fit.worst < best.worst)
            best = std::move(fit);
    }
    return best;
}
