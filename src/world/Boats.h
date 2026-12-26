#pragma once

#include <glm/glm.hpp>

#include <array>
#include <functional>
#include <vector>

struct IslandSite;
class Track;
class Weather;
struct World;

struct Boat {
    glm::vec2 position{0.0f}; // x and z
    glm::vec2 velocity{0.0f};
    float heading = 0.0f;     // turned from +Z towards +X
    float bearing = 0.0f;     // from the middle of the sea, which tells the place on the course
    float distance = 0.0f;    // from there
    float detour = 0.0f;      // how much of that is left from the course before an edit
    float speed = 0.0f;       // along the course; below 0 the other way round
    float sailSide = 1.0f;    // where the wind has blown the sails: 1 = towards +X of the boat, -1 = -X
    float sailHeight = 1.0f;  // less when they are reefed
    glm::mat4 hull{1.0f};
    glm::mat4 sails{1.0f};
};

struct Buoy {
    glm::vec2 position{0.0f};
    glm::mat4 pose{1.0f};
    float light = 0.0f; // of its lamp, which blinks: 0 to 1
};

// Four sailing boats go around the islands on one closed course, each on a lane of its own, and buoys mark the
// shallow water. The course is found anew after every edit of the track: it stays outside of the track, its
// supports and the sea around it where monsters, chests and the boss come up. A storm makes the boats run to the
// next place on the course that has an island between it and the wind.
class Boats {
public:
    static constexpr int kCount = 4;
    using HeightFn = std::function<float(const glm::vec2&)>;

    // Fixed step. sea is the surface that they float on; ground tells where the shores are and is only asked
    // the first time.
    void update(const World& world, const HeightFn& ground, const HeightFn& sea, float dt);

    const std::array<Boat, kCount>& boats() const { return m_boats; }
    const std::vector<Buoy>& buoys() const { return m_buoys; }
    bool awayFromBuoys(const glm::vec2& p, float distance) const;

private:
    static constexpr size_t kRays = 180; // directions in which the course is known
    static constexpr size_t kShoreRays = 48;
    using Shore = std::array<float, kShoreRays>; // distances from the middle of an island

    void measureShores(const World& world, const HeightFn& ground);
    float beyondShore(const IslandSite& site, const Shore& shore, const glm::vec2& p) const;
    void plotCourse(const World& world);
    void placeBuoys(const World& world);
    float courseAt(float bearing) const;
    float shelterFor(const World& world, const Boat& boat) const;
    void sail(const World& world, size_t index, bool jump, float dt);

    std::vector<Shore> m_shores; // of all islands
    std::array<float, kRays> m_course{};
    unsigned m_trackRevision = 0;
    std::array<Boat, kCount> m_boats;
    std::vector<Buoy> m_buoys;
};
