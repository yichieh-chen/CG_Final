// The rain of ink bombs: where they come down, when, and how the player gets away with it.
#include "boss_player.h"

#include "game/SeaTrainRules.h"

#include <cmath>
#include <cstdio>
#include <functional>

namespace {

using Attack = BossLogic::Attack;
using State = BossLogic::State;
using Type = InkBombs::Event::Type;

constexpr float kPause = 0.27f;

struct Tally {
    int train = 0;
    int rails = 0;
    int sea = 0;
};

// A salvo from a place beside the track against a train that is driven as the real rules allow it.
Tally salvo(const std::string& track, float start, float reaction, const std::function<void(GameInput&)>& react)
{
    World world;
    world.track.load(assetPath("tracks/" + track + ".txt"));
    world.train.running = true;
    world.train.place(world.track, start * world.track.length());
    SeaTrainRules rules(world);
    rules.start(world, 1, Difficulty::Normal);
    const WaterSettings water;
    const auto drive = [&](const GameInput& input) {
        world.train.update(world.track, kDt);
        rules.step(world, water, input, {}, kDt);
    };
    for (int step = 0; step < 180; ++step)
        drive({});

    const glm::vec3 mouth = world.train.carPose(world.track, 0).center + glm::vec3(80.0f, 0.0f, 40.0f);
    InkBombs bombs;
    bombs.aim(world, mouth, kPause);
    CHECK(bombs.toSpit() == InkBombs::kSalvo);
    Tally tally;
    for (int step = 0; step < 60 * 6; ++step) {
        const float t = static_cast<float>(step) * kDt;
        GameInput input;
        if (t > reaction)
            react(input);
        drive(input);
        if (bombs.toSpit() > 0 && t >= kPause * static_cast<float>(InkBombs::kSalvo - bombs.toSpit()))
            bombs.spit(mouth);
        for (const InkBombs::Bomb& bomb : bombs.flying())
            CHECK(bomb.flight > 2.0f); // time to see the ring and to do something
        for (const InkBombs::Event& event : bombs.update(world, kDt)) {
            tally.train += event.type == Type::HitTrain;
            tally.rails += event.type == Type::HitRails;
            tally.sea += event.type == Type::Splashed;
        }
    }
    CHECK(bombs.flying().empty() && bombs.toSpit() == 0);
    CHECK(tally.train + tally.rails == InkBombs::kSalvo / 2 && tally.sea == InkBombs::kSalvo / 2);
    return tally;
}

void testAim()
{
    int salvos = 0;
    Tally idle, brakes, dashes;
    const auto add = [](Tally& sum, const Tally& t) {
        sum.train += t.train;
        sum.rails += t.rails;
    };
    for (const char* track : {"archipelago", "sea_loop", "corkscrew", "big_drop"}) {
        for (float start = 0.0f; start < 0.95f; start += 0.1f) {
            ++salvos;
            add(idle, salvo(track, start, 0.0f, [](GameInput&) {}));
            add(brakes, salvo(track, start, 0.5f, [](GameInput& input) { input.brake = true; }));
            add(dashes, salvo(track, start, 0.5f, [](GameInput& input) { input.dash = true; }));
        }
    }
    std::printf("%d salvos: %d bombs hit a train that goes on, %d one that brakes, %d one that dashes\n", salvos, idle.train, brakes.train, dashes.train);
    CHECK(idle.train == 3 * salvos);
    CHECK(brakes.train == 0);
    CHECK(dashes.train <= salvos / 6); // of three each: hardly any
}

// Without a train in the way a bomb comes down on its ring when the ring has run out.
void testArc()
{
    World world = makeWorld("archipelago");
    const glm::vec3 from(20.0f, 18.0f, 500.0f);
    for (const glm::vec3& target : {glm::vec3(-60.0f, 0.0f, 520.0f), glm::vec3(40.0f, 35.0f, 420.0f)}) {
        InkBombs bombs;
        bombs.throwAt(from, {target, {0.0f, 1.0f, 0.0f}, false}, 2.7f);
        float top = 0.0f;
        float landed = 0.0f;
        glm::vec3 last = from;
        for (float t = kDt; landed == 0.0f && t < 5.0f; t += kDt) {
            for (const InkBombs::Event& event : bombs.update(world, kDt)) {
                if (event.type == Type::Spat)
                    continue;
                CHECK(event.type == Type::Splashed && event.position == target);
                landed = t;
            }
            if (landed == 0.0f) {
                last = bombs.flying().front().motion.position;
                CHECK(std::abs(bombs.flying().front().progress() - t / 2.7f) < 0.01f);
            }
            top = std::max(top, last.y);
        }
        CHECK(std::abs(landed - 2.7f) < 2.0f * kDt);
        CHECK(glm::distance(last, target) < 1.5f); // one step before
        CHECK(top > std::max(from.y, target.y) + 5.0f);
        CHECK(bombs.remains().size() == 1 && bombs.remains().front().kind == InkBombs::Remains::Kind::Stain);
        for (float t = 0.0f; t < InkBombs::kStainTime + 0.1f; t += kDt)
            bombs.update(world, kDt);
        CHECK(bombs.remains().empty());
    }
}

void testShotDown()
{
    World world = makeWorld("archipelago");
    InkBombs bombs;
    const glm::vec3 from = world.train.carPose(world.track, 0).center + glm::vec3(60.0f, 0.0f, 0.0f);
    bombs.aim(world, from, kPause);
    int shot = 0;
    for (int step = 0; step < 60 * 6; ++step) {
        world.train.update(world.track, kDt);
        if (bombs.toSpit() > 0 && step % 16 == 0)
            bombs.spit(from);
        if (!bombs.flying().empty() && bombs.flying().front().age > 1.0f) {
            const glm::vec3 p = bombs.flying().front().motion.position;
            const size_t before = bombs.flying().size();
            CHECK(bombs.hit(p + glm::vec3(0.0f, 9.0f, 0.0f), 1.0f) == InkBombs::Hit::Miss);
            CHECK(bombs.hit(p + glm::vec3(0.0f, 5.0f, 0.0f), 1.0f) == InkBombs::Hit::Damaged); // near is enough
            CHECK(bombs.hit(p, 1.0f) == InkBombs::Hit::Burst);
            CHECK(bombs.flying().size() == before - 1);
            ++shot;
        }
        for (const InkBombs::Event& event : bombs.update(world, kDt))
            CHECK(event.type == Type::Spat); // nothing comes down
    }
    CHECK(shot == InkBombs::kSalvo);
}

// The bombs open the second phase, and then they take turns with the wave.
void testCourse()
{
    World world = makeWorld("archipelago", 24.0f);
    BossLogic boss;
    boss.start(world);
    Player player{{-30.0f, 62.0f, -184.0f}};
    std::vector<Attack> attacks;
    std::vector<int> phases;
    State last = State::Inactive;
    float telegraph = 0.0f;
    int spat = 0; // in salvos; a few more fly at a train that the whirlpool holds
    for (int step = 0; step < 60 * 200 && boss.state() != State::Dying; ++step) {
        world.time += kDt;
        world.train.update(world.track, kDt);
        const GameInput input = player.play(boss, step);
        const BossLogic::Events events = boss.update(world, input, 0.0f, kDt);
        for (const InkBombs::Event& event : events.bombs) {
            if (event.type != Type::Spat)
                continue;
            spat += boss.attack() == Attack::Bombs;
            CHECK(boss.state() == State::Strike && (boss.attack() == Attack::Bombs || boss.vortex().heldFor() > 0.0f));
            CHECK(glm::distance(event.position, boss.mouth()) < 6.0f);
        }
        if (boss.weakSpotsOpen())
            CHECK(boss.bombs().flying().empty());
        if (boss.state() == State::Telegraph) {
            telegraph += kDt;
            if (last != State::Telegraph) {
                attacks.push_back(boss.attack());
                phases.push_back(boss.phase());
                telegraph = 0.0f;
            }
        } else if (last == State::Telegraph) {
            CHECK(telegraph > 0.9f);
        }
        last = boss.state();
    }
    CHECK(spat % InkBombs::kSalvo == 0 && spat >= 2 * InkBombs::kSalvo);
    CHECK(attacks.size() >= 5);
    for (size_t i = 0; i < attacks.size(); ++i) {
        if (phases[i] == 0)
            CHECK(attacks[i] == Attack::Wave);
        else
            CHECK(attacks[i] != attacks[i - 1]);
    }
}

// The gun locks on to them, and what gets through hurts the train.
void testRules()
{
    World world = makeWorld("archipelago");
    SeaTrainRules rules(world);
    rules.start(world, 1, Difficulty::Normal);
    const WaterSettings water;
    const glm::vec3 gun = Turret::pivot(rules.gunCar());
    SeaTrainRules::BossLink link;
    link.threats.push_back({gun + glm::vec3(0.0f, 30.0f, 80.0f), {0.0f, -4.0f, 0.0f}, 0.0f});
    const glm::vec3 eye = gun + glm::vec3(0.0f, 8.0f, -13.0f);
    rules.step(world, water, aimAt(eye, link.threats[0].position + glm::vec3(3.0f, 0.0f, 0.0f)), link, kDt);
    CHECK(rules.targetLocked());
    rules.step(world, water, aimAt(eye, link.threats[0].position + glm::vec3(25.0f, 0.0f, 0.0f)), link, kDt);
    CHECK(!rules.targetLocked());
    const float before = rules.health();
    rules.bombHit(gun);
    CHECK(rules.health() < before - 0.05f && rules.health() > before - 0.15f);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testArc();
    testAim();
    testShotDown();
    testCourse();
    testRules();
    return 0;
}
