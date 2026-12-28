#pragma once

#include "park/Attraction.h"
#include "world/SketchTrack.h"

#include <vector>

// The places of the park and the railway between them.
namespace park {

glm::mat4 padOf(RideId id);     // see Stage::pad
std::vector<Building> buildings(); // all rides, for World::buildings
bool inView(RideId id, const glm::vec3& p); // behind or beside a ride, from where some of its rounds are seen
glm::vec3 stopOf(RideId id);    // where the railway should pass, on the map

struct Route {
    std::vector<ControlPoint> points; // empty when no railway could be built
    struct Stop {
        RideId ride = RideId::Rockets;
        float place = 0.0f; // arc length, counted from start
    };
    std::vector<Stop> stops; // in the order in which the train comes to them
    float start = 0.0f;      // arc length of the track
    float length = 0.0f;
};

class RoutePlanner {
public:
    explicit RoutePlanner(const World& world);
    Route plan(const std::vector<RideId>& rides) const; // in this order as far as the sea allows it
    Route lastRide() const; // of the battle with the dragon: a long loop through the middle of the park
    Route through(const std::vector<glm::vec2>& places) const; // without stops

private:
    sketch::Map m_map;
};

} // namespace park
