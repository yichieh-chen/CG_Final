#pragma once

#include "core/Picking.h"
#include "core/Rng.h"
#include "game/GameMode.h"
#include "game/InkBombs.h"
#include "game/Vortex.h"
#include "world/World.h"

#include <optional>
#include <vector>

// The rules of the boss fight without any drawing, sound or OpenGL. It moves the boss, breaks and
// mends the track, and reports what happened so that BossFight can turn it into effects.
class BossLogic {
public:
    enum class State { Inactive, Rising, Idle, Telegraph, Strike, Recover, Diving, Dying };
    enum class Attack { Wave, Bombs, Whirlpool }; // each phase brings a new one

    static constexpr float kGapLength = 24.0f;
    static constexpr float kFairSeconds = 8.0f; // the train never needs less time to reach a new gap

    struct Events {
        bool roar = false;
        bool dived = false;         // it swims to a place with a better view of the train
        bool newPhase = false;      // it has lost a third of its health and flies into a rage
        bool slam = false;          // the wave starts; see wave()
        bool trackBroken = false;
        bool trackRepaired = false; // by the player
        bool trackHealed = false;   // by itself
        bool trainFell = false;     // fallPosition() tells where
        bool died = false;
        bool finished = false;      // the fight is over; nothing more will happen
        std::vector<InkBombs::Event> bombs;
        Vortex::Events whirlpool;
    };

    struct Wave {
        bool running = false;
        glm::vec2 origin{0.0f};
        glm::vec2 direction{0.0f, 1.0f};
        float travelled = 0.0f;
        float reach = 0.0f; // distance from the origin to the point it will break
    };

    enum class Hit { Miss, Body, WeakSpot, Bomb, BombBurst, Heart, HeartBurst };

    // health: damage on the weak spots. exact: bombs and gaps get the train only when they touch it in the picture.
    void start(World& world, float health = 24.0f, bool exact = false);
    void stop(World& world); // gives back the track that existed at start()
    void retreat() { m_retreats = true; } // dives and does not come up again: the round is over
    Events update(World& world, const GameInput& input, float swell, float dt);
    Hit hit(const glm::vec3& position, float radius, float damage);

    // Help from outside. It has come up and can be reached:
    bool up() const { return m_state == State::Idle || m_state == State::Telegraph || m_state == State::Strike || m_state == State::Recover; }
    // Interrupts what it does, if it is up; its weak spots are open for so long. still: it cannot move meanwhile.
    bool daze(float seconds, bool still = false);
    bool held() const { return m_heldFor > 0.0f; }
    void blast(float damage) { hurt(damage); } // from something larger than the gun
    void shootDown(const glm::vec3& position); // a bomb there
    void hardenBombs(int bullets) { m_bombs.toughness = bullets; }
    void repair() { m_repairNow = m_break.active; } // as if the player had done it

    State state() const { return m_state; }
    Attack attack() const { return m_attack; } // the one that it announces, carries out or rests from
    float stateTime() const { return m_stateTime; }
    float stateProgress() const; // 0..1 for the states with a fixed length
    float strikeTime() const;    // of this attack
    int phase() const { return m_phase; } // 0..2
    bool raging() const { return m_rage > 0.0f; } // the moment that begins a new phase
    float recoil() const { return m_recoil; }     // 1 while it spits a bomb
    float healthFraction() const;
    float fullHealth() const { return m_fullHealth; }

    const glm::vec3& home() const { return m_home; }
    glm::mat4 headTransform() const;
    glm::vec3 mouth() const;
    float yaw() const { return m_yaw; }
    bool weakSpotsOpen() const { return m_state == State::Recover && m_openLeft > 0.0f; }
    std::optional<glm::vec3> hint() const;  // what the player should act on: the glowing point or a weak spot
    std::optional<glm::vec3> focus() const; // where the view should lead: the same, its goal, or else the head

    const Wave& wave() const { return m_wave; }
    const InkBombs& bombs() const { return m_bombs; }
    const Vortex& vortex() const { return m_vortex; }
    bool trackBroken() const { return m_break.active; }
    const glm::vec3& brokenPoint() const { return m_break.point; }
    const glm::vec3& repairTarget() const { return m_break.original.position; }
    const glm::vec3& fallPosition() const { return m_fallPosition; }
    bool brakingTrain() const { return m_braking; }
    bool dragging() const { return m_dragging; }
    // The pointer is on the glowing point, or the button that dragged it is still down.
    bool capturingMouse() const { return m_break.active ? m_dragging || m_hovering : m_holdUntilRelease; }

    // Open water near the track and away from islands, in sight of the train from `delay` seconds on.
    static glm::vec3 findHome(const World& world, float delay = 0.0f);

    // In the coordinates of the head model.
    static constexpr glm::vec3 kEye{5.7f, 26.9f, 7.3f}; // and its mirror image
    static constexpr glm::vec3 kMouth{0.0f, 17.5f, 21.0f};

private:
    struct Break {
        bool active = false;
        int index = 0;
        ControlPoint original;
        glm::vec3 thrown{0.0f}; // where the wave leaves the point
        glm::vec3 point{0.0f};
        float age = 0.0f;
        float healIn = 0.0f;
    };

