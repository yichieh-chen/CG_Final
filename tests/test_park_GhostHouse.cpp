#include "core/Assets.h"
#include "park_clip.h"
#include "park_player.h"

#include <deque>

namespace {

void testGoodPlayer()
{
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u}) {
        const auto ride = park::makeGhostHouse();
        const parktest::Result r = parktest::playRide(*ride, seed);
        CHECK(r.finished);
        CHECK(r.hurts <= 2);
        CHECK(r.quality > 0.6f);
        for (const float seconds : r.seconds) {
            CHECK(seconds > 18.0f);
            CHECK(seconds < 60.0f);
        }
    }
}

void testNobodyPlays()
{
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        const auto ride = park::makeGhostHouse();
        const parktest::Result r = parktest::playRide(*ride, seed, 150.0f, [](const park::Stage&, const PassView&) { return park::Input(); });
        CHECK(r.finished); // every round ends by itself
        CHECK(r.hurts >= 3);
        CHECK(r.quality < 0.35f);
        for (const float seconds : r.seconds)
            CHECK(seconds < 95.0f); // the explanations stop every clock
    }
}

// Reads the scene well enough but only waves the light about.
void testCarelessPlayer()
{
    const auto ride = park::makeGhostHouse();
    float t = 0.0f;
    const parktest::Result r = parktest::playRide(*ride, 5, 150.0f, [&](const park::Stage& stage, const PassView& view) {
        t += 1.0f / 60.0f;
        return park::aimAt(view, stage.at({12.0f * std::sin(2.0f * t), 11.0f, 0.0f}));
    });
    CHECK(r.finished);
    CHECK(r.quality < 0.6f);
}

// The good player with another 0.13 s of delay and an unsteady hand: closer to a person than to a machine.
void testClumsyPlayer()
{
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u, 5u, 6u}) {
        const auto ride = park::makeGhostHouse();
        std::deque<park::Input> late(8);
        float t = 0.0f;
        const parktest::Result r = parktest::playRide(*ride, seed, 150.0f, [&](const park::Stage& stage, const PassView& view) {
            t += 1.0f / 60.0f;
            late.push_back(ride->autoplay(stage, view));
            park::Input in = late.front();
            late.pop_front();
            in.pointer += glm::vec2(17.0f * std::sin(7.0f * t), 14.0f * std::sin(9.3f * t));
            const glm::vec2 ndc(in.pointer.x / 640.0f - 1.0f, 1.0f - in.pointer.y / 360.0f);
            const glm::vec3 local(ndc.x / view.projection[0][0], ndc.y / view.projection[1][1], -1.0f);
            in.aim = {view.eye, glm::normalize(glm::transpose(glm::mat3(view.view)) * local)};
            return in;
        });
        CHECK(r.finished);
        CHECK(r.hurts <= 5);
        CHECK(r.quality > 0.5f);
    }
}

// Left in the middle of any round, as after a loss, the next ride starts clean.
void testStartsAfterLoss()
{
    const auto ride = park::makeGhostHouse();
    World world;
    parktest::CountingFx fx;
    Rng rng(3);
    park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
    for (int round = 0; round < 3; ++round) {
        ride->begin(stage, round);
        for (int i = 0; i < 900 && !ride->over(); ++i)
            ride->update(stage, ride->autoplay(stage, park::viewOf(ride->shot(stage), 16.0f / 9.0f)), 1.0f / 60.0f);
        ride->end(stage);
        const parktest::Result r = parktest::playRide(*ride, 4);
        CHECK(r.finished && r.hurts <= 2 && r.quality > 0.6f);
    }
}

size_t buildingProps(park::Attraction& ride, const park::Stage& stage)
{
    World world;
    ride.addBuilding(world, stage, 0.0f);
    return world.props.size();
}

// Whatever costs a heart is right before the eye at that moment, and in the picture.
void testHurtsAreContacts(Difficulty difficulty)
{
    for (const bool clicks : {false, true}) { // clicks into the sky, beside every mirror, change nothing
        const auto ride = park::makeGhostHouse();
        int before = 0, seen = 0;
        std::vector<glm::mat4> actors;
        const parktest::Result r = parktest::playRide(*ride, 7, 150.0f, [&](const park::Stage& stage, const PassView& view) {
            const int hurts = dynamic_cast<parktest::CountingFx&>(stage.fx).hurts;
            if (hurts > before) {
                before = hurts;
                const bool contact = std::any_of(actors.begin(), actors.end(), [&](const glm::mat4& m) {
                    // Ghosts have their origin in the head, dolls at their feet.
                    const glm::vec3 middle(m[3]), face = middle.y - stage.pad[3].y < 5.5f ? middle + glm::vec3(0.0f, 3.9f, 0.0f) : middle;
                    const float size = glm::length(glm::vec3(m[0]));
                    const glm::vec2 p = park::onCanvas(view, face);
                    return glm::distance(face, view.eye) < 3.2f + size && p.x > 100.0f && p.x < 1180.0f && p.y > 0.0f && p.y < 720.0f; });
                CHECK(contact);
                ++seen;
            }
            World now;
            ride->addActors(now, stage);
            actors.clear();
            for (const Prop& prop : now.props) {
                if (prop.creature)
                    actors.push_back(prop.transform);
            }
            park::Input in = clicks ? park::aimAt(view, view.eye + glm::vec3(glm::inverse(view.view) * glm::vec4(-1.4f, 0.75f, -1.5f, 0.0f))) : park::Input();
            in.pressed = in.held = clicks && static_cast<int>(4.0f * stage.time) % 2 == 0;
            return in;
        }, difficulty);
        CHECK(r.finished);
        CHECK(seen >= 6);
    }
}

