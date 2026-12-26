#pragma once

#include "game/Turret.h"
#include "world/World.h"

#include <algorithm>
#include <array>
#include <vector>

// The rain of ink bombs that the boss spits: where they come down, how they fly and what they hit.
// Rules only, without drawing or sound.
class InkBombs {
public:
    static constexpr int kSalvo = 6; // half of them for the train, half for the sea beside it
    static constexpr float kRadius = 2.5f;
    static constexpr float kHitRadius = 4.8f; // for bullets: small things in the air are hard to hit
    static constexpr float kRingRadius = 6.0f; // of the marked place; a bomb hits nothing outside of it

    struct Place {
        glm::vec3 position{0.0f};
        glm::vec3 up{0.0f, 1.0f, 0.0f}; // of the rails or the water there
        bool onTrack = false;
    };
    struct Bomb {
        ballistics::Motion motion;
        Place target;
        float age = 0.0f;
        float flight = 1.0f; // seconds from the mouth to the target
        float flash = 0.0f;  // 1 right after a hit
        int health = 2;      // bullets

        float progress() const { return std::min(age / flight, 1.0f); }
    };
    // What a bomb leaves behind: drops that fly apart, or a stain on the water.
    struct Remains {
        glm::vec3 position{0.0f};
        glm::vec3 velocity{0.0f};
        bool stain = false;
        float age = 0.0f;
    };
    struct Event {
        enum class Type { Spat, Splashed, HitRails, HitTrain };
        Type type = Type::Spat;
        glm::vec3 position{0.0f};
    };
    enum class Hit { Miss, Damaged, Burst };

    void clear();
    // Chooses the places for a whole salvo at once, for a train that goes on as it does now: whoever
    // changes his speed when the first bomb flies gets away. pause = seconds between two bombs.
    void aim(const World& world, const glm::vec3& mouth, float pause);
    int toSpit() const { return kSalvo - m_spat; } // of the salvo
    void spit(const glm::vec3& mouth);
    // A single one at a place that the caller has chosen.
    void throwAt(const glm::vec3& from, const Place& place, float flight);
    std::vector<Event> update(const World& world, float dt);
    Hit hit(const glm::vec3& position, float radius);
    void burstAll(); // in the air, without harm

    const std::vector<Bomb>& flying() const { return m_bombs; }
    const std::vector<Remains>& remains() const { return m_remains; }

    static constexpr float kStainTime = 4.5f;
    static constexpr float kBurstTime = 0.9f;

private:
    void burst(const Bomb& bomb);

    std::array<Place, kSalvo> m_salvo;
    int m_spat = kSalvo; // of these
    std::vector<Bomb> m_bombs;
    std::vector<Remains> m_remains;
    std::vector<Event> m_events; // of the bombs spat since the last update
};
