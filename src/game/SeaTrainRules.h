#pragma once

#include "core/Rng.h"
#include "game/Bonuses.h"
#include "game/Difficulty.h"
#include "game/FlyingFish.h"
#include "game/GameMode.h"
#include "game/Rank.h"
#include "game/Terrain.h"
#include "game/Turret.h"
#include "game/Waves.h"
#include "render/Water.h"
#include "world/World.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <vector>

// The rules of a round, without drawing, sound or OpenGL, so that tests can
// play whole rounds. SeaTrainMode shows the state and turns the events into
// effects. The caller moves the train; the rules only set its boost.
class SeaTrainRules {
public:
    enum class Act { Treasure, Monsters, Boss, Results };
    using Outcome = RoundOutcome;

    static constexpr int kActs = 3;
    static constexpr int kSeaTreasures = 10;
    static constexpr int kMonsters = Waves::kMonsters;
    static constexpr int kFish = Waves::kSchools * FishSchool::kFish;
    static constexpr float kMonsterScale = 1.5f;
    static constexpr float kTreasureScale = 2.2f;
    static constexpr float kInkRadius = 1.9f;    // of the core, which must reach a car
    static constexpr float kInkHitRadius = 3.8f; // for bullets; the drops around the core go this far
    static constexpr float kMonsterRadius = 8.0f;
    static constexpr float kFan = 0.07f; // radians between two bullets of the spread shot

    struct Monster {
        enum class State { Rising, Swimming, Telegraph, Dying, Leaving };
        int id = 0;
        State state = State::Rising;
        glm::vec3 position{0.0f}; // of the waterline
        glm::vec2 push{0.0f};     // knock-back velocity
        float yaw = 0.0f;
        float tilt = 0.0f;        // leaning back after a hit
        float timer = 0.0f;       // since the state began
        float age = 0.0f;
        float attackIn = 0.0f;
        float flash = 0.0f;       // 1 right after a hit
        float dissolve = 0.0f;
        int health = 1; // bullets

        glm::vec3 center() const { return position + glm::vec3(0.0f, 7.0f, 0.0f); }
        bool alive() const { return state != State::Dying && state != State::Leaving; }
    };
    struct Treasure {
        int id = 0;
        bool onRails = false;
        float param = 0.0f; // of the track, on the rails only; an arc length would change while the track is broken
        glm::vec3 position{0.0f};
        float age = 0.0f;
    };
    struct Projectile {
        ballistics::Motion motion;
        float age = 0.0f;
    };
    struct Shell : Projectile {
        size_t shot = 0; // counted from the start of the round; the bullets of a fan are one shot
        bool fan = false;
    };

    struct Event {
        enum class Type {
            ActStarted, Shot, ShellSplash, ShellExploded, TreasureTaken, MonsterRose, MonsterHit, MonsterBeaten,
            InkThrown, InkShot, InkSplash, TrainHit, SchoolCame, FishLeapt, FishDived, FishShot, FishHitTrain, SchoolBeaten,
            BonusCame, BonusTaken, BonusGone, Dash, BossHit, TrainFell, TrackRepaired, RoundEnded
        };
        Type type;
        glm::vec3 position{0.0f};
        glm::vec3 direction{0.0f};
        int points = 0; // awarded, with the combo already applied
        Bonuses::Kind bonus = Bonuses::Kind::Repair;
    };

    // What the rules must know about the boss, which lives in its own class.
    struct BossLink {
        // Tests a bullet and returns the points that it is worth; 0 = it missed.
        std::function<int(const glm::vec3& position, float radius, float damage)> hit;
        std::optional<glm::vec3> center; // lets the gun aim at it
        float radius = 0.0f;
        bool weak = false;               // its weak spot is open, so hits are worth more
        bool dying = false;              // beaten, the animation is still running
        bool holdFire = false;           // the player is dragging a control point
        std::vector<ballistics::Motion> threats; // what it has thrown; the gun locks on to these as well
        std::optional<glm::vec3> heart; // of its whirlpool, while bullets can hurt it; the same
        float heldFor = 0.0f;           // seconds that the whirlpool has held the train
    };

