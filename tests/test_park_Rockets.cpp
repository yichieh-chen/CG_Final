// The rocket range: a good player wins it well, nobody at all loses hearts, what hurts is seen to hit, nothing sticks
// in anything else, and nothing is left behind.
#include "core/Assets.h"
#include "park_clip.h"
#include "park_player.h"

#include <cstdlib>
#include <cstring>
#include <map>

namespace {

using glm::vec3;
using Play = std::function<park::Input(const park::Stage&, const PassView&)>;

enum class Kind { Rocket, Mini, Penguin, Canopy, Other };

// The meshes have no names, but their sizes tell them apart.
Kind kindOf(const std::shared_ptr<const MeshData>& mesh)
{
    static std::map<std::shared_ptr<const MeshData>, Kind> known;
    const auto found = known.find(mesh);
    if (found != known.end())
        return found->second;
    vec3 low(1e9f), high(-1e9f);
    for (const Vertex& v : mesh->vertices) {
        low = glm::min(low, v.position);
        high = glm::max(high, v.position);
    }
    const vec3 size = high - low;
    const Kind kind = size.z > 9.5f && size.z < 12.0f && low.z < -5.0f    ? Kind::Rocket
                      : high.y > 2.8f && high.y < 3.0f && low.y < -1.4f && low.y > -1.8f ? Kind::Penguin
                      : size.z > 2.8f && size.z < 3.6f && high.z < 1.7f && high.z > 1.3f ? Kind::Mini
                      : low.y < -4.0f && high.y > 2.6f && high.y < 2.9f                  ? Kind::Canopy
                                                                                          : Kind::Other;
    known[mesh] = kind;
    return kind;
}

struct HurtFx final : park::Fx {
    float slow = 1.0f, slowFor = 0.0f;
    int hurts = 0;
    std::vector<vec3> where;
    void slowMotion(float scale, float seconds) override { slow = scale, slowFor = seconds; }
    void hurt(const vec3& p) override { ++hurts, where.push_back(p); }
};

struct Seen {
    int hurts = 0;
    int friends = 0;         // of them for a friend that was hit
    int passed = 0;          // rockets that went past the player without a hurt
    float hurtGap = 0.0f;    // the worst distance from the eye, or a friend, to the thing that hurt
    float eyeGap = 1e9f;     // the nearest that a mesh came to the eye without being a hit
    float depth = 0.0f;      // the worst of all pairs that stick in each other
};

float vertexGap(const Prop& prop, const vec3& p)
{
    if (glm::distance(vec3(prop.transform[3]), p) > 17.0f) // the big one reaches 13
        return 1e9f;
    float gap = 1e9f;
    for (size_t i = 0; i < prop.mesh->vertices.size(); i += 3)
        gap = std::min(gap, glm::distance(vec3(prop.transform * glm::vec4(prop.mesh->vertices[i].position, 1.0f)), p));
    return gap;
}

// Plays some rounds and looks at what is in the picture. every: steps between two looks for clipping, 0 = none.
Seen watch(std::uint32_t seed, const Play& play, int every, int firstRound = 0, int lastRound = 2)
{
    const auto ride = park::makeRockets();
    World world;
    world.train.setCarCount(2);
    HurtFx fx;
    Rng rng(seed);
    Seen seen;
    const glm::mat4 toLocal = glm::inverse(park::padOf(park::RideId::Rockets));
    int step = 0;
    for (int round = firstRound; round <= lastRound; ++round) {
        park::Stage stage{world, fx, rng, park::padOf(park::RideId::Rockets), [](const glm::vec2&) { return 0.0f; }, world.time};
        ride->begin(stage, round);
        std::vector<Prop> before;
        for (int i = 0; !ride->over() && i < 9000; ++i, ++step) {
            fx.slowFor -= 1.0f / 60.0f;
            const float dt = (fx.slowFor > 0.0f ? fx.slow : 1.0f) / 60.0f;
            world.time += dt;
            stage.time = world.time;
            const PassView view = park::viewOf(ride->shot(stage), 16.0f / 9.0f);
            const int hurts = fx.hurts;
            ride->update(stage, play ? play(stage, view) : ride->autoplay(stage, view), dt); // play() still sees the last picture
            world.props.clear();
            world.dynamicMeshes.clear();
            ride->addBuilding(world, stage, 0.0f);
            const size_t building = world.props.size();
            ride->addActors(world, stage);

            const vec3 eye = view.eye;
            if (fx.hurts > hurts) { // it was seen there one step ago
                float gap = 1e9f;
                for (const Prop& prop : before) {
                    if (kindOf(prop.mesh) != Kind::Other)
                        gap = std::min(gap, vertexGap(prop, fx.where.back()));
                }
                const bool atEye = glm::distance(fx.where.back(), eye) < 5.5f;
                const bool atFriend = std::any_of(before.begin(), before.end(), [&](const Prop& p) { return kindOf(p.mesh) == Kind::Penguin && glm::distance(vec3(p.transform[3]), fx.where.back()) < 6.0f; });
                CHECK(atEye || atFriend);
                seen.friends += atFriend && !atEye;
                seen.hurtGap = std::max(seen.hurtGap, gap);
            }
            for (size_t k = building; k < world.props.size(); ++k) {
                const Prop& prop = world.props[k];
                if (prop.emissive)
                    continue;
                if (i % 3 == 0)
                    seen.eyeGap = std::min(seen.eyeGap, vertexGap(prop, eye));
                if (kindOf(prop.mesh) == Kind::Rocket && (toLocal * prop.transform[3]).z > 24.0f)
                    ++seen.passed;
            }
            if (every && step % every == 0) {
                for (size_t a = building; a < world.props.size(); ++a) {
                    const Prop& one = world.props[a];
                    const Kind kind = kindOf(one.mesh);
                    if (one.emissive || kind == Kind::Other) // light, and pieces of something that burst, may touch
                        continue;
                    const vec3 at(toLocal * one.transform[3]);
                    for (size_t b = 0; b < a; ++b) {
                        const Prop& two = world.props[b];
                        if (two.emissive && b >= building)
                            continue;
                        const Kind other = kindOf(two.mesh);
                        const float apart = glm::distance(vec3(one.transform[3]), vec3(two.transform[3]));
                        if (b >= building && (other == Kind::Other || (kind != other && (kind == Kind::Penguin || other == Kind::Penguin || kind == Kind::Canopy || other == Kind::Canopy) && apart < 9.0f)))
                            continue; // the penguin sits on its rocket and hangs on its parachute
                        if (b < building && (kind == Kind::Rocket || kind == Kind::Penguin) && at.z < -5.5f && glm::length(glm::vec2(at.x, at.y - 11.5f)) < 7.5f)
                            continue; // comes out of the drum
                        if (kind == Kind::Rocket && std::min(at.z, (toLocal * two.transform[3]).z) < -9.0f && b >= building)
                            continue; // one leaves its tube beside the other
                        if (b < building && round == 1 && glm::distance(at, vec3(-15.4f, 15.3f, -9.0f)) < 5.0f)
                            continue; // thrown at the target
                        if (b < building && round == 2 && glm::length(at - vec3(0.0f, 27.0f, -15.5f)) < 8.0f)
                            continue; // leaves the stays on which it stood
                        const parktest::Clip c = parktest::clip({one.mesh.get(), one.transform}, {two.mesh.get(), two.transform});
                        if (c.depth > 0.25f && std::getenv("ROCKETS_CLIPS"))
                            std::printf("clip %.2f round %d t %.2f: %zu (%zu verts, %.1f %.1f %.1f) in %zu of %zu (%zu verts)\n", static_cast<double>(c.depth), round, i / 60.0, a, one.mesh->vertices.size(),
                                        static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z), b, building, two.mesh->vertices.size());
                        seen.depth = std::max(seen.depth, c.depth);
                    }
                }
            }
            before.assign(world.props.begin() + static_cast<std::ptrdiff_t>(building), world.props.end());
        }
        CHECK(ride->over());
    }
    seen.hurts = fx.hurts;
    std::printf("seed %u: %d hurts, thing %.1f from the place, %d steps of rockets passing, eye %.1f, clip %.2f\n", seed, seen.hurts, static_cast<double>(seen.hurtGap), seen.passed,
                static_cast<double>(seen.eyeGap), static_cast<double>(seen.depth));
    return seen;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    if (const char* seeds = std::getenv("ROCKETS_SEEDS")) { // for a closer look
        for (int i = 0; i < std::atoi(seeds); ++i)
            watch(static_cast<std::uint32_t>(20 + i), nullptr, 6);
        return 0;
    }
    const auto ride = park::makeRockets();
    {
        const parktest::Result result = parktest::playRide(*ride, 42);
        CHECK(result.finished);
        CHECK(result.quality > 0.8f);
        CHECK(result.hurts <= 1);
        for (const float seconds : result.seconds)
            CHECK(seconds > 18.0f && seconds < 60.0f);
    }
    {
        const parktest::Result slow = parktest::playRide(*ride, 11, 150.0f, parktest::personPlaying(*ride, parktest::kAverage, 11));
        CHECK(slow.finished && slow.quality > 0.4f);
    }

