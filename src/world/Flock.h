#pragma once

#include "core/Frame.h"
#include "core/Rng.h"

#include <array>
#include <cstdint>
#include <vector>

struct World;

struct Gull {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f, 0.0f, 1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f}; // leans into turns
    float wingPhase = 0.0f;
    float beat = 1.0f;    // strength of the wing beat, 0 = gliding
    float alarm = 0.0f;   // 1 = just frightened, 0 = calm
    glm::vec3 danger{0.0f}; // what it flees from
    float untilChange = 0.0f; // seconds until it begins or stops gliding
    bool glides = false;

    Frame frame() const;
};

struct GullPose {
    glm::mat4 body{1.0f};
    std::array<glm::mat4, 2> innerWings; // right one, then the left one as a mirror image
    std::array<glm::mat4, 2> outerWings;
};
GullPose gullPose(const Gull& gull);

// Gulls that fly as boids (Reynolds 1987): every bird keeps its distance, matches the heading of the
// birds that it sees and stays close to them. The flock wanders around the main island, keeps clear
// of hills, lighthouses, the train and monsters, scatters when it is frightened and gathers again.
class Flock {
public:
    static constexpr int kCount = 36;
    static constexpr float kLowest = 24.0f; // they turn back at these heights
    static constexpr float kHighest = 66.0f;

    explicit Flock(std::uint32_t seed = 1);

    void update(const World& world, float dt); // fixed step
    // A shot or an explosion: birds within the radius fly off.
    void scare(const glm::vec3& where, float radius = 50.0f);

    const std::vector<Gull>& gulls() const { return m_gulls; }

private:
    // Something round to fly around, or a column up to its top.
    struct Obstacle {
        glm::vec3 center{0.0f};
        float radius = 0.0f;
        bool column = false;
    };

    glm::vec3 meetingPoint() const;
    void collectObstacles(const World& world);
    glm::vec3 avoidance(const Gull& gull) const;
    void fly(Gull& gull, const glm::vec3& steering, float dt);

    std::vector<Gull> m_gulls;
    std::vector<glm::vec3> m_steering;
    std::vector<Obstacle> m_obstacles;
    float m_time = 0.0f;
    Rng m_random;
};
