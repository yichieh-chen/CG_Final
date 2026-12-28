// The bonuses on the sea: when and where they come, what they do and for how long.
#include "check.h"

#include "core/Assets.h"
#include "game/AimBot.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr float kDt = 1.0f / 60.0f;
using Act = SeaTrainRules::Act;
using Kind = Bonuses::Kind;
using Type = SeaTrainRules::Event::Type;

// Share of the repair kits among many bonuses for a train in this state.
float repairKits(float health)
{
    Bonuses bonuses;
    bonuses.start(3);
    int count[Bonuses::kKinds] = {};
    constexpr int kMany = 600;
    for (int i = 0; i < kMany; ++i) {
        ++count[static_cast<int>(bonuses.add(i, glm::vec3(0.0f), health).kind)];
        bonuses.take(0);
    }
    CHECK(std::abs(count[static_cast<int>(Kind::Spread)] - count[static_cast<int>(Kind::Double)]) <= 1); // they take turns
    return static_cast<float>(count[static_cast<int>(Kind::Repair)]) / static_cast<float>(kMany);
}

void testKinds()
{
    CHECK(repairKits(1.0f) == 0.0f && repairKits(0.95f) == 0.0f);
    CHECK(repairKits(0.8f) > 0.2f && repairKits(0.5f) > 1.5f * repairKits(0.8f));
    CHECK(repairKits(0.1f) > repairKits(0.5f) && repairKits(0.1f) < 0.95f);
}

void testEffectTimes()
{
    Bonuses bonuses;
    bonuses.start(1);
    const auto takeOne = [&](Kind kind) {
        do {
            bonuses.items().clear();
            bonuses.add(0, glm::vec3(0.0f), 1.0f);
        } while (bonuses.items().front().kind != kind);
        bonuses.take(0);
    };
    const auto run = [&](float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt)
            bonuses.step(kDt);
    };
    takeOne(Kind::Spread);
    CHECK(bonuses.items().empty() && bonuses.left(Kind::Spread) == Bonuses::kSpreadTime && bonuses.left(Kind::Double) == 0.0f);
    run(0.6f * Bonuses::kSpreadTime);
    takeOne(Kind::Spread); // the time begins again and does not add up
    CHECK(bonuses.left(Kind::Spread) == Bonuses::kSpreadTime);
    takeOne(Kind::Double);
    run(Bonuses::kSpreadTime - 0.1f);
    CHECK(bonuses.left(Kind::Spread) > 0.0f);
    run(0.2f);
    CHECK(bonuses.left(Kind::Spread) == 0.0f && bonuses.left(Kind::Double) > 1.0f);

    // It is always there until the warning, and mostly there during it.
    Bonuses::Item item;
    int off = 0, steps = 0, changes = 0;
    for (bool before = false; item.left() > 0.0f; item.age += kDt) {
        const bool now = item.blinksOff();
        CHECK(!now || item.left() < Bonuses::kWarning);
        steps += item.left() < Bonuses::kWarning;
        off += now;
        changes += now != before;
        before = now;
    }
    CHECK(changes >= 12 && off > steps / 5 && off < steps / 2);
}

enum class Player { Idle, Bot, Collector }; // the last one shoots at nothing but bonuses

struct Arrival {
    Kind kind;
    Act act;
    float time;
    glm::vec3 position;
    float health;        // of the train
    float inReach = 0.0f; // seconds
    bool taken = false;

    bool operator==(const Arrival& o) const { return kind == o.kind && time == o.time && position == o.position && taken == o.taken; }
};

int g_fans = 0; // that have been measured

