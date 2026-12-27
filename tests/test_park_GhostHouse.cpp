#include "core/Assets.h"
#include "park_player.h"

#include <deque>

namespace {

void testGoodPlayer()
{
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u}) {
        const auto ride = park::makeGhostHouse();
        const parktest::Result r = parktest::playRide(*ride, seed);
        CHECK(r.finished);
        CHECK(r.hurts <= 2);
        CHECK(r.quality > 0.6f);
        for (const float seconds : r.seconds) {
            CHECK(seconds > 18.0f);
            CHECK(seconds < 60.0f);
        }
    }
}

void testNobodyPlays()
{
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        const auto ride = park::makeGhostHouse();
        const parktest::Result r = parktest::playRide(*ride, seed, 150.0f, [](const park::Stage&, const PassView&) { return park::Input(); });
        CHECK(r.finished); // every round ends by itself
        CHECK(r.hurts >= 3);
        CHECK(r.quality < 0.35f);
        for (const float seconds : r.seconds)
            CHECK(seconds < 76.0f);
    }
}

// Reads the scene well enough but only waves the light about.
void testCarelessPlayer()
{
    const auto ride = park::makeGhostHouse();
    float t = 0.0f;
    const parktest::Result r = parktest::playRide(*ride, 5, 150.0f, [&](const park::Stage& stage, const PassView& view) {
        t += 1.0f / 60.0f;
        return park::aimAt(view, stage.at({12.0f * std::sin(2.0f * t), 11.0f, 0.0f}));
    });
    CHECK(r.finished);
    CHECK(r.quality < 0.6f);
}

// The good player with another 0.13 s of delay and an unsteady hand: closer to a person than to a machine.
void testClumsyPlayer()
{
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u, 5u, 6u}) {
        const auto ride = park::makeGhostHouse();
        std::deque<park::Input> late(8);
        float t = 0.0f;
        const parktest::Result r = parktest::playRide(*ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) {
            t += 1.0f / 60.0f;
            late.push_back(ride->autoplay(stage, view));
            park::Input in = late.front();
            late.pop_front();
            in.pointer += glm::vec2(17.0f * std::sin(7.0f * t), 14.0f * std::sin(9.3f * t));
            const glm::vec2 ndc(in.pointer.x / 640.0f - 1.0f, 1.0f - in.pointer.y / 360.0f);
            const glm::vec3 local(ndc.x / view.projection[0][0], ndc.y / view.projection[1][1], -1.0f);
            in.aim = {view.eye, glm::normalize(glm::transpose(glm::mat3(view.view)) * local)};
            return in;
        });
        CHECK(r.finished);
        CHECK(r.hurts <= 3);
        CHECK(r.quality > 0.55f);
    }
}

// Left in the middle of any round, as after a loss, the next ride starts clean.
void testStartsAfterLoss()
{
    const auto ride = park::makeGhostHouse();
    World world;
    parktest::CountingFx fx;
    Rng rng(3);
    park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    for (int round = 0; round < 3; ++round) {
        ride->begin(stage, round);
        for (int i = 0; i < 900 && !ride->over(); ++i)
            ride->update(stage, ride->autoplay(stage, park::viewOf(ride->shot(stage), 16.0f / 9.0f)), 1.0f / 60.0f);
        ride->end(stage);
        const parktest::Result r = parktest::playRide(*ride, 4);
        CHECK(r.finished && r.hurts <= 2 && r.quality > 0.6f);
    }
}

// After a ride, won or not, the next one starts from the beginning.
void testStartsAgain()
{
    const auto ride = park::makeGhostHouse();
    const parktest::Result first = parktest::playRide(*ride, 9);
    const parktest::Result second = parktest::playRide(*ride, 9);
    CHECK(first.finished && second.finished);
    CHECK(second.quality > 0.6f);
}

void testBuilding()
{
    const auto ride = park::makeGhostHouse();
    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    const park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 3.0f};
    for (const float restored : {0.0f, 0.5f, 1.0f}) {
        world.props.clear();
        ride->addBuilding(world, stage, restored);
        CHECK(world.props.size() < 30);
        for (const Prop& prop : world.props) {
            for (const Vertex& v : prop.mesh->vertices) {
                const glm::vec3 p = glm::vec3(prop.transform * glm::vec4(v.position, 1.0f)) - glm::vec3(stage.pad[3]);
                CHECK(std::hypot(p.x, p.z) < 24.0f);
            }
        }
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testGoodPlayer();
    testNobodyPlays();
    testCarelessPlayer();
    testClumsyPlayer();
    testStartsAfterLoss();
    testStartsAgain();
    testBuilding();
    std::puts("ghost house tests passed");
    return 0;
}
