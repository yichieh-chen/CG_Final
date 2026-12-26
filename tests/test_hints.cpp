// The hints for new players: one at a time, at the right moment, gone when done.
#include "check.h"
#include "game/Hints.h"

#include <cmath>
#include <string>
#include <vector>

namespace {

using Kind = Hints::Kind;
using Type = SeaTrainRules::Event::Type;

constexpr float kDt = 1.0f / 60.0f;

// A round that has just begun, without the boss.
Hints newRound()
{
    Hints hints;
    hints.startRound();
    for (const Kind firstStep : {Kind::Shoot, Kind::Speed, Kind::Dash})
        hints.offer(firstStep, true);
    return hints;
}

void wait(Hints& hints, float seconds, const GameInput& input = {})
{
    for (float t = 0.0f; t < seconds; t += kDt)
        hints.update(input, kDt);
}

bool shows(const Hints& hints, Kind kind)
{
    return hints.shown() && hints.shown()->kind == kind;
}

GameInput firing()
{
    GameInput input;
    input.fire = true;
    return input;
}

void testFirstSteps()
{
    Hints hints = newRound();
    wait(hints, 1.5f);
    CHECK(!hints.shown());
    wait(hints, 1.0f);
    CHECK(shows(hints, Kind::Shoot) && hints.shown()->progress == 0.0f);

    for (int i = 0; i < 5; ++i)
        hints.notice(Type::TreasureTaken); // driven through: teaches nothing about the gun
    wait(hints, 5.0f, firing());
    CHECK(shows(hints, Kind::Shoot) && hints.shown()->progress == 0.0f);
    hints.notice(Type::TreasureTaken);
    hints.notice(Type::Shot);
    hints.notice(Type::ShellSplash);
    wait(hints, 0.1f, firing());
    CHECK(std::abs(hints.shown()->progress - 1.0f / 3.0f) < 1e-3f);
    hints.notice(Type::TreasureTaken);
    hints.notice(Type::TreasureTaken);
    wait(hints, 0.5f * Hints::kTickTime);
    CHECK(shows(hints, Kind::Shoot) && hints.shown()->progress == 1.0f && hints.shown()->doneFor > 0.0f);
    wait(hints, 0.6f * Hints::kTickTime);
    CHECK(!hints.shown());

    wait(hints, 1.0f);
    CHECK(shows(hints, Kind::Speed));
    GameInput faster;
    faster.accelerate = true;
    wait(hints, 0.3f, faster);
    CHECK(hints.shown()->progress > 0.3f && hints.shown()->progress < 0.7f);
    wait(hints, 0.4f, faster);
    CHECK(hints.shown()->progress == 1.0f);
    wait(hints, 2.0f);
    CHECK(shows(hints, Kind::Dash));
    hints.notice(Type::Dash);
    wait(hints, 2.0f);
    CHECK(!hints.shown());
    wait(hints, 60.0f);
    CHECK(!hints.shown());

    hints.startRound(); // all this is known now
    for (const Kind firstStep : {Kind::Shoot, Kind::Speed, Kind::Dash})
        hints.offer(firstStep, true);
    wait(hints, 60.0f);
    CHECK(!hints.shown());
}

void testPatience()
{
    // Nobody does anything: every hint gives up, and comes back in the next round.
    Hints hints;
    for (int round = 0; round < 2; ++round) {
        hints.startRound();
        std::vector<Kind> order;
        float busy = 0.0f;
        for (float t = 0.0f; t < 90.0f; t += kDt) {
            for (const Kind firstStep : {Kind::Shoot, Kind::Speed, Kind::Dash})
                hints.offer(firstStep, true);
            hints.update({}, kDt);
            if (hints.shown() && (order.empty() || order.back() != hints.shown()->kind))
                order.push_back(hints.shown()->kind);
            busy += hints.shown() ? kDt : 0.0f;
        }
        CHECK((order == std::vector<Kind>{Kind::Shoot, Kind::Speed, Kind::Dash}));
        CHECK(!hints.shown() && busy > 40.0f && busy < 50.0f);
    }
}

void testUrgent()
{
    Hints hints = newRound();
    wait(hints, 5.0f);
    CHECK(shows(hints, Kind::Shoot));
    hints.offer(Kind::Ink, true);
    hints.update({}, kDt);
    CHECK(shows(hints, Kind::Ink)); // at once
    hints.offer(Kind::Ink, false);
    wait(hints, 1.0f);
    CHECK(shows(hints, Kind::Ink)); // long enough to read it, although the ink has landed
    wait(hints, 3.0f);
    CHECK(shows(hints, Kind::Shoot)); // back to the lesson
    hints.offer(Kind::Ink, true);
    hints.update({}, kDt);
    CHECK(shows(hints, Kind::Ink));
    hints.notice(Type::InkShot);
    wait(hints, 0.5f);
    CHECK(shows(hints, Kind::Ink) && hints.shown()->progress == 1.0f);
    wait(hints, 10.0f);
    CHECK(shows(hints, Kind::Shoot)); // the ink is known
}

void testBoss()
{
    Hints hints;
    hints.startRound();
    hints.notice(Type::BossHit); // its body
    wait(hints, 20.0f, firing());
    CHECK(!hints.shown()); // nothing is offered

    hints.offer(Kind::WeakSpot, true);
    wait(hints, 1.0f, firing());
    CHECK(shows(hints, Kind::WeakSpot) && hints.shown()->progress == 0.0f);
    hints.offer(Kind::Mend, true);
    hints.update({}, kDt);
    CHECK(shows(hints, Kind::Mend)); // before anything else
    hints.notice(Type::TrackRepaired);
    wait(hints, Hints::kTickTime + 0.2f, firing());
    CHECK(shows(hints, Kind::WeakSpot));
    for (int i = 0; i < 4; ++i)
        hints.notice(Type::BossHit);
    wait(hints, Hints::kTickTime + 0.2f, firing());
    CHECK(!hints.shown());
    wait(hints, 20.0f);
    CHECK(!hints.shown());

    // What the game itself has to notice.
    hints.offer(Kind::Bombs, true);
    hints.learn(Kind::Bombs, 0.5f);
    wait(hints, 1.0f);
    CHECK(shows(hints, Kind::Bombs) && hints.shown()->progress == 0.5f);
    hints.learn(Kind::Bombs, 0.5f);
    wait(hints, Hints::kTickTime + 0.2f);
    CHECK(!hints.shown());

    // A dash takes the train out of the whirlpool.
    hints.offer(Kind::Whirlpool, true);
    wait(hints, 1.0f);
    CHECK(shows(hints, Kind::Whirlpool));
    hints.notice(Type::Dash);
    wait(hints, 0.1f);
    CHECK(hints.shown() && hints.shown()->progress == 1.0f);
}

void testWords()
{
    for (int i = 0; i < Hints::kKinds; ++i) {
        const Hints::Lesson& lesson = Hints::lesson(static_cast<Kind>(i));
        const std::string words = lesson.words;
        CHECK(words.size() < 45 && words[0] == '[' && words.find(']') != std::string::npos); // short, with a picture first
        CHECK(lesson.patience >= 5.0f && lesson.patience <= 60.0f);
    }
}

} // namespace

int main()
{
    testFirstSteps();
    testPatience();
    testUrgent();
    testBoss();
    testWords();
    return 0;
}
