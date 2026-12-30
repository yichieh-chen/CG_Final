// The last battle of the park: its railway, honest hits, the way through the campaign, and how hard it is.
// With "tune [GAMES] [DIFFICULTY]" it plays many more games.
#include "check.h"

#include "app/Audio.h"
#include "core/Assets.h"
#include "core/Picking.h"
#include "game/SeaTrainMode.h"
#include "game/Settings.h"
#include "game/Terrain.h"
#include "park/Solid.h"
#include "park_clip.h"
#include "render/ParticleSystem.h"
#include "render/PostProcess.h"

#define GLFW_INCLUDE_NONE
#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <glm/gtc/matrix_access.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <string>
#include <vector>

using namespace park;

namespace {

constexpr float kDt = 1.0f / 60.0f;

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

// Wherever the train is, the dragon finds open water beside the railway, and stays there.
void testPlaces()
{
    World world;
    const Route route = RoutePlanner(world).lastRide();
    CHECK(!route.points.empty());
    CHECK(route.length > 500.0f);
    world.track.setCurveType(CurveType::BSpline);
    world.track.setPoints(route.points);
    world.buildings = buildings();
    world.train.setCarCount(4);
    world.train.useArcLength = true;
    world.train.cruiseSpeed = 24.0f;
    const Track original = world.track;
    float toPads = 1e9f;
    for (float s = 0.0f; s < route.length; s += 2.0f)
        for (const Building& b : world.buildings)
            toPads = std::min(toPads, glm::distance(flat(world.track.frameAt(s).position), b.at));
    CHECK(toPads > 34.0f); // no building is wider than 29, no car wider than 3
    Terrain terrain(world.sites);
    terrain.follow(world.track);
    terrain.build(world.buildings);

    float padToHead = 1e9f, railToHead = 1e9f;
    int places = 0, seen = 0, samples = 0, whirlpools = 0;
    for (int start = 0; start < 16; ++start) {
        world.train.place(world.track, route.length * static_cast<float>(start) / 16.0f);
        world.train.running = true;
        for (int i = 0; i < 120; ++i)
            world.train.update(world.track, kDt);
        BossLogic boss;
        boss.start(world, 30.0f, true);
        glm::vec3 home(1e9f);
        for (int i = 0; i < 60 * 80 && boss.state() != BossLogic::State::Inactive; ++i) {
            world.time += kDt;
            world.train.update(world.track, kDt);
            GameInput idle;
            idle.aim = {{0.0f, 300.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
            boss.update(world, idle, 0.0f, kDt);
            if (boss.weakSpotsOpen() && i % 22 == 0)
                boss.hit(boss.mouth(), 0.6f, 1.0f);
            if (i % 90 == 0)
                boss.repair();
            whirlpools += boss.state() == BossLogic::State::Telegraph && boss.stateTime() == 0.0f && boss.attack() == BossLogic::Attack::Whirlpool;
            if (boss.home() != home && boss.state() != BossLogic::State::Inactive) {
                home = boss.home();
                ++places;
                for (const Building& b : world.buildings)
                    padToHead = std::min(padToHead, glm::distance(flat(home), b.at));
                for (float s = 0.0f; s < route.length; s += 3.0f)
                    railToHead = std::min(railToHead, glm::distance(flat(original.frameAt(s).position), flat(home)));
                CHECK(terrain.height(home.x, home.z) < -4.0f);
            }
            if (boss.up() && i % 20 == 0) {
                ++samples;
                seen += terrain.clearLine(world.train.carPose(world.track, 3).center + glm::vec3(0.0f, 7.0f, 0.0f), boss.home() + glm::vec3(0.0f, 26.0f, 0.0f));
            }
        }
        boss.stop(world);
        CHECK(world.gapBegin == world.gapEnd && world.track.length() == original.length());
    }
    std::printf("railway %.0f long, %.0f from the rides; %d places of the dragon, %.0f from rides, %.0f from rails, %d whirlpools, in sight %d %%\n", static_cast<double>(route.length), static_cast<double>(toPads), places,
                static_cast<double>(padToHead), static_cast<double>(railToHead), whirlpools, 100 * seen / samples);
    CHECK(padToHead > 28.0f + 20.0f);
    CHECK(railToHead > 40.0f);
    CHECK(whirlpools >= 8);
    CHECK(seen > 9 * samples / 10);
}

// A bomb hurts when it touches a car as it is drawn, and never without that.
void testBombs()
{
    World world;
    world.track.setPoints(RoutePlanner(world).lastRide().points);
    world.train.setCarCount(4);
    world.train.place(world.track, 200.0f);
    int hits = 0, misses = 0, strict = 0;
    for (float along = -14.0f; along <= 14.0f; along += 1.0f) {
        for (float across = -9.0f; across <= 9.0f; across += 1.0f) {
            for (const bool exact : {true, false}) {
                const glm::mat4 car = world.train.carPose(world.track, 0).body;
                const glm::vec3 goal(car * glm::vec4(across, 1.2f, along, 1.0f));
                InkBombs bombs;
                bombs.exact = exact;
                bombs.throwAt(goal + glm::vec3(0.0f, 30.0f, 40.0f), {goal, glm::vec3(0.0f, 1.0f, 0.0f), true}, 2.4f);
                bool hit = false, touched = false;
                for (int i = 0; i < 200 && !bombs.flying().empty(); ++i) {
                    for (const InkBombs::Event& e : bombs.update(world, kDt)) {
                        if (e.type != InkBombs::Event::Type::HitTrain)
                            continue;
                        hit = true;
                        for (const Solid& s : trainSolids(world))
                            touched = touched || touch(s, e.position, InkBombs::kRadius);
                    }
                }
                if (exact) {
                    CHECK(!hit || touched);
                    (hit ? hits : misses) += 1;
                    if (std::abs(across) < 2.0f && std::abs(along) < 4.0f)
                        CHECK(hit);
                } else {
                    strict += hit && !touched;
                }
            }
        }
    }
    std::printf("%d bombs hit, %d missed; the round of the arcade counts %d more that do not touch\n", hits, misses, strict);
}

// On every railway to three rides or less, neither the train nor the camera behind it gets into a building.
void testTravel()
{
    World world;
    const RoutePlanner planner(world);
    // The points of the buildings, thinned out, with the middle of each edge.
    std::array<std::vector<glm::vec3>, kStops> points;
    for (int i = 0; i < kStops; ++i) {
        const RideId id = static_cast<RideId>(i);
        const auto ride = makeRide(id, [](RideId) { return true; });
        Fx fx;
        Rng rng(1);
        std::set<std::array<int, 3>> taken;
        for (int k = 0; k < 12; ++k) {
            world.time = 0.9f * static_cast<float>(k);
            world.props.clear();
            const Stage stage{world, fx, rng, padOf(id), [](const glm::vec2&) { return 0.0f; }, world.time, Difficulty::Normal};
            ride->addBuilding(world, stage, k % 2 ? 1.0f : 0.0f);
            for (const Prop& prop : world.props) {
                if (!prop.mesh)
                    continue;
                for (size_t t = 0; t + 1 < prop.mesh->indices.size(); ++t) {
                    const glm::vec3 a = prop.mesh->vertices[prop.mesh->indices[t]].position, b = prop.mesh->vertices[prop.mesh->indices[t + 1]].position;
                    const glm::vec3 p(prop.transform * glm::vec4(t % 3 == 2 ? a : 0.5f * (a + b), 1.0f));
                    if (taken.insert({static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z))}).second)
                        points[static_cast<size_t>(i)].push_back(p);
                }
            }
        }
        world.props.clear();
    }
    std::vector<std::vector<RideId>> choices{{}, {RideId::Dragon}}; // none: the last battle
    for (int a = 0; a < kRides; ++a) {
        choices.push_back({static_cast<RideId>(a)});
        for (int b = 0; b < kRides; ++b) {
            if (b == a)
                continue;
            choices.push_back({static_cast<RideId>(a), static_cast<RideId>(b)});
            for (int d = 0; d < kRides; ++d) {
                if (d != a && d != b)
                    choices.push_back({static_cast<RideId>(a), static_cast<RideId>(b), static_cast<RideId>(d)});
            }
        }
    }
    world.train.setCarCount(1);
    float nearest = 1e9f, eyeNearest = 1e9f;
    for (const std::vector<RideId>& rides : choices) {
        const Route route = rides.empty() ? planner.lastRide() : planner.plan(rides);
        world.track.setCurveType(CurveType::BSpline);
        world.track.setPoints(route.points);
        for (float s = 0.0f; s < world.track.length(); s += 5.0f) {
            const Frame frame = world.track.frameAt(s);
            const Solid car{glm::translate(frame.matrix(), glm::vec3(0.0f, 4.0f, 0.0f)), glm::vec3(3.4f, 5.5f, 3.0f)};
            const glm::vec3 eye = frame.position + glm::vec3(0.0f, 19.0f, 0.0f);
            for (int i = 0; i < kStops; ++i) {
                if (glm::distance(flat(frame.position), flat(glm::vec3(padOf(static_cast<RideId>(i))[3]))) > 55.0f)
                    continue;
                for (const glm::vec3& p : points[static_cast<size_t>(i)]) {
                    nearest = std::min(nearest, distance(car, p));
                    eyeNearest = std::min(eyeNearest, glm::distance(eye, p));
                }
            }
        }
    }
    std::printf("%d railways: buildings stay %.1f from the train and %.1f from the camera\n", static_cast<int>(choices.size()), static_cast<double>(nearest), static_cast<double>(eyeNearest));
    CHECK(nearest > 1.0f);
    CHECK(eyeNearest > 3.0f);
}

// All that a mode needs, in a window that is never shown.
struct Game {
    World world;
    Water water;
    ParticleSystem particles;
    PostSettings post;
    Audio audio{Audio::Output::Nowhere};
    Settings settings;
    SeaTrainMode mode{world, ""};
    float seconds = 0.0f;

