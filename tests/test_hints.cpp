// The hints for new players: one at a time, at the right moment, gone when done.
#include "check.h"
#include "game/Hints.h"

#include <cmath>
#include <vector>

namespace {

using Kind = Hints::Kind;
using Type = SeaTrainRules::Event::Type;

constexpr float kDt = 1.0f / 60.0f;

void wait(Hints& hints, const Hints::Situation& now, float seconds)
{
    for (float t = 0.0f; t < seconds; t += kDt)
        hints.update(now, kDt);
}

bool shows(const Hints& hints, Kind kind)
{
    return hints.shown() && hints.shown()->kind == kind;
}

Hints::Situation firing()
{
    Hints::Situation now;
    now.firing = true;
    return now;
}

void testFirstSteps()
{
    Hints hints;
    hints.startRound();
    wait(hints, {}, 1.0f);
    CHECK(!hints.shown());
    wait(hints, {}, 1.0f);
    CHECK(shows(hints, Kind::Shoot) && hints.shown()->progress == 0.0f);

    for (int i = 0; i < 5; ++i)
        hints.notice(Type::TreasureTaken); // driven through: teaches nothing about the gun
    wait(hints, firing(), 5.0f);
    CHECK(shows(hints, Kind::Shoot) && hints.shown()->progress == 0.0f);
    hints.notice(Type::TreasureTaken);
    hints.notice(Type::Shot);
    hints.notice(Type::ShellSplash);
    wait(hints, firing(), 0.1f);
    CHECK(std::abs(hints.shown()->progress - 1.0f / 3.0f) < 1e-3f);
    hints.notice(Type::TreasureTaken);
    hints.notice(Type::TreasureTaken);
    wait(hints, {}, 0.5f * Hints::kTickTime);
    CHECK(shows(hints, Kind::Shoot) && hints.shown()->progress == 1.0f && hints.shown()->doneFor > 0.0f);
    wait(hints, {}, 0.6f * Hints::kTickTime);
    CHECK(!hints.shown());

    wait(hints, {}, 1.0f);
    CHECK(shows(hints, Kind::Speed));
    Hints::Situation faster;
    faster.changingSpeed = true;
    wait(hints, faster, 0.3f);
    CHECK(hints.shown()->progress > 0.3f && hints.shown()->progress < 0.7f);
    wait(hints, faster, 0.4f);
    CHECK(hints.shown()->progress == 1.0f);
    wait(hints, {}, 2.0f);
    CHECK(shows(hints, Kind::Dash));
    hints.notice(Type::Dash);
    wait(hints, {}, 2.0f);
    CHECK(!hints.shown());
    wait(hints, {}, 60.0f);
    CHECK(!hints.shown());

    hints.startRound(); // all this is known now
    wait(hints, {}, 60.0f);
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
    Hints hints;
    hints.startRound();
    wait(hints, {}, 5.0f);
    CHECK(shows(hints, Kind::Shoot));
    Hints::Situation ink;
    ink.inkComing = true;
    hints.update(ink, kDt);
    CHECK(shows(hints, Kind::Ink)); // at once
    wait(hints, {}, 1.0f);
    CHECK(shows(hints, Kind::Ink)); // long enough to read it, although the ink has landed
    wait(hints, {}, 3.0f);
    CHECK(shows(hints, Kind::Shoot)); // back to the lesson
    hints.update(ink, kDt);
    CHECK(shows(hints, Kind::Ink));
    hints.notice(Type::InkShot);
    wait(hints, ink, 0.5f);
    CHECK(shows(hints, Kind::Ink) && hints.shown()->progress == 1.0f);
    wait(hints, ink, 10.0f);
    CHECK(shows(hints, Kind::Shoot)); // the ink is known
}

void testBoss()
{
    Hints hints;
    hints.startRound();
    hints.notice(Type::Dash); // found out alone
    Hints::Situation boss = firing();
    boss.bossThere = true;
    for (int i = 0; i < 3; ++i) {
        hints.update(boss, kDt);
        hints.notice(Type::BossHit);
    }
    wait(hints, boss, 20.0f);
    CHECK(!hints.shown()); // no lesson about the speed in front of the boss

    Hints::Situation open = boss;
    open.weakSpotOpen = true;
    wait(hints, open, 1.0f);
    CHECK(shows(hints, Kind::WeakSpot));
    Hints::Situation broken = open;
    broken.trackBroken = true;
    hints.update(broken, kDt);
    CHECK(shows(hints, Kind::Mend)); // before anything else
    hints.notice(Type::TrackRepaired);
    wait(hints, open, Hints::kTickTime + 0.2f);
    CHECK(shows(hints, Kind::WeakSpot));
    for (int i = 0; i < 4; ++i)
        hints.notice(Type::BossHit);
    wait(hints, open, Hints::kTickTime + 0.2f);
    CHECK(!hints.shown());
    wait(hints, broken, 20.0f);
    CHECK(!hints.shown());
}

} // namespace

int main()
{
    testFirstSteps();
    testPatience();
    testUrgent();
    testBoss();
    return 0;
}
