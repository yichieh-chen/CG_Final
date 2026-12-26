#include "check.h"
#include "core/Assets.h"
#include "game/AimBot.h"
#include "game/ChaseCamera.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace {

constexpr float kDt = 1.0f / 60.0f;
using Act = SeaTrainRules::Act;
using Outcome = SeaTrainRules::Outcome;
using Type = SeaTrainRules::Event::Type;

enum class Player { Bot, Idle };

struct Round {
    Outcome outcome = Outcome::Lost;
    float seconds = 0.0f;
    int score = 0;
    float accuracy = 0.0f;
    float health = 0.0f;
    int beaten = 0;
    int treasures = 0;
    int risen = 0;
    int trainHits = 0;
    int schools = 0;
    int fish = 0;
    char rank = ' ';
    float actSeconds[SeaTrainRules::kActs] = {};
};

// Stands in for the real boss, which needs OpenGL: a ball in the sea that moves when the train is far away.
struct FakeBoss {
    glm::vec3 center{0.0f};
    float health = 16.0f;
};

Round play(const std::string& trackFile, int cars, Player player, std::uint32_t seed)
{
    World world;
    world.track.load(assetPath("tracks/" + trackFile + ".txt"));
    world.train.setCarCount(cars);
    world.train.running = true;
    world.train.place(world.track, 0.0f);
    SeaTrainRules rules(world);
    rules.start(world, seed);

    const WaterSettings water;
    ChaseCamera camera;
    camera.reset(Turret::pivot(rules.gunCar()), rules.gunCar());
    FakeBoss boss;
    Round round;
    while (rules.act() != Act::Results) {
        world.time += kDt;
        world.train.update(world.track, kDt);

        SeaTrainRules::BossLink link;
        if (rules.act() == Act::Boss) {
            const glm::vec3 gun = Turret::pivot(rules.gunCar());
            if (boss.center == glm::vec3(0.0f) || glm::distance(gun, boss.center) > 170.0f) {
                const glm::mat4& car = rules.gunCar();
                boss.center = gun + 90.0f * glm::vec3(car[2]) + 70.0f * glm::vec3(car[0]);
                boss.center.y = 14.0f;
            }
            link.center = boss.center;
            link.radius = 10.0f;
            link.hit = [&](const glm::vec3& p, float radius, float damage) {
                if (glm::distance(p, boss.center) > 10.0f + radius)
                    return false;
                boss.health -= damage;
                return true;
            };
        }
        GameInput input;
        input.aim = {camera.eye(), glm::vec3(rules.gunCar()[2])};
        if (player == Player::Bot)
            input = aimBotInput(rules, camera.eye(), link.center);
        rules.step(world, water, input, link, kDt);
        if (boss.health <= 0.0f)
            rules.bossDefeated();
        camera.update(Turret::pivot(rules.gunCar()), rules.gunCar(), input.aim.direction, rules.terrain(), false, kDt);

        for (const SeaTrainRules::Event& event : rules.takeEvents()) {
            round.trainHits += event.type == Type::TrainHit;
            round.risen += event.type == Type::MonsterRose;
            round.schools += event.type == Type::SchoolCame;
        }
        if (rules.act() != Act::Results)
            round.actSeconds[static_cast<int>(rules.act())] += kDt;
        CHECK(rules.health() >= 0.0f && rules.health() <= 1.0f);
        CHECK(rules.energy() >= 0.0f && rules.energy() <= 1.0f);
        CHECK(rules.turret().pitch() >= Turret::minPitch(rules.turret().yaw()) - 1e-3f);
        const glm::vec3 eye = camera.eye();
        CHECK(std::isfinite(eye.x + eye.y + eye.z) && eye.y > 2.0f);
        CHECK(eye.y > rules.terrain().height(eye.x, eye.z));
        CHECK(rules.roundTime() < 400.0f);
    }
    round.outcome = rules.outcome();
    round.seconds = rules.roundTime();
    round.score = rules.score();
    round.accuracy = rules.accuracy();
    round.health = rules.health();
    round.beaten = rules.monstersBeaten();
    round.treasures = rules.treasuresTaken();
    round.fish = rules.fishShot();
    round.rank = rules.rank();

    // The result screen keeps running without trouble.
    for (int i = 0; i < 120; ++i) {
        world.train.update(world.track, kDt);
        rules.step(world, water, {}, {}, kDt);
    }
    CHECK(rules.act() == Act::Results && rules.score() == round.score);
    return round;
}

void report(const std::string& name, int cars, const char* player, const Round& r)
{
    std::printf("%-11s %d cars %-4s: %s %c %6d pts, %3.0f s (%2.0f %2.0f %2.0f), accuracy %.2f, health %.2f, monsters %d/%d, fish %d in %d schools, treasure %d, hits taken %d\n",
                name.c_str(), cars, player, r.outcome == Outcome::Won ? "won " : r.outcome == Outcome::Lost ? "lost" : "esc.", r.rank, r.score,
                static_cast<double>(r.seconds), static_cast<double>(r.actSeconds[0]), static_cast<double>(r.actSeconds[1]), static_cast<double>(r.actSeconds[2]),
                static_cast<double>(r.accuracy), static_cast<double>(r.health), r.beaten, r.risen, r.fish, r.schools, r.treasures, r.trainHits);
}

