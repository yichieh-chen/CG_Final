// A player who fights the boss without any of the other rules, for the tests of the third act.
#pragma once

#include "check.h"

#include "core/Assets.h"
#include "game/BossLogic.h"

#include <algorithm>
#include <string>

constexpr float kDt = 1.0f / 60.0f;

inline World makeWorld(const std::string& track, float speed = 25.0f)
{
    World world;
    world.track.load(assetPath("tracks/" + track + ".txt"));
    world.train.cruiseSpeed = speed;
    world.train.place(world.track, 0.0f);
    world.train.running = true;
    for (int i = 0; i < 300; ++i)
        world.train.update(world.track, kDt);
    return world;
}

inline GameInput aimAt(const glm::vec3& eye, const glm::vec3& target)
{
    GameInput input;
    input.aim = {eye, glm::normalize(target - eye)};
    return input;
}

// Shoots at the mouth while it is open and drags the point back after one second.
struct Player {
    glm::vec3 eye;
    bool straightDown = false;
    float brokenFor = 0.0f;
    glm::vec3 from{0.0f};

    GameInput play(BossLogic& boss, int step)
    {
        GameInput input = aimAt(eye, boss.home());
        if (!boss.trackBroken()) {
            brokenFor = 0.0f;
            if (step % 20 == 0 && boss.weakSpotsOpen())
                CHECK(boss.hit(glm::vec3(boss.headTransform() * glm::vec4(BossLogic::kMouth, 1.0f)), 0.6f, 1.0f) == BossLogic::Hit::WeakSpot);
            return input;
        }
        brokenFor += kDt;
        if (brokenFor < 1.0f)
            return input;
        if (brokenFor < 1.0f + kDt)
            from = boss.brokenPoint();
        const glm::vec3 pointer = glm::mix(from, boss.repairTarget(), std::min(brokenFor - 1.0f, 1.0f));
        if (straightDown)
            input.aim = {{pointer.x, 200.0f, pointer.z}, {0.0f, -1.0f, 0.0f}};
        else
            input = aimAt(eye, pointer);
        input.fire = true;
        input.firePressed = brokenFor < 1.0f + kDt;
        return input;
    }
};
