// The coaster can be won by a good player and is lost by one who only looks on. It gives the railway back as it was.
#include "core/Assets.h"
#include "park/Solid.h"
#include "park_clip.h"
#include "park_player.h"

#include <deque>
#include <functional>
#include <string>

namespace {

using parktest::playRide;

void goodPlayers()
{
    for (const std::uint32_t seed : {1u, 2u, 12u}) {
        const auto ride = park::makeCoaster();
        const parktest::Result result = playRide(*ride, seed);
        CHECK(result.finished);
        CHECK(result.quality > 0.6f && result.quality <= 1.0f);
        CHECK(result.hurts == 0); // who passes beside everything is never hit
        for (const float seconds : result.seconds)
            CHECK(seconds > 20.0f && seconds < 60.0f);
    }
    const auto hard = park::makeCoaster(); // also Hard can be won without a scratch
    CHECK(playRide(*hard, 1, 150.0f, nullptr, Difficulty::Hard).hurts == 0);
}

void nobody()
{
    const auto ride = park::makeCoaster();
    const parktest::Result result = playRide(*ride, 5, 150.0f, [](const park::Stage&, const PassView&) { return park::Input{}; });
    CHECK(result.finished);
    CHECK(result.hurts >= 3 && result.quality < 0.35f);
    for (const float seconds : result.seconds)
        CHECK(seconds < 85.0f); // each new rule waits up to four seconds for the right key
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

// One round after another, with a look at the world after every step.
struct Watch final : park::Fx {
    float slow = 1.0f, slowFor = 0.0f;
    std::vector<glm::vec3> hurts; // of this step
    std::vector<std::string> words;
    void slowMotion(float scale, float seconds) override
    {
        slow = scale;
        slowFor = seconds;
    }
    void hurt(const glm::vec3& p) override { hurts.push_back(p); }
    void word(const char* text, const glm::vec3&, ImU32, float) override { words.push_back(text); }
};
struct Step {
    const World& world;
    const Watch& fx;
    size_t building; // so many props belong to the building
    int round, number;
};
using Play = std::function<void(int round, const World& world, park::Input& input)>; // changes what the good player does

void watch(std::uint32_t seed, const Play& play, const std::function<void(const Step&)>& look, int only = -1, Difficulty difficulty = Difficulty::Normal)
{
    constexpr float kDt = 1.0f / 60.0f;
    World world;
    world.train.setCarCount(2);
    Watch fx;
    Rng rng(seed);
    const auto ride = park::makeCoaster();
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(park::RideId::Coaster), [](const glm::vec2&) { return 0.0f; }, world.time, difficulty}; };
    for (int round = 0; round < 3; ++round) {
        if (only >= 0 && round != only)
            continue;
        park::Stage first = stage();
        ride->begin(first, round);
        for (int number = 0; !ride->over() && number < 9000; ++number) {
            fx.hurts.clear();
            fx.words.clear();
            fx.slowFor -= kDt;
            const float dt = kDt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
            world.time += dt;
            world.props.clear();
            world.ink.clear();
            world.train.update(world.track, dt);
            park::Stage now = stage();
            const PassView view = park::viewOf(ride->shot(now), 16.0f / 9.0f);
            park::Input input = ride->autoplay(now, view);
            if (play)
                play(round, world, input);
            ride->update(now, input, dt);
            ride->addBuilding(world, now, 0.0f);
            const size_t building = world.props.size();
            ride->addActors(world, now);
            look({world, fx, building, round, number});
        }
        CHECK(ride->over());
    }
}

float toMesh(const glm::vec3& p, const Prop& prop)
{
    const glm::vec3 local(glm::inverse(prop.transform) * glm::vec4(p, 1.0f));
    float nearest = 1e9f;
    for (size_t i = 0; i + 2 < prop.mesh->indices.size(); i += 3)
        nearest = std::min(nearest, parktest::detail::toTriangle(local, prop.mesh->vertices[prop.mesh->indices[i]].position, prop.mesh->vertices[prop.mesh->indices[i + 1]].position,
                                                                 prop.mesh->vertices[prop.mesh->indices[i + 2]].position));
    return nearest * glm::length(glm::vec3(prop.transform[1]));
}

