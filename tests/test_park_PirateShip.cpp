// The pirate ship: a good player gets through all three rounds with several hearts to spare, nobody does not.
#include "core/Assets.h"
#include "park_clip.h"
#include "park_player.h"

#include <deque>
#include <string>
#include <utility>

namespace {

// Somebody who is slower than the good player by a changing number of steps, and now and then forgets to press.
class SlowHands {
public:
    SlowHands(park::Attraction& ride, std::uint32_t seed, int least, int most, float forgets) : m_ride(ride), m_rng(seed), m_least(least), m_most(most), m_forgets(forgets) {}

    park::Input operator()(const park::Stage& stage, const PassView& view)
    {
        park::Input now = m_ride.autoplay(stage, view);
        // The good player presses only once and then waits for what comes of it: press again only after a while.
        ++m_step;
        if (now.action || now.pressed) {
            if (m_step < m_quietUntil) {
                now.action = now.pressed = false;
            } else {
                m_quietUntil = m_step + 16;
                m_delay = m_least + static_cast<int>(m_rng.uniform() * static_cast<float>(m_most - m_least + 1));
                if (m_rng.uniform() < m_forgets)
                    now.action = now.pressed = false;
            }
        }
        if (m_shown)
            m_kept.pop_front();
        m_shown = true;
        m_kept.push_back(now);
        while (static_cast<int>(m_kept.size()) > m_delay + 1) { // no edge gets lost when the delay shrinks
            const park::Input gone = m_kept.front();
            m_kept.pop_front();
            m_kept.front().action |= gone.action;
            m_kept.front().pressed |= gone.pressed;
        }
        return m_kept.front();
    }

private:
    park::Attraction& m_ride;
    Rng m_rng;
    int m_least, m_most;
    float m_forgets;
    bool m_shown = false; // the first one has been played
    int m_step = 0, m_quietUntil = 0, m_delay = 0;
    std::deque<park::Input> m_kept;
};

// The rules must not care how many pictures there are in a second.
float qualityAt(park::Attraction& ride, float rate)
{
    World world;
    parktest::CountingFx fx;
    Rng rng(3);
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(ride.id()), [](const glm::vec2&) { return 0.0f; }, world.time}; };
    for (int round = 0; round < 3; ++round) {
        park::Stage first = stage();
        ride.begin(first, round);
        for (float seconds = 0.0f; !ride.over(); seconds += 1.0f / rate) {
            CHECK(seconds < 75.0f);
            if (seconds >= 75.0f)
                return 0.0f;
            fx.slowFor -= 1.0f / rate;
            const float dt = (fx.slowFor > 0.0f ? fx.slow : 1.0f) / rate;
            world.time += dt;
            park::Stage now = stage();
            const park::Input input = ride.autoplay(now, park::viewOf(ride.shot(now), 16.0f / 9.0f));
            ride.update(now, input, dt);
        }
    }
    park::Stage last = stage();
    ride.end(last);
    CHECK(fx.hurts <= 2);
    std::printf("%.0f steps in a second: quality %.2f, %d hurts\n", static_cast<double>(rate), static_cast<double>(ride.quality()), fx.hurts);
    return ride.quality();
}

// ---- what is seen has to agree with what is counted

using parktest::Placed;

class WordFx final : public park::Fx {
public:
    std::vector<std::string> words; // of this step
    int hurts = 0;
    float slow = 1.0f, slowFor = 0.0f;

    void slowMotion(float scale, float seconds) override
    {
        slow = scale;
        slowFor = seconds;
    }
    void word(const char* text, const glm::vec3&, ImU32, float) override { words.emplace_back(text); }
    void hurt(const glm::vec3&) override { ++hurts; }
    bool said(const char* text) const { return std::find(words.begin(), words.end(), text) != words.end(); }
};

