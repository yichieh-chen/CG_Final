#pragma once

#include "game/SeaTrainRules.h"

#include <array>
#include <optional>

// Teaches a new player the controls: one hint at a time, when it is needed, until it has been done.
// Only the rules; HintPlate draws them.
class Hints {
public:
    enum class Kind { Mend, WeakSpot, Ink, Shoot, Speed, Dash }; // the most urgent first
    static constexpr int kKinds = 6;
    static constexpr float kTickTime = 1.0f; // a hint stays that long after it has been done

    // What the player is doing and what there is to do in one step.
    struct Situation {
        bool firing = false;
        bool changingSpeed = false;
        bool inkComing = false; // in the air, or a monster is about to throw it
        bool trackBroken = false;
        bool weakSpotOpen = false;
        bool bossThere = false; // the player has no time for anything else
    };

    struct Shown {
        Kind kind = Kind::Shoot;
        float age = 0.0f;      // seconds
        float progress = 0.0f; // 0..1; done at 1
        float doneFor = 0.0f;  // seconds
    };

    void startRound(); // what has been done once does not come again
    void notice(SeaTrainRules::Event::Type event);
    void update(const Situation& now, float dt);
    const std::optional<Shown>& shown() const { return m_shown; }

private:
    struct Lesson {
        float progress = 0.0f;
        float shownFor = 0.0f; // in this round
    };

    Lesson& lesson(Kind kind) { return m_lessons[static_cast<size_t>(kind)]; }
    const Lesson& lesson(Kind kind) const { return m_lessons[static_cast<size_t>(kind)]; }
    void teach(Kind kind, float share);
    bool settled(Kind kind) const; // done, or shown for long enough
    bool due(Kind kind) const;
    void updateShown(float dt);

    std::array<Lesson, kKinds> m_lessons;
    std::optional<Shown> m_shown;
    Situation m_now;
    float m_roundTime = 0.0f;
    float m_pause = 0.0f; // after a hint
};
