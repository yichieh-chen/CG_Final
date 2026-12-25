#include "world/TrackMesh.h"

#include "core/Sweep.h"

#include <algorithm>
#include <cmath>

namespace {

const glm::vec3 kSteel(0.42f, 0.45f, 0.50f);
const glm::vec3 kWood(0.27f, 0.15f, 0.08f);
const glm::vec3 kTimber(0.36f, 0.22f, 0.12f);
const glm::vec3 kStone(0.40f, 0.37f, 0.34f);

// The rail plane, where wheels touch, is the top of the rails.
constexpr float kRailHeight = 0.6f;
constexpr float kTieHeight = 0.5f;
constexpr float kAdaptiveAngle = 0.05f;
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

void addBeam(MeshData& mesh, const glm::vec3& from, const glm::vec3& to, const glm::vec3& facing, float halfWidth)
{
    Frame a;
    a.position = from;
    a.tangent = glm::normalize(to - from);
    a.right = glm::normalize(glm::cross(facing, a.tangent));
    a.up = glm::cross(a.tangent, a.right);
    Frame b = a;
    b.position = to;
    mesh.append(sweep(rectangle(-halfWidth, -halfWidth, halfWidth, halfWidth), {a, b}, false, kTimber));
}

constexpr float kLegSpread = 0.09f; // outward run of each leg per unit of height

struct Bent {
    glm::vec3 top;    // centre, just below the ties
    glm::vec3 side;   // horizontal, across the track
    glm::vec3 along;  // horizontal, along the track
    float halfWidth;  // at the top
};

bool crossesLowerTrack(const Bent& bent, float s, const Track& track, const std::vector<Frame>& samples,
                       float sampleSpacing, float baseY)
{
    constexpr float kTrainRadius = 5.0f;
    constexpr float kOwnTrack = 12.0f; // arc length either side that belongs to this support
    for (size_t i = 0; i < samples.size(); ++i) {
        const float gap = std::abs(static_cast<float>(i) * sampleSpacing - s);
        if (std::min(gap, track.length() - gap) < kOwnTrack)
            continue;
        const glm::vec3 train = samples[i].position + 3.0f * samples[i].up;
        if (samples[i].position.y > bent.top.y || train.y + kTrainRadius < baseY)
            continue;
        const glm::vec3 offset = train - bent.top;
        const float width = bent.halfWidth + kLegSpread * std::max(-offset.y + kTrainRadius, 0.0f);
        if (std::abs(glm::dot(offset, bent.along)) < kTrainRadius &&
            std::abs(glm::dot(offset, bent.side)) < width + kTrainRadius)
            return true;
    }
    return false;
}

// A trestle: two leaning legs, level beams and crossed braces.
void addBent(MeshData& mesh, const Bent& bent, const Frame& frame, float baseY)
{
    constexpr float kPanelHeight = 12.0f;
    constexpr int kMostPanels = 16; // enough for every height that the editor allows
    const auto legPoint = [&](float sign, float y) {
        const glm::vec3 head = bent.top + frame.right * (sign * bent.halfWidth);
        const float drop = head.y - y;
        return glm::vec3(head.x, y, head.z) + bent.side * (sign * kLegSpread * drop);
    };
    const glm::vec3 left = bent.top - frame.right * bent.halfWidth;
    const glm::vec3 right = bent.top + frame.right * bent.halfWidth;
    addBeam(mesh, left - frame.right * 0.6f, right + frame.right * 0.6f, bent.along, 0.4f);
    addBeam(mesh, left, legPoint(-1.0f, baseY), bent.along, 0.4f);
    addBeam(mesh, right, legPoint(1.0f, baseY), bent.along, 0.4f);

    const float height = std::min(left.y, right.y) - baseY;
    const int panels = std::clamp(static_cast<int>(std::round(height / kPanelHeight)), 1, kMostPanels);
    const float panel = height / static_cast<float>(panels);
    for (int i = 0; i < panels; ++i) {
        const float low = baseY + panel * static_cast<float>(i);
        const float high = low + panel;
        if (i > 0)
            addBeam(mesh, legPoint(-1.0f, low), legPoint(1.0f, low), bent.along, 0.28f);
        const glm::vec3 apart = bent.along * 0.35f; // so that the braces do not cut through each other
        addBeam(mesh, legPoint(-1.0f, low) + apart, legPoint(1.0f, high) + apart, bent.along, 0.18f);
        addBeam(mesh, legPoint(1.0f, low) - apart, legPoint(-1.0f, high) - apart, bent.along, 0.18f);
    }
}

// An endless track, from a file with far-away points, gets coarser parts instead of millions of them.
float coarseness(const Track& track)
{
    constexpr float kLongTrack = 20000.0f;
    return std::max(track.length() / kLongTrack, 1.0f);
}

int evenCount(float length, float spacing)
{
    return std::max(1, static_cast<int>(std::round(length / std::max(spacing, 0.1f))));
}

float positive(float value, float period)
{
    value = std::fmod(value, period);
    return value < 0.0f ? value + period : value;
}

// True when s lies in the gap or within margin of it.
bool inGap(const Track& track, const TrackMeshOptions& options, float s, float margin)
{
    if (options.gapBegin == options.gapEnd)
        return false;
    const float length = positive(options.gapEnd - options.gapBegin, track.length());
    return positive(s - options.gapBegin + margin, track.length()) < length + 2.0f * margin;
}

// From the end of the gap round to its beginning.
std::vector<Frame> intactFrames(const Track& track, const TrackMeshOptions& options)
{
    constexpr float kSpacing = 1.5f;
    const float intact = positive(options.gapBegin - options.gapEnd, track.length());
    const int steps = std::max(2, static_cast<int>(std::ceil(intact / (kSpacing * coarseness(track)))));
    std::vector<Frame> frames;
    for (int i = 0; i <= steps; ++i)
        frames.push_back(track.frameAt(options.gapEnd + intact * static_cast<float>(i) / static_cast<float>(steps)));
    return frames;
}

MeshData buildSupports(const Track& track, const TrackMeshOptions& options)
{
    constexpr float kMinUp = 0.5f;     // steeper or upside-down track hangs free
    constexpr float kMinHeight = 2.0f;

    const int sampleCount = evenCount(track.length(), 2.0f * coarseness(track));
    const float sampleSpacing = track.length() / static_cast<float>(sampleCount);
    std::vector<Frame> samples;
    for (int i = 0; i < sampleCount; ++i)
        samples.push_back(track.frameAt(static_cast<float>(i) * sampleSpacing));

    MeshData mesh;
    const int count = evenCount(track.length(), options.supportSpacing * coarseness(track));
    for (int i = 0; i < count; ++i) {
        const float s = track.length() * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
        if (inGap(track, options, s, 1.0f))
            continue;
        const Frame frame = track.frameAt(s);
        const glm::vec3 level(frame.right.x, 0.0f, frame.right.z);
        if (frame.up.y < kMinUp || glm::length(level) < 0.1f)
            continue;
        Bent bent;
        bent.top = frame.position - frame.up * (kRailHeight + kTieHeight + 0.4f);
        bent.side = glm::normalize(level);
        bent.along = glm::cross(bent.side, glm::vec3(0.0f, 1.0f, 0.0f));
        bent.halfWidth = 0.5f * options.gauge;
        const float lowestHead = bent.top.y - std::abs(frame.right.y) * bent.halfWidth;
        if (lowestHead - options.supportBaseY < kMinHeight ||
            crossesLowerTrack(bent, s, track, samples, sampleSpacing, options.supportBaseY))
            continue;
        addBent(mesh, bent, frame, options.supportBaseY);
    }
    return mesh;
}

} // namespace

