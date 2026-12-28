#include "check.h"
#include "core/Assets.h"
#include "core/Models.h"
#include "world/TrainParts.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

constexpr float kDt = 1.0f / 60.0f;

Track loadTrack(const char* name)
{
    Track track;
    track.load(assetPath(std::string("tracks/") + name + ".txt"));
    return track;
}

glm::vec3 transformed(const glm::mat4& m, const glm::vec3& p)
{
    return glm::vec3(m * glm::vec4(p, 1.0f));
}

// Turn of a wheelset in its bogie or on the locomotive, 0 = as modelled, forwards positive.
float turnOf(const glm::mat4& wheelset, const glm::mat4& frame)
{
    const glm::vec3 up(wheelset[1]);
    return std::atan2(glm::dot(up, glm::vec3(frame[2])), glm::dot(up, glm::vec3(frame[1])));
}

struct Bogies {
    std::vector<glm::vec3> places;
    std::vector<glm::vec3> ahead;
    std::vector<float> turns;
    std::vector<float> radii;
};

Bogies look(const Track& track, const Train& train)
{
    Bogies b;
    for (int car = 0; car < train.carCount(); ++car) {
        const TrainCarPose pose = train.carPose(track, car);
        const RunningGear gear = runningGear(pose, car == 0);
        for (const bool front : {true, false}) {
            const glm::mat4& bogie = front ? pose.frontBogie : pose.rearBogie;
            const bool drives = car == 0 && !front;
            const glm::mat4& frame = drives ? pose.body : bogie;
            const size_t first = front ? 0 : 2;
            CHECK(std::abs(turnOf(gear.wheelsets[first], frame) - turnOf(gear.wheelsets[first + 1], frame)) < 1e-4f);
            b.places.push_back(glm::vec3(bogie[3]));
            b.ahead.push_back(glm::vec3(bogie[2]));
            b.turns.push_back(turnOf(gear.wheelsets[first], frame));
            b.radii.push_back(drives ? models::kDriveRadius : models::kWheelRadius);
        }
    }
    return b;
}

// Every wheel rolls exactly as far as its own bogie has moved along the rails.
void checkRolled(const Bogies& before, const Bogies& after)
{
    for (size_t i = 0; i < before.places.size(); ++i) {
        const glm::vec3 way = after.places[i] - before.places[i];
        const float moved = glm::length(way) * (glm::dot(way, before.ahead[i]) < 0.0f ? -1.0f : 1.0f);
        const float turned = std::remainder(after.turns[i] - before.turns[i], glm::two_pi<float>());
        CHECK(std::abs(turned * before.radii[i] - moved) < 3e-3f);
    }
}

void testWheels()
{
    for (const char* name : {"archipelago", "loop0", "corkscrew", "uneven_flat"}) {
        const Track track = loadTrack(name);
        for (const bool physics : {false, true}) {
            for (const bool arcLength : {true, false}) {
                Train train;
                train.running = true;
                train.usePhysics = physics;
                train.useArcLength = arcLength;
                train.place(track, track.length() - 30.0f); // soon starts a new lap
                Bogies before = look(track, train);
                for (int step = 0; step < 60 * 20; ++step) {
                    train.update(track, kDt);
                    const Bogies after = look(track, train);
                    checkRolled(before, after);
                    before = after;
                }
                train.running = false;
                train.update(track, kDt);
                CHECK(look(track, train).turns == before.turns);
                for (const float distance : {-0.5f, -1.0f, 0.7f, -1.3f}) { // by hand, both ways
                    train.nudge(track, distance);
                    const Bogies after = look(track, train);
                    checkRolled(before, after);
                    before = after;
                }
            }
        }

        // There and back again over the start of the track.
        Train train;
        train.place(track, 5.0f);
        const Bogies start = look(track, train);
        for (int i = 0; i < 40; ++i)
            train.nudge(track, -1.0f);
        for (int i = 0; i < 40; ++i)
            train.nudge(track, 1.0f);
        const Bogies back = look(track, train);
        for (size_t i = 0; i < start.turns.size(); ++i)
            CHECK(std::abs(std::remainder(start.turns[i] - back.turns[i], glm::two_pi<float>())) < 2e-3f);
        train.relabel(track, 45.0f); // a new name for the same place is no movement
        CHECK(std::abs(train.position() - 45.0f) < 0.01f);
        CHECK(std::abs(turnOf(runningGear(train.carPose(track, 0), true).wheelsets[0], train.carPose(track, 0).frontBogie) - back.turns[0]) < 1e-3f);
    }
}