// Without a boss: the last act takes its longest time.
std::vector<Arrival> play(const std::string& track, Player player, std::uint32_t seed, Difficulty difficulty)
{
    World world;
    world.track.load(assetPath("tracks/" + track + ".txt"));
    world.train.running = true;
    world.train.place(world.track, 0.0f);
    SeaTrainRules rules(world);
    rules.start(world, seed, difficulty);
    const WaterSettings water;
    std::vector<Arrival> arrivals;
    float spreadFor = 0.0f, doubleFor = 0.0f;
    size_t shells = 0;
    while (rules.act() != Act::Results) {
        world.time += kDt;
        world.train.update(world.track, kDt);
        const glm::vec3 eye = Turret::pivot(rules.gunCar()) + glm::vec3(0.0f, 4.0f, 0.0f);
        GameInput input;
        input.aim = {eye, glm::vec3(rules.gunCar()[2])};
        if (player == Player::Bot)
            input = aimBotInput(rules, eye, std::nullopt);
        if (player == Player::Collector && !rules.bonuses().items().empty()) {
            input.aim.direction = glm::normalize(rules.bonuses().items().front().center() - eye);
            input.fire = rules.targetLocked() && rules.onTarget();
        }
        const float health = rules.health();
        const bool spread = rules.spreadShot();
        const bool doubled = rules.doubleScore();
        rules.step(world, water, input, {}, kDt);

        const std::vector<SeaTrainRules::Event> events = rules.takeEvents();
        const auto scored = std::count_if(events.begin(), events.end(), [](const SeaTrainRules::Event& e) { return e.points > 0; });
        const auto count = [&](Type type) { return std::count_if(events.begin(), events.end(), [&](const SeaTrainRules::Event& e) { return e.type == type; }); };
        for (const SeaTrainRules::Event& event : events) {
            if (event.type == Type::BonusCame) {
                arrivals.push_back({event.bonus, rules.act(), rules.roundTime(), event.position, health});
                CHECK(event.bonus != Kind::Repair || health < 0.95f);
            }
            if (event.type == Type::BonusTaken) {
                arrivals.back().taken = true;
                if (event.bonus == Kind::Repair && count(Type::TrainHit) + count(Type::FishHitTrain) + count(Type::TreasureTaken) == 0)
                    CHECK(std::abs(rules.health() - std::min(health + Bonuses::kRepair, 1.0f)) < 1e-4f);
                spreadFor = event.bonus == Kind::Spread ? 0.0f : spreadFor;
                doubleFor = event.bonus == Kind::Double ? 0.0f : doubleFor;
            }
            if (event.type == Type::MonsterHit && scored == 1)
                CHECK(event.points == 12 * rules.multiplier() * (doubled ? 2 : 1));
            if (event.type == Type::Shot && events.size() == 1) // nothing has been hit
                CHECK(rules.shells().size() + 3 >= shells + (spread ? 3 : 1) && rules.shells().back().fan == spread);
        }
        shells = rules.shells().size();
        spreadFor += kDt;
        doubleFor += kDt;
        CHECK(!rules.spreadShot() || spreadFor < Bonuses::kSpreadTime + 0.1f);
        CHECK(!rules.doubleScore() || doubleFor < Bonuses::kDoubleTime + 0.1f);
        if (count(Type::Shot) > 0 && rules.shells().size() >= 3 && rules.shells().back().fan) {
            const size_t last = rules.shells().size() - 1; // the bullets on both sides of the one in the middle
            const float angle = std::acos(glm::dot(glm::normalize(rules.shells()[last].motion.velocity), glm::normalize(rules.shells()[last - 1].motion.velocity)));
            CHECK(std::abs(angle - 2.0f * std::atan(SeaTrainRules::kFan)) < 0.002f);
            ++g_fans;
        }
        for (const Bonuses::Item& item : rules.bonuses().items()) {
            CHECK(item.age <= Bonuses::kStay && rules.terrain().height(item.position.x, item.position.z) < -4.0f);
            if (rules.canPointAt(item.center()) && glm::distance(item.position, eye) < 175.0f)
                arrivals.back().inReach += kDt;
        }
    }
    CHECK(rules.bonuses().items().empty() && rules.bonusesSeen() == static_cast<int>(arrivals.size()));
    return arrivals;
}

void report(const std::string& track, const char* player, const std::vector<Arrival>& arrivals)
{
    std::printf("%-13s %-9s:", track.c_str(), player);
    for (const Arrival& a : arrivals)
        std::printf(" %c%.0f%s(%.0f)", "RSD"[static_cast<int>(a.kind)], static_cast<double>(a.time), a.taken ? "+" : "", static_cast<double>(a.inReach));
    std::printf("\n");
}

// Four to six in a round, in every act, and each of them can be shot for some seconds.
void testArrivals()
{
    int seldom = 0, all = 0;
    for (const char* track : {"archipelago", "loop0", "spiral", "three_tunnels"}) {
        const std::vector<Arrival> arrivals = play(track, Player::Idle, 1, Difficulty::Easy);
        report(track, "idle", arrivals);
        CHECK(arrivals.size() >= 4 && arrivals.size() <= 6);
        CHECK(arrivals.front().act != Act::Boss && arrivals.back().act == Act::Boss);
        for (const Arrival& a : arrivals) {
            CHECK(!a.taken);
            seldom += a.inReach < 3.0f;
            ++all;
        }
    }
    CHECK(8 * seldom <= all);
}

void testCollector()
{
    int taken = 0, all = 0, kits = 0;
    for (const char* track : {"archipelago", "figure8"}) {
        const std::vector<Arrival> arrivals = play(track, Player::Collector, 2, Difficulty::Normal);
        report(track, "collector", arrivals);
        for (const Arrival& a : arrivals) {
            taken += a.taken;
            kits += a.kind == Kind::Repair;
            ++all;
        }
    }
    CHECK(kits > 0); // nobody defends the train
    CHECK(4 * taken >= 3 * all);
}

void testDeterminism()
{
    const std::vector<Arrival> first = play("archipelago", Player::Bot, 7, Difficulty::Normal);
    CHECK(g_fans > 5);
    report("archipelago", "bot", first);
    CHECK(first == play("archipelago", Player::Bot, 7, Difficulty::Normal));
    CHECK(!(first == play("archipelago", Player::Bot, 8, Difficulty::Normal)));
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testKinds();
    testEffectTimes();
    testArrivals();
    testCollector();
    testDeterminism();
    std::puts("bonus tests passed");
    return 0;
}
