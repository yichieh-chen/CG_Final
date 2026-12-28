#pragma once

#include "core/MeshData.h"
#include "world/Track.h"

class SupportLand;

struct TrackMeshOptions {
    float gauge = 5.0f;          // distance between the two rails; the rail plane is the rail top
    float tieSpacing = 3.0f;     // arc length between ties
    float supportSpacing = 18.0f;
    float supportBaseY = -18.0f; // supports reach the sea floor
    const SupportLand* land = nullptr; // the islands that they stand on; without it there is only sea
    bool adaptive = true;
    int fewerSamples = 1;        // divides the number of adaptive rail samples, to show what they do
    float gapBegin = 0.0f;       // arc lengths of a stretch to leave out; none when equal
    float gapEnd = 0.0f;

    bool inGap(const Track& track, float s, float margin) const; // or within the margin of it
};

struct TrackMesh {
    MeshData rails;
    MeshData tie;                       // one tie, instanced
    std::vector<glm::mat4> tieInstances;
    MeshData supports;
    std::vector<float> supported;       // arc lengths where the track rests on a support, in order
    CurveSamples railSamples;           // where the rails were swept through
};

TrackMesh buildTrackMesh(const Track& track, const TrackMeshOptions& options = {});

// Another pair of rails for comparison, through other samples of a closed smooth track, with a rung at
// each of them. It is wider but lower than the real one, whose heads stay visible on top of it.
MeshData buildOtherRails(const CurveSamples& samples, float gauge, const glm::vec3& color);

// An endless track, from a file with far-away points, gets coarser parts instead of millions of them.
float coarseness(const Track& track);
int evenCount(float length, float spacing); // of parts along a length, at least one