void testSliderCrank()
{
    using namespace models;
    float low = 1e9f;
    float high = -1e9f;
    SliderCrank before = solveSliderCrank(0.0f);
    constexpr int kSteps = 720;
    for (int i = 1; i <= kSteps; ++i) {
        const float angle = glm::two_pi<float>() * static_cast<float>(i) / kSteps;
        const SliderCrank now = solveSliderCrank(angle);
        CHECK(std::abs(glm::length(now.pin) - kCrankRadius) < 1e-5f);
        CHECK(std::abs(glm::distance(now.pin, now.crosshead) - kMainRodLength) < 1e-5f);
        CHECK(now.crosshead.y == kCylinderRise);
        CHECK(std::abs(now.crosshead.x - before.crosshead.x) < 1.3f * kCrankRadius * glm::two_pi<float>() / kSteps);
        low = std::min(low, now.crosshead.x);
        high = std::max(high, now.crosshead.x);
        before = now;
    }
    // At the dead points crank and rod lie on one line.
    const auto reach = [](float along) { return std::sqrt(along * along - kCylinderRise * kCylinderRise); };
    CHECK(std::abs(high - reach(kMainRodLength + kCrankRadius)) < 1e-3f);
    CHECK(std::abs(low - reach(kMainRodLength - kCrankRadius)) < 1e-3f);
    // The crosshead stays between the bars, and its rod in the cylinder.
    CHECK(kDriveAxles[0] + low > 0.1f && kDriveAxles[0] + high < kCylinderBack);
}

// The rods hold on to the pins of the turning wheels, on both sides and in any place.
void testRods()
{
    const Track track = loadTrack("corkscrew");
    Train train;
    train.place(track, 0.0f);
    for (int i = 0; i < 400; ++i) {
        train.nudge(track, 1.37f);
        const TrainCarPose pose = train.carPose(track, 0);
        const RunningGear gear = runningGear(pose, true);
        for (size_t side = 0; side < 2; ++side) {
            const float x = side == 0 ? 1.0f : -1.0f;
            const glm::vec3 crank = side == 0 ? glm::vec3(0.0f, models::kCrankRadius, 0.0f) : glm::vec3(0.0f, 0.0f, models::kCrankRadius);
            const glm::vec3 onSide = crank + glm::vec3(x * models::kSideRodX, 0.0f, 0.0f);
            const float between = models::kDriveAxles[0] - models::kDriveAxles[1];
            CHECK(glm::distance(transformed(gear.sideRods[side], glm::vec3(0.0f)), transformed(gear.wheelsets[3], onSide)) < 1e-3f);
            CHECK(glm::distance(transformed(gear.sideRods[side], {0.0f, 0.0f, between}), transformed(gear.wheelsets[2], onSide)) < 1e-3f);
            const glm::vec3 onMain = crank + glm::vec3(x * models::kMainRodX, 0.0f, 0.0f);
            CHECK(glm::distance(transformed(gear.mainRods[side], glm::vec3(0.0f)), transformed(gear.wheelsets[2], onMain)) < 1e-3f);
            CHECK(glm::distance(transformed(gear.mainRods[side], {0.0f, 0.0f, models::kMainRodLength}), transformed(gear.pistonRods[side], glm::vec3(0.0f))) < 1e-3f);
        }
    }
}

void testRiders()
{
    const glm::vec3 hand(0.0f, 0.0f, 0.88f);
    glm::vec3 before = transformed(riderPose(glm::mat4(1.0f), 0.0f).forearms, hand);
    CHECK(before.y < 1.0f && before.z > 0.5f); // in the lap
    for (int i = 1; i <= 50; ++i) {
        const RiderPose pose = riderPose(glm::mat4(1.0f), static_cast<float>(i) / 50.0f);
        const glm::vec3 now = transformed(pose.forearms, hand);
        CHECK(glm::distance(now, before) < 0.12f);
        CHECK(glm::distance(transformed(pose.upperArms, models::kRiderElbow), glm::vec3(pose.forearms[3])) < 1e-5f);
        before = now;
    }
    CHECK(before.y > 2.6f && std::abs(before.z) < 0.4f); // overhead
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testWheels();
    testSliderCrank();
    testRods();
    testRiders();
    return 0;
}