    struct Spot {
        glm::vec2 position{0.0f};
        float cost = 0.0f; // for the place alone, wherever the train is
    };

    // The next attack from a place, in seconds from now: the boss is up, it opens its weak spots, and
    // the player has had time to hit them.
    struct Visit {
        float up = 0.0f;
        float rest = 0.0f;
        float end = 0.0f;
        float held = 0.0f; // just before the rest a whirlpool holds the train for so long
    };

    struct Glimpse {
        glm::mat4 car{1.0f};
        glm::vec3 gun{0.0f};
        bool rest = false; // the player wants to hit the weak spots now
    };

    static std::vector<Spot> findSpots(const World& world);
    static Visit visit(int phase, Attack attack, float up, float idle);
    static std::vector<Glimpse> lookAhead(const World& world, const Visit& visit);
    static float outOfReach(const Glimpse& glimpse, const glm::vec2& spot); // 0..1, for the open mouth
    static float viewCost(const World& world, const std::vector<Glimpse>& glimpses, const glm::vec2& spot);
    static Spot bestSpot(const World& world, const std::vector<Spot>& spots, const Visit& visit);
    float costOfStaying(const World& world, float idle) const;
    bool wantsToMove(const World& world, float idle) const;
    bool timeToMove(const World& world, float idle, float dt);
    bool leftBehind(const World& world, float dt);
    void dive();
    void surface(const World& world, const Spot& spot, float riseTime);

    void enterState(State state);
    void hurt(float damage);
    float phaseEnd() const; // its health when this phase is over
    float nose() const { return m_bombs.exact ? 0.0f : 5.0f; } // of the train, ahead of its position
    float telegraphTime() const;
    Attack nextAttack() const { return m_next; }
    void planNext();
    bool canAttack(const World& world, float dt); // the next attack has a place; otherwise it plans another one in the end
    void announce(const World& world);
    void holdTrain(const World& world); // while the whirlpool is there
    void beginRest(float open);
    void moveHead(const World& world, float swell, float dt);
    void launchWave(const World& world);
    int choosePoint(const World& world, float trainPosition, bool onCrest) const;
    void breakTrack(World& world);
    void movePoint(World& world, const glm::vec3& position);
    void mendTrack(World& world);
    bool dragPoint(World& world, const GameInput& input); // true when the point is back in place
    void slowTrain(World& world, float dt);
    bool trainInGap(const World& world) const;

    State m_state = State::Inactive;
    float m_stateTime = 0.0f;
    Attack m_attack = Attack::Wave;
    Attack m_before = Attack::Wave; // the attack before that one
    Attack m_next = Attack::Wave;
    int m_phase = 0;
    int m_attacks = 0; // in this phase
    bool m_phaseLost = false; // the next one begins with the next step
    float m_rage = 0.0f;      // seconds left
    float m_fullHealth = 1.0f;
    float m_health = 0.0f;
    float m_openLeft = 0.0f;
    float m_heldFor = 0.0f;
    bool m_repairNow = false;

    std::vector<Spot> m_spots;
    Spot m_spot; // the one at m_home
    bool m_moved = false; // since the last attack
    float m_stay = 0.0f;   // seconds since it came up here
    float m_lookIn = 0.0f; // until it compares places again
    bool m_retreats = false;
    float m_missedFor = 0.0f; // seconds for which the gun has not been able to reach the open mouth
    float m_riseTime = 1.0f;
    float m_diveFrom = 0.0f;
    glm::vec3 m_home{0.0f};
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_roll = 0.0f;
    float m_lift = 0.0f;
    float m_reach = 0.0f; // how far it leans out towards where it looks
    float m_swell = 0.0f;

    std::vector<ControlPoint> m_savedPoints;
    CurveType m_savedType = CurveType::BSpline;

    Wave m_wave;
    InkBombs m_bombs;
    float m_recoil = 0.0f;
    Vortex m_vortex;
    std::optional<Vortex::Place> m_vortexPlace; // for the next one
    float m_searchFor = 0.0f; // seconds that it has looked for one
    float m_searchIn = 0.0f;
    int m_thrown = 0; // bombs at the train that the whirlpool holds
    int m_target = 0;
    int m_lastTarget = -1;
    Break m_break;
    float m_trainPosition = 0.0f; // at the end of the last step
    float m_covered = 0.0f;       // in this step, also when it is held back
    float m_slowFor = 0.0f;
    bool m_braking = false;
    glm::vec3 m_fallPosition{0.0f};

    bool m_dragging = false;
    bool m_hovering = false;
    bool m_holdUntilRelease = false;
    bool m_dragVertical = false;
    glm::vec3 m_dragNormal{0.0f, 1.0f, 0.0f};
    glm::vec3 m_dragStartPoint{0.0f};
    glm::vec3 m_dragStartHit{0.0f};
    PointDrag m_verticalDrag;
    Rng m_random{77};
};
