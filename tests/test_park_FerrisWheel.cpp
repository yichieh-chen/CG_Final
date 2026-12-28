// The ferris wheel can be won, loses hearts when nobody plays, and leaves the world as it was.
#include "core/Assets.h"
#include "park_clip.h"
#include "park_player.h"

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace {

// ---- Clipping ----------------------------------------------------------------------------------------------------------

struct Item { parktest::Placed placed; std::string name; glm::vec3 low, high; };

// What stands in the picture now. The parts of the building have names, everybody else is an "actor".
std::vector<Item> itemsOf(const park::Attraction& ride, const park::Stage& stage)
{
    static std::map<const MeshData*, std::string> names;
    if (names.empty()) {
        const auto other = park::makeFerrisWheel();
        World world;
        park::Fx silent;
        Rng rng(1);
        park::Stage first{world, silent, rng, park::padOf(other->id()), [](const glm::vec2&) { return 0.0f; }};
        other->begin(first, 0);
        other->addBuilding(world, first, 0.0f);
        const char* parts[]{"pier", "wheel", "bulbs", "bulbs", "bulbs", "face"};
        for (size_t i = 0; i < world.props.size(); ++i)
            names[world.props[i].mesh.get()] = i < 6 ? parts[i] : "gondola";
        world.props.clear(); // the glad face
        other->begin(first, 1);
        other->addBuilding(world, first, 0.0f);
        names[world.props[5].mesh.get()] = "face";
        other->end(first);
    }
    World world;
    ride.addBuilding(world, stage, 0.0f);
    ride.addActors(world, stage);
    std::vector<Item> items;
    for (const Prop& prop : world.props) {
        if (!prop.mesh || (prop.emissive && !names.count(prop.mesh.get())) || prop.mesh->vertices.empty()) // drawn foam and fireworks
            continue;
        const auto known = names.find(prop.mesh.get());
        Item item{{prop.mesh.get(), prop.transform}, known != names.end() ? known->second : "actor", glm::vec3(1e9f), glm::vec3(-1e9f)};
        for (const Vertex& v : prop.mesh->vertices) {
            const glm::vec3 p(prop.transform * glm::vec4(v.position, 1.0f));
            item.low = glm::min(item.low, p);
            item.high = glm::max(item.high, p);
        }
        items.push_back(std::move(item));
    }
    return items;
}

float depthOf(const Item& a, const Item& b)
{
    const glm::vec3 deep = glm::min(a.high, b.high) - glm::max(a.low, b.low);
    if (std::min({deep.x, deep.y, deep.z}) <= 0.0f)
        return 0.0f;
    const float depth = parktest::clip(a.placed, b.placed).depth;
    if (depth < 0.3f) // a ray along an edge may miscount: once more, a hair beside
        return depth;
    return std::min(depth, parktest::clip(a.placed, {b.placed.mesh, glm::translate(glm::mat4(1.0f), {0.004f, 0.002f, 0.003f}) * b.placed.at}).depth);
}

// How deep each pair of kinds sticks in each other in a whole ride. share: looks at one of so many pairs, at others in the next step.
std::map<std::string, float> clipsOf(park::Attraction& ride, std::uint32_t seed, int every, size_t share)
{
    std::map<std::string, float> all;
    int step = 0;
    size_t turn = 0;
    parktest::playRide(ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) {
        const park::Input input = ride.autoplay(stage, view);
        if (++step % every)
            return input;
        const std::vector<Item> items = itemsOf(ride, stage);
        for (size_t i = 0; i < items.size(); ++i) {
            for (size_t k = i + 1; k < items.size(); ++k) {
                const std::string &a = items[i].name, &b = items[k].name;
                const bool oneBody = (a == "wheel" || a == "bulbs" || a == "face") && (b == "wheel" || b == "bulbs" || b == "face"); // turn together
                if (oneBody || ++turn % share != 0)
                    continue;
                float& worst = all[a < b ? a + "+" + b : b + "+" + a];
                worst = std::max(worst, depthOf(items[i], items[k]));
            }
        }
        return input;
    });
    return all;
}

// ---- Honest hits ---------------------------------------------------------------------------------------------------------

struct Hurt { std::string word; glm::vec3 where; int round; float contact; float toGondola; };

class HurtFx final : public park::Fx {
public:
    float slow = 1.0f, slowFor = 0.0f;
    std::string last;
    std::vector<Hurt> now;
    void slowMotion(float scale, float seconds) override { slow = scale, slowFor = seconds; }
    void word(const char* text, const glm::vec3&, ImU32, float) override { last = text; }
    void hurt(const glm::vec3& where) override { now.push_back({last, where, 0, 0.0f, 0.0f}); }
};

