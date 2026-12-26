// Least-squares B-splines through drawn points.
#include "check.h"
#include "core/Rng.h"
#include "world/CurveFit.h"
#include "world/Track.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr float kTwoPi = 6.28318531f;
using Points = std::vector<glm::vec3>;

Track trackOf(const Points& controls)
{
    std::vector<ControlPoint> points;
    for (const glm::vec3& p : controls)
        points.push_back({p});
    Track track;
    track.setPoints(points);
    return track;
}

// A bumpy ring; uneven shifts its points along it.
Points ring(int count, float uneven)
{
    Points controls;
    for (int i = 0; i < count; ++i) {
        const float angle = kTwoPi * (static_cast<float>(i) + uneven * std::sin(1.7f * static_cast<float>(i))) / static_cast<float>(count);
        const float radius = 100.0f + 25.0f * std::cos(3.0f * angle);
        controls.push_back({radius * std::cos(angle), 20.0f + 8.0f * std::sin(2.0f * angle), radius * std::sin(angle)});
    }
    return controls;
}

Points samplesOf(const Track& track, int count)
{
    Points samples;
    for (int i = 0; i < count; ++i)
        samples.push_back(track.frameAt(track.length() * static_cast<float>(i) / static_cast<float>(count)).position);
    return samples;
}

// The fit is the curve that a track with these control points has.
float worstDistance(const Points& points, const CurveFit& fit)
{
    CHECK(fit.places.size() == points.size());
    const Track track = trackOf(fit.controls);
    float worst = 0.0f;
    for (size_t i = 0; i < points.size(); ++i)
        worst = std::max(worst, glm::distance(track.frameAtParam(fit.places[i]).position, points[i]));
    return worst;
}

void testRecovery()
{
    for (const int count : {6, 9, 12}) {
        const Points controls = ring(count, 0.0f);
        const Points samples = samplesOf(trackOf(controls), 300);
        const CurveFit fit = fitClosedBSpline(samples, count);
        CHECK(static_cast<int>(fit.controls.size()) == count);
        CHECK(fit.worst < 0.01f);
        CHECK(std::abs(worstDistance(samples, fit) - fit.worst) < 0.01f);
        for (size_t i = 0; i < controls.size(); ++i)
            CHECK(glm::distance(fit.controls[i], controls[i]) < 0.1f);
    }
    // The first guess, even places for even distances, is far off here.
    CHECK(fitClosedBSpline(samplesOf(trackOf(ring(12, 0.25f)), 300), 12).worst < 0.03f);
}

void testNoise()
{
    Rng rng(5);
    const Track track = trackOf(ring(10, 0.0f));
    Points samples = samplesOf(track, 240);
    const Points clean = samples;
    for (glm::vec3& p : samples)
        p += glm::vec3(rng.range(-2.0f, 2.0f), 0.0f, rng.range(-2.0f, 2.0f));
    const CurveFit fit = fitClosedBSpline(samples, 10);
    CHECK(fit.worst < 3.5f);
    const Points curve = samplesOf(trackOf(fit.controls), 1500);
    float mean = 0.0f;
    for (const glm::vec3& p : clean) { // many points together know better than each of them
        float nearest = 1e9f;
        for (const glm::vec3& q : curve)
            nearest = std::min(nearest, glm::distance(p, q));
        mean += nearest / static_cast<float>(clean.size());
    }
    CHECK(mean < 0.6f);
}

void testCount()
{
    const auto count = [](float bumps, float tolerance) {
        Points loop;
        for (int i = 0; i < 300; ++i) {
            const float angle = kTwoPi * static_cast<float>(i) / 300.0f;
            const float radius = 100.0f + 12.0f * std::cos(bumps * angle);
            loop.push_back({radius * std::cos(angle), 15.0f, radius * std::sin(angle)});
        }
        const CurveFit fit = fitClosedBSpline(loop, tolerance, 6, 40);
        CHECK(fit.worst <= tolerance || fit.controls.size() == 40);
        if (fit.controls.size() > 6)
            CHECK(fitClosedBSpline(loop, static_cast<int>(fit.controls.size()) - 1).worst > tolerance);
        return static_cast<int>(fit.controls.size());
    };
    CHECK(count(0.0f, 1.0f) == 6); // a circle needs few
    CHECK(count(3.0f, 1.0f) < count(7.0f, 1.0f));
    CHECK(count(5.0f, 0.2f) > count(5.0f, 2.0f));
}

void testDegenerate()
{
    const auto finite = [](const CurveFit& fit) {
        return std::isfinite(fit.worst) && std::all_of(fit.controls.begin(), fit.controls.end(), [](const glm::vec3& p) {
                   return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && glm::length(p) < 1000.0f;
               });
    };
    CHECK(fitClosedBSpline({}, 8).controls.empty());
    const glm::vec3 a(10.0f, 5.0f, -3.0f);
    for (const Points& points : {Points{a}, Points(50, a), Points{a, {60.0f, 5.0f, 0.0f}}, Points{a, a, {60.0f, 5.0f, 0.0f}, {20.0f, 5.0f, 40.0f}}}) {
        const CurveFit fit = fitClosedBSpline(points, 8); // more control points than points
        CHECK(fit.controls.size() == 8 && finite(fit) && fit.worst < 3.0f);
    }
    Points line; // there and back
    for (int i = 0; i < 80; ++i)
        line.push_back({static_cast<float>(i < 40 ? i : 80 - i), 0.0f, 0.0f});
    CHECK(finite(fitClosedBSpline(line, 1.0f, 6, 40)));
    CHECK(fitClosedBSpline(line, 1).controls.size() == 4); // a track needs that many
}

} // namespace

int main()
{
    testRecovery();
    testNoise();
    testCount();
    testDegenerate();
    return 0;
}
