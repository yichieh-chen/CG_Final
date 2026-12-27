// The drawing ride: a good player gets through it, somebody who does nothing loses, and it always ends.
#include "core/Assets.h"
#include "park_player.h"

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makeInkCircle();
    for (std::uint32_t seed = 1; seed <= 12; ++seed) { // the same object again and again, as in the game
        const parktest::Result result = parktest::playRide(*ride, seed);
        CHECK(result.finished);
        CHECK(result.quality > 0.6f);
        CHECK(result.hurts <= 2);
        for (const float seconds : result.seconds) {
            CHECK(seconds > 18.0f);
            CHECK(seconds < 60.0f);
        }
    }
    const auto idle = [](const park::Stage&, const PassView&) { return park::Input{}; };
    const parktest::Result lazy = parktest::playRide(*ride, 3, 150.0f, idle);
    CHECK(lazy.finished);
    CHECK(lazy.hurts >= 3);
    CHECK(lazy.quality < 0.35f);
    for (const float seconds : lazy.seconds)
        CHECK(seconds < 75.0f);

    // Holding the button all the time without moving is no way to stop the world for good.
    bool first = true;
    const auto stuck = [&first](const park::Stage& stage, const PassView& view) {
        park::Input input = park::aimAt(view, stage.at({3.0f, 0.0f, 9.0f}));
        input.held = true;
        input.pressed = first;
        first = !first;
        return input;
    };
    const parktest::Result held = parktest::playRide(*ride, 5, 400.0f, stuck);
    CHECK(held.finished);
    CHECK(held.quality < 0.35f);

    // Lost in the middle of every round, then played again: nothing of the first try is left.
    for (int lost = 0; lost < 3; ++lost) {
        World sea;
        parktest::CountingFx silent;
        Rng dice(7);
        park::Stage half{sea, silent, dice, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        for (int round = 0; round <= lost; ++round)
            ride->begin(half, round);
        for (int step = 0; step < 900 && !ride->over(); ++step) {
            half.time += 1.0f / 60.0f;
            ride->update(half, ride->autoplay(half, park::viewOf(ride->shot(half), 16.0f / 9.0f)), 1.0f / 60.0f);
        }
        ride->end(half);
        const parktest::Result again = parktest::playRide(*ride, 20u + static_cast<std::uint32_t>(lost));
        CHECK(again.finished);
        CHECK(again.quality > 0.6f);
        CHECK(again.hurts <= 2);
    }

    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 1000.0f};
    ride->addBuilding(world, stage, 1.0f);
    CHECK(world.props.size() > 20); // the fountain has grown
    CHECK(world.props.size() < 30);
}