    GameContext context() { return {world, water, particles, post, audio, settings, true}; }
    void enter()
    {
        GameContext c = context();
        mode.enter(c);
    }
    void step(const GameInput& input)
    {
        const float slowed = mode.paused() ? 0.0f : kDt * mode.timeScale();
        world.time += slowed;
        world.train.update(world.track, slowed);
        GameContext c = context();
        mode.update(c, input, kDt);
        particles.update(slowed);
        seconds += kDt;
        for (const Prop& prop : world.props)
            CHECK(std::isfinite(prop.transform[3].x + prop.transform[3].y + prop.transform[3].z + prop.transform[0].x));
    }
};

// A person at the mouse: sees everything a little later, the hand trembles, moves only so fast and rests now and then.
class Hand {
public:
    Hand(float late, float shaky, float lapses, std::uint32_t seed) : m_late(late), m_shaky(shaky), m_lapses(lapses), m_rng(seed * 7919u + 5u) {}

    GameInput play(const GameInput& good, const PassView& view)
    {
        constexpr glm::vec2 kWindow(1280.0f, 720.0f);
        constexpr float kSpeed = 1500.0f; // pixels per second
        const glm::vec4 p = view.projection * view.view * glm::vec4(good.aim.origin + 100.0f * good.aim.direction, 1.0f);
        Wish wish{good, 0.5f * kWindow};
        if (p.w > 0.01f)
            wish.at = (0.5f + 0.5f * glm::vec2(p.x, -p.y) / p.w) * kWindow;
        else
            wish.at.x = glm::dot(good.aim.direction, glm::vec3(glm::row(view.view, 0))) > 0.0f ? kWindow.x : 0.0f;
        m_coming.push_back(wish);
        if (m_coming.size() > static_cast<size_t>(60.0f * m_late) + 1)
            m_coming.pop_front();
        GameInput input = m_coming.front().input;
        if (m_step++ % 18 == 0)
            m_offTo = m_shaky * glm::vec2(m_rng.range(-1.0f, 1.0f), m_rng.range(-1.0f, 1.0f));
        m_off += 0.12f * (m_offTo - m_off);
        const glm::vec2 way = m_coming.front().at + m_off - m_at;
        m_at += way * std::min(kSpeed * kDt / std::max(glm::length(way), 1e-3f), 1.0f);
        m_at = glm::clamp(m_at, glm::vec2(0.0f), kWindow);
        input.aim = screenRay(m_at, kWindow, view.view, view.projection);
        if (m_lapse > 0)
            --m_lapse;
        else if (m_rng.uniform() < m_lapses / 45.0f)
            m_lapse = 45;
        if (m_lapse > 0)
            input.fire = input.firePressed = input.dash = false;
        // Nobody calls for help in the same instant.
        m_ready = good.action ? m_ready + 1 : m_ready;
        input.action = m_ready > static_cast<int>(60.0f * (0.6f + 8.0f * m_late));
        if (input.action)
            m_ready = 0;
        return input;
    }

private:
    struct Wish {
        GameInput input;
        glm::vec2 at;
    };
    float m_late, m_shaky, m_lapses;
    Rng m_rng;
    std::deque<Wish> m_coming;
    glm::vec2 m_at{640.0f, 360.0f}, m_off{0.0f}, m_offTo{0.0f};
    int m_step = 0, m_lapse = 0, m_ready = 0;
};

struct Outcome {
    bool won = false;
    float seconds = 0.0f;
};

Outcome fight(Difficulty difficulty, float late, float shaky, float lapses, std::uint32_t seed)
{
    Game game;
    game.enter();
    {
        GameContext c = game.context();
        game.mode.playLastBattle(c, difficulty);
    }
    Hand hand(late, shaky, lapses, seed);
    game.world.time = 0.37f * static_cast<float>(seed);
    for (std::uint32_t i = 0; i < 9 * seed; ++i) // the fight begins at another place
        game.world.train.update(game.world.track, 0.1f);
    float begun = -1.0f;
    const LastBattle& battle = game.mode.park().battle();
    while (!game.mode.park().atFinale() && !game.mode.park().atLoss()) {
        const PassView view = game.mode.chaseView(16.0f / 9.0f);
        const GameInput good = game.mode.autoplay();
        game.step(battle.fromGun() ? hand.play(good, view) : good);
        if (begun < 0.0f && battle.fromGun())
            begun = game.seconds;
        CHECK(game.seconds < 330.0f);
    }
    const Outcome outcome{game.mode.park().atFinale(), game.seconds - begun};
    std::printf("  %s after %3.0f s, train %.2f, %d falls, %d bombs, %d calls%s\n", outcome.won ? "won " : "lost", static_cast<double>(outcome.seconds), static_cast<double>(battle.rules().health()), battle.falls(), battle.bombHits(),
                battle.rescue().calls(), battle.escaped() ? ", it got away" : "");
    return outcome;
}

float shareWon(const char* who, Difficulty difficulty, float late, float shaky, float lapses, int games)
{
    float won = 0.0f, seconds = 0.0f;
    for (int i = 0; i < games; ++i) {
        const Outcome o = fight(difficulty, late, shaky, lapses, static_cast<std::uint32_t>(i + 1));
        won += o.won ? 1.0f : 0.0f;
        seconds += o.seconds;
    }
    std::printf("== %s, %s: won %.0f %%, %.0f s\n", settingsOf(difficulty).name, who, static_cast<double>(100.0f * won / static_cast<float>(games)), static_cast<double>(seconds / static_cast<float>(games)));
    std::fflush(stdout);
    return won / static_cast<float>(games);
}

void tune(int games, int only)
{
    for (const Difficulty d : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard, Difficulty::Hell}) {
        if (only >= 0 && d != static_cast<Difficulty>(only))
            continue;
        shareWon("skilled", d, 0.12f, 14.0f, 0.03f, games);
        shareWon("average", d, 0.34f, 48.0f, 0.22f, games);
        shareWon("beginner", d, 0.45f, 65.0f, 0.30f, games);
    }
}

