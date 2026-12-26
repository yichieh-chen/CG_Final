#include "game/Hints.h"

#include <algorithm>
#include <iterator>

namespace {

constexpr float kFirstHint = 1.8f;  // seconds after the start of a round, when the name of the act has moved aside
constexpr float kPause = 0.7f;      // between two hints
constexpr float kShortest = 2.5f;   // long enough to read it, even when the reason has gone
constexpr float kHoldSpeedKey = 0.6f;
constexpr float kHitsToLearn = 3.0f; // that show that the player can fire
constexpr float kWeakHitsToLearn = 4.0f;

bool isFirstStep(Hints::Kind kind)
{
    return kind >= Hints::Kind::Shoot;
}

} // namespace

const Hints::Lesson& Hints::lesson(Kind kind)
{
    static constexpr Lesson kLessons[] = {
        {"[DRAG] DRAG THE GLOWING POINT BACK", Ring::Point, 40.0f},
        {"[MOUSE] SHOOT ITS HEART OR [SHIFT] DASH", Ring::Heart, 15.0f},
        {"[MOUSE] SHOOT THE BOMBS", Ring::Danger, 15.0f},
        {"[MOUSE] SHOOT WHILE ITS EYES GLOW", Ring::WeakSpot, 20.0f},
        {"[MOUSE] SHOOT THE FLYING INK", Ring::Danger, 15.0f},
        {"[MOUSE] AIM AND HOLD TO FIRE", Ring::None, 25.0f},
        {"[W] FASTER  [S] SLOWER", Ring::None, 10.0f},
        {"[SHIFT] HOLD TO DASH", Ring::None, 10.0f},
    };
    static_assert(std::size(kLessons) == kKinds, "one line for each hint");
    return kLessons[static_cast<size_t>(kind)];
}

void Hints::startRound()
{
    for (State& s : m_states)
        s = {s.progress < 1.0f ? 0.0f : 1.0f, 0.0f, false};
    m_shown.reset();
    m_firing = false;
    m_roundTime = m_pause = 0.0f;
}

void Hints::learn(Kind kind, float share)
{
    float& progress = state(kind).progress;
    progress += share;
    if (progress > 0.999f)
        progress = 1.0f;
}

void Hints::notice(SeaTrainRules::Event::Type event)
{
    using Type = SeaTrainRules::Event::Type;
    const bool hit = event == Type::TreasureTaken || event == Type::MonsterHit || event == Type::InkShot || event == Type::BossHit;
    if (hit && m_firing) // a chest on the rails takes no bullet
        learn(Kind::Shoot, 1.0f / kHitsToLearn);
    if (event == Type::BossHit && state(Kind::WeakSpot).offered)
        learn(Kind::WeakSpot, 1.0f / kWeakHitsToLearn);
    if (event == Type::InkShot)
        learn(Kind::Ink);
    if (event == Type::TrackRepaired)
        learn(Kind::Mend);
    if (event == Type::Dash) {
        learn(Kind::Dash);
        if (state(Kind::Whirlpool).offered)
            learn(Kind::Whirlpool);
    }
}

bool Hints::settled(Kind kind) const
{
    return state(kind).progress >= 1.0f || state(kind).shownFor >= lesson(kind).patience;
}

bool Hints::due(Kind kind) const
{
    const bool ready = !isFirstStep(kind) || (m_roundTime > kFirstHint && m_pause <= 0.0f);
    return ready && state(kind).offered && !settled(kind);
}

void Hints::updateShown(float dt)
{
    Shown& hint = *m_shown;
    hint.age += dt;
    hint.progress = state(hint.kind).progress;
    state(hint.kind).shownFor += dt;
    if (hint.progress >= 1.0f)
        hint.doneFor += dt;
    const bool over = hint.progress >= 1.0f ? hint.doneFor >= kTickTime : settled(hint.kind) || (!due(hint.kind) && hint.age >= kShortest);
    if (over) {
        m_shown.reset();
        m_pause = kPause;
    }
}

void Hints::update(const GameInput& input, float dt)
{
    m_firing = input.fire && !input.mouseOverUi;
    m_roundTime += dt;
    m_pause = std::max(m_pause - dt, 0.0f);
    if (input.accelerate || input.brake)
        learn(Kind::Speed, dt / kHoldSpeedKey);
    if (m_shown)
        updateShown(dt);
    if (m_shown && m_shown->progress >= 1.0f)
        return; // the tick is to be seen
    for (int i = 0; i < kKinds; ++i) {
        const Kind kind = static_cast<Kind>(i);
        if (m_shown && m_shown->kind <= kind)
            return; // nothing is more urgent
        if (due(kind)) {
            m_shown = Shown{kind};
            return;
        }
    }
}