    const Play idle = [](const park::Stage&, const PassView&) { return park::Input{}; };
    { // Somebody who only watches.
        const parktest::Result result = parktest::playRide(*ride, 5, 150.0f, idle);
        CHECK(result.finished);
        CHECK(result.hurts >= 3 && result.quality < 0.35f);
        for (const float seconds : result.seconds)
            CHECK(seconds < 95.0f); // every new rule waits until it can be read
    }
    // Somebody who only hammers the button with a resting hand: every round still ends.
    int step = 0;
    const parktest::Result hammer = parktest::playRide(*ride, 6, 150.0f, [&](const park::Stage&, const PassView& view) {
        park::Input input;
        input.pointer = {640.0f, 330.0f};
        input.aim = screenRay(input.pointer, {1280.0f, 720.0f}, view.view, view.projection);
        input.held = ++step % 12 < 6;
        input.pressed = step % 12 == 0;
        return input;
    });
    CHECK(hammer.finished);
    CHECK(hammer.quality < 0.6f);
    for (const float seconds : hammer.seconds)
        CHECK(seconds < 95.0f);

    // Whatever hurts is there: the nose at the eye, or the friend that was hit. The others go past and cost nothing.
    {
        const Seen lost = watch(5, idle, 0, 0, 0);
        CHECK(lost.hurts == 2); // at most one for each salvo, though several rockets come; the first with each of three rules is free
        CHECK(lost.passed > 10);
        CHECK(lost.hurtGap < 3.0f);
        CHECK(lost.eyeGap > 1.5f);
        const Seen later = watch(8, idle, 0, 1, 2);
        CHECK(later.hurts >= 6);
        CHECK(later.hurtGap < 4.0f);
        CHECK(later.eyeGap > 1.5f);
    }
    // The penguin: a shot over its head costs nothing, one at its belly does, after a warning.
    const auto shootAt = [](float above) {
        return [above, step = 0](const park::Stage& stage, const PassView& view) mutable {
            park::Input input;
            for (const Prop& prop : stage.world.props) {
                if (kindOf(prop.mesh) == Kind::Penguin) {
                    input = park::aimAt(view, vec3(prop.transform[3]) + vec3(0.0f, above, 0.0f));
                    input.held = true;
                    input.pressed = ++step % 20 == 0;
                }
            }
            return input;
        };
    };
    CHECK(watch(9, shootAt(5.5f), 0, 1, 1).friends == 0);
    CHECK(watch(9, shootAt(0.5f), 0, 1, 1).friends == 2);

    // Nothing sticks in anything else while it is played well.
    {
        const Seen good = watch(3, nullptr, 8);
        CHECK(good.depth < 0.5f);
        CHECK(good.eyeGap > 2.0f);
    }

    // After a loss in the middle of a round the next attempt starts afresh.
    {
        World world;
        parktest::CountingFx fx;
        Rng rng(4);
        park::Stage stage{world, fx, rng, park::padOf(park::RideId::Rockets), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        ride->begin(stage, 2);
        for (int i = 0; i < 600; ++i)
            ride->update(stage, {}, 1.0f / 60.0f);
        ride->end(stage);
        CHECK(!ride->over());
    }
    const parktest::Result anew = parktest::playRide(*ride, 1);
    CHECK(anew.finished && anew.hurts == 0 && anew.quality > 0.8f);

    // Afterwards the building stands as before, and the actors are gone.
    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    park::Stage stage{world, fx, rng, park::padOf(park::RideId::Rockets), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    ride->addBuilding(world, stage, 1.0f);
    CHECK(world.props.size() < 30);
    world.props.clear();
    ride->addActors(world, stage);
    CHECK(world.props.empty());
    CHECK(world.dynamicMeshes.empty());
}
