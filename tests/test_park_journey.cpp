// The ways between the rides, without a window: how long they take, what players of all kinds get, and that nothing is left behind.
#include "check.h"
#include "core/Assets.h"
#include "park/Journey.h"
#include "park/Sights.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>

using namespace park;

namespace {

constexpr float kDt = 1.0f / 60.0f;

class CountingFx final : public Fx {
public:
    int hurts = 0, words = 0;
    void hurt(const glm::vec3&) override { ++hurts; }
    void word(const char*, const glm::vec3&, ImU32, float) override { ++words; }
};

struct Player {
    float late = 0.0f;   // seconds
    float shaky = 0.0f;  // canvas units
    float lapses = 0.0f; // share of the time
    bool plays = true;
};
constexpr Player kGood{}, kBeginner{0.35f, 40.0f, 0.3f, true}, kNobody{0.0f, 0.0f, 0.0f, false};

struct Result {
    float seconds = 0.0f, ink = 0.0f;
    int hearts = 0, props = 0;
};

struct Park {
    World world;
    RoutePlanner planner{world};
    Terrain terrain{world.sites};
};

Result travel(Park& park, const Route& route, size_t leg, Journey::Kind kind, Difficulty difficulty, const Player& player, std::uint32_t seed)
{
    World& world = park.world;
    world.track.setCurveType(CurveType::BSpline);
    world.track.setPoints(route.points);
    park.terrain.follow(world.track);
    world.train.setCarCount(2);
    world.train.useArcLength = true;
    const float from = leg == 0 ? 0.0f : route.stops[leg - 1].place + 4.0f;
    world.train.place(world.track, route.start + from);
    world.train.running = true;
    CountingFx fx;
    Rng rng(seed), hand(seed + 77);
    PassView view = viewOf(chaseShot(world, park.terrain, 0.0f, false), 16.0f / 9.0f);
    const auto scene = [&]() -> Journey::Scene { return {world, fx, rng, park.terrain, [](const glm::vec2&) { return 0.0f; }, view, world.time}; };
    Journey journey;
    Journey::Scene first = scene();
    journey.begin(first, route, from, route.stops[leg].place, kind, difficulty);
    Result result;
    std::deque<Input> coming;
    glm::vec2 off(0.0f), offTo(0.0f);
    int lapse = 0;
    for (int step = 0; !journey.over(); ++step) {
        CHECK(result.seconds < 60.0f);
        world.time += kDt;
        world.train.update(world.track, kDt);
        Journey::Scene now = scene();
        coming.push_back(journey.autoplay(now));
        Input input = coming.front();
        if (static_cast<float>(coming.size()) > 60.0f * player.late)
            coming.pop_front();
        else
            input = {};
        if (step % 20 == 0)
            offTo = player.shaky * glm::vec2(hand.range(-1.0f, 1.0f), hand.range(-1.0f, 1.0f));
        off += 0.15f * (offTo - off);
        const glm::vec2 meant = input.pointer;
        input.pointer += off;
        if (lapse > 0 || !player.plays) {
            --lapse;
            input = {};
            input.pointer = player.plays ? meant + off : glm::vec2(0.0f);
        } else if (hand.uniform() < player.lapses / 30.0f) {
            lapse = 30;
        }
        journey.update(now, input, kDt, kDt);
        world.props.clear();
        journey.addProps(world, now);
        result.props = std::max(result.props, static_cast<int>(world.props.size()));
        for (const Prop& prop : world.props)
            CHECK(std::isfinite(prop.transform[3].x + prop.transform[3].y + prop.transform[3].z + prop.transform[0].x));
        CHECK(journey.ink() >= 0.0f && journey.ink() <= 1.0f);
        view = viewOf(journey.shot(world, park.terrain), 16.0f / 9.0f);
        result.seconds += kDt;
    }
    result.ink = journey.ink();
    result.hearts = journey.hearts();
    CHECK((result.hearts == 1) == journey.full());
    CHECK(fx.hurts == 0); // never a heart of a ride
    CHECK(world.train.loose.empty());
    CHECK(std::abs(std::remainder(world.train.position() - route.start - route.stops[leg].place, route.length)) < 4.0f);
    journey.end(world);
    CHECK(world.train.lean == 0.0f && !journey.over());
    return result;
}

void testSkip(Park& park, const Route& route)
{
    World& world = park.world;
    world.track.setPoints(route.points);
    world.train.place(world.track, route.start);
    CountingFx fx;
    Rng rng(1);
    Journey::Scene scene{world, fx, rng, park.terrain, nullptr, {}, 0.0f};
    Journey journey;
    journey.begin(scene, route, 0.0f, route.stops[0].place, Journey::Kind::Bottles, Difficulty::Normal);
    CHECK(!journey.over());
    journey.skip(scene);
    CHECK(journey.over() && journey.hearts() == 0);
    CHECK(std::abs(world.train.position() - std::fmod(route.start + route.stops[0].place, route.length)) < 3.0f);
}

// No car, no camera and no ride comes into one of the sights.
void testSights(Park& park, const Route& route)
{
    Track track;
    track.setCurveType(CurveType::BSpline);
    track.setPoints(route.points);
    park.terrain.follow(track);
    const std::vector<Sight> sights = sightsAlong(route, track, park.terrain);
    int beside = 0, arches = 0;
    for (const Sight& s : sights) {
        const glm::vec2 p(s.place.x, s.place.z);
        for (int i = 0; i < kStops; ++i)
            CHECK(glm::distance(p, glm::vec2(padOf(static_cast<RideId>(i))[3].x, padOf(static_cast<RideId>(i))[3].z)) > (static_cast<RideId>(i) == RideId::Dragon ? 100.0f : 60.0f) + s.reach());
        beside += !s.fixed;
        if (s.kind == Sight::Kind::Arch) {
            ++arches;
            continue;
        }
        for (float at = 0.0f; at < route.length; at += 4.0f) {
            const glm::vec3 rail = track.frameAt(at).position;
            CHECK(glm::distance(p, glm::vec2(rail.x, rail.z)) > s.reach() + 6.0f);
        }
    }
    std::printf("%d sights, %d of them beside the rails, %d arches\n", static_cast<int>(sights.size()), beside, arches);
    CHECK(beside >= static_cast<int>(3 * route.stops.size()));
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    Park park;
    const auto id = [](int i) { return static_cast<RideId>(i); };
    const std::vector<Route> routes{park.planner.plan({id(0), id(1), id(2)}), park.planner.plan({id(3), id(4), id(5)}), park.planner.plan({id(4), id(2), id(3)}), park.planner.plan({RideId::Dragon})};
    for (const Route& route : routes) {
        CHECK(!route.points.empty());
        testSights(park, route);
    }
    testSkip(park, routes[0]);
    constexpr const char* kNames[] = {"bottles", "lanterns", "gulls", "shadow"};
    float shortest = 1e9f, longest = 0.0f, sum = 0.0f;
    int legs = 0;
    for (int k = 0; k < Journey::kKinds; ++k) {
        const auto kind = static_cast<Journey::Kind>(k);
        for (const Difficulty difficulty : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard}) {
            float good = 0.0f, beginner = 0.0f, nobody = 0.0f, worst = 1.0f, least = 1.0f, full = 0.0f;
            int n = 0, props = 0;
            for (const Route& route : routes) {
                for (size_t leg = 0; leg < route.stops.size(); ++leg, ++n) {
                    const auto seed = static_cast<std::uint32_t>(17 * n + k);
                    const Result a = travel(park, route, leg, kind, difficulty, kGood, seed), b = travel(park, route, leg, kind, difficulty, kBeginner, seed), c = travel(park, route, leg, kind, difficulty, kNobody, seed);
                    good += a.ink;
                    beginner += b.ink;
                    nobody += c.ink;
                    full += static_cast<float>(b.hearts);
                    least = std::min(least, a.ink);
                    worst = std::min(worst, b.ink);
                    props = std::max(props, a.props);
                    for (const Result& r : {a, b, c}) {
                        shortest = std::min(shortest, r.seconds);
                        longest = std::max(longest, r.seconds);
                        sum += r.seconds;
                        ++legs;
                    }
                }
            }
            const float share = 1.0f / static_cast<float>(n);
            std::printf("%-9s difficulty %d: good %.2f (at least %.2f), beginner %.2f (at least %.2f, full %.0f %%), nobody %.2f, up to %d props\n", kNames[k], static_cast<int>(difficulty), static_cast<double>(good * share),
                        static_cast<double>(least), static_cast<double>(beginner * share), static_cast<double>(worst), static_cast<double>(100.0f * full * share), static_cast<double>(nobody * share), props);
            CHECK(least > 0.99f); // a good player always fills the tank
            CHECK(beginner * share > (difficulty == Difficulty::Hard ? 0.5f : 0.7f));
            CHECK(worst > 0.3f);
            CHECK(nobody * share < 0.35f); // but it does not fill by itself
        }
    }
    std::printf("%.1f to %.1f seconds, %.1f in the mean\n", static_cast<double>(shortest), static_cast<double>(longest), static_cast<double>(sum / static_cast<float>(legs)));
    CHECK(shortest > 15.0f && longest < 40.0f);
    CHECK(sum / static_cast<float>(legs) > 20.0f && sum / static_cast<float>(legs) < 30.0f);
}