// Whatever goes wrong: where it hurts, the train and something else meet in the picture.
void honestHits()
{
    using In = park::Input;
    struct Mistake {
        const char* name;
        Play play;
        std::vector<const char*> words; // that have to appear
        int only = -1;                  // the round, or all of them
    };
    const std::vector<Mistake> mistakes{
        {"stays upright", [](int, const World&, In& in) { in.left = in.right = false; }, {"BONK!", "POW!", "CRASH!", "CHOMP!"}},
        {"leans the wrong way", [](int round, const World&, In& in) { if (round == 1) std::swap(in.left, in.right); }, {"BONK!", "POW!"}, 1},
        {"never brakes", [](int round, const World&, In& in) { if (round == 1) in.down = false; }, {"WHALE!"}, 1},
        {"never dashes", [](int, const World&, In& in) { in.dash = false; }, {"BOING!", "CRUNCH!"}},
        {"always dashes", [](int round, const World&, In& in) { if (round == 1) { in.dash = true; in.down = false; } }, {}, 1},
        {"never jumps", [](int, const World&, In& in) { in.action = false; }, {"CRUNCH!"}, 2},
        {"is too fast", [](int round, const World&, In& in) { if (round == 2) { in.up = true; in.down = false; } }, {"CRUNCH!"}, 2},
        {"does no tricks", [](int round, const World& world, In& in) { if (round == 2 && !world.train.loose.empty()) in.left = in.right = in.down = false; }, {"CRUNCH!"}, 2},
        {"has no steam", [](int round, const World&, In& in) { if (round == 0) in.up = false; }, {"CHOMP!"}, 0},
    };
    for (const Mistake& mistake : mistakes) {
        std::vector<Prop> before; // the step before: what is hit may be in pieces already
        std::vector<Metaball> ink;
        std::vector<park::Solid> cars;
        std::vector<std::string> words;
        int hurts = 0;
        watch(5, mistake.play, [&](const Step& step) {
            const World& world = step.world;
            for (const std::string& word : step.fx.words)
                words.push_back(word);
            const std::vector<park::Solid> now = park::trainSolids(world);
            for (const glm::vec3& p : step.fx.hurts) {
                ++hurts;
                float train = 1e9f, thing = 1e9f;
                for (const std::vector<park::Solid>* solids : std::array<const std::vector<park::Solid>*, 2>{{&cars, &now}}) {
                    for (const park::Solid& car : *solids)
                        train = std::min(train, park::distance(car, p));
                }
                for (const Prop& prop : before)
                    thing = prop.mesh ? std::min(thing, toMesh(p, prop)) : thing;
                for (const Metaball& ball : ink)
                    thing = std::min(thing, glm::distance(ball.center, p) - ball.radius);
                for (float s = world.gapEnd; world.gapBegin != world.gapEnd && s < world.gapEnd + 25.0f; s += 1.0f) { // the rails after a flight
                    const Frame f = world.track.frameAt(s);
                    const glm::vec3 local = glm::transpose(glm::mat3(f.matrix())) * (p - f.position);
                    thing = std::min(thing, std::max(std::abs(local.x) - 3.2f, 0.0f) + std::max(std::abs(local.y) - 0.6f, 0.0f) + std::max(std::abs(local.z) - 0.5f, 0.0f));
                }
                if (train > 1.4f || thing > 1.6f)
                    std::printf("%s, round %d: %.2f from the train, %.2f from what it hits\n", mistake.name, step.round, static_cast<double>(train), static_cast<double>(thing));
                CHECK(train <= 1.4f && thing <= 1.6f);
            }
            before.assign(world.props.begin() + static_cast<std::ptrdiff_t>(step.building), world.props.end());
            ink = world.ink;
            cars = now;
        }, mistake.only, Difficulty::Hard); // where not even the first mistake is free
        std::printf("who %s gets %d hurts\n", mistake.name, hurts);
        CHECK(hurts > 0);
        for (const char* word : mistake.words)
            CHECK(std::count(words.begin(), words.end(), word) > 0);
    }
}

// Nothing sticks in the train or in its other car, and nothing that does goes unpunished. The camera is never in a car.
void noClipping()
{
    for (const Difficulty difficulty : {Difficulty::Normal, Difficulty::Hard}) { // on Hard more stands closer together
        constexpr std::uint32_t seed = 2;
        float worst = 0.0f, between = 0.0f;
        watch(seed, nullptr, [&](const Step& step) {
            if (step.number % 6)
                return;
            const World& world = step.world;
            const std::vector<parktest::Placed> cars = parktest::trainMeshes(world);
            between = std::max(between, parktest::clip(cars[0], cars[1]).depth);
            for (size_t i = step.number % 24 ? step.building : 0; i < world.props.size(); ++i) {
                if (world.props[i].dissolve > 0.4f) // goes up in smoke
                    continue;
                float depth = parktest::trainClip(world, world.props[i]).depth;
                if (depth > 0.5f) { // a ray through the seam of an open model sees ghosts: look twice
                    Prop beside = world.props[i];
                    beside.transform[3] += glm::vec4(0.031f, 0.017f, 0.023f, 0.0f);
                    depth = std::min(depth, parktest::trainClip(world, beside).depth);
                }
                if (depth > 0.5f)
                    std::printf("seed %u, round %d, step %d: prop %d of %d corners is %.2f deep in the train\n", seed, step.round, step.number, static_cast<int>(i),
                                static_cast<int>(world.props[i].mesh->vertices.size()), static_cast<double>(depth));
                worst = std::max(worst, depth);
            }
        }, -1, difficulty);
        std::printf("deepest: %.2f in the train, %.2f between the cars\n", static_cast<double>(worst), static_cast<double>(between));
        CHECK(worst < 0.5f && between < 0.2f);
    }
}

// The cars fly like bodies: no jerks, each one turns about its middle, and somersaults are real ones.
void flights()
{
    std::array<glm::mat4, 2> before{};
    int turned = 0, flown = 0;
    float lowest = 1.0f;
    watch(3, nullptr, [&](const Step& step) {
        const Train& train = step.world.train;
        for (int car = 0; car < 2; ++car) {
            const glm::mat4 body = train.carPose(step.world.track, car).body;
            glm::mat4& last = before[static_cast<size_t>(car)];
            if (step.number > 1) {
                const glm::vec3 heart(0.0f, 4.2f, 0.0f);
                const float way = glm::distance(glm::vec3(body * glm::vec4(heart, 1.0f)), glm::vec3(last * glm::vec4(heart, 1.0f)));
                if (way > 1.6f)
                    std::printf("car %d jumps %.2f in step %d\n", car, static_cast<double>(way), step.number);
                CHECK(way < 1.6f);
                CHECK(glm::dot(glm::vec3(body[1]), glm::vec3(last[1])) > 0.9f);
            }
            last = body;
            lowest = std::min(lowest, body[1].y);
            if (!train.loose.empty())
                ++flown;
            if (body[1].y < -0.8f)
                ++turned;
        }
    }, 2);
    CHECK(flown > 300 && turned > 20 && lowest < -0.95f);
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
        CHECK(!world.train.running && world.train.cruiseSpeed == 31.0f && world.train.lean == 0.0f && world.train.boost == 0.0f && world.train.loose.empty());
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
    honestHits();
    noClipping();
    flights();
}