TrackMesh buildTrackMesh(const Track& track, const TrackMeshOptions& options)
{
    TrackMesh result;
    result.tie = buildTie(options.gauge);
    if (!(track.length() > 0.0f))
        return result;

    const bool closed = options.gapBegin == options.gapEnd;
    const float coarse = coarseness(track);
    const std::vector<Frame> frames = !closed          ? intactFrames(track, options)
                                      : options.adaptive ? track.sampleAdaptive(kAdaptiveAngle * coarse, kAdaptiveSpacing * coarse)
                                                         : track.sampleUniform(kUniformSpacing * coarse);
    result.railFrames = static_cast<int>(frames.size());
    result.rails = buildRails(frames, options.gauge, closed, track.curveType() == CurveType::Linear);

    const int ties = evenCount(track.length(), options.tieSpacing * coarse);
    for (int i = 0; i < ties; ++i) {
        const float s = track.length() * static_cast<float>(i) / static_cast<float>(ties);
        if (!inGap(track, options, s, 0.6f))
            result.tieInstances.push_back(track.frameAt(s).matrix());
    }
    result.supports = buildSupports(track, options);
    return result;
}

MeshData buildTunnel(const Track& track, float begin, float end, float radius)
{
    constexpr float kThickness = 0.9f;
    constexpr float kFoot = -1.2f; // walls end just below the ties
    constexpr float kStep = 1.5f;
    constexpr int kArcSegments = 20;

    if (!(track.length() > 0.0f))
        return {};
    float length = std::fmod(end - begin, track.length());
    if (length < 0.0f)
        length += track.length();
    if (length < 0.01f)
        return {};

    // A horseshoe: up the outer wall and over, then back along the inner wall.
    const float centerY = 0.35f * radius;
    std::vector<glm::vec2> profile;
    const auto addArc = [&](float r, bool reversed) {
        for (int i = 0; i <= kArcSegments; ++i) {
            const int j = reversed ? kArcSegments - i : i;
            const float a = 3.14159265f * static_cast<float>(j) / static_cast<float>(kArcSegments);
            profile.push_back({r * std::cos(a), centerY + r * std::sin(a)});
        }
    };
    const float outer = radius + kThickness;
    profile.push_back({outer, kFoot});
    addArc(outer, false);
    profile.push_back({-outer, kFoot});
    profile.push_back({-radius, kFoot});
    addArc(radius, true);
    profile.push_back({radius, kFoot});

    const int steps = std::max(2, static_cast<int>(std::ceil(length / kStep)));
    std::vector<Frame> path;
    for (int i = 0; i <= steps; ++i)
        path.push_back(track.frameAt(begin + length * static_cast<float>(i) / static_cast<float>(steps)));
    return sweep(profile, path, false, kStone);
}
