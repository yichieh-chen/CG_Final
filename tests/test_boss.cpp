#include "boss_player.h"
#include "check.h"

#include "core/Assets.h"
#include "game/BossLogic.h"
#include "game/Terrain.h"
#include "game/Tentacle.h"
#include "world/TrackMesh.h"

#include <cmath>
#include <string>

namespace {

const char* const kTracks[] = {"archipelago", "loop0", "spiral", "reset"};

bool samePoints(const std::vector<ControlPoint>& a, const std::vector<ControlPoint>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].position != b[i].position || a[i].up != b[i].up)
            return false;
    }
    return true;
}

void checkRestored(const World& world, const Track& original)
{
    CHECK(samePoints(world.track.points(), original.points()));
    CHECK(world.track.curveType() == original.curveType());
    CHECK(world.track.length() == original.length());
    CHECK(world.gapBegin == world.gapEnd);
    CHECK(world.train.position() >= 0.0f && world.train.position() < world.track.length());
}

void testHome()
{
    for (const char* name : kTracks) {
        const World world = makeWorld(name);
        const glm::vec3 home = BossLogic::findHome(world);
        const auto flatDistance = [&](const glm::vec3& p) { return glm::length(glm::vec2(p.x - home.x, p.z - home.z)); };
        float nearest = 1e9f;
        for (float s = 0.0f; s < world.track.length(); s += 2.0f)
            nearest = std::min(nearest, flatDistance(world.track.frameAt(s).position));
        CHECK(nearest > 38.0f && nearest < 90.0f);
        for (const IslandSite& site : world.sites)
            CHECK(flatDistance(site.position) > site.params.radius + 18.0f);
        CHECK(std::abs(home.x) < 180.0f && std::abs(home.z) < 180.0f);
    }
}

// The boss is of no use behind an island. Every attack must begin in sight of the train.
void testInSight()
{
    for (const char* name : kTracks) {
        World world = makeWorld(name);
        Terrain terrain(world.sites);
        terrain.follow(world.track);
        BossLogic boss;
        boss.start(world);
        Player player{{-30.0f, 62.0f, -184.0f}};
        int seen = 0;
        int samples = 0;
        std::vector<glm::vec3> homes;
        for (int step = 0; step < 60 * 90 && boss.state() != BossLogic::State::Dying; ++step) {
            world.time += kDt;
            world.train.update(world.track, kDt);
            GameInput input = player.play(boss, step);
            boss.update(world, input, 0.0f, kDt);
            if (homes.empty() || homes.back() != boss.home())
                homes.push_back(boss.home());
            if (boss.state() != BossLogic::State::Rising && boss.state() != BossLogic::State::Diving && step % 10 == 0) {
                const glm::vec3 eye = world.train.carPose(world.track, 1).center + glm::vec3(0.0f, 10.0f, 0.0f);
                seen += terrain.clearLine(eye, boss.home() + glm::vec3(0.0f, 26.0f, 0.0f));
                ++samples;
            }
        }
        std::printf("%-12s in sight %3d%% of the time, %d places\n", name, 100 * seen / samples, static_cast<int>(homes.size()));
        CHECK(4 * seen > 3 * samples);
    }
}

void testPlayerWins()
{
    for (const char* name : kTracks) {
        for (const bool straightDown : {false, true}) {
            World world = makeWorld(name);
            const Track original = world.track;
            BossLogic boss;
            boss.start(world);
            Player player{{-30.0f, 62.0f, -184.0f}, straightDown};
            int breaks = 0;
            int repairs = 0;
            int deaths = 0;
            bool finished = false;
            int step = 0;
            for (; step < 60 * 240 && !finished; ++step) {
                world.time += kDt;
                world.train.update(world.track, kDt);
                const GameInput input = player.play(boss, step);
                const BossLogic::Events e = boss.update(world, input, 0.0f, kDt);
                breaks += e.trackBroken;
                repairs += e.trackRepaired;
                deaths += e.died;
                CHECK(!e.trainFell);
                CHECK(boss.trackBroken() == (world.gapBegin != world.gapEnd));
                if (e.trackRepaired) {
                    checkRestored(world, original);
                    CHECK(boss.capturingMouse()); // until the button is released
                }
                finished = e.finished;
            }
            std::printf("%-12s won after %5.1f s, %d breaks\n", name, static_cast<double>(step) * static_cast<double>(kDt), breaks);
            CHECK(finished);
            CHECK(deaths == 1);
            CHECK(breaks >= 2 && repairs >= breaks - 1);
            CHECK(boss.state() == BossLogic::State::Inactive);
            checkRestored(world, original);
        }
    }
}

