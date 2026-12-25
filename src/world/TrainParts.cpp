#include "world/TrainParts.h"

#include "core/Models.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace {

// Positive angles roll towards +Z.
glm::mat4 turnedAroundX(const glm::mat4& m, const glm::vec3& position, float angle)
{
    return glm::rotate(glm::translate(m, position), angle, glm::vec3(1.0f, 0.0f, 0.0f));
}

// Rolling without slipping: the angle is the distance divided by the radius.
float rolledAngle(double distance, float radius)
{
    return static_cast<float>(std::fmod(distance / static_cast<double>(radius), glm::two_pi<double>()));
}

} // namespace

SliderCrank solveSliderCrank(float angle)
{
    SliderCrank result;
    result.pin = models::kCrankRadius * glm::vec2(std::sin(angle), std::cos(angle));
    // The rod is the long side of a right triangle whose height is known.
    const float rise = models::kCylinderRise - result.pin.y;
    result.crosshead = {result.pin.x + std::sqrt(models::kMainRodLength * models::kMainRodLength - rise * rise), models::kCylinderRise};
    return result;
}

RunningGear runningGear(const TrainCarPose& pose, bool locomotive)
{
    using namespace models;
    RunningGear gear;
    const auto wheelset = [](const glm::mat4& bogie, float z, double rolled) {
        return turnedAroundX(bogie, {0.0f, kWheelRadius, z}, rolledAngle(rolled, kWheelRadius));
    };
    gear.wheelsets[0] = wheelset(pose.frontBogie, kBogieAxle, pose.frontRolled);
    gear.wheelsets[1] = wheelset(pose.frontBogie, -kBogieAxle, pose.frontRolled);
    if (!locomotive) {
        gear.wheelsets[2] = wheelset(pose.rearBogie, kBogieAxle, pose.rearRolled);
        gear.wheelsets[3] = wheelset(pose.rearBogie, -kBogieAxle, pose.rearRolled);
        return gear;
    }

    const float turned = rolledAngle(pose.rearRolled, kDriveRadius);
    for (size_t i = 0; i < kDriveAxles.size(); ++i)
        gear.wheelsets[2 + i] = turnedAroundX(pose.body, {0.0f, kDriveRadius, kDriveAxles[i]}, turned);
    for (size_t side = 0; side < 2; ++side) {
        const float crank = turned + (side == 0 ? 0.0f : glm::half_pi<float>());
        const SliderCrank drive = solveSliderCrank(crank);
        const glm::mat4 body = side == 0 ? pose.body : glm::scale(pose.body, {-1.0f, 1.0f, 1.0f});
        const auto at = [](float x, float axle, const glm::vec2& p) { return glm::vec3(x, kDriveRadius + p.y, axle + p.x); };
        gear.sideRods[side] = glm::translate(body, at(kSideRodX, kDriveAxles[1], drive.pin));
        const glm::vec2 along = drive.crosshead - drive.pin;
        gear.mainRods[side] = turnedAroundX(body, at(kMainRodX, kDriveAxles[0], drive.pin), -std::atan2(along.y, along.x));
        gear.pistonRods[side] = glm::translate(body, at(kMainRodX, kDriveAxles[0], drive.crosshead));
    }
    return gear;
}

RiderPose riderPose(const glm::mat4& body, float handsUp)
{
    // The arm swings forward and up; the elbow straightens on the way.
    const float upper = glm::radians(glm::mix(-52.0f, 82.0f, handsUp));
    const float forearm = glm::radians(glm::mix(5.0f, 96.0f, handsUp));
    RiderPose pose;
    pose.upperArms = turnedAroundX(body, models::kRiderShoulder, -upper);
    pose.forearms = turnedAroundX(pose.upperArms, models::kRiderElbow, upper - forearm);
    return pose;
}