struct Scene {
    std::vector<Prop> building, actors, arms;
};
// The order in which the building is added: two frames with a sign and two chains of lamps each, pier, arms, hull...
constexpr size_t kFrame = 0, kOtherFrame = 4, kHull = 10;
// ...and on deck the boom and the two in the bow come last. The captain, his sabre and his hat are the first actors.
const Prop& boomOf(const Scene& scene) { return scene.building[scene.building.size() - 2]; }

Placed placed(const Prop& prop) { return {prop.mesh.get(), prop.transform}; }

float gap(const Prop& a, const Prop& b) // between their corners, so a little too much
{
    std::vector<glm::vec3> corners;
    for (const Vertex& v : a.mesh->vertices)
        corners.push_back(glm::vec3(a.transform * glm::vec4(v.position, 1.0f)));
    float least = 1e9f;
    for (const Vertex& v : b.mesh->vertices) {
        const glm::vec3 p(b.transform * glm::vec4(v.position, 1.0f));
        for (const glm::vec3& c : corners) {
            const glm::vec3 d = p - c;
            least = std::min(least, glm::dot(d, d));
        }
    }
    return std::sqrt(least);
}

float depth(const Prop& a, const Prop& b)
{
    const float deep = parktest::clip(placed(a), placed(b)).depth;
    if (deep < 0.3f)
        return deep;
    Placed moved = placed(b); // a ray along an edge can be wrong once, not twice
    moved.at[3] += glm::vec4(0.013f, 0.0f, 0.007f, 0.0f);
    return std::min(deep, parktest::clip(placed(a), moved).depth);
}

using Play = std::function<park::Input(const park::Stage&, const PassView&)>;
using See = std::function<void(const Scene& before, const Scene& now, const WordFx& fx, float seconds)>;

// Plays one round and shows every step.
void watch(park::Attraction& ride, int round, std::uint32_t seed, const Play& play, const See& see)
{
    World world;
    world.train.setCarCount(2);
    WordFx fx;
    Rng rng(seed);
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(ride.id()), [](const glm::vec2&) { return 0.0f; }, world.time}; };
    Scene before;
    park::Stage first = stage();
    ride.begin(first, 0); // resets the quality
    ride.begin(first, round);
    for (float seconds = 0.0f; !ride.over() && seconds < 75.0f; seconds += 1.0f / 60.0f) {
        fx.slowFor -= 1.0f / 60.0f;
        const float dt = (fx.slowFor > 0.0f ? fx.slow : 1.0f) / 60.0f;
        world.time += dt;
        fx.words.clear();
        park::Stage now = stage();
        ride.update(now, play(now, park::viewOf(ride.shot(now), 16.0f / 9.0f)), dt);
        Scene scene;
        world.props.clear();
        ride.addBuilding(world, now, 0.0f);
        scene.building = std::exchange(world.props, {});
        world.dynamicMeshes.clear();
        ride.addActors(world, now);
        scene.actors = std::exchange(world.props, {});
        for (const MeshData& mesh : world.dynamicMeshes)
            scene.arms.push_back(park::meshProp(std::make_shared<const MeshData>(mesh), glm::mat4(1.0f)));
        see(before, scene, fx, seconds);
        before = std::move(scene);
    }
    park::Stage last = stage();
    ride.end(last);
}

