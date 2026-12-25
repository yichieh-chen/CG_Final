// Where the boss is as seen from the gun, measured over whole fights in which nobody shoots.
#include "check.h"

#include "core/Assets.h"
#include "game/BossLogic.h"
#include "game/ChaseCamera.h"
#include "game/Terrain.h"
#include "game/Turret.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr int kStarts = 6;

struct Sight {
    float ahead = 0.0f;    // share of the time within 60 degrees of the direction of travel
    float behind = 0.0f;   // more than 90 degrees
    float distance = 0.0f; // mean
    float clear = 0.0f;    // no island in between
    float inPicture = 0.0f; // of the camera behind the gun, with the mouse left alone
    float inReach = 0.0f;  // the barrel can point at its mouth over the roof of the car
    float up = 0.0f;       // share of the time that it is not rising or diving
    float shortestStay = 1e9f; // seconds between coming up and diving
    float places = 0.0f;   // per fight
    float attacks = 0.0f;
};

Sight watch(const std::string& track, float speed)
{
    Sight sight;
    int samples = 0;
    int steps = 0;
    float upFor = 0.0f;
    for (int start = 0; start < kStarts; ++start) {
        World world;
        world.track.load(assetPath("tracks/" + track + ".txt"));
        const Terrain terrain(world.sites);
        world.train.setCarCount(4);
        world.train.cruiseSpeed = speed;
        world.train.running = true;
        world.train.place(world.track, world.track.length() * static_cast<float>(start) / kStarts);
        for (int i = 0; i < 300; ++i)
            world.train.update(world.track, kDt);
        BossLogic boss;
        boss.start(world);
        GameInput idle;
        idle.aim = {{0.0f, 300.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
        ChaseCamera camera;
        const auto gunCar = [&] { return world.train.carPose(world.track, world.train.carCount() - 1).body; };
        const auto head = [&] { return boss.home() + glm::vec3(0.0f, 19.0f, 0.0f); };
        camera.reset(Turret::pivot(gunCar()), gunCar());
        float stay = 0.0f;
        sight.places += 1.0f;
        for (int step = 0; step < 60 * 115; ++step, ++steps) {
            world.time += kDt;
            world.train.update(world.track, kDt);
            const BossLogic::Events events = boss.update(world, idle, 0.0f, kDt);
            sight.attacks += events.slam ? 1.0f : 0.0f;
            if (events.dived) {
                sight.places += 1.0f;
                sight.shortestStay = std::min(sight.shortestStay, stay);
            }
            constexpr int kLook = 5; // the camera does not need every step
            if (step % kLook == 0) {
                const glm::mat4 car = gunCar();
                const glm::vec3 forward = -glm::vec3(glm::transpose(camera.view(1.0f).view)[2]);
                camera.update(Turret::pivot(car), car, forward, terrain, false, kLook * kDt,
                              boss.state() == BossLogic::State::Diving ? std::nullopt : std::optional<glm::vec3>(head()));
            }
            if (boss.state() == BossLogic::State::Rising || boss.state() == BossLogic::State::Diving) {
                stay = 0.0f;
                continue;
            }
            stay += kDt;
            upFor += kDt;
            if (step % 10 != 0)
                continue;
            const glm::mat4 car = gunCar();
            const glm::vec3 gun(car * glm::vec4(0.0f, 8.0f, 0.0f, 1.0f));
            const glm::vec2 line(boss.home().x - gun.x, boss.home().z - gun.z);
            const float cosine = glm::dot(glm::normalize(line), glm::normalize(glm::vec2(car[2].x, car[2].z)));
            sight.ahead += cosine > 0.5f ? 1.0f : 0.0f;
            sight.behind += cosine < 0.0f ? 1.0f : 0.0f;
            sight.distance += glm::length(line);
            sight.clear += terrain.clearLine(gun, boss.home() + glm::vec3(0.0f, 26.0f, 0.0f)) ? 1.0f : 0.0f;
            const glm::vec3 aim = glm::transpose(glm::mat3(car)) * glm::normalize(boss.home() + glm::vec3(0.0f, 14.0f, 0.0f) - Turret::pivot(car));
            sight.inReach += std::asin(aim.y) > Turret::minPitch(std::atan2(aim.x, aim.z)) ? 1.0f : 0.0f;
            const PassView view = camera.view(16.0f / 9.0f);
            const glm::vec4 clip = view.projection * view.view * glm::vec4(head(), 1.0f);
            sight.inPicture += clip.w > 0.0f && std::max(std::abs(clip.x), std::abs(clip.y)) < 0.95f * clip.w ? 1.0f : 0.0f;
            ++samples;
        }
    }
    const auto count = static_cast<float>(samples);
    sight.ahead /= count;
    sight.behind /= count;
    sight.distance /= count;
    sight.clear /= count;
    sight.inPicture /= count;
    sight.inReach /= count;
    sight.up = upFor / (kDt * static_cast<float>(steps));
    sight.places /= kStarts;
    sight.attacks /= kStarts;
    std::printf("%-12s speed %2.0f: ahead %2.0f %%, behind %2.0f %%, distance %3.0f, clear %3.0f %%, in the picture %2.0f %%, in reach %2.0f %%, up %2.0f %%, %.1f places, shortest stay %4.1f s, %.1f attacks\n",
                track.c_str(), static_cast<double>(speed), static_cast<double>(100.0f * sight.ahead), static_cast<double>(100.0f * sight.behind),
                static_cast<double>(sight.distance), static_cast<double>(100.0f * sight.clear), static_cast<double>(100.0f * sight.inPicture), static_cast<double>(100.0f * sight.inReach), static_cast<double>(100.0f * sight.up),
                static_cast<double>(sight.places), static_cast<double>(sight.shortestStay), static_cast<double>(sight.attacks));
    return sight;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    // When the boss only moved to escape from islands, it was ahead for 27 % of the time, behind for
    // 55 % and in the picture for 13 % on the start track.
    for (const char* track : {"archipelago", "sea_loop"}) {
        const Sight slow = watch(track, 24.0f); // cruising
        CHECK(slow.ahead > 0.6f && slow.behind < 0.25f);
        const Sight fast = watch(track, 36.0f); // W held down
        CHECK(fast.ahead > 0.5f && fast.behind < 0.35f);
        for (const Sight& sight : {slow, fast}) {
            CHECK(sight.distance < 145.0f && sight.clear > 0.85f);
            CHECK(sight.inPicture > 0.7f); // because the camera leads towards it
            CHECK(sight.inReach > 0.65f);
            CHECK(sight.shortestStay > 9.0f && sight.places < 10.0f); // it must stay long enough to be fought
            CHECK(sight.attacks >= 3.0f);
        }
    }
    return 0;
}
