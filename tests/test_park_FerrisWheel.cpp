// The ferris wheel can be won, loses hearts when nobody plays, and leaves the world as it was.
#include "core/Assets.h"
#include "park_player.h"

#include <deque>

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makeFerrisWheel();
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        const parktest::Result good = parktest::playRide(*ride, seed);
        CHECK(good.finished);
        CHECK(good.quality > 0.6f);
        CHECK(good.hurts <= 2);
        for (const float seconds : good.seconds) {
            CHECK(seconds > 25.0f);
            CHECK(seconds < 60.0f);
        }
    }
    for (std::uint32_t seed = 1; seed <= 3; ++seed) { // nobody plays
        const parktest::Result idle = parktest::playRide(*ride, seed, 150.0f, [](const park::Stage&, const PassView&) { return park::Input{}; });
        CHECK(idle.finished);
        CHECK(idle.hurts >= 3 || idle.quality < 0.35f);
        CHECK(idle.quality < 0.35f);
        for (const float seconds : idle.seconds)
            CHECK(seconds < 75.0f);
    }

    for (std::uint32_t seed = 1; seed <= 6; ++seed) { // a slower hand: everything happens a sixth of a second later
        std::deque<park::Input> late(10);
        const parktest::Result slow = parktest::playRide(*ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) {
            late.push_back(ride->autoplay(stage, view));
            const park::Input now = late.front();
            late.pop_front();
            return now;
        });
        std::printf("slow hand: %.0f %.0f %.0f s, %d hurts\n", static_cast<double>(slow.seconds[0]), static_cast<double>(slow.seconds[1]), static_cast<double>(slow.seconds[2]), slow.hurts);
        CHECK(slow.finished);
        CHECK(slow.quality > 0.5f);
    }

    // Somebody who never lets go of the keys and the button cannot stop the game.
    const parktest::Result stubborn = parktest::playRide(*ride, 4, 150.0f, [](const park::Stage&, const PassView& view) {
        park::Input input = park::aimAt(view, glm::vec3(0.0f));
        input.held = input.down = input.actionHeld = true;
        return input;
    });
    CHECK(stubborn.finished);
    for (const float seconds : stubborn.seconds)
        CHECK(seconds < 75.0f);

    // The same game with slow and with fast pictures, and right after one that has been given up.
    for (const float dt : {1.0f / 30.0f, 1.0f / 144.0f}) {
        World sea;
        parktest::CountingFx fx;
        Rng dice(7);
        const auto now = [&]() -> park::Stage { return {sea, fx, dice, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, sea.time}; };
        park::Stage broken = now();
        ride->begin(broken, 2);
        ride->update(broken, {}, 0.5f);
        ride->end(broken);
        for (int round = 0; round < 3; ++round) {
            park::Stage first = now();
            ride->begin(first, round);
            float seconds = 0.0f;
            for (; !ride->over() && seconds < 75.0f; seconds += dt) {
                fx.slowFor -= dt;
                const float step = dt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
                sea.time += step;
                park::Stage stage = now();
                const park::Input input = ride->autoplay(stage, park::viewOf(ride->shot(stage), 16.0f / 9.0f));
                ride->update(stage, input, step);
            }
            CHECK(ride->over());
            CHECK(seconds > 25.0f);
            CHECK(seconds < 60.0f);
        }
        park::Stage last = now();
        ride->end(last);
        std::printf("%.0f pictures a second: %d hurts, quality %.2f\n", static_cast<double>(1.0f / dt), fx.hurts, static_cast<double>(ride->quality()));
        CHECK(fx.hurts <= 2);
        CHECK(ride->quality() > 0.6f);
    }

    // A lost round leaves a ruin that stands still, and nothing in the sea.
    World world;
    park::Fx silent;
    Rng rng(5);
    park::Stage stage{world, silent, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    ride->begin(stage, 0);
    ride->update(stage, {}, 0.5f);
    ride->end(stage);
    CHECK(world.ink.empty());
    CHECK(world.props.empty());
    ride->addBuilding(world, stage, 0.0f);
    CHECK(world.props.size() < 30);
    world.props.clear();
    ride->addBuilding(world, stage, 1.0f);
    CHECK(world.props.size() < 30);
}
