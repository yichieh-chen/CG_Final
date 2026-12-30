// The drawing ride: a good player gets through it, somebody who does nothing loses, and it always ends.
#include "core/Assets.h"
#include "park/Solid.h"
#include "park_clip.h"
#include "park_player.h"

#include <map>
#include <string>

namespace {

constexpr float kStep = 1.0f / 60.0f;

// Remembers what a picture would show.
class Watcher final : public park::Fx {
public:
    int hurts = 0, words = 0;
    std::string said;
    glm::vec3 where{0.0f};
    glm::vec3 pool{0.0f};
    float poolRadius = 0.0f; // of this step
    float slow = 1.0f, slowFor = 0.0f;
    bool anyPool = false;

    void slowMotion(float scale, float seconds) override { slow = scale, slowFor = seconds; }
    void hurt(const glm::vec3& at) override { ++hurts, where = at; }
    void word(const char* text, const glm::vec3&, ImU32, float) override { said = text, ++words; }
    void whirlpool(const glm::vec3& center, float radius, float strength) override
    {
        pool = center;
        poolRadius = strength > 0.0f ? radius : 0.0f;
        anyPool |= strength > 0.5f;
    }
};

// One round, step by step, for whatever a test wants to do with it.
struct Game {
    std::unique_ptr<park::Attraction> ride = park::makeInkCircle();
    World world, actors;
    Watcher fx;
    Rng rng;
    Difficulty difficulty;

    Game(int round, std::uint32_t seed, Difficulty d = Difficulty::Normal) : rng(seed), difficulty(d)
    {
        world.train.setCarCount(2);
        park::Stage s = stage();
        for (int i = 0; i <= round; ++i)
            ride->begin(s, i);
        look();
    }
    park::Stage stage() { return {world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, world.time, difficulty}; }
    PassView view() { return park::viewOf(ride->shot(stage()), 16.0f / 9.0f); }
    void look()
    {
        actors.props.clear();
        actors.ink.clear();
        actors.dynamicMeshes.clear();
        ride->addActors(actors, stage());
    }
    void step(const park::Input& input)
    {
        fx.poolRadius = 0.0f;
        fx.slowFor -= kStep;
        const float dt = kStep * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
        world.time += dt;
        park::Stage s = stage();
        ride->update(s, input, dt);
        look();
    }
    void wait(float seconds)
    {
        for (float t = 0.0f; t < seconds; t += kStep)
            step(park::Input{});
    }
    // Draws along points on the sea, in the coordinates of the world.
    void draw(const std::vector<glm::vec3>& line)
    {
        for (size_t i = 0; i < line.size(); ++i) {
            park::Input input = park::aimAt(view(), line[i]);
            input.pressed = i == 0;
            input.held = true;
            step(input);
        }
        park::Input up = park::aimAt(view(), line.back());
        up.released = true;
        step(up);
    }
    // A point of the world as the picture shows it, on the sea behind it.
    glm::vec3 behind(const glm::vec3& p)
    {
        const glm::vec3 eye = view().eye;
        return eye + eye.y / (eye.y - p.y) * (p - eye);
    }
    void circle(const glm::vec3& p, float radius)
    {
        std::vector<glm::vec3> line;
        for (int i = 0; i <= 30; ++i)
            line.push_back(p + radius * glm::vec3(std::cos(0.21f * static_cast<float>(i)), 0.0f, std::sin(0.21f * static_cast<float>(i))));
        draw(line);
    }
};

glm::vec3 placeOf(const Prop& prop, const glm::vec3& p = glm::vec3(0.0f)) { return glm::vec3(prop.transform * glm::vec4(p, 1.0f)); }

// A loop catches what is in it in the picture, and nothing beside it.
void testLoops()
{
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        for (const bool beside : {false, true}) {
            Game game(0, seed);
            game.wait(1.6f);
            const auto beast = std::find_if(game.actors.props.begin(), game.actors.props.end(), [](const Prop& p) { return p.creature; });
            CHECK(beast != game.actors.props.end());
            const glm::vec3 body = game.behind(placeOf(*beast, {0.0f, 4.0f, 1.0f}));
            game.circle(body + glm::vec3(0.0f, 0.0f, beside ? 7.5f : 0.0f), 3.4f);
            CHECK(game.fx.hurts == 0);
            game.wait(0.6f);
            CHECK(game.fx.anyPool == !beside);
        }
        for (const bool beside : {false, true}) {
            Game game(0, seed, Difficulty::Hard); // no mistake is free
            game.wait(1.6f);
            const auto swimmer = std::find_if(game.actors.props.begin(), game.actors.props.end(), [](const Prop& p) { return !p.creature; });
            CHECK(swimmer != game.actors.props.end());
            const glm::vec3 body = game.behind(placeOf(*swimmer, {0.0f, 0.6f, 0.0f}));
            game.circle(body + glm::vec3(0.0f, 0.0f, beside ? -5.8f : 0.0f), 3.2f); // the ink runs close by him
            CHECK(game.fx.hurts == (beside ? 0 : 1));
            if (!beside)
                CHECK(glm::distance(game.fx.where, placeOf(*swimmer)) < 4.0f);
        }
    }
}