void testIdlePlayer()
{
    for (const char* name : kTracks) {
        for (const float speed : {25.0f, 70.0f}) {
            World world = makeWorld(name, speed);
            const Track original = world.track;
            BossLogic boss;
            boss.start(world);
            const GameInput idle = aimAt({0.0f, 300.0f, 0.0f}, {0.0f, 400.0f, 0.0f});
            int falls = 0;
            int breaks = 0;
            int dives = 0;
            int fallsThisBreak = 0;
            float brokenFor = 0.0f;
            for (int step = 0; step < 60 * 150; ++step) {
                world.time += kDt;
                world.train.update(world.track, kDt);
                const BossLogic::Events e = boss.update(world, idle, 0.0f, kDt);
                brokenFor += kDt;
                dives += e.dived;
                if (e.trackBroken) {
                    ++breaks;
                    brokenFor = 0.0f;
                    fallsThisBreak = 0;
                }
                if (e.trainFell) {
                    ++falls;
                    CHECK(++fallsThisBreak == 1);
                    CHECK(brokenFor >= BossLogic::kFairSeconds);
                    CHECK(world.train.speed() == 0.0f);
                    CHECK(world.train.running);
                }
                CHECK(!e.trackRepaired);
                if (e.trackHealed)
                    checkRestored(world, original);
            }
            std::printf("%-12s speed %2.0f: %d breaks, %d falls, %d dives\n", name, static_cast<double>(speed), breaks, falls, dives);
            CHECK(falls >= 3);
            boss.stop(world);
            checkRestored(world, original);
        }
    }
}

void testStopAnyTime()
{
    for (const char* name : {"archipelago", "loop0"}) {
        for (const CurveType type : {CurveType::Linear, CurveType::Cardinal, CurveType::BSpline}) {
            for (float when = 0.0f; when < 45.0f; when += 0.71f) {
                World world = makeWorld(name);
                world.track.setCurveType(type);
                const Track original = world.track;
                BossLogic boss;
                boss.start(world);
                Player player{{-30.0f, 62.0f, -184.0f}};
                for (int step = 0; static_cast<float>(step) * kDt < when; ++step) {
                    world.train.update(world.track, kDt);
                    boss.update(world, player.play(boss, step), 0.0f, kDt);
                }
                boss.stop(world);
                checkRestored(world, original);
                CHECK(boss.healthFraction() == 0.0f);
                CHECK(!boss.trackBroken() && !boss.capturingMouse());
            }
        }
    }
}

void runUntilBroken(World& world, BossLogic& boss)
{
    boss.start(world);
    const GameInput idle = aimAt({0.0f, 300.0f, 0.0f}, {0.0f, 400.0f, 0.0f});
    for (int step = 0; step < 60 * 40 && !boss.trackBroken(); ++step) {
        world.train.update(world.track, kDt);
        boss.update(world, idle, 0.0f, kDt);
    }
    CHECK(boss.trackBroken());
    for (int step = 0; step < 60; ++step) {
        const glm::vec3 before = world.train.carPose(world.track, 0).center;
        world.train.update(world.track, kDt);
        boss.update(world, idle, 0.0f, kDt);
        CHECK(glm::distance(before, world.train.carPose(world.track, 0).center) < 1.5f); // the train does not jump
    }
}

void testDrag()
{
    World world = makeWorld("archipelago");
    BossLogic boss;
    runUntilBroken(world, boss);
    CHECK(glm::distance(boss.brokenPoint(), boss.repairTarget()) > 12.0f);

    // Pressing somewhere else does nothing.
    const glm::vec3 eye(-30.0f, 62.0f, -184.0f);
    const glm::vec3 start = boss.brokenPoint();
    GameInput input = aimAt(eye, start + glm::vec3(0.0f, 40.0f, 0.0f));
    input.fire = input.firePressed = true;
    boss.update(world, input, 0.0f, kDt);
    CHECK(!boss.capturingMouse());
    input = aimAt(eye, start);
    boss.update(world, input, 0.0f, kDt);
    CHECK(boss.capturingMouse()); // hovering is enough, so that the first click does not fire
    CHECK(!boss.dragging());

    // With Ctrl only the height changes.
    input.fire = input.firePressed = input.vertical = true;
    boss.update(world, input, 0.0f, kDt);
    input = aimAt(eye, start + glm::vec3(0.0f, 5.0f, 0.0f));
    input.fire = input.vertical = true;
    boss.update(world, input, 0.0f, kDt);
    CHECK(boss.dragging());
    CHECK(std::abs(boss.brokenPoint().x - start.x) < 1e-4f && std::abs(boss.brokenPoint().z - start.z) < 1e-4f);
    CHECK(std::abs(boss.brokenPoint().y - start.y - 5.0f) < 0.5f);

    boss.update(world, aimAt(eye, start), 0.0f, kDt);
    CHECK(!boss.dragging());
}

