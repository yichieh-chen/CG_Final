// The film before the campaign: long enough to read, and nothing of it is left in the world afterwards.
#include "check.h"
#include "app/Audio.h"
#include "core/Assets.h"
#include "game/SeaTrainMode.h"
#include "game/Settings.h"
#include "render/ParticleSystem.h"
#include "render/PostProcess.h"
#include "render/Water.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using park::Opening;

namespace {

constexpr float kDt = 1.0f / 60.0f;

void testCaptions()
{
    CHECK(Opening::length() > 25.0f && Opening::length() < 33.0f);
    const std::vector<Opening::Caption>& all = Opening::captions();
    CHECK(all.size() == 6);
    for (size_t i = 0; i < all.size(); ++i) {
        CHECK(std::strlen(all[i].text) > 5);
        CHECK(all[i].to - all[i].from >= 3.4f); // 0.4 s of it are the way in and out
        CHECK(all[i].to <= Opening::length() + 1e-3f);
        if (i > 0)
            CHECK(all[i].from > all[i - 1].from && (i > 3 || all[i].from >= all[i - 1].to)); // the last three stay together
    }
}

struct Game {
    World world;
    Water water;
    ParticleSystem particles;
    PostSettings post;
    Audio audio{Audio::Output::Nowhere};
    Settings settings;
    SeaTrainMode mode{world, ""};