void testRounds()
{
    for (const char* name : {"archipelago", "loop0", "spiral"}) {
        for (const int cars : {2, 8}) {
            const Round bot = play(name, cars, Player::Bot, 1);
            report(name, cars, "bot", bot);
            CHECK(bot.outcome == Outcome::Won);
            CHECK(bot.seconds > 45.0f && bot.seconds < 200.0f);
            CHECK(bot.accuracy > 0.4f && bot.score > 5000);
            CHECK(bot.schools == Waves::kSchools && bot.risen > Waves::kMonsters / 2);
            CHECK(bot.beaten >= 1 && bot.beaten + bot.fish >= 6 && bot.treasures >= 5);

            const Round idle = play(name, cars, Player::Idle, 1);
            report(name, cars, "idle", idle);
            CHECK(idle.outcome != Outcome::Won);
            CHECK(idle.seconds > 40.0f && idle.seconds < 250.0f);
            CHECK(idle.trainHits > 0 && idle.beaten == 0 && idle.fish == 0);
            CHECK(idle.score < bot.score / 2);
        }
    }
}

void testDeterminism()
{
    const Round a = play("archipelago", 4, Player::Bot, 7);
    const Round b = play("archipelago", 4, Player::Bot, 7);
    const Round c = play("archipelago", 4, Player::Bot, 8);
    CHECK(a.score == b.score && a.seconds == b.seconds && a.trainHits == b.trainHits);
    CHECK(a.score != c.score || a.seconds != c.seconds);
}

void testBallistics()
{
    const glm::vec3 from(0.0f, 20.0f, 0.0f);
    for (const glm::vec3& to : {glm::vec3(100.0f, 0.0f, 40.0f), glm::vec3(-60.0f, 30.0f, 5.0f), glm::vec3(10.0f, 0.0f, 0.0f)}) {
        const auto s = ballistics::solve(from, to);
        CHECK(s.has_value());
        const ballistics::Motion shell{from, ballistics::kShellSpeed * s->direction, ballistics::kShellGravity};
        CHECK(glm::distance(shell.at(s->time), to) < 0.1f);
    }
    CHECK(!ballistics::solve(from, {9000.0f, 0.0f, 0.0f}));

    const ballistics::Motion ink{{80.0f, 10.0f, 0.0f}, {-20.0f, 15.0f, 10.0f}, 16.0f};
    const ballistics::Solution lead = ballistics::intercept(from, ink);
    const ballistics::Motion shell{from, ballistics::kShellSpeed * lead.direction, ballistics::kShellGravity};
    CHECK(glm::distance(shell.at(lead.time), ink.at(lead.time)) < 1.0f);
}

void testTurret()
{
    // Low over the sides and the front, high over the cupola behind.
    CHECK(Turret::minPitch(0.0f) < -0.2f && Turret::minPitch(0.0f) > -0.6f);
    CHECK(Turret::minPitch(1.57f) < -0.3f);
    CHECK(Turret::minPitch(3.14f) > 0.3f && Turret::minPitch(3.14f) < 0.7f);

    // Every direction is reached, limited in speed, from every other one.
    const glm::mat4 car = glm::rotate(glm::translate(glm::mat4(1.0f), {5.0f, 9.0f, 3.0f}), 0.7f, glm::vec3(0.0f, 1.0f, 0.0f));
    Turret turret;
    for (const float yaw : {3.1f, 0.0f, -2.5f, 2.5f, -0.5f, 3.0f, -3.0f}) {
        const glm::vec3 wanted = glm::mat3(car) * glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
        for (int i = 0; i < 180; ++i) {
            const float before = turret.yaw();
            turret.turnTowards(car, wanted, kDt);
            CHECK(std::abs(std::remainder(turret.yaw() - before, 6.2831853f)) <= Turret::kYawSpeed * kDt + 1e-4f);
            CHECK(turret.pitch() >= Turret::minPitch(turret.yaw()) - 1e-3f);
        }
        CHECK(std::abs(std::remainder(turret.yaw() - yaw, 6.2831853f)) < 0.01f);
    }
}

// Who holds the trigger while the beaten boss falls apart loses nothing by it.
void testBeatenBoss()
{
    World world; // the train stands still
    SeaTrainRules rules(world);
    rules.start(world, 1);
    rules.skipTo(Act::Boss);
    const WaterSettings water;
    const glm::mat4& car = rules.gunCar();
    const glm::vec3 eye = Turret::pivot(car) + glm::vec3(0.0f, 4.0f, 0.0f);
    SeaTrainRules::BossLink link;
    link.center = eye + 60.0f * glm::vec3(car[2]) + 40.0f * glm::vec3(car[0]);
    link.radius = 10.0f;
    bool solid = true;
    link.hit = [&](const glm::vec3& p, float radius, float) { return solid && glm::distance(p, *link.center) < link.radius + radius ? 10 : 0; };
    const auto shoot = [&](float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            GameInput input;
            input.aim = {eye, glm::normalize(*link.center - eye)};
            input.fire = true;
            rules.step(world, water, input, link, kDt);
        }
        return rules.accuracy();
    };
    const float fought = shoot(4.0f);
    CHECK(fought > 0.5f && rules.targetLocked());
    solid = false;
    link.dying = true;
    const float watched = shoot(5.0f);
    CHECK(watched >= fought && !rules.targetLocked());
    link.dying = false; // misses like these count
    CHECK(shoot(1.0f) < watched);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testBallistics();
    testTurret();
    testBeatenBoss();
    testRounds();
    testDeterminism();
    std::puts("game tests passed");
    return 0;
}
