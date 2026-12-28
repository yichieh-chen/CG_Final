#pragma once

#include "core/Rng.h"
#include "game/Terrain.h"
#include "game/Turret.h"
#include "render/Water.h"
#include "world/World.h"

#include <array>
#include <vector>

// Six flying fish that attack the train together. They race along just under the surface and leap out
// one after the other, every row of leaps closer than the one before. At last they throw themselves at
// the train. Every row is planned ahead for a place that the gun will see and reach by then.
class FishSchool {
public:
    static constexpr int kFish = 6;
    static constexpr float kScale = 2.0f;     // of the model
    static constexpr float kHitRadius = 5.0f; // for bullets; forgives small misses

    // Between two leaps, under water: a cubic Hermite curve.
    struct Way {
        glm::vec2 from{0.0f};
        glm::vec2 leave{0.0f}; // velocity at the beginning
        glm::vec2 to{0.0f};
        glm::vec2 arrive{0.0f}; // velocity at the end
        float time = 1.0f;

        glm::vec2 at(float t) const; // seconds since the beginning
    };
    struct Fish {
        enum class State { Hidden, Swimming, Leaping, Attacking, Shot, Gone };
        State state = State::Hidden;
        ballistics::Motion motion; // now; gravity only in the air
        float timer = 0.0f;        // since the state began
        Way way;                   // to the next leap
        ballistics::Motion leap;   // the next one
        float leapAt = 0.0f;       // age of the school when it begins
        float depth = 0.0f;        // where it began to swim

        bool inAir() const { return state == State::Leaping || state == State::Attacking; }
        bool active() const { return state != State::Shot && state != State::Gone; }
    };
    struct Splash {
        ballistics::Motion motion;
        bool leaving = false; // the water, or diving into it
    };

    FishSchool(std::uint32_t seed, int rows, float side); // side of the train on which they come: -1 or 1

    void step(const World& world, const WaterSettings& water, const Terrain& terrain, float dt);
    void remove(size_t index, bool shot); // hit by a bullet, or it has reached the train

    const std::array<Fish, kFish>& fish() const { return m_fish; }
    const std::vector<Splash>& splashes() const { return m_splashes; } // of the last step
    int shot() const { return m_shot; }
    bool over() const;                                   // none is left
    bool coming() const { return m_row > 0; }            // they have found a place for their first leaps
    bool attacking() const { return m_row > m_rows; }    // the next leap or the present one goes at the train
    float leapIn() const { return m_rowBegins - m_age; } // seconds until the next row; negative during it
    glm::vec3 stage() const;                             // the middle of that row

private:
    struct Plan {
        Way way;           // of the leader to the start of the row
        float in = 0.0f;   // seconds until then
        float cost = 0.0f; // lower is better
    };

    bool hidden() const; // all of them are deep down
    Plan findPlan(const World& world, const Terrain& terrain);
    void planRow(const World& world, const Terrain& terrain);
    void swim(Fish& fish, const World& world, const WaterSettings& water, float dt);
    void leaveWater(Fish& fish, size_t index, const World& world);

    Rng m_rng;
    int m_rows;    // before the attack
    int m_row = 0; // how many have been planned
    float m_age = 0.0f;
    float m_side;
    float m_planAt = 0.0f;
    float m_lookingSince = 0.0f; // for a place of the next row
    float m_rowBegins = 0.0f;
    Way m_way; // of the leader to the present row
    int m_shot = 0;
    std::array<Fish, kFish> m_fish;
    std::vector<Splash> m_splashes;
};
