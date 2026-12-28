#pragma once

#include "game/BossFight.h"
#include "game/SeaTrainRules.h"
#include "park/Attraction.h"

#include <array>
#include <vector>

namespace park {

// The restored rides help in the last battle, one after another. A meter fills with time and with hits; when it is
// full, the player may call the next one.
class Rescue {
public:
    struct Scene {
        GameContext& context;
        Fx& fx;
        BossFight& boss;
        SeaTrainRules& rules;
    };

    void start(const std::array<bool, kRides>& restored, std::uint32_t turn = 0); // turn: who comes first
    void charge(float share) { m_meter = std::min(m_meter + share, 1.0f); }
    float meter() const { return m_meter; }
    bool ready() const { return m_meter >= 1.0f && !m_called && !m_order.empty(); }
    bool waiting() const { return m_called; } // for the dragon to come up
    RideId next() const { return m_order.empty() ? RideId::Rockets : m_order[m_turn % m_order.size()]; }
    void call(); // when ready
    void update(Scene& scene, float dt);
    void salute(Scene& scene, float time, float dt); // all of them fire at the dragon that sinks; time since its last hit
    void addProps(World& world, const BossFight& boss) const;

    bool freeDash() const { return m_dashLeft > 0.0f; }
    int shields() const { return static_cast<int>(m_gondolas.size()); }
    int calls() const { return m_calls; }
    static const char* cry(RideId ride);  // short, for the strip across the picture
    static const char* deed(RideId ride); // what it does
    float cryAge() const { return m_cryAge; } // seconds
    RideId last() const { return m_last; }

private:
    struct Shot { // a rocket, a cannonball or a ghost on its way to the head
        RideId from = RideId::Rockets;
        glm::vec3 start{0.0f};
        glm::vec3 bend{0.0f}; // of the way
        glm::vec3 off{0.0f};  // from the middle of the head
        glm::vec3 at{0.0f};
        glm::vec3 way{0.0f, 1.0f, 0.0f};
        float wait = 0.0f;    // before it flies
        float age = 0.0f;
        float flight = 1.0f;
        bool last = false;
        bool show = false;    // without any effect on the fight
    };
    struct Gondola {
        float turn = 0.0f;
        bool leaps = false; // in front of a bomb
        float leap = 0.0f;  // 0..1
        glm::vec3 from{0.0f}, at{0.0f};
    };

    void begin(Scene& scene, RideId ride);
    void launch(RideId ride, int count, bool show, const glm::vec3& head);
    void updateShots(Scene& scene, float dt);
    void updateGondolas(Scene& scene, float dt);
    void arrive(Scene& scene, const Shot& shot);

    std::vector<RideId> m_order;
    size_t m_turn = 0;
    float m_meter = 0.0f;
    bool m_called = false;
    int m_calls = 0;
    RideId m_last = RideId::Rockets;
    float m_cryAge = 1e3f;
    float m_time = 0.0f;
    std::vector<Shot> m_shots;
    std::vector<Gondola> m_gondolas;
    float m_dashLeft = 0.0f;
    float m_dashAge = 0.0f;
    float m_tiedFor = 0.0f; // seconds that ink or ghosts hold the dragon
    float m_tiedAge = 0.0f;
    RideId m_tiedBy = RideId::GhostHouse;
    int m_saluted = 0;
    Rng m_rng{11};
};

} // namespace park
