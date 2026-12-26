#pragma once

#include "game/SeaTrainRules.h"

#include <array>
#include <optional>

// Teaches a new player the controls: one hint at a time, when it is needed, until it has been done.
// Only the rules and the words; HintPlate draws them.
// A new hint is an entry in Kind and a line in lesson(). The game then calls offer() in every step, to
// say whether there is something to do, and learn() when the player has done it.
class Hints {
public:
    // The most urgent first. The last three are the first steps: one after the other from the start of a round.
    enum class Kind { Mend, Whirlpool, Bombs, WeakSpot, Ink, Shoot, Speed, Dash };
    static constexpr int kKinds = static_cast<int>(Kind::Dash) + 1;
    static constexpr float kTickTime = 1.0f; // a hint stays that long after it has been done

    enum class Ring { None, Danger, WeakSpot, Point, Heart }; // that marks the target in the scene
    struct Lesson {
        const char* words; // for hud::Canvas::keyLine()
        Ring ring;
        float patience; // seconds in a round after which it gives up
    };
    static const Lesson& lesson(Kind kind);

    struct Shown {
        Kind kind = Kind::Shoot;
        float age = 0.0f;      // seconds
        float progress = 0.0f; // 0..1; done at 1
        float doneFor = 0.0f;  // seconds
    };

    void startRound(); // what has been done once does not come again
    void offer(Kind kind, bool now) { state(kind).offered = now; }
    void learn(Kind kind, float share = 1.0f);
    void notice(SeaTrainRules::Event::Type event);
    void update(const GameInput& input, float dt);
    const std::optional<Shown>& shown() const { return m_shown; }

private:
    struct State {
        float progress = 0.0f;
        float shownFor = 0.0f; // in this round
        bool offered = false;
    };

    State& state(Kind kind) { return m_states[static_cast<size_t>(kind)]; }
    const State& state(Kind kind) const { return m_states[static_cast<size_t>(kind)]; }
    bool settled(Kind kind) const; // done, or shown for long enough
    bool due(Kind kind) const;
    void updateShown(float dt);

    std::array<State, kKinds> m_states;
    std::optional<Shown> m_shown;
    bool m_firing = false;
    float m_roundTime = 0.0f;
    float m_pause = 0.0f; // after a hint
};
