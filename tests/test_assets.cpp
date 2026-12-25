#include "check.h"

#include "core/Assets.h"
#include "world/Track.h"
#include "world/Train.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr float kDegree = 0.01745329f;

float angle(const glm::vec3& a, const glm::vec3& b)
{
    return std::acos(glm::clamp(glm::dot(a, b), -1.0f, 1.0f));
}

std::vector<Frame> evenFrames(const Track& track)
{
    const int count = static_cast<int>(track.length()); // about one unit apart
    std::vector<Frame> frames;
    for (int i = 0; i < count; ++i)
        frames.push_back(track.frameAt(track.length() * static_cast<float>(i) / static_cast<float>(count)));
    return frames;
}

void checkUsable(const Track& track)
{
    CHECK(track.points().size() >= static_cast<size_t>(Track::kMinPoints));
    CHECK(track.length() > 50.0f);
    for (const Frame& f : evenFrames(track)) {
        CHECK(std::isfinite(f.position.x + f.position.y + f.position.z));
        CHECK(std::abs(glm::length(f.up) - 1.0f) < 1e-3f);
        CHECK(std::abs(glm::dot(f.up, f.tangent)) < 1e-3f);
    }
}

// Our own tracks also have to be good rides.
void checkRide(const Track& track)
{
    const std::vector<Frame> frames = evenFrames(track);
    const size_t n = frames.size();
    for (size_t i = 0; i < n; ++i) {
        const Frame& a = frames[i];
        const Frame& b = frames[(i + 1) % n];
        const float step = glm::distance(a.position, b.position);
        CHECK(a.position.y > 5.0f && a.position.y < 62.0f);
        CHECK(std::max(std::abs(a.position.x), std::abs(a.position.z)) < 115.0f);
        CHECK(angle(a.tangent, b.tangent) * 10.0f < step); // radius of at least 10
        CHECK(angle(a.up, b.up) < 7.0f * kDegree);
        // Nothing else may pass through the box that the train sweeps.
        for (size_t j = 0; j < n; ++j) {
            const size_t apart = std::min((i + n - j) % n, (j + n - i) % n);
            if (apart < 30)
                continue;
            const glm::vec3 d = frames[j].position - a.position;
            const glm::vec3 box(std::max(std::abs(glm::dot(d, a.right)) - 3.5f, 0.0f), std::max(std::abs(glm::dot(d, a.up) - 4.5f) - 5.5f, 0.0f),
                                glm::dot(d, a.tangent));
            CHECK(glm::length(box) > 6.0f);
        }
    }
}

struct SpeedRange {
    float lowest = 1e9f;
    float highest = 0.0f;
};

SpeedRange ride(const Track& track, bool arcLength, bool physics)
{
    Train train;
    train.running = true;
    train.useArcLength = arcLength;
    train.usePhysics = physics;
    train.place(track, 0.0f);
    SpeedRange range;
    for (int i = 0; i < 60 * 60; ++i) {
        train.update(track, 1.0f / 60.0f);
        if (i < 180) // still gathering speed
            continue;
        range.lowest = std::min(range.lowest, train.speed());
        range.highest = std::max(range.highest, train.speed());
    }
    return range;
}

float lowestUp(const Track& track)
{
    float lowest = 1.0f;
    for (const Frame& f : evenFrames(track))
        lowest = std::min(lowest, f.up.y);
    return lowest;
}

Track loaded(const std::string& name)
{
    Track track;
    track.load(assetPath("tracks/" + name));
    return track;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    std::set<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(assetPath("tracks"))) {
        const std::string name = entry.path().filename().string();
        CHECK(entry.path().extension() == ".txt");
        checkUsable(loaded(name));
        names.insert(name);
    }
    for (const char* name : {"archipelago.txt", "figure8.txt", "loop0.txt", "reset.txt", "spiral.txt", "sqiggle.txt"})
        CHECK(names.count(name) == 1);

    for (const char* name : {"sea_loop.txt", "corkscrew.txt", "big_drop.txt", "uneven_flat.txt"}) {
        CHECK(names.count(name) == 1);
        checkRide(loaded(name));
    }
    CHECK(lowestUp(loaded("sea_loop.txt")) < -0.99f);  // upside down at the top
    CHECK(lowestUp(loaded("corkscrew.txt")) < -0.99f);

    const SpeedRange drop = ride(loaded("big_drop.txt"), true, true);
    CHECK(drop.highest > 1.5f * drop.lowest);
    const Track flat = loaded("uneven_flat.txt");
    const SpeedRange even = ride(flat, true, false);
    const SpeedRange uneven = ride(flat, false, false);
    CHECK(even.highest - even.lowest < 0.1f);
    CHECK(uneven.highest > 5.0f * uneven.lowest);
    return 0;
}