// The light beside a ghost does nothing to it; the light on it bursts it.
void testLightHasToHit()
{
    for (const bool on : {false, true}) {
        const auto ride = park::makeGhostHouse();
        World world;
        parktest::CountingFx fx;
        Rng rng(11);
        park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 0.0f};
        ride->begin(stage, 0);
        for (int i = 0; i < 220 && fx.points == 0; ++i) {
            stage.time += 1.0f / 60.0f;
            World now;
            ride->addActors(now, stage);
            const PassView view = park::viewOf(ride->shot(stage), 16.0f / 9.0f);
            park::Input in = park::aimAt(view, stage.at({0.0f, 40.0f, -5.0f}));
            for (const Prop& prop : now.props) {
                if (prop.creature) { // three bodies beside it, or right on it
                    const glm::vec3 p(prop.transform[3]);
                    in = park::aimAt(view, p + (on ? 0.0f : p.x > stage.pad[3].x ? -9.0f : 9.0f) * glm::vec3(glm::inverse(view.view)[0]));
                    break;
                }
            }
            ride->update(stage, in, 1.0f / 60.0f);
        }
        CHECK((fx.points > 0) == on);
        CHECK(fx.hurts == 0);
        ride->end(stage);
    }
}

// Nobody walks or flies through anything. Allowed: ghosts that come out of the wall or out of each other are still small,
// what stands at the wall may graze its frame, and the host goes in and out of his mirror. His face and hat belong to him.
void testNoClipping(Difficulty difficulty)
{
    const auto ride = park::makeGhostHouse();
    int step = 0;
    size_t building = 0;
    const parktest::Result r = parktest::playRide(*ride, 3, 150.0f, [&](const park::Stage& stage, const PassView& view) {
        if (building == 0)
            building = buildingProps(*ride, stage);
        if (++step % 12 == 0) {
            World now;
            now.time = stage.time;
            ride->addBuilding(now, stage, 0.0f);
            ride->addActors(now, stage);
            const std::vector<Prop>& props = now.props;
            const auto grown = [&](const Prop& p) {
                return p.creature && p.dissolve <= 0.0f && glm::length(glm::vec3(p.transform[1])) > 0.99f && (glm::inverse(stage.pad) * p.transform[3]).z > -1.2f; };
            for (size_t i = building; i < props.size(); ++i) {
                const bool twins = !props[i].creature && !props[i].emissive && props[i].mesh->vertices.size() > 300; // mirrors
                if (!grown(props[i]) && !twins)
                    continue;
                for (size_t k = 0; k < i; ++k) {
                    if (twins ? props[k].mesh != props[i].mesh : k >= building && !grown(props[k]))
                        continue;
                    const parktest::Clip c = parktest::clip({props[i].mesh.get(), props[i].transform}, {props[k].mesh.get(), props[k].transform});
                    if (c.depth > 0.45f)
                        std::printf("prop %zu in %zu: %.2f at step %d\n", i, k, static_cast<double>(c.depth), step);
                    CHECK(c.depth <= 0.45f);
                }
            }
        }
        return ride->autoplay(stage, view);
    }, difficulty);
    CHECK(r.finished);
}

// After a ride, won or not, the next one starts from the beginning.
void testStartsAgain()
{
    const auto ride = park::makeGhostHouse();
    const parktest::Result first = parktest::playRide(*ride, 9);
    const parktest::Result second = parktest::playRide(*ride, 9);
    CHECK(first.finished && second.finished);
    CHECK(second.quality > 0.6f);
}

void testBuilding()
{
    const auto ride = park::makeGhostHouse();
    World world;
    parktest::CountingFx fx;
    Rng rng(1);
    const park::Stage stage{world, fx, rng, park::padOf(ride->id()), [](const glm::vec2&) { return 0.0f; }, 3.0f};
    for (const float restored : {0.0f, 0.5f, 1.0f}) {
        world.props.clear();
        ride->addBuilding(world, stage, restored);
        CHECK(world.props.size() < 30);
        for (const Prop& prop : world.props) {
            for (const Vertex& v : prop.mesh->vertices) {
                const glm::vec3 p = glm::vec3(prop.transform * glm::vec4(v.position, 1.0f)) - glm::vec3(stage.pad[3]);
                CHECK(std::hypot(p.x, p.z) < 24.0f);
            }
        }
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testGoodPlayer();
    testNobodyPlays();
    testCarelessPlayer();
    testClumsyPlayer();
    testLightHasToHit();
    for (const Difficulty difficulty : {Difficulty::Normal, Difficulty::Hard}) {
        testHurtsAreContacts(difficulty);
        testNoClipping(difficulty);
    }
    testStartsAfterLoss();
    testStartsAgain();
    testBuilding();
    std::puts("ghost house tests passed");
    return 0;
}
