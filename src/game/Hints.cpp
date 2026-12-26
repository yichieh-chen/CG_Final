#include "game/Hints.h"

#include <algorithm>

namespace {

constexpr float kFirstHint = 1.5f;  // seconds after the start of a round
constexpr float kPause = 0.7f;      // between two hints
constexpr float kShortest = 2.5f;   // long enough to read it, even when the reason has gone
constexpr int kHitsToLearn = 3;     // that show that the player can fire
constexpr int kWeakHitsToLearn = 4;
constexpr float kHoldSpeedKey = 0.6f;

// Seconds in a round after which a hint gives up.
float patience(Hints::Kind kind)
{
    switch (kind) {
    case Hints::Kind::Mend: return 40.0f;
    case Hints::Kind::Shoot: return 25.0f;
    case Hints::Kind::WeakSpot: return 20.0f;
    case Hints::Kind::Ink: return 15.0f;
    case Hints::Kind::Speed:
    case Hints::Kind::Dash: break;
    }
    return 10.0f;
}

} // namespace

void Hints::startRound()
{
    for (Lesson& l : m_lessons)
        l = {l.progress < 1.0f ? 0.0f : 1.0f, 0.0f};
    m_shown.reset();
    m_now = {};
    m_roundTime = m_pause = 0.0f;
}

void Hints::teach(Kind kind, float share)
{
    float& progress = lesson(kind).progress;
    progress += share;
    if (progress > 0.999f)
        progress = 1.0f;
}

void Hints::notice(SeaTrainRules::Event::Type event)
{
    using Type = SeaTrainRules::Event::Type;
    const bool hit = event == Type::TreasureTaken || event == Type::MonsterHit || event == Type::InkShot || event == Type::BossHit;
    if (hit && m_now.firing) // a chest on the rails takes no bullet
        teach(Kind::Shoot, 1.0f / static_cast<float>(kHitsToLearn));
    if (event == Type::BossHit && m_now.weakSpotOpen)
        teach(Kind::WeakSpot, 1.0f / static_cast<float>(kWeakHitsToLearn));
    if (event == Type::InkShot)
        teach(Kind::Ink, 1.0f);
    if (event == Type::TrackRepaired)
        teach(Kind::Mend, 1.0f);
    if (event == Type::Dash)
        teach(Kind::Dash, 1.0f);
}

bool Hints::settled(Kind kind) const
{
    return lesson(kind).progress >= 1.0f || lesson(kind).shownFor >= patience(kind);
}

bool Hints::due(Kind kind) const
{
    if (settled(kind))
        return false;
    switch (kind) {
    case Kind::Mend: return m_now.trackBroken;
    case Kind::WeakSpot: return m_now.weakSpotOpen;
    case Kind::Ink: return m_now.inkComing;
    case Kind::Shoot: return m_roundTime > kFirstHint;
    case Kind::Speed: return settled(Kind::Shoot) && !m_now.bossThere;
    case Kind::Dash: return settled(Kind::Shoot) && settled(Kind::Speed) && !m_now.bossThere;
    }
    return false;
}

void Hints::updateShown(float dt)
{
    Shown& hint = *m_shown;
    hint.age += dt;
    hint.progress = lesson(hint.kind).progress;
    lesson(hint.kind).shownFor += dt;
    if (hint.progress >= 1.0f)
        hint.doneFor += dt;
    const bool over = hint.progress >= 1.0f ? hint.doneFor >= kTickTime : settled(hint.kind) || (!due(hint.kind) && hint.age >= kShortest);
    if (over) {
        m_shown.reset();
        m_pause = kPause;
    }
}

void Hints::update(const Situation& now, float dt)
{
    m_now = now;
    m_roundTime += dt;
    m_pause = std::max(m_pause - dt, 0.0f);
    if (now.changingSpeed)
        teach(Kind::Speed, dt / kHoldSpeedKey);
    if (m_shown)
        updateShown(dt);
    if (m_shown && m_shown->progress >= 1.0f)
        return; // the tick is to be seen
    for (int i = 0; i < kKinds; ++i) {
        const Kind kind = static_cast<Kind>(i);
        if (m_shown && m_shown->kind <= kind)
            return; // nothing is more urgent
        const bool urgent = kind < Kind::Shoot;
        if (due(kind) && (urgent || m_pause <= 0.0f)) {
            m_shown = Shown{kind};
            return;
        }
    }
}
