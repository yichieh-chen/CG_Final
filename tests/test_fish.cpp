// The schools of flying fish and the order of the waves in the second act.
#include "check.h"

#include "core/Assets.h"
#include "game/FlyingFish.h"
#include "game/Waves.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr int kRows = 2; // before the attack, as in the game
constexpr float kLongestVisit = 40.0f;
using State = FishSchool::Fish::State;

// A train on its way over the sea.
struct Sea {
    World world;
    Terrain terrain{world.sites};
    WaterSettings water;

    Sea(const std::string& track, float start) // share of the track
    {
        world.track.load(assetPath("tracks/" + track + ".txt"));
        terrain.follow(world.track);
        world.train.cruiseSpeed = 24.0f;
        world.train.running = true;
        world.train.place(world.track, start * world.track.length());
        for (int i = 0; i < 120; ++i) // until it has its speed
            world.train.update(world.track, kDt);
    }

    void step(FishSchool& school)
    {
        world.time += kDt;
        world.train.update(world.track, kDt);
        school.step(world, water, terrain, kDt);
    }

    bool touchesTrain(const glm::vec3& p) const
    {
        for (int i = 0; i < world.train.carCount(); ++i)
            if (glm::distance(world.train.carPose(world.track, i).center, p) < 7.0f)
                return true;
        return false;
    }
};

float flatDistance(const glm::vec3& a, const glm::vec3& b)
{
    return glm::length(glm::vec2(a.x - b.x, a.z - b.z));
}

// The leaps of a school that nobody disturbs: how long, how far, how high and how close behind each other.
void testLeaps()
{
    int leaps = 0;
    for (const float start : {0.0f, 0.3f, 0.7f}) {
        Sea sea("archipelago", start);
        FishSchool school(5, kRows, 1.0f);
        std::array<FishSchool::Fish, FishSchool::kFish> before;
        std::array<glm::vec3, FishSchool::kFish> from{};
        std::array<float, FishSchool::kFish> begin{};
        std::array<float, FishSchool::kFish> top{};
        for (float time = 0.0f; !school.over(); time += kDt) {
            CHECK(time < kLongestVisit);
            sea.step(school);
            for (size_t i = 0; i < before.size(); ++i) {
                const FishSchool::Fish& fish = school.fish()[i];
                const glm::vec3 p = fish.motion.position;
                if (before[i].state != State::Hidden && fish.active())
                    CHECK(glm::distance(p, before[i].motion.position) < 2.0f); // no jumps, also not at the surface
                if (fish.inAir() && !before[i].inAir()) {
                    CHECK(std::abs(p.y - kWaterLevel) < 1.0f && sea.terrain.height(p.x, p.z) < -3.0f);
                    if (i > 0 && before[i - 1].inAir())
                        CHECK(std::abs(time - begin[i - 1] - (school.attacking() ? 0.24f : 0.17f)) < 0.02f);
                    from[i] = p;
                    begin[i] = time;
                    top[i] = p.y;
                }
                top[i] = std::max(top[i], p.y);
                if (before[i].state == State::Leaping && !fish.inAir()) {
                    CHECK(std::abs(time - begin[i] - 1.5f) < 0.15f);
                    CHECK(std::abs(flatDistance(p, from[i]) - 32.0f) < 3.0f);
                    CHECK(top[i] > 6.5f && top[i] < 24.5f);
                    ++leaps;
                }
                before[i] = fish;
            }
        }
    }
    CHECK(leaps == 3 * kRows * FishSchool::kFish);
}

void testStage()
{
    Sea sea("archipelago", 0.3f);
    FishSchool school(5, kRows, -1.0f);
    CHECK(!school.coming());
    int rows = 0;
    for (float before = 0.0f; !school.attacking(); before = school.leapIn()) {
        sea.step(school);
        if (!school.coming() || before < -0.95f || school.leapIn() >= -0.95f)
            continue;
        glm::vec3 sum(0.0f); // of the fish that are in the air, in the middle of a row
        int count = 0;
        for (const FishSchool::Fish& fish : school.fish()) {
            sum += fish.inAir() ? fish.motion.position : glm::vec3(0.0f);
            count += fish.inAir();
        }
        CHECK(count == FishSchool::kFish);
        CHECK(flatDistance(sum / static_cast<float>(count), school.stage()) < 8.0f);
        ++rows;
    }
    CHECK(rows == kRows);
}

void testShots()
{
    // One of them is shot in the first row and never comes back; the others go on.
    Sea sea("archipelago", 0.3f);
    FishSchool school(5, kRows, 1.0f);
    bool attacked = false;
    for (float time = 0.0f; !school.over(); time += kDt) {
        CHECK(time < kLongestVisit);
        sea.step(school);
        if (school.shot() == 0 && school.fish()[2].inAir())
            school.remove(2, true);
        CHECK(school.shot() == 0 || school.fish()[2].state == State::Shot);
        attacked = attacked || school.fish()[3].state == State::Attacking;
    }
    CHECK(school.shot() == 1 && attacked);

    // All of them are shot at the top of their first leap: the visit is over at once.
    FishSchool easy(6, kRows, 1.0f);
    for (float time = 0.0f; !easy.over(); time += kDt) {
        CHECK(time < kLongestVisit && !easy.attacking());
        sea.step(easy);
        for (size_t i = 0; i < easy.fish().size(); ++i)
            if (easy.fish()[i].inAir() && easy.fish()[i].motion.velocity.y < 0.0f)
                easy.remove(i, true);
    }
    CHECK(easy.shot() == FishSchool::kFish);
}