void testHits()
{
    World world = makeWorld("archipelago");
    BossLogic boss;
    CHECK(boss.hit({0.0f, 0.0f, 0.0f}, 0.6f, 1.0f) == BossLogic::Hit::Miss);
    boss.start(world);
    for (int step = 0; step < 60 * 6; ++step)
        boss.update(world, {}, 0.0f, kDt);
    CHECK(boss.healthFraction() == 1.0f);
    const auto mouth = [&] { return glm::vec3(boss.headTransform() * glm::vec4(BossLogic::kMouth, 1.0f)); };
    CHECK(boss.hit(boss.home() + glm::vec3(0.0f, 70.0f, 0.0f), 0.6f, 1.0f) == BossLogic::Hit::Miss);
    CHECK(boss.hit(mouth(), 0.6f, 1.0f) == BossLogic::Hit::Body);
    // However hard it is hit, a phase does not end before its attack.
    for (int i = 0; i < 100; ++i)
        boss.hit(mouth(), 0.6f, 5.0f);
    CHECK(boss.phase() == 0);
    CHECK(boss.healthFraction() > 0.6f);
}

// The last hit falls while the track is broken: the track heals, and nothing breaks or falls any more.
void testWinWithBrokenTrack()
{
    World world = makeWorld("archipelago");
    const Track original = world.track;
    BossLogic boss;
    boss.start(world);
    bool died = false;
    bool finished = false;
    for (int step = 0; step < 60 * 240 && !finished; ++step) {
        world.time += kDt;
        world.train.update(world.track, kDt);
        const bool lastPhase = boss.phase() == 2;
        if (!lastPhase || boss.trackBroken())
            boss.hit(glm::vec3(boss.headTransform() * glm::vec4(BossLogic::kEye, 1.0f)), 0.5f, 1000.0f);
        const BossLogic::Events events = boss.update(world, {}, 0.0f, kDt);
        if (events.died) {
            CHECK(events.trackHealed);
            died = true;
        }
        if (died)
            CHECK(!boss.trackBroken() && world.gapBegin == world.gapEnd && !events.trackBroken && !events.trainFell);
        finished = events.finished;
    }
    CHECK(died && finished);
    checkRestored(world, original);
}

// When the round is over it dives, whatever it was doing, and does not come up again.
void testRetreat()
{
    for (const float after : {1.0f, 6.0f, 9.0f, 14.0f}) {
        World world = makeWorld("archipelago");
        BossLogic boss;
        boss.start(world);
        const GameInput idle;
        for (float t = 0.0f; t < after; t += kDt)
            boss.update(world, idle, 0.0f, kDt);
        boss.retreat();
        CHECK(boss.update(world, idle, 0.0f, kDt).dived);
        for (float t = 0.0f; t < 8.0f; t += kDt) {
            const BossLogic::Events events = boss.update(world, idle, 0.0f, kDt);
            CHECK(!events.dived && !events.roar);
            CHECK(boss.state() == BossLogic::State::Diving);
        }
        CHECK(boss.headTransform()[3].y < -20.0f);
        boss.stop(world);
    }
}

void testGapInMesh()
{
    for (const char* name : kTracks) {
        const World world = makeWorld(name);
        const Track& track = world.track;
        const float length = track.length();
        for (const float center : {0.3f * length, 4.0f, length - 3.0f}) { // the last two span the start of the track
            TrackMeshOptions options;
            options.gapBegin = std::fmod(center - 12.0f + length, length);
            options.gapEnd = std::fmod(center + 12.0f, length);
            const TrackMesh mesh = buildTrackMesh(track, options);
            const TrackMesh whole = buildTrackMesh(track);
            CHECK(mesh.tieInstances.size() < whole.tieInstances.size());
            const glm::vec3 middle = track.frameAt(center).position;
            float begin = 1e9f;
            float end = 1e9f;
            for (const Vertex& v : mesh.rails.vertices) {
                CHECK(glm::distance(v.position, middle) > 4.0f);
                begin = std::min(begin, glm::distance(v.position, track.frameAt(options.gapBegin).position));
                end = std::min(end, glm::distance(v.position, track.frameAt(options.gapEnd).position));
            }
            CHECK(begin < 3.0f && end < 3.0f); // the rails reach both edges
            CHECK(mesh.supports.indices.size() <= whole.supports.indices.size());
        }
    }
}

void testTentacle()
{
    Tentacle arm({0.0f, -10.0f, 0.0f}, 0.5f, 50.0f, 3.0f, 0.0f);
    CHECK(arm.point(1.0f).y < 0.0f);
    for (int step = 0; step < 240; ++step)
        arm.update({}, 0.5f, 3.0f, kDt);
    CHECK(arm.point(0.6f).y > 5.0f);
    const MeshData mesh = arm.mesh();
    CHECK(mesh.indices.size() / 3 < 1600);
    for (const std::uint32_t i : mesh.indices)
        CHECK(i < mesh.vertices.size());
    for (const Vertex& v : mesh.vertices) {
        CHECK(std::abs(glm::length(v.normal) - 1.0f) < 1e-3f);
        CHECK(glm::length(v.position) < 70.0f);
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testHome();
    testInSight();
    testHits();
    testDrag();
    testPlayerWins();
    testIdlePlayer();
    testStopAnyTime();
    testWinWithBrokenTrack();
    testRetreat();
    testGapInMesh();
    testTentacle();
    return 0;
}
