#pragma once

#include "world/World.h"

#include <optional>

// The whirlpool that the boss opens beside the track: where it opens, how it holds the train, and how
// the train gets away. Rules only, without drawing or sound.
class Vortex {
public:
    static constexpr float kRadius = 17.0f;
    static constexpr float kHitRadius = 5.0f; // of the heart, for bullets
    static constexpr float kStirTime = 1.6f;  // a ring of foam shows where it will be
    static constexpr float kOpenTime = 1.3f;
    static constexpr float kCloseTime = 1.2f;
    static constexpr float kLongest = 8.5f;   // from the moment that it opens until it closes by itself
    static constexpr float kMostHeld = 0.82f; // share of the way that a train in its grip loses

    enum class Stage { Gone, Stirring, Open, Closing };
    enum class Hit { Miss, Heart, Burst };

    struct Place {
        glm::vec2 center{0.0f};
        float height = 0.0f; // of the heart above the sea; it rises where the gun could not point so far down
        float holdAt = 0.0f; // arc length at which the engine is stuck
        float side = 1.0f;   // of the track: 1 = to the right
    };
    struct Events {
        bool opened = false;
        bool caught = false; // the train
        bool torn = false;   // the train has torn itself loose
        bool closing = false;
    };

    // Beside the track ahead of the train, as it will be there after `delay` seconds: in open water, in sight,
    // and so that the gun reaches the heart from the train that is held. Not everywhere is there such a place.
    static std::optional<Place> findPlace(const World& world, const glm::vec3& boss, float delay);

    void stir(const Place& place, int heartHealth); // announces it there
    void close();
    void stop(World& world); // at once
    // Holds the train back. covered = how far it has come in this step.
    Events update(World& world, float covered, float dt);
    Events advance(float dt); // the same without a train, to look at
    Hit hit(const glm::vec3& position, float radius);

    Stage stage() const { return m_stage; }
    bool there() const { return m_stage != Stage::Gone; }
    bool beating() const { return m_stage == Stage::Open && m_health > 0; } // the heart can be shot
    const Place& place() const { return m_place; }
    glm::vec3 heart() const;
    float health() const { return static_cast<float>(m_health) / static_cast<float>(m_fullHealth); } // of the heart, 0..1
    float flash() const { return m_flash; }       // 1 right after a hit
    float strength() const { return m_strength; } // 0..1
    float turn() const { return m_turn; }         // radians so far
    float grip() const { return m_grip; }         // on the train, 0..1
    float heldFor() const { return m_heldFor; }   // seconds
    float creep() const;                          // share of its speed that the train keeps
    float age() const { return m_age; }           // seconds in this stage

private:
    void enter(Stage stage);
    void pull(World& world, float covered, float dt, Events& events);

    Stage m_stage = Stage::Gone;
    Place m_place;
    float m_age = 0.0f;
    int m_fullHealth = 1;
    int m_health = 0; // bullets
    float m_strength = 0.0f;
    float m_closeFrom = 0.0f; // strength when it began to close
    float m_turn = 0.0f;
    float m_flash = 0.0f;
    float m_grip = 0.0f;
    float m_heldFor = 0.0f;
    float m_pulling = 0.0f; // seconds of the dash that tears the train loose
    bool m_caught = false;
    bool m_lost = false; // the train has got away
};
