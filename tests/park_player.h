#pragma once

// Plays a ride of the park without a window: no pictures, no sound, only its rules.
#include "check.h"
#include "park/Route.h"

#include <cmath>
#include <cstdio>
#include <deque>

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
    int hurtsOf[3] = {}; // per round
    int points = 0;
    float quality = 0.0f;
};

// play: what the player does in a step; by default the ride's own good player.
inline Result playRide(park::Attraction& ride, std::uint32_t seed, float mostSeconds = 150.0f,
                       const std::function<park::Input(const park::Stage&, const PassView&)>& play = nullptr,
                       Difficulty difficulty = Difficulty::Normal)
{
    constexpr float kDt = 1.0f / 60.0f;
    World world;
    world.train.setCarCount(2);
    CountingFx fx;
    Rng rng(seed);
    Result result;
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(ride.id()), [](const glm::vec2&) { return 0.0f; }, world.time, difficulty}; };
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
        result.hurtsOf[round] = fx.hurts - result.hurts;
        result.hurts = fx.hurts;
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

// How a person differs from the good player of a ride.
struct Person {
    float late = 0.12f;    // seconds that everything comes later, on top of the time that the good player needs
    float shaky = 9.0f;    // how far the pointer is off, canvas units
    float lapses = 0.07f;  // share of the time in which the keys are let go: looking elsewhere, unsure
};
inline constexpr Person kSkilled{0.05f, 4.0f, 0.02f}, kAverage{0.12f, 9.0f, 0.07f}, kBeginner{0.25f, 18.0f, 0.15f};

// Plays like the good player of the ride, but as that person would. A lapse lasts about half a second.
inline std::function<park::Input(const park::Stage&, const PassView&)> personPlaying(park::Attraction& ride, const Person& person, std::uint32_t seed)
{
    struct State {
        Rng rng;
        std::deque<park::Input> coming;
        glm::vec2 off{0.0f}, offTo{0.0f};
        int step = 0, lapseLeft = 0;
    };
    const auto state = std::make_shared<State>(State{Rng(seed * 7919u + 13u), {}, {}, {}, 0, 0});
    return [&ride, person, state](const park::Stage& stage, const PassView& view) {
        State& s = *state;
        s.coming.push_back(ride.autoplay(stage, view));
        const bool waiting = s.coming.size() <= static_cast<size_t>(60.0f * person.late);
        park::Input in = waiting ? park::Input{} : s.coming.front();
        if (!waiting)
            s.coming.pop_front();
        if (s.step++ % 20 == 0)
            s.offTo = person.shaky * glm::vec2(s.rng.range(-1.0f, 1.0f), s.rng.range(-1.0f, 1.0f));
        s.off += 0.15f * (s.offTo - s.off);
        in.pointer += s.off;
        // The ray through that place. Units of the canvas: the picture is 720 high.
        const glm::vec2 ndc(in.pointer.x / 640.0f - 1.0f, 1.0f - in.pointer.y / 360.0f);
        const glm::mat4 back = glm::inverse(view.projection * view.view);
        const glm::vec4 far4 = back * glm::vec4(ndc, 1.0f, 1.0f);
        in.aim = {view.eye, glm::normalize(glm::vec3(far4) / far4.w - view.eye)};
        if (s.lapseLeft > 0) {
            --s.lapseLeft;
            in.left = in.right = in.up = in.down = in.dash = in.action = in.actionHeld = in.pressed = false;
        } else if (s.rng.uniform() < person.lapses / 30.0f) {
            s.lapseLeft = 30;
        }
        return in;
    };
}

// The mean over many games of what such a person gets. For tuning: every ride should feel about equally hard.
struct Standing {
    float rounds[3] = {}; // hurts in each
    float hurts = 0.0f, quality = 0.0f, lost = 0.0f; // lost: share of the games that use up all hearts
};
inline Standing standing(const std::function<std::unique_ptr<park::Attraction>()>& make, const Person& person, Difficulty difficulty, int hearts, int games = 12)
{
    Standing sum;
    for (int i = 0; i < games; ++i) {
        const auto ride = make();
        const Result r = playRide(*ride, static_cast<std::uint32_t>(100 + i), 200.0f, personPlaying(*ride, person, static_cast<std::uint32_t>(i)), difficulty);
        CHECK(r.finished);
        sum.hurts += static_cast<float>(r.hurts) / static_cast<float>(games);
        for (int k = 0; k < 3; ++k)
            sum.rounds[k] += static_cast<float>(r.hurtsOf[k]) / static_cast<float>(games);
        sum.quality += r.quality / static_cast<float>(games);
        sum.lost += (r.hurts >= hearts ? 1.0f : 0.0f) / static_cast<float>(games);
    }
    std::printf("== difficulty %d, late %.2f: %.1f hearts (%.1f, %.1f, %.1f), quality %.2f, lost %.0f %%\n", static_cast<int>(difficulty), static_cast<double>(person.late),
                static_cast<double>(sum.hurts), static_cast<double>(sum.rounds[0]), static_cast<double>(sum.rounds[1]), static_cast<double>(sum.rounds[2]), static_cast<double>(sum.quality), static_cast<double>(100.0f * sum.lost));
    return sum;
}

} // namespace parktest