// Plays one round and measures at each lost heart whether something really sticks in the wheel or in a gondola.
std::vector<Hurt> hurtsOf(int round, std::uint32_t seed, Difficulty difficulty, const std::function<park::Input(park::Attraction&, const park::Stage&, const PassView&)>& play)
{
    const auto ride = park::makeFerrisWheel();
    World world;
    HurtFx fx;
    Rng rng(seed);
    std::vector<Hurt> all;
    const auto stage = [&]() -> park::Stage { return {world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, world.time, difficulty}; };
    park::Stage first = stage();
    ride->begin(first, round);
    for (int step = 0; step < 60 * 100 && !ride->over(); ++step) {
        fx.slowFor -= 1.0f / 60.0f;
        const float dt = (fx.slowFor > 0.0f ? fx.slow : 1.0f) / 60.0f;
        world.time += dt;
        park::Stage now = stage();
        const park::Input input = play(*ride, now, park::viewOf(ride->shot(now), 16.0f / 9.0f));
        ride->update(now, input, dt);
        for (Hurt h : fx.now) {
            h.round = round;
            h.toGondola = 1e9f;
            const std::vector<Item> items = itemsOf(*ride, now);
            for (const Item& a : items)
                for (const Item& b : items)
                    if (round == 2 && (a.name == "wheel" || a.name == "gondola") && b.name == "actor" && b.placed.mesh->vertices.size() > 1100) // the small ones are the passengers
                        h.contact = std::max(h.contact, depthOf(a, b));
            for (const Item& a : items)
                if (a.name == "gondola")
                    h.toGondola = std::min(h.toGondola, glm::length(glm::max(glm::max(a.low - h.where, h.where - a.high), glm::vec3(0.0f))));
            all.push_back(h);
        }
        fx.now.clear();
    }
    CHECK(ride->over());
    park::Stage last = stage();
    ride->end(last);
    return all;
}

void honestHits()
{
    // Nobody hops (on Hard, where not even the first mistake is free): every heart is lost at a place where the wheel really touches the thing.
    int crashes = 0;
    for (const Hurt& h : hurtsOf(2, 3, Difficulty::Hard, [](park::Attraction& ride, const park::Stage& stage, const PassView& view) {
             park::Input input = ride.autoplay(stage, view);
             input.action = input.down = false;
             return input;
         })) {
        std::printf("  %-10s contact %.2f\n", h.word.c_str(), static_cast<double>(h.contact));
        if (h.word != "CRUNCH!" && h.word != "BOING!" && h.word != "BONK!")
            continue;
        ++crashes;
        CHECK(h.contact > 0.02f);
        CHECK(h.contact < 2.0f); // at the first touch, not in the middle
    }
    CHECK(crashes >= 5); // most of the five things on the way, and the ferry
    // Who hops in time loses nothing.
    CHECK(hurtsOf(2, 3, Difficulty::Normal, [](park::Attraction& ride, const park::Stage& stage, const PassView& view) { return ride.autoplay(stage, view); }).empty());

    // Nobody turns the wheel: the guests bump against the wrong gondola.
    const std::vector<Hurt> wrong = hurtsOf(1, 3, Difficulty::Normal, [](park::Attraction&, const park::Stage&, const PassView&) { return park::Input{}; });
    CHECK(!wrong.empty());
    for (const Hurt& h : wrong)
        CHECK(h.word != "WRONG ONE!" || h.toGondola < 1.0f);

    // Round 1: the hand catches only what it reaches.
    for (const float beside : {0.0f, 260.0f}) {
        const auto ride = park::makeFerrisWheel();
        int catches = 0;
        class CatchFx final : public park::Fx {
        public:
            int* count = nullptr;
            void soundAt(Sound sound, const glm::vec3& p, float volume) override { *count += sound == Sound::Pickup && volume > 0.7f && p.y > 3.5f ? 1 : 0; }
        } fx;
        fx.count = &catches;
        World world;
        Rng rng(4);
        park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }};
        ride->begin(stage, 0);
        for (int i = 0; i < 60 * 5; ++i) {
            const PassView view = park::viewOf(ride->shot(stage), 16.0f / 9.0f);
            park::Input input = ride->autoplay(stage, view);
            input.pointer.y += beside;
            const glm::vec4 far4 = glm::inverse(view.projection * view.view) * glm::vec4(input.pointer.x / 640.0f - 1.0f, 1.0f - input.pointer.y / 360.0f, 1.0f, 1.0f);
            input.aim = {view.eye, glm::normalize(glm::vec3(far4) / far4.w - view.eye)};
            ride->update(stage, input, 1.0f / 60.0f);
            world.time = stage.time += 1.0f / 60.0f;
        }
        ride->end(stage);
        CHECK(beside > 0.0f ? catches == 0 : catches > 0);
    }
}

