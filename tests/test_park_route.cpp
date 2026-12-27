// The park builds a railway for every choice of rides: it stops beside each of them and runs through none.
#include "check.h"
#include "core/Assets.h"
#include "park/Route.h"

#include <algorithm>
#include <cstdio>

using namespace park;

int main(int, char** argv)
{
    initAssets(argv[0]);
    World world;
    const RoutePlanner planner(world);
    std::vector<std::vector<RideId>> choices{{RideId::Dragon}};
    const auto ride = [](int i) { return static_cast<RideId>(i); };
    for (int a = 0; a < kRides; ++a) {
        choices.push_back({ride(a)});
        for (int b = 0; b < kRides; ++b) {
            if (b == a)
                continue;
            choices.push_back({ride(a), ride(b)});
            for (int c = 0; c < kRides; ++c) {
                if (c != a && c != b)
                    choices.push_back({ride(a), ride(b), ride(c)});
            }
        }
    }
    int bad = 0;
    float farthest = 0.0f, closest = 1e9f, longest = 0.0f;
    for (const std::vector<RideId>& rides : choices) {
        const Route route = planner.plan(rides);
        CHECK(!route.points.empty());
        CHECK(route.stops.size() == rides.size());
        Track track;
        track.setPoints(route.points);
        longest = std::max(longest, track.length());
        float off = 0.0f, near = 1e9f;
        for (const Route::Stop& stop : route.stops) {
            const glm::vec3 p = track.frameAt(route.start + stop.place).position;
            off = std::max(off, glm::distance(glm::vec2(p.x, p.z), glm::vec2(stopOf(stop.ride).x, stopOf(stop.ride).z)));
        }
        for (float s = 0.0f; s < track.length(); s += 4.0f) {
            const glm::vec3 p = track.frameAt(s).position;
            for (int i = 0; i < kStops; ++i)
                near = std::min(near, glm::distance(glm::vec2(p.x, p.z), glm::vec2(padOf(ride(i))[3].x, padOf(ride(i))[3].z)));
        }
        farthest = std::max(farthest, off);
        closest = std::min(closest, near);
        if (off > 62.0f || near < 24.0f) {
            ++bad;
            for (const RideId r : rides)
                std::printf("%d ", static_cast<int>(r));
            std::printf(": %.0f from a stop, %.0f from a ride\n", static_cast<double>(off), static_cast<double>(near));
        }
    }
    std::printf("%d choices, %d bad, at most %.0f from a stop, at least %.0f from a ride, up to %.0f long\n", static_cast<int>(choices.size()), bad, static_cast<double>(farthest),
                static_cast<double>(closest), static_cast<double>(longest));
    CHECK(bad == 0);
}