    explicit SeaTrainRules(const World& world);

    void start(World& world, std::uint32_t seed, Difficulty difficulty = Difficulty::Normal);
    void skipTo(Act act) { beginAct(act); } // right after start(), to show a later part
    // Right after start(): only the boss, who stays for so long, and a train that can take that many times the damage.
    void fightBoss(float seconds, float armour, float railRepair); // railRepair: health from a chest on the rails
    void mend(float share) { m_health = std::min(m_health + share, 1.0f); } // of the train
    void fillEnergy() { m_energy = 1.0f; }
    float bossTime() const { return m_bossTime; } // until it gets away
    void step(World& world, const WaterSettings& water, const GameInput& input, const BossLink& boss, float dt);

    // Reported by the owner of the boss.
    void bossDefeated();
    void trainFell(const glm::vec3& position);
    void trackRepaired(const glm::vec3& position);
    void bombHit(const glm::vec3& position);

    Difficulty difficulty() const { return m_difficulty; }
    const DifficultySettings& settings() const { return settingsOf(m_difficulty); }
    Act act() const { return m_act; }
    float actTime() const { return m_actTime; }
    float roundTime() const { return m_roundTime; }
    bool ending() const { return m_endingIn > 0.0f; }
    Outcome outcome() const { return m_outcome; }
    int score() const { return m_score; }
    RoundResult result() const { return {m_score, accuracy(), m_health, m_outcome}; }
    char rank() const { return rankOf(result(), settings()); }
    float health() const { return m_health; }         // 0..1
    float energy() const { return m_energy; }         // 0..1
    bool dashing() const { return m_dashing; }
    int combo() const { return m_combo; }
    int multiplier() const { return 1 + std::min(m_combo / 15, 4); }
    float comboTime() const;                          // 0..1 until the combo ends
    float accuracy() const;                           // 0..1
    bool spreadShot() const { return m_bonuses.left(Bonuses::Kind::Spread) > 0.0f; }
    bool doubleScore() const { return m_bonuses.left(Bonuses::Kind::Double) > 0.0f; }
    int treasuresTaken() const { return m_treasuresTaken; }
    int seaTreasuresLeft() const;                     // still floating or still to come
    int monstersBeaten() const { return m_monstersBeaten; }
    int fishShot() const { return m_fishShot; }
    int bonusesTaken() const { return m_bonusesTaken; }
    int bonusesSeen() const { return m_bonusesSeen; }

    const std::vector<Monster>& monsters() const { return m_monsters; }
    const std::vector<Treasure>& treasures() const { return m_treasures; }
    const std::vector<Shell>& shells() const { return m_shells; }
    const std::vector<Projectile>& ink() const { return m_ink; }
    const std::vector<ballistics::Motion>& threats() const { return m_threats; } // of the boss, as of the last step
    const std::optional<glm::vec3>& heart() const { return m_heart; }            // the same
    float heldFor() const { return m_heldFor; }
    const std::vector<FishSchool>& schools() const { return m_schools; }
    const Bonuses& bonuses() const { return m_bonuses; }
    std::vector<Event> takeEvents();                  // everything since the last call

    const Turret& turret() const { return m_turret; }
    const glm::mat4& gunCar() const { return m_cars.back().body; }
    const std::vector<TrainCarPose>& cars() const { return m_cars; }
    const Terrain& terrain() const { return m_terrain; }
    bool targetLocked() const { return m_locked; }    // something worth shooting is under the crosshair
    bool onTarget() const { return m_onTarget; }      // the barrel has reached the direction asked for
    bool tooLow() const { return m_tooLow; }          // the roof keeps the barrel from pointing that far down
    bool canPointAt(const glm::vec3& target) const;   // in range, barrel clear of the roof, no hill in between

