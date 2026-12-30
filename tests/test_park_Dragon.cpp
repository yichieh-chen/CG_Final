// The dragon can be driven out with any number of restored rides, and beats those who do nothing. What costs a heart can
// be seen to touch the boat, and nothing goes through anything else.
#include "core/Assets.h"
#include "core/Models.h"
#include "park_clip.h"
#include "park_player.h"

using glm::vec3;
using park::RideId;

#include <deque>
#include <set>
#include <string>

namespace {

// The good player, but every press comes late by some steps and some do not come at all.
struct Sloppy {
    park::Attraction& ride;
    size_t late;
    float forgets;
    Rng rng{77};
    std::deque<park::Input> waiting;

    park::Input operator()(const park::Stage& stage, const PassView& view)
    {
        park::Input input = ride.autoplay(stage, view);
        if (rng.uniform() < forgets)
            input.pressed = input.action = input.left = input.right = input.up = input.down = false;
        waiting.push_back(input);
        if (waiting.size() <= late)
            return {};
        input = waiting.front();
        waiting.pop_front();
        return input;
    }
};

struct Run { float seconds = 0.0f, quality = 0.0f; int hurts = 0; size_t props = 0; };

// Like playRide(), with another length of a step. Stops after some time to look like a loss.
Run playAt(park::Attraction& ride, float dt, float until = 1e6f)
{
    World world;
    parktest::CountingFx fx;
    Rng rng(11);
    Run run;
    for (int round = 0; round < 3; ++round) {
        park::Stage first{world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, world.time};
        ride.begin(first, round);
        while (!ride.over() && run.seconds < 400.0f) {
            fx.slowFor -= dt;
            const float step = dt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
            world.time += step;
            world.props.clear();
            world.dynamicMeshes.clear();
            world.ink.clear();
            park::Stage now{world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, world.time};
            const park::Input input = ride.autoplay(now, park::viewOf(ride.shot(now), 16.0f / 9.0f));
            ride.update(now, input, step);
            ride.addBuilding(world, now, 0.0f);
            ride.addActors(world, now);
            run.props = std::max(run.props, world.props.size());
            run.seconds += dt;
            if (run.seconds > until) {
                ride.end(now);
                return run;
            }
        }
    }
    run.quality = ride.quality();
    run.hurts = fx.hurts;
    std::printf("steps of %.4f s: %.0f s, %d hurts, quality %.2f, %d props\n", static_cast<double>(dt), static_cast<double>(run.seconds), run.hurts, static_cast<double>(run.quality), static_cast<int>(run.props));
    return run;
}

// Plays a game and looks at what is in the world to be drawn.
using Play = std::function<park::Input(const park::Stage&, const PassView&, int round, float seconds)>;
using Look = std::function<void(const World&, size_t building, bool hurt, const std::string& where)>;

class HurtFx final : public park::Fx {
public:
    int hurts = 0;
    float slow = 1.0f, slowFor = 0.0f;
    std::set<std::string> words;
    int freeHits = 0;
    void slowMotion(float scale, float seconds) override { slow = scale; slowFor = seconds; }
    void hurt(const vec3& p) override { ++hurts; at.push_back(p); }
    void word(const char* text, const vec3&, ImU32, float) override
    {
        words.insert(text);
        freeHits += std::string(text) == "FREE HIT!";
    }
    std::vector<vec3> at;
};

HurtFx watch(park::Attraction& ride, std::uint32_t seed, const Play& play, const Look& look, int rounds = 3, float until = 1e6f, Difficulty difficulty = Difficulty::Normal)
{
    World world;
    HurtFx fx;
    Rng rng(seed);
    constexpr float kDt = 1.0f / 60.0f;
    for (int round = 0; round < rounds; ++round) {
        const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, world.time, difficulty}; };
        park::Stage first = stage();
        ride.begin(first, round);
        float seconds = 0.0f;
        while (!ride.over() && seconds < until) {
            fx.slowFor -= kDt;
            const float dt = kDt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
            world.time += dt;
            seconds += kDt;
            world.props.clear();
            world.dynamicMeshes.clear();
            world.ink.clear();
            park::Stage now = stage();
            const int before = fx.hurts;
            ride.update(now, play(now, park::viewOf(ride.shot(now), 16.0f / 9.0f), round, seconds), dt);
            if (ride.over()) // what comes now belongs to the next round
                break;
            ride.addBuilding(world, now, 0.0f);
            const size_t building = world.props.size();
            ride.addActors(world, now);
            if (look)
                look(world, building, fx.hurts > before, "round " + std::to_string(round + 1) + ", " + std::to_string(seconds) + " s");
        }
    }
    return fx;
}

