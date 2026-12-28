// The third attack of the boss: where the whirlpool opens, how it holds the train, and the ways out of it.
#include "boss_player.h"

#include "game/Terrain.h"
#include "game/Turret.h"
#include "game/Vortex.h"

#include <cmath>
#include <optional>
#include <vector>

namespace {

using State = BossLogic::State;
using Attack = BossLogic::Attack;
using Stage = Vortex::Stage;

constexpr float kDelay = Vortex::kStirTime + Vortex::kOpenTime;

glm::vec2 flat(const glm::vec3& v)
{
    return {v.x, v.z};
}

// A train on its way to a whirlpool, without the boss.
struct Trip {
    World world;
    Vortex vortex;
    float covered = 0.0f;
    float freely = 0.0f; // the way without a whirlpool
    Vortex::Events events; // of all steps

    explicit Trip(const std::string& track, int heart = 20) : world(makeWorld(track))
    {
        const std::optional<Vortex::Place> place = Vortex::findPlace(world, BossLogic::findHome(world), kDelay);
        CHECK(place.has_value());
        if (place)
            vortex.stir(*place, heart);
    }

    void step()
    {
        const float length = world.track.length();
        const float before = world.train.position();
        world.time += kDt;
        world.train.update(world.track, kDt);
        const float way = std::remainder(world.train.position() - before, length);
        const Vortex::Events now = vortex.update(world, way, kDt);
        const float moved = std::remainder(world.train.position() - before, length);
        CHECK(moved > -1e-3f && moved < way + 1e-3f); // never backwards
        covered += moved;
        freely += way;
        CHECK(!(now.opened && events.opened) && !(now.caught && events.caught) && !(now.torn && events.torn));
        events.opened |= now.opened;
        events.caught |= now.caught;
        events.torn |= now.torn;
        events.closing |= now.closing;
    }
    void run(float seconds)
    {
        for (float t = 0.0f; t < seconds; t += kDt)
            step();
    }
    bool runUntilHeld(float seconds)
    {
        for (float t = 0.0f; t < 15.0f && vortex.heldFor() < seconds; t += kDt)
            step();
        return vortex.heldFor() >= seconds;
    }
};

// In open water beside the track, in front of the train, and so that the gun of the held train can do something.
void testPlaces()
{
    int starts = 0;
    int found = 0;
    int reached = 0;
    for (const char* track : {"archipelago", "sea_loop", "big_drop", "corkscrew", "three_tunnels"}) {
        World world = makeWorld(track);
        const Terrain terrain(world.sites);
        const glm::vec3 boss = BossLogic::findHome(world);
        for (int i = 0; i < 6; ++i) {
            world.train.nudge(world.track, world.track.length() / 6.0f);
            ++starts;
            const std::optional<Vortex::Place> place = Vortex::findPlace(world, boss, kDelay);
            if (!place)
                continue;
            ++found;
            const glm::vec2 c = place->center;
            for (const IslandSite& site : world.sites)
                CHECK(glm::distance(c, flat(site.position)) > site.params.radius + Vortex::kRadius);
            for (float a = 0.0f; a < 6.28f; a += 0.4f) {
                const glm::vec2 rim = c + Vortex::kRadius * glm::vec2(std::cos(a), std::sin(a));
                CHECK(terrain.height(rim.x, rim.y) < -3.0f);
            }
            float nearest = 1e6f;
            for (float s = 0.0f; s < world.track.length(); s += 3.0f)
                nearest = std::min(nearest, glm::distance(c, flat(world.track.frameAt(s).position)));
            CHECK(nearest > 12.0f && nearest < 60.0f);

            Train held = world.train;
            const float way = std::remainder(place->holdAt - world.train.position(), world.track.length());
            CHECK(way > kDelay * world.train.speed()); // it is open before the train gets there
            held.nudge(world.track, way - 10.0f);
            held.lean = 0.3f * place->side;
            const glm::mat4 car = held.carPose(world.track, held.carCount() - 1).body;
            const glm::vec3 gun = Turret::pivot(car);
            const glm::vec3 heart(c.x, place->height, c.y);
            CHECK(terrain.clearLine(gun, heart));
            CHECK(glm::dot(flat(heart - gun), flat(glm::vec3(car[2]))) > 0.0f);
            reached += Turret::clearsRoof(car, glm::normalize(heart - gun), 0.0f);
        }
    }
    std::printf("%d places for %d starts at once, the gun reaches the heart from %d of them\n", found, starts, reached);
    CHECK(found * 10 >= starts * 7); // the boss waits a little for the rest
    CHECK(reached * 10 >= found * 9);
}

void testHold()
{
    for (const char* track : {"archipelago", "corkscrew"}) {
        Trip trip(track);
        const Vortex& vortex = trip.vortex;
        CHECK(vortex.stage() == Stage::Stirring && !vortex.beating() && vortex.heart().y < -5.0f);
        trip.run(Vortex::kStirTime + 0.05f);
        CHECK(trip.events.opened && vortex.stage() == Stage::Open);
        CHECK(vortex.strength() < 0.35f);
        trip.run(Vortex::kOpenTime);
        CHECK(vortex.strength() > 0.99f && vortex.heart().y > 2.0f);

        CHECK(trip.runUntilHeld(1.0f) && trip.events.caught);
        const float covered = trip.covered;
        const float freely = trip.freely;
        trip.run(1.5f);
        CHECK(trip.covered - covered < 0.45f * (trip.freely - freely)); // much slower
        CHECK(trip.world.train.lean * vortex.place().side > 0.2f);       // towards the funnel
        Train upright = trip.world.train;
        upright.lean = 0.0f;
        const glm::mat4 car = trip.world.train.carPose(trip.world.track, 1).body;
        const glm::vec3 tipped(car[1] - upright.carPose(trip.world.track, 1).body[1]);
        CHECK(glm::dot(flat(tipped), vortex.place().center - flat(glm::vec3(car[3]))) > 0.0f);

        // It gives up in the end, and nothing is left of it.
        trip.run(Vortex::kLongest + Vortex::kCloseTime);
        CHECK(trip.events.closing && !trip.events.torn && !vortex.there());
        CHECK(trip.world.train.lean == 0.0f && vortex.strength() == 0.0f && vortex.grip() == 0.0f);
    }
}

void testHeart()
{
    constexpr int kBullets = 20;
    Trip trip("archipelago", kBullets);
    CHECK(trip.vortex.hit(trip.vortex.heart(), 1.0f) == Vortex::Hit::Miss); // still under water
    CHECK(trip.runUntilHeld(0.8f));
    CHECK(trip.vortex.hit(trip.vortex.heart() + glm::vec3(0.0f, Vortex::kHitRadius + 1.0f, 0.0f), 0.6f) == Vortex::Hit::Miss);
    for (int i = 1; i < kBullets; ++i)
        CHECK(trip.vortex.hit(trip.vortex.heart() + glm::vec3(3.0f, 0.0f, 0.0f), 0.6f) == Vortex::Hit::Heart);
    CHECK(trip.vortex.beating() && trip.vortex.health() > 0.0f && trip.vortex.health() < 0.1f);
    CHECK(trip.vortex.hit(trip.vortex.heart(), 0.6f) == Vortex::Hit::Burst);
    CHECK(!trip.vortex.beating() && trip.vortex.hit(trip.vortex.heart(), 0.6f) == Vortex::Hit::Miss);
    trip.run(0.35f);
    CHECK(trip.vortex.grip() == 0.0f && trip.world.train.lean == 0.0f); // free at once
    trip.run(Vortex::kCloseTime);
    CHECK(!trip.vortex.there());
}

void testDash()
{
    Trip trip("archipelago");
    CHECK(trip.runUntilHeld(0.8f));
    trip.world.train.boost = 7.0f; // full speed alone is not enough
    trip.run(0.6f);
    CHECK(!trip.events.torn && trip.vortex.grip() > 0.5f);
    trip.world.train.boost = 28.0f;
    trip.run(0.5f);
    CHECK(trip.events.torn);
    trip.run(0.3f);
    CHECK(trip.vortex.grip() == 0.0f && trip.vortex.stage() == Stage::Closing);
}

// A round can be lost while the whirlpool holds the train, which stops then and must stay where it is.
void testStop()
{
    World world = makeWorld("sea_loop", 24.0f);
    BossLogic boss;
    boss.start(world);
    Player player{{0.0f, 60.0f, -180.0f}};
    int stopped = 0;
    for (int step = 0; step < 60 * 300 && stopped < 300; ++step) {
        world.time += kDt;
        const bool held = boss.vortex().grip() > 0.5f;
        if (held)
            world.train.boost = -world.train.cruiseSpeed;
        if (held && world.train.speed() == 0.0f && ++stopped % 4 == 0)
            world.train.nudge(world.track, 0.01f); // the arc length is rounded in another way at each place
        world.train.update(world.track, kDt);
        const float before = world.train.position();
        const GameInput input = boss.phase() < 2 || boss.trackBroken() ? player.play(boss, step) : aimAt(player.eye, boss.home());
        boss.update(world, input, 0.0f, kDt);
        if (held)
            CHECK(std::abs(std::remainder(world.train.position() - before, world.track.length())) < 0.5f);
    }
    CHECK(stopped >= 100);
}

struct Course {
    std::vector<Attack> attacks[3];
    int breaks = 0;
    int bombsWhileHeld = 0;
    int caught = 0;
    float weakAfterWhirlpool = 0.0f;
    glm::vec3 lastHeart{0.0f};
};

// A player who fights until the last phase has begun, and from then on only mends the track.
Course watchFight(const std::string& track, float seconds)
{
    World world = makeWorld(track, 24.0f);
    BossLogic boss;
    boss.start(world);
    Player player{{0.0f, 60.0f, -180.0f}};
    Course course;
    State last = State::Inactive;
    float lastPhase = 0.0f;
    for (int step = 0; step < 60 * 300 && lastPhase < seconds; ++step) {
        world.time += kDt;
        world.train.update(world.track, kDt);
        GameInput input = aimAt(player.eye, boss.home());
        if (boss.phase() < 2 || boss.trackBroken())
            input = player.play(boss, step);
        const BossLogic::Events events = boss.update(world, input, 0.0f, kDt);
        lastPhase += boss.phase() == 2 ? kDt : 0.0f;
        course.breaks += events.trackBroken;
        course.caught += events.whirlpool.caught;
        const Vortex& vortex = boss.vortex();
        if (vortex.there()) { // one thing at a time
            CHECK(boss.attack() == Attack::Whirlpool && !boss.wave().running && !boss.trackBroken());
            CHECK(boss.state() == State::Telegraph || boss.state() == State::Strike || vortex.stage() == Stage::Closing);
            course.lastHeart = vortex.heart();
        }
        for (const InkBombs::Event& bomb : events.bombs)
            course.bombsWhileHeld += bomb.type == InkBombs::Event::Type::Spat && vortex.there();
        CHECK(boss.bombs().flying().size() <= (boss.attack() == Attack::Whirlpool ? 2u : 6u));
        if (boss.weakSpotsOpen()) {
            CHECK(boss.bombs().flying().empty() && !vortex.beating());
            course.weakAfterWhirlpool += boss.attack() == Attack::Whirlpool ? kDt : 0.0f;
        }
        if (boss.state() == State::Telegraph && last != State::Telegraph)
            course.attacks[boss.phase()].push_back(boss.attack());
        last = boss.state();
    }
    boss.stop(world);
    CHECK(world.train.lean == 0.0f);
    return course;
}

// Each phase opens with its own attack; the last one mixes all three and never repeats one at once.
void testCourse()
{
    const Course course = watchFight("archipelago", 150.0f);
    CHECK(course.attacks[0].front() == Attack::Wave && course.attacks[1].front() == Attack::Bombs);
    const std::vector<Attack>& mixed = course.attacks[2];
    CHECK(mixed.size() >= 7 && mixed.front() == Attack::Whirlpool);
    for (size_t i = 1; i < mixed.size(); ++i)
        CHECK(mixed[i] != mixed[i - 1]);
    for (const Attack attack : {Attack::Wave, Attack::Bombs, Attack::Whirlpool})
        CHECK(std::count(mixed.begin(), mixed.end(), attack) >= 2);
    bool repeats = true; // the same three again and again
    for (size_t i = 3; i < mixed.size(); ++i)
        repeats = repeats && mixed[i] == mixed[i - 3];
    CHECK(!repeats);
    CHECK(course.caught >= 2 && course.bombsWhileHeld >= course.caught); // nobody has shot at the hearts
    CHECK(course.weakAfterWhirlpool > 5.0f * static_cast<float>(course.caught - 1)); // the film may end in the last one

    const Course again = watchFight("archipelago", 150.0f);
    CHECK(again.attacks[2] == mixed && again.lastHeart == course.lastHeart && again.breaks == course.breaks);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testPlaces();
    testHold();
    testHeart();
    testDash();
    testStop();
    testCourse();
    return 0;
}
