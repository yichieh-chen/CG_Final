#pragma once

// Plays a ride of the park without a window: no pictures, no sound, only its rules.
#include "check.h"
#include "park/Route.h"

#include <cmath>
#include <cstdio>

namespace parktest {

class CountingFx final : public park::Fx {
public:
    int hurts = 0;
    int points = 0;
    int slowMotions = 0;
    float slow = 1.0f;
    float slowFor = 0.0f;

    void slowMotion(float scale, float seconds) override
    {
        slow = scale;
        slowFor = seconds;
        ++slowMotions;
    }
    void score(int p, const glm::vec3&) override { points += p; }
    void hurt(const glm::vec3&) override { ++hurts; }
};

struct Result {
    bool finished = false;
    float seconds[3] = {}; // of the player, per round
    int hurts = 0;
    int points = 0;
    float quality = 0.0f;
};

// play: what the player does in a step; by default the ride's own good player.
inline Result playRide(park::Attraction& ride, std::uint32_t seed, float mostSeconds = 150.0f,
                       const std::function<park::Input(const park::Stage&, const PassView&)>& play = nullptr)
{
    constexpr float kDt = 1.0f / 60.0f;
    World world;
    world.train.setCarCount(2);
    CountingFx fx;
    Rng rng(seed);
    Result result;
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(ride.id()), [](const glm::vec2&) { return 0.0f; }, world.time}; };
    for (int round = 0; round < 3; ++round) {
        park::Stage first = stage();
        ride.begin(first, round);
        float& seconds = result.seconds[round];
        while (!ride.over()) {
            if (seconds > mostSeconds)
                return result;
            fx.slowFor -= kDt;
            const float dt = kDt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
            world.time += dt;
            world.props.clear();
            world.dynamicMeshes.clear();
            world.ink.clear();
            world.train.update(world.track, dt);
            park::Stage now = stage();
            const PassView view = park::viewOf(ride.shot(now), 16.0f / 9.0f);
            const park::Input input = play ? play(now, view) : ride.autoplay(now, view);
            ride.update(now, input, dt);
            ride.addBuilding(world, now, 0.0f);
            ride.addActors(world, now);
            CHECK(world.props.size() < 400);
            for (const Prop& prop : world.props)
                CHECK(std::isfinite(prop.transform[3].x + prop.transform[3].y + prop.transform[3].z + prop.transform[0].x));
            seconds += kDt;
        }
    }
    park::Stage last = stage();
    ride.end(last);
    result.finished = true;
    result.hurts = fx.hurts;
    result.points = fx.points;
    result.quality = ride.quality();
    std::printf("%-16s seed %u: %.0f + %.0f + %.0f s, %d hurts, %d points, quality %.2f\n", ride.name(), seed, static_cast<double>(result.seconds[0]),
                static_cast<double>(result.seconds[1]), static_cast<double>(result.seconds[2]), result.hurts, result.points, static_cast<double>(result.quality));
    return result;
}

} // namespace parktest