// A wall in the way sends the ink back; one beside it does not, and then the ink really arrives at the harbour.
void testWalls()
{
    for (const Difficulty difficulty : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard}) {
        for (const float aside : {0.0f, 7.5f, -7.5f}) {
            Game game(1, 3, difficulty);
            const glm::vec3 harbour = placeOf(game.actors.props.front());
            while (game.actors.ink.empty())
                game.step(park::Input{});
            const glm::vec3 first = game.actors.ink.front().center;
            for (int i = 0; i < 8; ++i)
                game.step(park::Input{});
            const glm::vec3 ball = game.actors.ink.front().center;
            glm::vec3 way = ball - first;
            way.y = 0.0f;
            way = glm::normalize(way);
            const glm::vec3 side(-way.z, 0.0f, way.x);
            const glm::vec3 middle = glm::vec3(ball.x, 0.0f, ball.z) + 8.0f * way + aside * side;
            std::vector<glm::vec3> wall;
            for (int i = -5; i <= 5; ++i)
                wall.push_back(middle + 0.55f * static_cast<float>(i) * side);
            game.draw(wall);
            float least = 1e9f;
            for (int i = 0; i < 700 && game.fx.words == 0; ++i) {
                if (!game.actors.ink.empty()) {
                    const Metaball& ink = game.actors.ink.front();
                    const glm::vec3 local = glm::transpose(glm::mat3(game.stage().pad)) * (ink.center - harbour);
                    const float rock = glm::length(glm::vec2(local.x, local.z)) - 4.0f;
                    const float pier = std::max(local.x - 8.4f, std::abs(local.z) - 1.3f);
                    least = std::min(least, std::min(rock, pier) - ink.radius);
                }
                game.step(park::Input{});
            }
            CHECK(game.fx.hurts == (aside == 0.0f || difficulty != Difficulty::Hard ? 0 : 1)); // else the first one is free
            CHECK(game.fx.said == (aside == 0.0f ? "BOING!" : "SPLAT!"));
            if (aside != 0.0f)
                CHECK(least < 0.4f); // they touch
        }
    }
}

// Somebody who does nothing is hurt, but by something that is there.
void testBlows()
{
    for (const int round : {0, 2}) {
        Game game(round, 4, Difficulty::Hard);
        for (int i = 0; i < 1500 && game.fx.hurts == 0; ++i)
            game.step(park::Input{});
        CHECK(game.fx.hurts == 1);
        CHECK(game.fx.said == (round == 0 ? "CHOMP!" : "WHACK!"));
        float nearest = 1e9f;
        for (const Prop& p : game.actors.props)
            if (p.creature)
                nearest = std::min(nearest, park::distance(placeOf(p), placeOf(p, {0.0f, 8.0f, 0.0f}), game.fx.where));
        for (const Metaball& ink : game.actors.ink)
            nearest = std::min(nearest, glm::distance(ink.center, game.fx.where) - ink.radius);
        CHECK(nearest < (round == 0 ? 4.0f : 1.0f));
    }
}

// The first mistake with a rule is free, but on Hard; the second one costs a heart.
void testFreeMistakes()
{
    for (const Difficulty difficulty : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard}) {
        Game game(0, 2, difficulty);
        for (int i = 0; i < 6000 && game.fx.words == 0; ++i)
            game.step(park::Input{});
        CHECK(game.fx.said == "CHOMP!");
        CHECK(game.fx.hurts == (difficulty == Difficulty::Hard ? 1 : 0));
        for (int i = 0; i < 6000 && game.fx.words == 1; ++i)
            game.step(park::Input{});
        CHECK(game.fx.hurts == (difficulty == Difficulty::Hard ? 2 : 1));
    }
}

// Nothing sticks in anything else. Allowed: what a whirlpool swallows, a beast and its prey, a flash of lightning and a face with its own parts.
void testClipping()
{
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        for (int round = 0; round < 2; ++round) {
            Game game(round, seed);
            World building;
            for (int step = 0; step < 4200 && !game.ride->over(); ++step) {
                const auto biting = game.fx.hurts;
                game.step(game.ride->autoplay(game.stage(), game.view()));
                static int calm = 0;
                calm = game.fx.hurts != biting ? 60 : std::max(calm - 1, 0);
                if (step % 12 || calm > 0)
                    continue;
                building.props.clear();
                game.ride->addBuilding(building, game.stage(), 0.0f);
                const auto swallowed = [&](const Prop& p) { return game.fx.poolRadius > 0.0f && glm::distance(placeOf(p), game.fx.pool) < game.fx.poolRadius + 3.0f; };
                const auto& props = game.actors.props;
                const auto guest = [&](const Prop& p) { return round == 0 && props.size() > 1 && (p.mesh == props.back().mesh || p.mesh == props[props.size() - 2].mesh); }; // a swimmer or his arms
                for (size_t i = 0; i < props.size(); ++i) {
                    for (size_t k = 0; k < i + building.props.size(); ++k) {
                        const bool own = k < i;
                        const Prop& other = own ? props[k] : building.props[k - i];
                        if (!props[i].mesh || !other.mesh || glm::distance(placeOf(props[i]), placeOf(other)) > 26.0f || (!guest(props[i]) && swallowed(props[i]) && (!own || (swallowed(other) && !guest(other)))))
                            continue;
                        if (own && !props[i].creature && !other.creature && glm::distance(placeOf(props[i]), placeOf(other)) < 1.5f)
                            continue; // a swimmer and his arms
                        const parktest::Clip c = parktest::clip({props[i].mesh.get(), props[i].transform}, {other.mesh.get(), other.transform});
                        CHECK(c.depth < 0.9f || c.where.y < -1.5f); // deeper down nobody sees it
                    }
                }
            }
        }
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testLoops();
    testWalls();
    testBlows();
    testFreeMistakes();
    testClipping();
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
        CHECK(seconds < 115.0f); // the explanations stop every clock; in the game all hearts are gone long before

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
