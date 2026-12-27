// The dragon can be beaten with any number of restored rides, and beats those who do nothing.
#include "core/Assets.h"
#include "park_player.h"

using park::RideId;

#include <deque>

namespace {

// The good player, but every press comes late by some steps and some do not come at all.
struct Sloppy {
    park::Attraction& ride;
    size_t late;
    float forgets;
    Rng rng{77};
    std::deque<park::Input> waiting;

    park::Input operator()(const park::Stage& stage, const PassView& view)
    {
        park::Input input = ride.autoplay(stage, view);
        if (rng.uniform() < forgets)
            input.pressed = input.action = input.left = input.right = input.up = input.down = false;
        waiting.push_back(input);
        if (waiting.size() <= late)
            return {};
        input = waiting.front();
        waiting.pop_front();
        return input;
    }
};

struct Run { float seconds = 0.0f, quality = 0.0f; int hurts = 0; size_t props = 0; };

// Like playRide(), with another length of a step. Stops after some time to look like a loss.
Run playAt(park::Attraction& ride, float dt, float until = 1e6f)
{
    World world;
    parktest::CountingFx fx;
    Rng rng(11);
    Run run;
    for (int round = 0; round < 3; ++round) {
        park::Stage first{world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, world.time};
        ride.begin(first, round);
        while (!ride.over() && run.seconds < 400.0f) {
            fx.slowFor -= dt;
            const float step = dt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
            world.time += step;
            world.props.clear();
            world.dynamicMeshes.clear();
            world.ink.clear();
            park::Stage now{world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, world.time};
            const park::Input input = ride.autoplay(now, park::viewOf(ride.shot(now), 16.0f / 9.0f));
            ride.update(now, input, step);
            ride.addBuilding(world, now, 0.0f);
            ride.addActors(world, now);
            run.props = std::max(run.props, world.props.size());
            run.seconds += dt;
            if (run.seconds > until) {
                ride.end(now);
                return run;
            }
        }
    }
    run.quality = ride.quality();
    run.hurts = fx.hurts;
    std::printf("steps of %.4f s: %.0f s, %d hurts, quality %.2f, %d props\n", static_cast<double>(dt), static_cast<double>(run.seconds), run.hurts, static_cast<double>(run.quality), static_cast<int>(run.props));
    return run;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto with = [](int rides) { return [rides](RideId id) { return static_cast<int>(id) < rides; }; };

    std::uint32_t seed = 1;
    for (const int rides : {6, 3, 4, 5, 6, 0, 6, 3}) {
        const auto ride = park::makeDragon(with(rides));
        const parktest::Result result = parktest::playRide(*ride, seed++);
        CHECK(result.finished);
        CHECK(result.quality > 0.7f);
        CHECK(result.hurts <= 2);
        for (const float seconds : result.seconds)
            CHECK(seconds > 25.0f && seconds < 75.0f);
    }

    // Somebody who only watches loses all five hearts in the first round, and even then every round comes to an end.
    const auto idle = park::makeDragon(with(6));
    const parktest::Result watched = parktest::playRide(*idle, 5, 150.0f, [](const park::Stage&, const PassView&) { return park::Input(); });
    CHECK(watched.finished);
    CHECK(watched.hurts >= 5);
    CHECK(watched.quality < 0.35f);

    // Hammering on everything is not a way to win.
    int step = 0;
    const auto wild = park::makeDragon(with(6));
    const parktest::Result hammered = parktest::playRide(*wild, 6, 150.0f, [&step](const park::Stage&, const PassView& view) {
        park::Input input = park::aimAt(view, view.eye - glm::vec3(glm::inverse(view.view)[2]) * 50.0f);
        ++step;
        input.pressed = input.action = step % 6 == 0;
        input.left = step % 24 < 12;
        input.right = !input.left;
        return input;
    });
    CHECK(hammered.finished);
    CHECK(hammered.quality < 0.6f);

    // A person who is slow and makes mistakes gets through with some hearts left.
    for (const std::uint32_t s : {21u, 22u, 23u}) {
        const auto ride = park::makeDragon(with(6));
        const parktest::Result result = parktest::playRide(*ride, s, 150.0f, Sloppy{*ride, 6, 0.08f});
        CHECK(result.finished);
        CHECK(result.hurts <= 4);
        CHECK(result.quality > 0.6f);
    }

    // The same fight at every frame rate, also when it begins again after a loss in the middle of the night.
    for (const float dt : {1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 144.0f}) {
        const auto ride = park::makeDragon(with(6));
        playAt(*ride, dt, 50.0f);
        const Run run = playAt(*ride, dt);
        CHECK(run.seconds > 100.0f && run.seconds < 170.0f);
        CHECK(run.quality > 0.7f);
        CHECK(run.hurts <= 2);
        CHECK(run.props < 300);
    }

    // The colour of the dragon does not stay in the world.
    {
        World world;
        parktest::CountingFx fx;
        Rng rng(3);
        park::Stage stage{world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        const auto ride = park::makeDragon(with(6));
        ride->begin(stage, 2);
        for (int i = 0; i < 60; ++i)
            ride->update(stage, {}, 1.0f / 60.0f);
        CHECK(world.bossRage > 0.0f);
        ride->addActors(world, stage);
        ride->end(stage);
        CHECK(world.bossRage == 0.0f);
        CHECK(world.dynamicMeshes.empty());
        world.props.clear();
        ride->addBuilding(world, stage, 1.0f);
        CHECK(world.props.size() < 30);
    }
}