void testAttack()
{
    int attackers = 0;
    int hits = 0;
    for (const char* track : {"archipelago", "loop0", "spiral", "three_tunnels"}) {
        for (const float start : {0.1f, 0.4f, 0.8f}) {
            Sea sea(track, start);
            FishSchool school(9, kRows, -1.0f);
            float time = 0.0f;
            for (; !school.over(); time += kDt) {
                CHECK(time < kLongestVisit); // also where they find no good place
                sea.step(school);
                for (size_t i = 0; i < school.fish().size(); ++i) {
                    const FishSchool::Fish& fish = school.fish()[i];
                    if (fish.state != State::Attacking)
                        continue;
                    attackers += fish.timer == 0.0f;
                    if (sea.touchesTrain(fish.motion.position)) {
                        school.remove(i, false);
                        ++hits;
                    }
                }
            }
            CHECK(school.shot() == 0);
        }
    }
    std::printf("%d of %d attackers have reached the train\n", hits, attackers);
    CHECK(attackers >= 30 && 10 * hits > 6 * attackers);
}

// The sum of all positions, which differs as soon as one step does.
glm::vec3 traceOf(std::uint32_t seed)
{
    Sea sea("archipelago", 0.3f);
    FishSchool school(seed, kRows, 1.0f);
    glm::vec3 sum(0.0f);
    while (!school.over()) {
        sea.step(school);
        for (const FishSchool::Fish& fish : school.fish())
            sum += fish.motion.position;
    }
    return sum;
}

void testDeterminism()
{
    const glm::vec3 trace = traceOf(3);
    CHECK(trace == traceOf(3));
    CHECK(trace != traceOf(4));
}

struct Fighter {
    Waves::Call kind;
    float left; // seconds until it is beaten
};

// The enemies of one act as letters, with a space for a rest, for a player who needs so many seconds for each of them.
std::string orderOf(float monsterTime, float schoolTime)
{
    Waves waves;
    waves.start();
    std::vector<Fighter> fighters;
    std::string order;
    float quiet = 0.0f;
    float time = 0.0f;
    for (; !waves.over(); time += kDt) {
        CHECK(time < 60.0f);
        const auto count = [&](Waves::Call kind) {
            return static_cast<int>(std::count_if(fighters.begin(), fighters.end(), [&](const Fighter& f) { return f.kind == kind; }));
        };
        const Waves::Call call = waves.step(kDt, count(Waves::Call::Monster), count(Waves::Call::School));
        if (call != Waves::Call::Nothing) {
            const bool monster = call == Waves::Call::Monster;
            order += monster ? 'M' : 'F';
            fighters.push_back({call, monster ? monsterTime : schoolTime});
            CHECK(count(Waves::Call::Monster) <= 3 && count(Waves::Call::School) <= Waves::kSchools);
        }
        const bool rested = quiet > 0.75f;
        quiet = fighters.empty() ? quiet + kDt : 0.0f;
        if (!rested && quiet > 0.75f)
            order += ' ';
        for (Fighter& fighter : fighters)
            fighter.left -= kDt;
        fighters.erase(std::remove_if(fighters.begin(), fighters.end(), [](const Fighter& f) { return f.left <= 0.0f; }), fighters.end());
    }
    std::printf("waves with %.0f s for a monster:%s, %.0f s\n", static_cast<double>(monsterTime), order.c_str(), static_cast<double>(time));
    return order;
}

void testWaves()
{
    // Monsters, a school, and then both together, with a rest before each wave.
    const std::string order = orderOf(3.0f, 10.0f);
    CHECK(order.substr(0, 9) == " MMMM F M");
    CHECK(std::count(order.begin(), order.end(), 'M') == Waves::kMonsters);
    CHECK(std::count(order.begin(), order.end(), 'F') == Waves::kSchools);

    // The act goes on although nothing is beaten.
    orderOf(1000.0f, 1000.0f);

    // An enemy that finds no place comes a little later.
    Waves waves;
    waves.start();
    Waves::Call call = Waves::Call::Nothing;
    while (call == Waves::Call::Nothing)
        call = waves.step(kDt, 0, 0);
    waves.postpone(call);
    CHECK(waves.step(kDt, 0, 0) == Waves::Call::Nothing);
    float wait = 0.0f;
    for (; waves.step(kDt, 0, 0) != call; wait += kDt)
        CHECK(wait < 1.0f);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testLeaps();
    testStage();
    testShots();
    testAttack();
    testDeterminism();
    testWaves();
    std::puts("fish tests passed");
    return 0;
}
