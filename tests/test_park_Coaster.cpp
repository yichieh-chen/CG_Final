// The coaster can be won by a good player and is lost by one who only looks on. It gives the railway back as it was.
#include "core/Assets.h"
#include "park_player.h"

#include <deque>

namespace {

using parktest::playRide;

void goodPlayers()
{
    for (const std::uint32_t seed : {1u, 2u, 3u, 7u, 12u}) {
        const auto ride = park::makeCoaster();
        const parktest::Result result = playRide(*ride, seed);
        CHECK(result.finished);
        CHECK(result.quality > 0.6f && result.quality <= 1.0f);
        CHECK(result.hurts <= 2);
        for (const float seconds : result.seconds)
            CHECK(seconds > 20.0f && seconds < 60.0f);
    }
}

void nobody()
{
    const auto ride = park::makeCoaster();
    const parktest::Result result = playRide(*ride, 5, 150.0f, [](const park::Stage&, const PassView&) { return park::Input{}; });
    CHECK(result.finished);
    CHECK(result.hurts >= 3 && result.quality < 0.35f);
    for (const float seconds : result.seconds)
        CHECK(seconds < 75.0f);
}

// Holding down everything is no way to win.
void allKeys()
{
    const auto ride = park::makeCoaster();
    const parktest::Result result = playRide(*ride, 5, 150.0f, [](const park::Stage&, const PassView&) {
        park::Input in;
        in.left = in.up = in.dash = in.action = true;
        return in;
    });
    CHECK(result.finished && result.hurts >= 3);
}

// A person is later than the good player in everything, and still gets through.
void slowHands()
{
    for (const size_t late : {8u, 15u}) { // steps
        const auto ride = park::makeCoaster();
        std::deque<park::Input> inputs;
        const parktest::Result result = playRide(*ride, 6, 150.0f, [&](const park::Stage& stage, const PassView& view) {
            inputs.push_back(ride->autoplay(stage, view));
            const park::Input in = inputs.front();
            if (inputs.size() > late)
                inputs.pop_front();
            return in;
        });
        CHECK(result.finished && result.hurts <= 2 && result.quality > 0.6f);
    }
}

// Another go with the same ride is as good as the first one, wherever that has ended.
void onceMore()
{
    const auto ride = park::makeCoaster();
    const parktest::Result first = playRide(*ride, 4), second = playRide(*ride, 4);
    CHECK(first.finished && second.finished && second.hurts <= 2);
    CHECK(std::abs(first.quality - second.quality) < 0.05f);
    for (int i = 0; i < 3; ++i)
        CHECK(std::abs(first.seconds[i] - second.seconds[i]) < 2.0f);
}

// Whenever the ride ends, the railway, the train and the gap are as before.
void givesBack()
{
    for (const int rounds : {1, 2, 3}) {
        World world;
        world.train.setCarCount(2);
        world.train.place(world.track, 77.0f);
        world.train.cruiseSpeed = 31.0f;
        world.train.running = false;
        const std::vector<ControlPoint> points = world.track.points();
        const CurveType type = world.track.curveType();
        const float place = world.train.position();
        parktest::CountingFx fx;
        Rng rng(3);
        const auto ride = park::makeCoaster();
        park::Stage stage{world, fx, rng, park::padOf(park::RideId::Coaster), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        for (int round = 0; round < rounds; ++round) {
            ride->begin(stage, round);
            for (int i = 0; i < 200; ++i) {
                world.train.update(world.track, 1.0f / 60.0f);
                ride->update(stage, {}, 1.0f / 60.0f);
            }
        }
        CHECK(world.track.points().size() != points.size() || world.track.points()[0].position != points[0].position);
        ride->end(stage);
        ride->end(stage); // twice does no harm
        CHECK(world.track.points().size() == points.size() && world.track.curveType() == type);
        for (size_t i = 0; i < points.size(); ++i)
            CHECK(world.track.points()[i].position == points[i].position && world.track.points()[i].up == points[i].up);
        CHECK(std::abs(world.train.position() - place) < 0.01f);
        CHECK(!world.train.running && world.train.cruiseSpeed == 31.0f && world.train.lean == 0.0f && world.train.boost == 0.0f);
        CHECK(world.gapBegin == world.gapEnd);
        CHECK(std::isfinite(ride->shot(stage).eye.x)); // the camera of the page after a loss
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    goodPlayers();
    nobody();
    allKeys();
    slowHands();
    onceMore();
    givesBack();
}