    // After the train has been moved by hand.
    void updateCars(const World& world);

private:
    struct Target {
        ballistics::Motion motion;
        bool locked = false;
    };

    Target findTarget(const Ray& aim, const BossLink& boss) const;
    void updateDrive(World& world, const GameInput& input, float dt);
    void updateGun(const World& world, const GameInput& input, const BossLink& boss, float dt);
    void updateShells(const BossLink& boss, float dt);
    void updateTreasures(const World& world, const WaterSettings& water, float dt);
    void updateWaves(const World& world, float dt);
    void updateMonsters(const World& world, const WaterSettings& water, float dt);
    void updateFish(const World& world, const WaterSettings& water, float dt);
    void updateInk(float dt);
    void updateBonuses(const World& world, const WaterSettings& water, const BossLink& boss, float dt);
    void updateAct(const World& world, const BossLink& boss, float dt);

    void beginAct(Act act);
    void beginEnding(Outcome outcome, float delay);
    void award(Event::Type type, const glm::vec3& position, int points, const glm::vec3& direction = glm::vec3(0.0f));
    void hurtTrain(Event::Type type, const glm::vec3& position, float damage);
    bool touchesTrain(const glm::vec3& position, float radius) const;
    bool addMonster(const World& world);
    void hitMonster(Monster& monster, const glm::vec3& shellVelocity);
    bool shootFish(const glm::vec3& from, const glm::vec3& to);
    void countHit(const Shell& shell);
    void forgiveShells();
    void throwInk(const World& world, Monster& monster);
    std::optional<glm::vec3> findSeaSpot(const World& world, float nearest, float farthest, float farthestAhead = 140.0f);
    void addRailTreasure(const World& world);
    int secondsInReach(const World& world, const glm::vec3& target) const;
    bool leaveBonus(const World& world, const glm::vec3& position, int seconds); // it must be in reach that long
    void takeBonus(size_t index);

    Terrain m_terrain;
    Rng m_rng{1};
    Turret m_turret;
    std::vector<TrainCarPose> m_cars;
    std::vector<Monster> m_monsters;
    std::vector<Treasure> m_treasures;
    std::vector<Shell> m_shells;
    std::vector<Projectile> m_ink;
    std::vector<ballistics::Motion> m_threats;
    std::optional<glm::vec3> m_heart;
    float m_heldFor = 0.0f;
    std::vector<FishSchool> m_schools;
    Bonuses m_bonuses;
    std::vector<Event> m_events;

    Difficulty m_difficulty = Difficulty::Normal;
    Act m_act = Act::Results;
    Outcome m_outcome = Outcome::Lost;
    float m_actTime = 0.0f;
    float m_roundTime = 0.0f;
    float m_endingIn = 0.0f; // counts down once the round is decided
    float m_health = 1.0f;
    float m_armour = 1.0f;
    float m_bossTime = 0.0f;
    float m_railRepair = 0.0f;
    float m_energy = 1.0f;
    bool m_dashing = false;
    float m_reload = 0.0f;
    bool m_locked = false;
    bool m_onTarget = false;
    bool m_tooLow = false;

    int m_score = 0;
    int m_combo = 0;
    float m_comboLeft = 0.0f;
    std::vector<bool> m_shots; // one for each time the gun has fired: has it hit something, or is it free?
    int m_shotsHit = 0;
    int m_shotsFree = 0; // they do not count
    int m_treasuresTaken = 0;
    int m_monstersBeaten = 0;
    int m_fishShot = 0;
    int m_bonusesTaken = 0;
    int m_bonusesSeen = 0;

    Waves m_waves;
    float m_schoolSide = 1.0f; // of the train, for the next one
    int m_nextId = 0;
    int m_seaTreasuresAdded = 0;
    float m_nextSeaTreasure = 0.0f;
    float m_nextRailTreasure = 0.0f;
    std::optional<glm::vec3> m_schoolPlace; // where a whole school was shot
    float m_nextBonusTry = 0.0f;
    int m_bossBonuses = 0; // that the last act still has
};