// On deck: every blow has something at the captain in the picture, and nothing goes through him without a blow.
void testBlows(park::Attraction& ride)
{
    const auto hold = [](bool left, bool right, bool down) {
        return [=](const park::Stage&, const PassView&) {
            park::Input input;
            input.left = left;
            input.right = right;
            input.down = down;
            return input;
        };
    };
    int blows = 0, clearMisses = 0, bombs = 0, idle = -1;
    for (const Play& play : {Play(hold(false, false, false)), Play(hold(true, false, false)), Play(hold(false, true, false)), Play(hold(false, false, true))}) {
        float lastBlow = -9.0f;
        watch(ride, 1, 4, play, [&](const Scene& before, const Scene& now, const WordFx& fx, float seconds) {
            if (before.actors.size() < 3)
                return;
            const Prop &captain = now.actors[0], &was = before.actors[0];
            const bool bonk = fx.said("BONK!"), clonk = fx.said("CLONK!"), kaboom = fx.said("KABOOM!");
            if (bonk || clonk || kaboom) {
                ++blows;
                lastBlow = seconds;
                bombs += kaboom ? 1 : 0;
                float near = clonk ? gap(boomOf(before), was) : 1e9f;
                if (!clonk) {
                    for (size_t i = 3; i < before.actors.size(); ++i) {
                        if (glm::distance(glm::vec3(before.actors[i].transform[3]), glm::vec3(was.transform[3])) < 7.0f)
                            near = std::min(near, gap(before.actors[i], was));
                    }
                }
                CHECK(near < (kaboom ? 2.4f : 1.3f)); // the last step before; a bomb also has its blast
            }
            if (fx.said("WHOOSH")) // the boom misses only somebody who has ducked
                CHECK(glm::length(glm::vec3(captain.transform[1])) < 0.7f);
            for (size_t i = 3; i < now.actors.size(); ++i) {
                const float away = glm::distance(glm::vec3(now.actors[i].transform[3]), glm::vec3(captain.transform[3]));
                if (away > 6.0f)
                    continue;
                if (away < 3.0f && depth(now.actors[i], captain) > 0.6f)
                    CHECK(seconds - lastBlow < 0.5f);
                else if (seconds - lastBlow > 0.5f)
                    ++clearMisses;
            }
            if (static_cast<int>(60.0f * seconds) % 2 == 0 && depth(boomOf(now), captain) > 0.2f)
                CHECK(seconds - lastBlow < 0.5f);
        });
        if (idle < 0)
            idle = bombs;
    }
    std::printf("%d blows, %d steps with something close by that did not touch\n", blows, clearMisses);
    CHECK(blows > 20);
    CHECK(idle >= 6); // whoever stands in the way of the balls gets every one of them: three to learn and three big ones at least
    CHECK(clearMisses > 50);
}

// The shark hurts only with its mouth at the hull, and pins fall only when something is at them.
void testBites(park::Attraction& ride)
{
    const Play nothing = [](const park::Stage&, const PassView&) { return park::Input{}; };
    int hurts = 0;
    watch(ride, 0, 2, nothing, [&](const Scene& before, const Scene&, const WordFx& fx, float) {
        if (fx.hurts == hurts)
            return;
        hurts = fx.hurts;
        CHECK(!before.actors.empty() && gap(before.actors.back(), before.building[kHull]) < 1.6f);
    });
    CHECK(hurts >= 2); // the first bite only costs the oars

    const Play good = [&](const park::Stage& stage, const PassView& view) { return ride.autoplay(stage, view); };
    bool stood = false, fell = false;
    watch(ride, 2, 2, good, [&](const Scene& before, const Scene&, const WordFx& fx, float) {
        stood = stood || before.actors.size() > 10;
        if (fx.said("KRASH!")) {
            fell = true;
            float near = 1e9f;
            for (size_t i = 1; i <= 10; ++i) // after the raft
                near = std::min(near, gap(before.actors[i], before.building[kHull]));
            CHECK(near < 1.6f);
        }
    });
    CHECK(stood && fell);

    // The arms of the kraken get a ship that flies straight on, and not one that steers clear.
    for (const bool steers : {false, true}) {
        int slaps = 0, misses = 0;
        const Play play = [&](const park::Stage& stage, const PassView& view) {
            park::Input input = ride.autoplay(stage, view);
            input.left = input.left && steers;
            input.right = input.right && steers;
            return input;
        };
        watch(ride, 2, 3, play, [&](const Scene& before, const Scene&, const WordFx& fx, float) {
            misses += fx.said("MISSED ME!") ? 1 : 0;
            if (!fx.said("SLAP!"))
                return;
            ++slaps;
            CHECK(before.arms.size() > 2);
            CHECK(std::min(gap(before.arms[0], before.building[kHull]), gap(before.arms[1], before.building[kHull])) < 2.0f);
        });
        CHECK(steers ? slaps == 0 && misses == 2 : slaps >= 1);
    }
}

