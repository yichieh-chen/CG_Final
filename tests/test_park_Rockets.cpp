// The rocket range: a good player wins it well, nobody at all loses hearts, and nothing is left behind.
#include "core/Assets.h"
#include "park_player.h"

#include <deque>

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makeRockets();
    for (const std::uint32_t seed : {1u, 2u, 3u, 7u, 42u, 99u}) {
        const parktest::Result result = parktest::playRide(*ride, seed);
        CHECK(result.finished);
        CHECK(result.quality > 0.6f);
        CHECK(result.hurts <= 2);
        for (const float seconds : result.seconds)
            CHECK(seconds > 18.0f && seconds < 60.0f);
    }

    // Somebody whose hands are an eighth of a second late and unsteady.
    std::deque<park::Input> late;
    Rng tremble(8);
    const parktest::Result slow = parktest::playRide(*ride, 11, 150.0f, [&](const park::Stage& stage, const PassView& view) {
        park::Input input = ride->autoplay(stage, view);
        input.pointer += glm::vec2(tremble.range(-9.0f, 9.0f), tremble.range(-9.0f, 9.0f));
        input.aim = screenRay(input.pointer, {1280.0f, 720.0f}, view.view, view.projection);
        late.push_back(input);
        if (late.size() <= 8)
            return park::Input{};
        const park::Input then = late.front();
        late.pop_front();
        return then;
    });
    CHECK(slow.finished);
    CHECK(slow.quality > 0.5f);
    CHECK(slow.hurts <= 2);

    // Somebody who only watches.
    const parktest::Result idle = parktest::playRide(*ride, 5, 150.0f, [](const park::Stage&, const PassView&) { return park::Input{}; });
    CHECK(idle.finished);
    CHECK(idle.hurts >= 3 || idle.quality < 0.35f);
    CHECK(idle.quality < 0.35f);
    for (const float seconds : idle.seconds)
        CHECK(seconds < 75.0f);

    // Somebody who only hammers the button with a resting hand: every round still ends.
    int step = 0;
    const parktest::Result hammer = parktest::playRide(*ride, 6, 150.0f, [&](const park::Stage&, const PassView& view) {
        park::Input input;
        input.pointer = {640.0f, 330.0f};
        input.aim = screenRay(input.pointer, {1280.0f, 720.0f}, view.view, view.projection);
        input.held = ++step % 12 < 6;
        input.pressed = step % 12 == 0;
        return input;
    });
    CHECK(hammer.finished);
    CHECK(hammer.quality < 0.6f);
    for (const float seconds : hammer.seconds)
        CHECK(seconds < 75.0f);

    // After a loss in the middle of a round the next attempt starts afresh.
    {
        World world;
        parktest::CountingFx fx;
        Rng rng(4);
        park::Stage stage{world, fx, rng, park::padOf(park::RideId::Rockets), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        ride->begin(stage, 2);
        for (int i = 0; i < 600; ++i)
            ride->update(stage, {}, 1.0f / 60.0f);
        ride->end(stage);
        CHECK(!ride->over());
    }
    const parktest::Result anew = parktest::playRide(*ride, 1);
    CHECK(anew.finished && anew.hurts == 0 && anew.quality > 0.9f);

    // Afterwards the building stands as before, and the actors are gone.
    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    park::Stage stage{world, fx, rng, park::padOf(park::RideId::Rockets), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    ride->addBuilding(world, stage, 1.0f);
    CHECK(world.props.size() < 30);
    world.props.clear();
    ride->addActors(world, stage);
    CHECK(world.props.empty());
    CHECK(world.dynamicMeshes.empty());
}
