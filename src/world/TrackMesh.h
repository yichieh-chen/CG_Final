#pragma once

#include "core/MeshData.h"
#include "world/Track.h"

struct TrackMeshOptions {
    float gauge = 5.0f;          // distance between the two rails; the rail plane is the rail top
    float tieSpacing = 3.0f;     // arc length between ties
    float supportSpacing = 18.0f;
    float supportBaseY = -18.0f; // supports reach the sea floor
    bool adaptive = true;
    float gapBegin = 0.0f;       // arc lengths of a stretch to leave out; none when equal
    float gapEnd = 0.0f;
};

struct TrackMesh {
    MeshData rails;
    MeshData tie;                       // one tie, instanced
    std::vector<glm::mat4> tieInstances;
    MeshData supports;                  // skips places where a support would cross lower track
    int railFrames = 0;                 // shown in the UI to compare uniform and adaptive sampling
};

TrackMesh buildTrackMesh(const Track& track, const TrackMeshOptions& options = {});
// Horseshoe tunnel that follows the track between two arc lengths (wraps when end < begin).
// radius is the inner half-width; the floor is open.
MeshData buildTunnel(const Track& track, float begin, float end, float radius);
