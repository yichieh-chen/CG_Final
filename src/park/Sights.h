#pragma once

#include "game/Terrain.h"
#include "park/Attraction.h"
#include "park/Route.h"

#include <vector>

// What there is to see between the rides: ruins of the park in the sea, grey until the train brings its colour.
namespace park {

struct Sight {
    enum class Kind { Gate, Duck, Balloon, Wreck, Teacup, Tent, Buoy, Arch };
    Kind kind = Kind::Buoy;
    glm::vec3 place{0.0f};
    float turn = 0.0f;  // around +Y
    float phase = 0.0f; // of its rocking
    bool fixed = true;  // stands there for every railway; the others belong to one route

    float reach() const; // nothing of it is further from its middle
};

// The fixed ones that the track of this route leaves standing, and others beside its rails with arches over them.
std::vector<Sight> sightsAlong(const Route& route, const Track& track, const Terrain& terrain);
std::vector<Sight> fixedSights();
void addSight(World& world, const Sight& sight, float size, float time, float waterHeight);

MeshData arch(float halfWidth, float height, float depth); // striped columns down to -depth and a beam with lamps
MeshData grey(MeshData mesh); // the same without its colour

} // namespace park
