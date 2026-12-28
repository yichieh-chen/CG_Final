#pragma once

#include "world/Train.h"

#include <array>

// Poses of the parts that move on their own: wheels, rods and the riders' arms. All are computed
// from where the train is, so they are exact in both directions and at any speed.

// One side of the locomotive's drive, seen from the side: x is forward and y up, with the driving
// axle at the origin. The crank turns, the crosshead slides along y = kCylinderRise.
struct SliderCrank {
    glm::vec2 pin{0.0f};
    glm::vec2 crosshead{0.0f};
};
SliderCrank solveSliderCrank(float angle); // of the crank, 0 = up, turning forwards

struct RunningGear {
    // Front to rear. On the locomotive the last two are its driving wheels.
    std::array<glm::mat4, 4> wheelsets;
    // Right side, then the left one as a mirror image. Only for the locomotive.
    std::array<glm::mat4, 2> sideRods;
    std::array<glm::mat4, 2> mainRods;
    std::array<glm::mat4, 2> pistonRods;
};
RunningGear runningGear(const TrainCarPose& pose, bool locomotive);

struct RiderPose {
    glm::mat4 upperArms{1.0f};
    glm::mat4 forearms{1.0f};
};
// body is where the rider sits. 0 = hands down, 1 = hands up.
RiderPose riderPose(const glm::mat4& body, float handsUp);
