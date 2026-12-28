// The view from behind the gun: what it does in tunnels, in tight curves and while the boss is there.
#include "check.h"

#include "core/Assets.h"
#include "game/ChaseCamera.h"
#include "game/Terrain.h"
#include "game/Turret.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace {

constexpr float kDt = 1.0f / 60.0f;

struct Ride {
    World world;
    Terrain terrain;
    ChaseCamera camera;

    explicit Ride(const std::string& track, float start = 0.0f) : terrain(world.sites)
    {
        world.track.load(assetPath("tracks/" + track + ".txt"));
        terrain.follow(world.track);
        world.train.cruiseSpeed = 24.0f;
        world.train.running = true;
        world.train.place(world.track, start * world.track.length());
        for (int i = 0; i < 180; ++i)
            world.train.update(world.track, kDt);
        camera.reset(gun(), car());
    }

    glm::mat4 car() const { return world.train.carPose(world.track, world.train.carCount() - 1).body; }
    glm::vec3 gun() const { return Turret::pivot(car()); }
    glm::vec3 forward() const { return -glm::vec3(glm::transpose(camera.view(1.0f).view)[2]); }

    // The pointer stays so far beside the middle of the picture.
    void step(const std::optional<glm::vec3>& interest = std::nullopt, float pointer = 0.0f)
    {
        world.train.update(world.track, kDt);
        const float yaw = std::atan2(forward().x, forward().z) + pointer;
        camera.update(gun(), car(), {std::sin(yaw), -0.2f, std::cos(yaw)}, terrain, false, kDt, interest, ChaseCamera::passage(world, terrain));
    }

    float share() const { return ChaseCamera::passage(world, terrain).share; }
    float height() const // of the eye above the rails behind the gun
    {
        const Frame frame = world.track.frameAt(world.train.position() - 3.0f * (Train::kCarLength + Train::kCarGap) - 22.0f);
        return camera.eye().y - frame.position.y;
    }
};

float angleBetween(const glm::vec3& a, const glm::vec3& b)
{
    return std::acos(glm::clamp(glm::dot(a, b), -1.0f, 1.0f));
}

void testTunnels()
{
    for (const char* track : {"archipelago", "three_tunnels", "figure8"}) {
        Ride ride(track);
        const int steps = static_cast<int>(ride.world.track.length() / 24.0f / kDt);
        int inside = 0;
        for (int i = 0; i < steps; ++i) {
            const glm::vec3 eye = ride.camera.eye();
            const glm::vec3 forward = ride.forward();
            ride.step();
            CHECK(glm::distance(ride.camera.eye(), eye) < 45.0f * kDt);
            CHECK(angleBetween(ride.forward(), forward) < 1.6f * kDt);
            if (ride.share() >= 1.0f && ride.terrain.solid(ride.gun()) && ride.terrain.solid(ride.camera.eye())) {
                CHECK(ride.height() > 7.6f && ride.height() < 10.6f); // between the roof of the car and the vault
                ++inside;
            } else {
                CHECK(!ride.terrain.solid(ride.camera.eye()) || ride.share() >= 1.0f);
            }
        }
        // A new round from the middle of a tunnel starts with a quiet picture.
        while (!ride.terrain.solid(ride.gun()) || ride.share() < 1.0f)
            ride.step();
        ride.world.train.place(ride.world.track, 0.0f);
        ride.camera.reset(ride.gun(), ride.car());
        const float height = ride.camera.eye().y - ride.gun().y;
        for (int i = 0; i < 20; ++i)
            ride.step();
        CHECK(std::abs(ride.camera.eye().y - ride.gun().y - height) < 1.5f);
        std::printf("%-13s %.1f s with the eye in a tunnel\n", track, static_cast<double>(static_cast<float>(inside) * kDt));
        CHECK(inside > 10);
    }
}

// Whoever fights the boss or looks back keeps the view and rises over the hill instead.
void testOverTheHill()
{
    for (const bool boss : {true, false}) {
        Ride ride("three_tunnels", 0.4f); // a long way in front of the third one
        bool over = false;
        for (int i = 0; i < 60 * 10; ++i) {
            if (boss)
                ride.step(glm::vec3(60.0f, 19.0f, -60.0f));
            else
                ride.step(std::nullopt, i < 60 ? 0.9f : 0.0f);
            CHECK(!ride.terrain.solid(ride.camera.eye()));
            over = over || ride.terrain.solid(ride.gun());
        }
        CHECK(over);
    }
}

// Whoever looks past a portal at the boss must not have the rock beside it right in front of the eye.
void testRockBesidePortals()
{
    int walls = 0;
    int frames = 0;
    for (const char* track : {"three_tunnels", "archipelago", "figure8"}) {
        for (const float angle : {0.8f, 2.4f, 4.0f, 5.6f}) {
            Ride ride(track);
            const int steps = static_cast<int>(ride.world.track.length() / 24.0f / kDt);
            for (int i = 0; i < steps; ++i, ++frames) {
                ride.step(120.0f * glm::vec3(std::sin(angle), 0.15f, std::cos(angle)));
                const glm::vec3 right = glm::normalize(glm::cross(ride.forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
                for (const float across : {-0.8f, 0.0f, 0.8f}) {
                    if (ride.terrain.solid(ride.camera.eye() + 5.0f * glm::normalize(ride.forward() + across * right))) {
                        ++walls;
                        break;
                    }
                }
            }
        }
    }
    std::printf("%d of %d frames with rock close to the eye\n", walls, frames);
    CHECK(walls * 500 < frames);
}

bool shows(const Ride& ride, const glm::vec3& p)
{
    const PassView view = ride.camera.view(16.0f / 9.0f);
    const glm::vec4 clip = view.projection * view.view * glm::vec4(p, 1.0f);
    return clip.w > 0.0f && std::max(std::abs(clip.x), std::abs(clip.y)) < clip.w;
}

// The boss may come while the view is in a tunnel. Behind it the view does not stay low any longer.
void testBossComesInTunnel()
{
    Ride ride("archipelago");
    const glm::vec3 boss(49.0f, 19.0f, -56.0f);
    for (int i = 0; i < 60 * 30 && !ride.terrain.solid(ride.camera.eye()); ++i)
        ride.step();
    CHECK(ride.terrain.solid(ride.camera.eye()) && !shows(ride, boss));
    int outside = 0;
    for (int i = 0; i < 60 * 10 && !shows(ride, boss); ++i) {
        ride.step(boss);
        outside += !ride.terrain.solid(ride.camera.eye()) && !ride.terrain.solid(ride.gun());
    }
    std::printf("on the boss %.1f s after the tunnel\n", static_cast<double>(static_cast<float>(outside) * kDt));
    CHECK(shows(ride, boss) && outside < 60);
}

void testStaysOnBoss()
{
    Ride ride("reset"); // a small circle: the train turns by 40 degrees per second
    const glm::vec3 boss(-90.0f, 19.0f, -40.0f);
    int seen = 0;
    int samples = 0;
    for (int i = 0; i < 60 * 25; ++i) {
        ride.step(boss);
        if (i < 60 * 4)
            continue;
        seen += shows(ride, boss);
        ++samples;
    }
    CHECK(seen == samples);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testTunnels();
    testOverTheHill();
    testRockBesidePortals();
    testBossComesInTunnel();
    testStaysOnBoss();
    return 0;
}
