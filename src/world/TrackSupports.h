#pragma once

#include "core/MeshData.h"
#include "world/Earthworks.h"
#include "world/TrackMesh.h"

#include <array>
#include <vector>

// A space that no timber may enter: a prism along the tangent of its frame. The section is symmetric
// and convex: half its width (x) at three heights above the frame (y), from the bottom to the top.
struct ClearSpace {
    Frame frame;
    float halfLength = 1.0f;
    std::array<glm::vec2, 3> section{};

    // Whether a round bar between two points comes into it.
    bool meets(const glm::vec3& from, const glm::vec3& to, float radius) const;
};

// The room that a train needs on a closed track, with the hands of the riders and the gun raised.
// Long cars stand out in curves, and tall ones lean out where the track twists.
std::vector<ClearSpace> trainRooms(const std::vector<Frame>& frames, float spacing);

// What the supports have to know of the islands: the ground that they stand on, and the tunnels,
// whale ribs and lighthouses that they must leave alone.
class SupportLand {
public:
    // works is used until this object is gone. lighthouse is the height of the tower, 0 = none.
    void add(const Earthworks& works, const glm::vec3& origin, float reach, float lighthouse);

    float height(const glm::vec2& p) const; // far below the sea floor where there is no island
    const std::vector<ClearSpace>& buildings() const { return m_buildings; }

private:
    struct Island {
        const Earthworks* works = nullptr;
        glm::vec3 origin{0.0f};
        float reach = 0.0f;
    };
    std::vector<Island> m_islands;
    std::vector<ClearSpace> m_buildings;
};

// Wooden trestles under every stretch that is neither steep nor upside down nor close to the ground.
// Where a lower stretch is in the way, a support moves a little along the track, or its legs stand
// wide on both sides of the lower track and carry that as well.
struct TrackSupports {
    MeshData mesh;
    std::vector<float> places; // arc lengths where the track rests on a support, in order
};
TrackSupports buildTrackSupports(const Track& track, const TrackMeshOptions& options);
