#include "world/TrackMesh.h"

#include "core/Sweep.h"
#include "world/TrackSupports.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

const glm::vec3 kSteel(0.42f, 0.45f, 0.50f);
const glm::vec3 kWood(0.27f, 0.15f, 0.08f);

// The rail plane, where wheels touch, is the top of the rails.
constexpr float kRailHeight = 0.6f;
constexpr float kTieHeight = 0.5f;
constexpr float kAdaptiveTolerance = 0.015f; // between the rails and the curve; a rail is 0.56 wide
constexpr float kAdaptiveSpacing = 12.0f;
constexpr float kUniformSpacing = 1.0f;

std::vector<glm::vec2> rectangle(float left, float bottom, float right, float top)
{
    return {{left, bottom}, {right, bottom}, {right, top}, {left, top}};
}

MeshData buildRails(const std::vector<Frame>& frames, float gauge, bool closed, bool corners)
{
    const std::vector<glm::vec2> profile = {{-0.4f, -kRailHeight}, {0.4f, -kRailHeight}, {0.4f, -0.48f},
                                            {0.12f, -0.4f},        {0.12f, -0.22f},      {0.28f, -0.16f},
                                            {0.28f, 0.0f},         {-0.28f, 0.0f},       {-0.28f, -0.16f},
                                            {-0.12f, -0.22f},      {-0.12f, -0.4f},      {-0.4f, -0.48f}};
    // At the corners of a linear track the rails need a mitre joint to keep their distance. A smooth
    // track has none, and a joint would only make a spike where its points are too close together.
    const size_t n = frames.size();
    std::vector<float> mitre(n, 1.0f);
    for (size_t i = 0; corners && i < (closed ? n : n - 1); ++i) {
        const glm::vec3 side = glm::cross(frames[i].up, frames[(i + 1) % n].position - frames[i].position);
        const float len = glm::length(side);
        if (len > 1e-4f)
            mitre[i] = 1.0f / std::max(glm::dot(frames[i].right, side / len), 0.4f);
    }

    MeshData rails;
    for (const float side : {-0.5f, 0.5f}) {
        std::vector<Frame> offset = frames;
        for (size_t i = 0; i < n; ++i)
            offset[i].position += offset[i].right * (side * gauge * mitre[i]);

        // On the inside of a hairpin the joint lies before the frames next to it. Leaving those out
        // keeps the rail from doubling back.
        std::vector<Frame> path;
        std::vector<float> scale;
        for (size_t i = 0; i < n; ++i) {
            const Frame& f = offset[i];
            const size_t before = (i + n - 1) % n;
            const size_t after = (i + 1) % n;
            // The joint itself is mitre[] times wider, which needs some room as well.
            const bool forward =
                glm::dot(f.position - offset[before].position, f.tangent) > mitre[before] - 1.0f &&
                glm::dot(offset[after].position - f.position, f.tangent) > mitre[after] - 1.0f;
            const bool openEnd = !closed && (i == 0 || i == n - 1);
            if (forward || openEnd || mitre[i] > 1.01f) {
                path.push_back(f);
                scale.push_back(mitre[i]);
            }
        }
        rails.append(sweep(profile, path, closed, kSteel, scale));
    }
    return rails;
}

MeshData buildTie(float gauge)
{
    Frame back;
    Frame front;
    back.position.z = -0.45f;
    front.position.z = 0.45f;
    const float half = 0.5f * gauge + 1.0f;
    return sweep(rectangle(-half, -kRailHeight - kTieHeight, half, -kRailHeight), {back, front}, false, kWood);
}

float positive(float value, float period)
{
    value = std::fmod(value, period);
    return value < 0.0f ? value + period : value;
}

// From the end of the gap round to its beginning.
CurveSamples intactSamples(const Track& track, const TrackMeshOptions& options)
{
    constexpr float kSpacing = 1.5f;
    const float intact = positive(options.gapBegin - options.gapEnd, track.length());
    const int steps = std::max(2, static_cast<int>(std::ceil(intact / (kSpacing * coarseness(track)))));
    CurveSamples samples;
    for (int i = 0; i <= steps; ++i) {
        samples.places.push_back(positive(options.gapEnd + intact * static_cast<float>(i) / static_cast<float>(steps), track.length()));
        samples.frames.push_back(track.frameAt(samples.places.back()));
    }
    return samples;
}

// Pieces that are n times longer leave the curve n * n times further.
CurveSamples adaptiveSamples(const Track& track, const TrackMeshOptions& options)
{
    const float longer = coarseness(track) * static_cast<float>(std::max(options.fewerSamples, 1));
    return track.sampleAdaptive(kAdaptiveTolerance * longer * longer, kAdaptiveSpacing * longer, 0.5f * options.gauge);
}

} // namespace

float coarseness(const Track& track)
{
    constexpr float kLongTrack = 20000.0f;
    return std::max(track.length() / kLongTrack, 1.0f);
}

int evenCount(float length, float spacing)
{
    return std::max(1, static_cast<int>(std::round(length / std::max(spacing, 0.1f))));
}

bool TrackMeshOptions::inGap(const Track& track, float s, float margin) const
{
    if (gapBegin == gapEnd)
        return false;
    const float length = positive(gapEnd - gapBegin, track.length());
    return positive(s - gapBegin + margin, track.length()) < length + 2.0f * margin;
}

TrackMesh buildTrackMesh(const Track& track, const TrackMeshOptions& options)
{
    TrackMesh result;
    result.tie = buildTie(options.gauge);
    if (!(track.length() > 0.0f))
        return result;

    const bool closed = options.gapBegin == options.gapEnd;
    const float coarse = coarseness(track);
    result.railSamples = !closed            ? intactSamples(track, options)
                         : options.adaptive ? adaptiveSamples(track, options)
                                            : track.sampleUniform(kUniformSpacing * coarse);
    result.rails = buildRails(result.railSamples.frames, options.gauge, closed, track.curveType() == CurveType::Linear);

    const int ties = evenCount(track.length(), options.tieSpacing * coarse);
    for (int i = 0; i < ties; ++i) {
        const float s = track.length() * static_cast<float>(i) / static_cast<float>(ties);
        if (!options.inGap(track, s, 0.6f))
            result.tieInstances.push_back(track.frameAt(s).matrix());
    }
    TrackSupports supports = buildTrackSupports(track, options);
    result.supports = std::move(supports.mesh);
    result.supported = std::move(supports.places);
    return result;
}

MeshData buildOtherRails(const CurveSamples& samples, float gauge, const glm::vec3& color)
{
    constexpr float kHalfWidth = 0.55f;
    constexpr float kTop = -0.2f;
    MeshData rails;
    for (const float side : {-0.5f, 0.5f}) {
        std::vector<Frame> path = samples.frames;
        for (Frame& f : path)
            f.position += side * gauge * f.right;
        rails.append(sweep(rectangle(-kHalfWidth, -kRailHeight, kHalfWidth, kTop), path, true, color));
    }
    Frame back;
    Frame front;
    back.position.z = -kHalfWidth;
    front.position.z = kHalfWidth;
    const float half = 0.5f * gauge;
    const MeshData rung = sweep(rectangle(-half, -kRailHeight, half, kTop), {back, front}, false, color);
    for (const Frame& f : samples.frames)
        rails.append(rung, f.matrix());
    return rails;
}