// From the ride of the dragon to the end of the campaign.
void testCampaign()
{
    Game game;
    game.enter();
    GameContext c = game.context();
    game.mode.playPark(c, RideId::Dragon);
    bool fought = false;
    const ParkMode& park = game.mode.park();
    while (!park.atFinale()) {
        CHECK(!park.atMap()); // no way round the battle
        if (!park.battle().active())
            CHECK(park.starsOf(RideId::Dragon) == 2); // of enterRide(); a victory over the ride alone changes nothing
        fought = fought || park.battle().fromGun();
        game.step(game.mode.autoplay());
        CHECK(game.seconds < 700.0f);
    }
    CHECK(fought);
    for (int i = 0; i < 60 * 14 && !park.atMap(); ++i)
        game.step(game.mode.autoplay());
    CHECK(park.atMap());
    CHECK(game.world.buildings.empty() && game.world.train.carCount() == 2);
    CHECK(park.starsOf(RideId::Dragon) >= 1);
    std::printf("campaign: ride and battle won after %.0f s\n", static_cast<double>(game.seconds));
}

// Who does nothing loses, may try again at once, and finds the dragon on the map.
void testLoss()
{
    Game game;
    game.enter();
    GameContext c = game.context();
    game.mode.playLastBattle(c);
    const ParkMode& park = game.mode.park();
    GameInput idle;
    idle.aim = {{0.0f, 50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    for (int defeat = 0; defeat < 2; ++defeat) {
        while (!park.atLoss()) {
            game.step(idle);
            CHECK(game.seconds < 900.0f);
        }
        CHECK(!park.battle().boss().active());
        std::printf("doing nothing: lost after %.0f s, %d falls, %d bombs\n", static_cast<double>(game.seconds), park.battle().falls(), park.battle().bombHits());
        for (int i = 0; i < 70; ++i)
            game.step(idle);
        CHECK(park.atLoss());
        GameInput again = idle;
        again.action = true;
        game.step(again);
        CHECK(park.battle().fromGun());
        CHECK(park.battle().rules().health() == 1.0f);
    }
}

// Each ride alone: its help does something for the fight, and nothing sticks in the train.
void testRescue()
{
    for (int i = 0; i < kRides; ++i) {
        const RideId ride = static_cast<RideId>(i);
        Game game;
        GameContext c = game.context();
        Fx fx;
        LastBattle battle(game.world);
        battle.prepare(c, RoutePlanner(game.world).lastRide());
        LastBattle::Setup setup;
        setup.restored[static_cast<size_t>(i)] = true;
        battle.begin(c, setup);
        int calls = 0, held = 0, opened = 0, dashes = 0, guards = 0, stopped = 0;
        float hurt = 0.0f, before = 1.0f, deepest = 0.0f;
        for (int step = 0; step < 60 * 130 && battle.state() == LastBattle::State::Fighting; ++step) {
            game.world.time += kDt;
            game.world.train.update(game.world.track, kDt);
            game.world.props.clear();
            game.world.dynamicMeshes.clear();
            GameInput input = battle.autoplay();
            const bool bait = ride == RideId::FerrisWheel && battle.boss().bombs().empty(); // bombs come after the first third
            input.fire = input.fire && (battle.boss().trackBroken() || bait); // only the rides fight
            input.action = battle.rescue().ready();
            const int guardsBefore = battle.rescue().shields();
            battle.update(c, fx, input, kDt, kDt);
            battle.addProps(game.world, game.world.time);
            const BossLogic& dragon = battle.boss().logic();
            calls = battle.rescue().calls();
            if (battle.boss().active())
                hurt += std::max(before - battle.boss().healthFraction(), 0.0f);
            before = battle.boss().healthFraction();
            held += dragon.held();
            opened += dragon.weakSpotsOpen() && calls > 0;
            dashes += battle.rescue().freeDash() && battle.rules().energy() == 1.0f;
            guards = std::max(guards, battle.rescue().shields());
            stopped += battle.rescue().shields() < guardsBefore;
            if (step % 20 == 0) {
                for (const Prop& prop : game.world.props)
                    deepest = std::max(deepest, parktest::trainClip(game.world, prop).depth);
            }
        }
        std::printf("help %d: %d calls, dragon lost %.2f, held %.1f s, free dash %.1f s, %d bombs stopped, sticks %.2f in the train\n", i, calls, static_cast<double>(hurt), static_cast<double>(static_cast<float>(held) * kDt),
                    static_cast<double>(static_cast<float>(dashes) * kDt), stopped, static_cast<double>(deepest));
        CHECK(calls >= 2);
        CHECK(deepest < 0.3f);
        if (ride == RideId::Rockets || ride == RideId::PirateShip)
            CHECK(hurt > 0.15f && opened > 60 * 8);
        if (ride == RideId::GhostHouse || ride == RideId::InkCircle)
            CHECK(held > 60 * 8);
        if (ride == RideId::FerrisWheel)
            CHECK(guards == 3 && stopped >= 2);
        if (ride == RideId::Coaster)
            CHECK(dashes > 60 * 15);
        battle.stop(c);
    }
}

// Whenever somebody leaves, the world is as it was.
void testLeaving()
{
    for (const float when : {1.0f, 14.0f, 19.0f, 33.0f, 46.0f, 64.0f}) {
        Game game;
        const Track track = game.world.track;
        const int cars = game.world.train.carCount();
        const float position = game.world.train.position();
        const Weather::Mood mood = game.world.weather.mood();
        game.enter();
        GameContext c = game.context();
        game.mode.playLastBattle(c);
        while (game.seconds < when)
            game.step(when > 30.0f ? game.mode.autoplay() : GameInput{Ray{{0.0f, 50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}});
        game.mode.leave(c);
        const std::vector<ControlPoint>&now = game.world.track.points(), &before = track.points();
        CHECK(now.size() == before.size());
        for (size_t i = 0; i < now.size(); ++i)
            CHECK(now[i].position == before[i].position);
        CHECK(game.world.track.curveType() == track.curveType());
        CHECK(game.world.train.carCount() == cars && game.world.train.position() == position);
        CHECK(game.world.train.boost == 0.0f && game.world.train.lean == 0.0f);
        CHECK(game.world.gapBegin == game.world.gapEnd);
        CHECK(game.world.buildings.empty() && game.world.props.empty() && game.world.ink.empty() && game.world.dynamicMeshes.empty());
        CHECK(game.world.weather.mood() == mood && game.world.bossRage == 0.0f);
        CHECK(game.post.look.paper == 0.0f && game.post.look.spots.empty() && game.post.dashStrength == 0.0f);
        CHECK(game.water.whirlpool.strength == 0.0f);
        CHECK(!game.mode.inPark());
    }
}

} // namespace

int main(int argc, char** argv)
{
    initAssets(argv[0]);
    const bool tuning = argc > 1 && std::strcmp(argv[1], "tune") == 0;
    if (!tuning) {
        testPlaces();
        testBombs();
        testTravel();
    }
    if (!glfwInit()) {
        std::printf("no display: the battle itself is not tested\n");
        return 0;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "test", nullptr, nullptr);
    if (!window) {
        std::printf("no OpenGL: the battle itself is not tested\n");
        glfwTerminate();
        return 0;
    }
    glfwMakeContextCurrent(window);
    CHECK(gladLoadGL(glfwGetProcAddress));
    if (tuning) {
        tune(argc > 2 ? std::atoi(argv[2]) : 12, argc > 3 ? std::atoi(argv[3]) : -1); // number of games, difficulty
    } else {
        testCampaign();
        testLoss();
        testLeaving();
        testRescue();
        CHECK(shareWon("skilled", Difficulty::Normal, 0.12f, 14.0f, 0.03f, 1) > 0.6f);
        CHECK(shareWon("average", Difficulty::Normal, 0.34f, 48.0f, 0.22f, 3) > 0.3f);
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