// The boat is the only thing with this scale.
const Prop* boatOf(const World& world)
{
    for (const Prop& prop : world.props)
        if (prop.mesh && std::abs(glm::length(vec3(prop.transform[1])) - 1.12f) < 0.002f && prop.mesh->vertices.size() > 600)
            return &prop;
    return nullptr;
}

float fromPoint(const std::vector<vec3>& points, const vec3& p)
{
    float nearest = 1e6f;
    for (const vec3& q : points)
        nearest = std::min(nearest, glm::distance(p, q));
    return nearest;
}

std::vector<vec3> pointsOf(const MeshData& mesh, const glm::mat4& at)
{
    std::vector<vec3> points;
    for (const Vertex& v : mesh.vertices)
        points.push_back(vec3(at * glm::vec4(v.position, 1.0f)));
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) // large faces have few corners
        points.push_back((points[mesh.indices[i]] + points[mesh.indices[i + 1]] + points[mesh.indices[i + 2]]) / 3.0f);
    return points;
}

const MeshData& headMesh()
{
    static const MeshData mesh = models::bossSkull(0);
    return mesh;
}

const MeshData& jawMesh()
{
    static const MeshData mesh = models::bossJaw(0);
    return mesh;
}

// How far the nearest thing that can hurt is from the boat: arms, head, rockets, balls of ink.
float nearestDanger(const World& world, const Prop& boat, size_t building)
{
    const std::vector<vec3> hull = pointsOf(*boat.mesh, boat.transform);
    const vec3 middle(boat.transform[3]);
    float nearest = 1e6f;
    const auto measure = [&](const std::vector<vec3>& points) {
        for (const vec3& p : points)
            if (glm::distance(p, middle) < 25.0f)
                nearest = std::min(nearest, fromPoint(hull, p));
    };
    for (const MeshData& arm : world.dynamicMeshes)
        measure(pointsOf(arm, glm::mat4(1.0f)));
    for (size_t i = building; i < world.props.size(); ++i) {
        const Prop& prop = world.props[i];
        if (prop.model == ModelId::BossHead)
            measure(pointsOf(headMesh(), prop.transform));
        else if (prop.mesh && std::abs(glm::length(vec3(prop.transform[1])) - 1.3f) < 0.002f) // the shark rockets
            measure(pointsOf(*prop.mesh, prop.transform));
    }
    for (const Metaball& ball : world.ink)
        nearest = std::min(nearest, fromPoint(hull, ball.center) - ball.radius);
    return nearest;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto with = [](int rides) { return [rides](RideId id) { return static_cast<int>(id) < rides; }; };

    std::uint32_t seed = 1;
    for (const int rides : {6, 3, 4, 5, 6, 0, 6, 3}) {
        const auto ride = park::makeDragon(with(rides));
        const parktest::Result result = parktest::playRide(*ride, seed++);
        CHECK(result.finished);
        CHECK(result.quality > 0.7f);
        CHECK(result.hurts <= 2);
        for (const float seconds : result.seconds)
            CHECK(seconds > 25.0f && seconds < 80.0f);
    }

    // Who does not touch a key in the lesson gets the first arm at about 10.2 s, on the middle lane. Who stays is hit once, who is
    // beside it is not, on either side. The first hit costs a heart only on Hard, where the arm is a little sooner
    // and the next one is there at 11.4 s.
    const auto firstBlow = [&with](char key, float from, Difficulty difficulty = Difficulty::Normal) {
        const auto ride = park::makeDragon(with(6));
        return watch(*ride, 9, [&ride, key, from](const park::Stage& stage, const PassView& view, int, float seconds) {
            park::Input input = ride->autoplay(stage, view);
            input.left = key == 'A' && seconds > from && seconds < from + 0.1f;
            input.right = key == 'D' && seconds > from && seconds < from + 0.1f;
            return input;
        }, nullptr, 1, difficulty == Difficulty::Hard ? 10.9f : 11.4f, difficulty);
    };
    CHECK(firstBlow(0, 0.0f).freeHits == 1 && firstBlow(0, 0.0f).hurts == 0);
    CHECK(firstBlow(0, 0.0f, Difficulty::Hard).freeHits == 0 && firstBlow(0, 0.0f, Difficulty::Hard).hurts == 1);
    CHECK(firstBlow('A', 9.6f).freeHits == 0);
    CHECK(firstBlow('D', 9.6f).freeHits == 0);
    CHECK(firstBlow('A', 9.8f).freeHits == 0);  // late, but out of the way in time
    CHECK(firstBlow('A', 10.55f).freeHits == 1); // it has already hit

    // Whatever costs a heart is at the boat in that moment, however badly somebody plays.
    for (const int kind : {0, 1, 2}) {
        const auto ride = park::makeDragon(with(6));
        int seen = 0;
        World last; // a step before: a ball or a rocket is gone when it has hit
        const HurtFx fx = watch(*ride, 31u + static_cast<std::uint32_t>(kind), [&](const park::Stage& stage, const PassView& view, int, float seconds) {
            park::Input input = ride->autoplay(stage, view);
            if (kind == 0) // watches
                return park::Input();
            if (kind == 1) { // sails about without looking, and never jumps or bats
                input.left = std::fmod(seconds, 0.9f) < 0.1f;
                input.right = std::fmod(seconds + 0.4f, 1.1f) < 0.1f;
                input.action = false;
            } else if (std::fmod(seconds, 2.0f) < 1.0f) { // is often away
                return park::Input();
            }
            return input;
        }, [&](const World& world, size_t building, bool hurt, const std::string& where) {
            const Prop* boat = boatOf(world);
            if (hurt && boat) {
                ++seen;
                const Prop* before = boatOf(last);
                const float gap = std::min(nearestDanger(world, *boat, building), before ? nearestDanger(last, *before, building) : 1e6f);
                if (gap > 2.0f)
                    std::printf("%s: hurt by something %.1f away\n", where.c_str(), static_cast<double>(gap));
                CHECK(gap <= 2.0f); // between points of both surfaces
            }
            last.props = world.props;
            last.ink = world.ink;
        }, 3, 1e6f, Difficulty::Hard); // where nothing is free
        std::printf("careless player %d: %d hurts\n", kind, fx.hurts);
        CHECK(fx.hurts >= (kind == 2 ? 1 : 5));
        CHECK(seen == fx.hurts);
        CHECK(fx.words.count("NOT YET!") == 1 && fx.words.count("FINISHED!") == 0); // it gets away in any case
    }

    // Nothing goes through the castle, and the arms and the head not through the boat unless it costs a heart.
    {
        const auto ride = park::makeDragon(with(6));
        int step = 0;
        const HurtFx fx = watch(*ride, 1, [&ride](const park::Stage& stage, const PassView& view, int, float) { return ride->autoplay(stage, view); },
              [&step](const World& world, size_t building, bool, const std::string& where) {
                  if (++step % 36 != 0)
                      return;
                  const auto check = [&where](const parktest::Placed& a, const parktest::Placed& b, float most, const char* what) {
                      const parktest::Clip c = parktest::clip(a, b);
                      if (c.where.y < -2.0f || c.depth <= most) // deep in the ink nobody sees it
                          return;
                      std::printf("%s: %s, %.2f deep\n", where.c_str(), what, static_cast<double>(c.depth));
                      CHECK(c.depth <= most);
                  };
                  const Prop* boat = boatOf(world);
                  for (size_t i = building; i < world.props.size(); ++i) {
                      const Prop& part = world.props[i];
                      if (part.model != ModelId::BossHead && part.model != ModelId::BossJaw)
                          continue;
                      const parktest::Placed head{part.model == ModelId::BossHead ? &headMesh() : &jawMesh(), part.transform};
                      for (size_t k = 0; k < building; ++k) // a blow may throw it against its own gate
                          if (world.props[k].mesh && !world.props[k].emissive)
                              check(head, {world.props[k].mesh.get(), world.props[k].transform}, 1.6f, "head in the castle");
                      if (boat)
                          check(head, {boat->mesh.get(), boat->transform}, 0.5f, "head in the boat");
                  }
                  for (const MeshData& arm : world.dynamicMeshes) {
                      if (arm.vertices.size() < 500) // the rope, which is tied to both
                          continue;
                      for (size_t k = 0; k < building; ++k)
                          if (world.props[k].mesh && !world.props[k].emissive)
                              check({&arm, glm::mat4(1.0f)}, {world.props[k].mesh.get(), world.props[k].transform}, 0.8f, "arm in the castle");
                      if (boat)
                          check({&arm, glm::mat4(1.0f)}, {boat->mesh.get(), boat->transform}, 0.5f, "arm in the boat");
                  }
              });
        CHECK(fx.hurts <= 2);
    }

    // Somebody who only watches loses all five hearts in the first round, and even then every round comes to an end.
    const auto idle = park::makeDragon(with(6));
    const parktest::Result watched = parktest::playRide(*idle, 5, 150.0f, [](const park::Stage&, const PassView&) { return park::Input(); });
    CHECK(watched.finished);
    CHECK(watched.hurts >= 5);
    CHECK(watched.quality < 0.35f);

    // Hammering on everything is not a way to win.
    int step = 0;
    const auto wild = park::makeDragon(with(6));
    const parktest::Result hammered = parktest::playRide(*wild, 6, 150.0f, [&step](const park::Stage&, const PassView& view) {
        park::Input input = park::aimAt(view, view.eye - glm::vec3(glm::inverse(view.view)[2]) * 50.0f);
        ++step;
        input.pressed = input.action = step % 6 == 0;
        input.left = step % 24 < 12;
        input.right = !input.left;
        return input;
    });
    CHECK(hammered.finished);
    CHECK(hammered.quality < 0.6f);

    // A person who is slow and makes mistakes gets through with some hearts left.
    for (const std::uint32_t s : {21u, 22u, 23u}) {
        const auto ride = park::makeDragon(with(6));
        const parktest::Result result = parktest::playRide(*ride, s, 150.0f, Sloppy{*ride, 6, 0.08f});
        CHECK(result.finished);
        CHECK(result.hurts <= 2);
        CHECK(result.quality > 0.6f);
    }

    // How hard it is, with five hearts: Normal is for everybody, Hard costs an average player about three, and who is good at it
    // still gets through with nearly all.
    const auto all = [&with] { return park::makeDragon(with(6)); };
    CHECK(parktest::standing(all, parktest::kAverage, Difficulty::Normal, 5, 8).hurts <= 1.0f);
    CHECK(parktest::standing(all, parktest::kBeginner, Difficulty::Normal, 5, 8).hurts <= 4.25f);
    CHECK(parktest::standing(all, parktest::kSkilled, Difficulty::Hard, 5, 8).hurts <= 1.0f);
    const float hard = parktest::standing(all, parktest::kAverage, Difficulty::Hard, 5, 8).hurts;
    CHECK(hard >= 1.75f && hard <= 4.25f);
    CHECK(parktest::standing(all, parktest::kBeginner, Difficulty::Hard, 5, 8).hurts <= 9.5f);

    // The same fight at every frame rate, also when it begins again after a loss in the middle of the night.
    for (const float dt : {1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 144.0f}) {
        const auto ride = park::makeDragon(with(6));
        playAt(*ride, dt, 50.0f);
        const Run run = playAt(*ride, dt);
        CHECK(run.seconds > 100.0f && run.seconds < 175.0f);
        CHECK(run.quality > 0.7f);
        CHECK(run.hurts <= 2);
        CHECK(run.props < 300);
    }

    // The colour of the dragon does not stay in the world.
    {
        World world;
        parktest::CountingFx fx;
        Rng rng(3);
        park::Stage stage{world, fx, rng, park::padOf(RideId::Dragon), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        const auto ride = park::makeDragon(with(6));
        ride->begin(stage, 2);
        for (int i = 0; i < 60; ++i)
            ride->update(stage, {}, 1.0f / 60.0f);
        CHECK(world.bossRage > 0.0f);
        ride->addActors(world, stage);
        ride->end(stage);
        CHECK(world.bossRage == 0.0f);
        CHECK(world.dynamicMeshes.empty());
        world.props.clear();
        ride->addBuilding(world, stage, 1.0f);
        CHECK(world.props.size() < 30);
    }
}