    GameContext context() { return {world, water, particles, post, audio, settings, true}; }
    const ParkMode& park() const { return mode.park(); }
    void step(bool press = false, bool space = false)
    {
        GameInput input;
        input.aim = {{0.0f, 50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        input.firePressed = press;
        input.action = space;
        const float slowed = mode.paused() ? 0.0f : kDt * mode.timeScale();
        world.time += slowed;
        world.train.update(world.track, slowed);
        GameContext c = context();
        mode.update(c, input, kDt);
        world.weather.update(kDt);
        particles.update(slowed);
        for (const Prop& prop : world.props)
            CHECK(std::isfinite(prop.transform[3].x + prop.transform[3].y + prop.transform[3].z + prop.transform[0].x));
        const PassView view = mode.chaseView(16.0f / 9.0f);
        CHECK(std::isfinite(view.eye.x + view.eye.y + view.eye.z + view.view[0][0]));
        CHECK(post.look.spots.size() <= 48);
    }
};

struct Before {
    std::vector<ControlPoint> points;
    CurveType curve;
    int cars;
    float place, speed, rage;

    explicit Before(const World& world)
        : points(world.track.points()), curve(world.track.curveType()), cars(world.train.carCount()), place(world.train.position()), speed(world.train.cruiseSpeed), rage(world.bossRage)
    {
    }
    void check(const World& world, bool samePlace) const
    {
        CHECK(world.track.points().size() == points.size());
        for (size_t i = 0; i < points.size(); ++i)
            CHECK(world.track.points()[i].position == points[i].position);
        CHECK(world.track.curveType() == curve);
        CHECK(world.train.carCount() == cars && world.train.cruiseSpeed == speed && world.train.lean == 0.0f && world.train.boost == 0.0f);
        CHECK(!samePlace || world.train.position() == place);
        CHECK(world.bossRage == rage);
        CHECK(world.dynamicMeshes.empty() && world.ink.empty());
    }
};

void checkMap(const Game& game, Weather::Mood mood)
{
    CHECK(game.park().atMap() && !game.park().opening().active() && !game.park().wantsTitle());
    CHECK(!game.world.train.running);
    CHECK(game.world.weather.mood() == mood);
    CHECK(game.water.whirlpool.strength == 0.0f);
    CHECK(game.post.look.paper == 1.0f && game.post.look.dark == 0.0f && game.post.look.skyInk == 0.0f);
    CHECK(game.mode.timeScale() > 0.0f);
}

void testWhole()
{
    Game game;
    GameContext c = game.context();
    game.mode.enter(c);
    game.mode.playPark(c);
    CHECK(game.park().atMap()); // without the film, as for the tools
    game.step();
    const Before before(game.world);
    const Weather::Mood mood = game.world.weather.mood();
    game.mode.playOpening(c);
    game.step(true, true); // the key that has opened it
    CHECK(game.park().opening().active());
    float seconds = kDt, dark = 0.0f, waited = 0.0f;
    int cuts = 0, scene = 0;
    bool colored = true;
    while (game.park().opening().active() && seconds < 60.0f) {
        if (waited < 2.0f && seconds > 10.0f) { // a pause in the middle
            game.mode.setPaused(true);
            CHECK(game.mode.paused());
            const float at = game.park().opening().time();
            game.step();
            CHECK(game.park().opening().time() == at);
            waited += kDt;
            if (waited >= 2.0f)
                game.mode.setPaused(false);
            continue;
        }
        game.step();
        seconds += kDt;
        if (!game.park().opening().active())
            break;
        const Opening::Scene now = game.park().opening().scene();
        cuts += static_cast<int>(now) != scene;
        CHECK(static_cast<int>(now) == scene || static_cast<int>(now) == scene + 1);
        scene = static_cast<int>(now);
        colored = colored && (now >= Opening::Scene::Drink || game.post.look.paper == 0.0f);
        dark = std::max(dark, game.post.look.dark);
        if (now == Opening::Scene::Alone) { // all rides stand still
            for (int i = 0; i < park::kRides; ++i)
                CHECK(game.park().opening().restored(static_cast<park::RideId>(i)) == 0.0f);
        }
    }
    std::printf("the film takes %.1f s with %d cuts\n", static_cast<double>(seconds), cuts);
    CHECK(std::abs(seconds - Opening::length()) < 0.2f);
    CHECK(cuts == static_cast<int>(Opening::Scene::Count) - 1);
    CHECK(colored && dark > 0.5f);
    game.step();
    checkMap(game, mood);
    before.check(game.world, false); // the little train stays where it was seen
}

void testSkipping()
{
    Game game;
    GameContext c = game.context();
    game.mode.enter(c);
    game.mode.playPark(c);
    game.step();
    const Before before(game.world);
    const Weather::Mood mood = game.world.weather.mood();
    for (float when = 0.8f; when < Opening::length(); when += 1.7f) {
        game.mode.playOpening(c);
        for (float t = 0.0f; t < when; t += kDt)
            game.step();
        CHECK(game.park().opening().active());
        const int how = static_cast<int>(when * 10.0f) % 3;
        if (how == 0)
            CHECK(game.mode.goBack()); // Esc
        game.step(how == 1, how == 2);
        game.step();
        checkMap(game, mood);
        before.check(game.world, true);
    }
}

// To the editor or the title in the middle of it.
void testLeaving()
{
    for (const float when : {1.0f, 4.0f, 9.0f, 11.0f, 14.5f, 20.0f, 23.0f, 29.0f}) {
        Game game;
        const Before before(game.world);
        const Weather::Mood mood = game.world.weather.mood();
        GameContext c = game.context();
        game.mode.enter(c);
        game.mode.playOpening(c);
        for (float t = 0.0f; t < when; t += kDt)
            game.step();
        game.mode.leave(c);
        before.check(game.world, true);
        CHECK(game.world.props.empty() && game.world.weather.mood() == mood);
        CHECK(game.post.look.paper == 0.0f && game.post.look.spots.empty() && game.post.look.dark == 0.0f && game.post.dashStrength == 0.0f);
        CHECK(game.post.outlineFadeEnd == PostSettings().outlineFadeEnd);
        CHECK(game.water.whirlpool.strength == 0.0f && !game.mode.inPark());
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testCaptions();
    if (!glfwInit()) {
        std::printf("no display: the film itself is not tested\n");
        return 0;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "test", nullptr, nullptr);
    if (!window) {
        std::printf("no OpenGL: the film itself is not tested\n");
        glfwTerminate();
        return 0;
    }
    glfwMakeContextCurrent(window);
    CHECK(gladLoadGL(glfwGetProcAddress));
    testWhole();
    testSkipping();
    testLeaving();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
