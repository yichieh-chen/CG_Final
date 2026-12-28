// The park builds a railway for every choice of rides: it stops beside each of them and runs through none.
#include "check.h"
#include "core/Assets.h"
#include "park/Route.h"

#include <algorithm>
#include <chrono>
#include <cmath>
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
    float farthest = 0.0f, closest = 1e9f, longest = 0.0f, shortLeg = 1e9f, longLeg = 0.0f, sumOfLegs = 0.0f, edge = 0.0f;
    int legs = 0, hidden = 0;
    double slowest = 0.0, all = 0.0;
    for (const std::vector<RideId>& rides : choices) {
        const auto began = std::chrono::steady_clock::now();
        const Route route = planner.plan(rides);
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        slowest = std::max(slowest, took);
        all += took;
        CHECK(!route.points.empty());
        CHECK(route.stops.size() == rides.size());
        Track track;
        track.setPoints(route.points);
        longest = std::max(longest, track.length());
        float off = 0.0f, near = 1e9f;
        float before = 0.0f, worstLeg = 1.0f;
        int behind = 0;
        for (size_t i = 0; i < rides.size(); ++i) { // in the order of the player
            CHECK(route.stops[i].ride == rides[i]);
            const float leg = route.stops[i].place - before;
            before = route.stops[i].place;
            shortLeg = std::min(shortLeg, leg);
            longLeg = std::max(longLeg, leg);
            sumOfLegs += leg;
            ++legs;
            if (leg < 600.0f || leg > 1100.0f)
                worstLeg = leg;
        }
        for (const Route::Stop& stop : route.stops) {
            const glm::vec3 p = track.frameAt(route.start + stop.place).position;
            off = std::max(off, glm::distance(glm::vec2(p.x, p.z), glm::vec2(stopOf(stop.ride).x, stopOf(stop.ride).z)));
        }
        for (float s = 0.0f; s < track.length(); s += 4.0f) {
            const glm::vec3 p = track.frameAt(s).position;
            for (const RideId r : rides)
                behind += inView(r, p) || glm::distance(glm::vec2(p.x, p.z), glm::vec2(padOf(r)[3].x, padOf(r)[3].z)) < 34.0f;
            edge = std::max(edge, std::max(std::abs(p.x), std::abs(p.z)));
            for (int i = 0; i < kStops; ++i)
                near = std::min(near, glm::distance(glm::vec2(p.x, p.z), glm::vec2(padOf(ride(i))[3].x, padOf(ride(i))[3].z)));
        }
        hidden += behind > 5; // samples of 4 units
        farthest = std::max(farthest, off);
        closest = std::min(closest, near);
        if (off > 45.0f || near < 25.0f || worstLeg != 1.0f) {
            ++bad;
            for (const RideId r : rides)
                std::printf("%d ", static_cast<int>(r));
            std::printf(": %.0f from a stop, %.0f from a ride, leg %.0f\n", static_cast<double>(off), static_cast<double>(near), static_cast<double>(worstLeg));
        }
    }
    std::printf("%d choices, %d bad, at most %.0f from a stop, at least %.0f from a ride, up to %.0f long\n", static_cast<int>(choices.size()), bad, static_cast<double>(farthest),
                static_cast<double>(closest), static_cast<double>(longest));
    std::printf("legs from %.0f to %.0f, %.0f in the mean; the railway reaches %.0f; planned in %.0f ms, at most %.0f\n", static_cast<double>(shortLeg), static_cast<double>(longLeg),
                static_cast<double>(sumOfLegs / static_cast<float>(legs)), static_cast<double>(edge), all / static_cast<double>(choices.size()), slowest);
    std::printf("%d of them run through the picture of a ride\n", hidden);
    CHECK(bad == 0);
    CHECK(hidden <= 8);
}