// Whole rounds of the good player: nothing sticks in the ship, the boom or the frames. What touches on purpose: the
// feet of the captain on the planks, the raft under the keel, treasure on the nose, balls that burst, flying wreckage.
void testClipping(park::Attraction& ride)
{
    const Play good = [&](const park::Stage& stage, const PassView& view) { return ride.autoplay(stage, view); };
    for (int round = 0; round < 3; ++round) {
        int step = 0;
        float worst = 0.0f, when = 0.0f;
        watch(ride, round, 6, good, [&](const Scene&, const Scene& now, const WordFx&, float seconds) {
            if (step++ % 9 != 0)
                return;
            std::vector<const Prop*> solid{&now.building[kHull], &now.building[kFrame], &now.building[kOtherFrame]};
            if (round == 1)
                solid.push_back(&boomOf(now));
            for (const Prop& actor : now.actors) {
                for (const Prop* other : solid) {
                    const float deep = depth(actor, *other);
                    if (deep > worst) {
                        worst = deep;
                        when = seconds;
                    }
                }
            }
            if (round < 2)
                CHECK(depth(now.building[kHull], now.building[kFrame]) < 0.1f);
        });
        std::printf("round %d: at most %.2f deep, at %.1f s\n", round + 1, static_cast<double>(worst), static_cast<double>(when));
        CHECK(worst < (round == 2 ? 0.75f : 0.55f));
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makePirateShip();
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        const parktest::Result good = parktest::playRide(*ride, seed);
        CHECK(good.finished);
        CHECK(good.quality > 0.6f);
        CHECK(good.hurts <= 2);
        for (const float seconds : good.seconds)
            CHECK(seconds > 20.0f && seconds < 60.0f);
    }

    const auto idle = [](const park::Stage&, const PassView&) { return park::Input{}; };
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        const parktest::Result nobody = parktest::playRide(*ride, seed, 150.0f, idle);
        CHECK(nobody.finished);
        CHECK(nobody.hurts >= 3);
        CHECK(nobody.quality < 0.35f);
        for (const float seconds : nobody.seconds)
            CHECK(seconds < 75.0f);
    }

    for (const float rate : {30.0f, 60.0f, 144.0f, 240.0f})
        CHECK(qualityAt(*ride, rate) > 0.6f);

    // A person: up to a tenth of a second behind, unsteadily, and one press in ten does not come.
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        SlowHands hands(*ride, seed, 0, 6, 0.1f);
        const parktest::Result person = parktest::playRide(*ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) { return hands(stage, view); });
        CHECK(person.finished);
        CHECK(person.quality > 0.5f);
    }

    testBlows(*ride);
    testBites(*ride);
    testClipping(*ride);

    // Hammering on the key is not a way through the first round.
    int step = 0;
    const auto hammer = [&](const park::Stage&, const PassView&) {
        park::Input input;
        input.action = input.actionHeld = ++step % 7 == 0;
        return input;
    };
    CHECK(parktest::playRide(*ride, 5, 150.0f, hammer).quality < 0.5f);

    // Afterwards the building is a ruin again that moves with nothing but the time.
    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    const park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    ride->addBuilding(world, stage, 0.0f);
    const std::vector<Prop> ruin = std::exchange(world.props, {});
    CHECK(!ruin.empty() && ruin.size() <= 30);
    park::makePirateShip()->addBuilding(world, stage, 0.0f);
    CHECK(world.props.size() == ruin.size());
    for (size_t i = 0; i < ruin.size(); ++i)
        CHECK(world.props[i].transform == ruin[i].transform);
}