void noClipping()
{
    // Meant to touch: the axle in its cradle, the sleeves of the gondolas on their bars, hands that hold somebody, people who
    // squeeze into one gondola or tumble out of it, and an elbow at a spoke on the way through.
    const std::map<std::string, float> most{{"face+pier", 0.6f}, {"gondola+wheel", 0.55f}, {"actor+actor", 1.1f}, {"actor+gondola", 0.75f}, {"actor+wheel", 0.75f}, {"actor+bulbs", 0.65f}};
    for (const std::uint32_t seed : {5u}) {
        const auto ride = park::makeFerrisWheel();
        for (const auto& [pair, depth] : clipsOf(*ride, seed, 41, 7)) {
            const auto allowed = most.find(pair);
            const float limit = allowed != most.end() ? allowed->second : 0.35f;
            if (depth > limit)
                std::printf("%s stick in each other: %.2f\n", pair.c_str(), static_cast<double>(depth));
            CHECK(depth <= limit);
        }
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makeFerrisWheel();
    honestHits();
    noClipping();
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        const parktest::Result good = parktest::playRide(*ride, seed);
        CHECK(good.finished);
        CHECK(good.quality > 0.6f);
        CHECK(good.hurts <= 2);
        for (const float seconds : good.seconds) {
            CHECK(seconds > 25.0f);
            CHECK(seconds < 60.0f);
        }
    }
    for (std::uint32_t seed = 1; seed <= 3; ++seed) { // nobody plays
        const parktest::Result idle = parktest::playRide(*ride, seed, 150.0f, [](const park::Stage&, const PassView&) { return park::Input{}; });
        CHECK(idle.finished);
        CHECK(idle.hurts >= 3 || idle.quality < 0.35f);
        CHECK(idle.quality < 0.35f);
        for (const float seconds : idle.seconds)
            CHECK(seconds < 95.0f); // each new rule waits up to five seconds for the right key
    }

    for (std::uint32_t seed = 1; seed <= 6; ++seed) { // a slower hand: everything happens a sixth of a second later
        std::deque<park::Input> late(10);
        const parktest::Result slow = parktest::playRide(*ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) {
            late.push_back(ride->autoplay(stage, view));
            const park::Input now = late.front();
            late.pop_front();
            return now;
        });
        std::printf("slow hand: %.0f %.0f %.0f s, %d hurts\n", static_cast<double>(slow.seconds[0]), static_cast<double>(slow.seconds[1]), static_cast<double>(slow.seconds[2]), slow.hurts);
        CHECK(slow.finished);
        CHECK(slow.quality > 0.5f);
    }

    // Somebody who never lets go of the keys and the button cannot stop the game.
    const parktest::Result stubborn = parktest::playRide(*ride, 4, 150.0f, [](const park::Stage&, const PassView& view) {
        park::Input input = park::aimAt(view, glm::vec3(0.0f));
        input.held = input.down = input.actionHeld = true;
        return input;
    });
    CHECK(stubborn.finished);
    for (const float seconds : stubborn.seconds)
        CHECK(seconds < 100.0f);

    // The same game with slow and with fast pictures, and right after one that has been given up.
    for (const float dt : {1.0f / 30.0f, 1.0f / 144.0f}) {
        World sea;
        parktest::CountingFx fx;
        Rng dice(7);
        const auto now = [&]() -> park::Stage { return {sea, fx, dice, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, sea.time}; };
        park::Stage broken = now();
        ride->begin(broken, 2);
        ride->update(broken, {}, 0.5f);
        ride->end(broken);
        for (int round = 0; round < 3; ++round) {
            park::Stage first = now();
            ride->begin(first, round);
            float seconds = 0.0f;
            for (; !ride->over() && seconds < 75.0f; seconds += dt) {
                fx.slowFor -= dt;
                const float step = dt * (fx.slowFor > 0.0f ? fx.slow : 1.0f);
                sea.time += step;
                park::Stage stage = now();
                const park::Input input = ride->autoplay(stage, park::viewOf(ride->shot(stage), 16.0f / 9.0f));
                ride->update(stage, input, step);
            }
            CHECK(ride->over());
            CHECK(seconds > 25.0f);
            CHECK(seconds < 60.0f);
        }
        park::Stage last = now();
        ride->end(last);
        std::printf("%.0f pictures a second: %d hurts, quality %.2f\n", static_cast<double>(1.0f / dt), fx.hurts, static_cast<double>(ride->quality()));
        CHECK(fx.hurts <= 2);
        CHECK(ride->quality() > 0.6f);
    }

    // A lost round leaves a ruin that stands still, and nothing in the sea.
    World world;
    park::Fx silent;
    Rng rng(5);
    park::Stage stage{world, silent, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    ride->begin(stage, 0);
    ride->update(stage, {}, 0.5f);
    ride->end(stage);
    CHECK(world.ink.empty());
    CHECK(world.props.empty());
    ride->addBuilding(world, stage, 0.0f);
    CHECK(world.props.size() < 30);
    world.props.clear();
    ride->addBuilding(world, stage, 1.0f);
    CHECK(world.props.size() < 30);
}
