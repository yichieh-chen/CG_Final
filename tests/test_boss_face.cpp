// The face of the boss over whole fights: a villain needs eyes that can be seen.
#include "boss_player.h"
#include "check.h"

#include "core/Assets.h"
#include "game/BossFace.h"
#include "game/BossLogic.h"
#include "game/Turret.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace {

using State = BossLogic::State;

constexpr float kOpen = 0.35f; // share of the irises that counts as open eyes

struct Watch {
    float above = 0.0f;     // seconds with the eyes above the water
    float open = 0.0f;      // and with open eyes
    float roars = 0.0f;     // seconds with the jaws wide apart
    int blinks = 0;
    int snaps = 0;          // the jaws came together at once
};

glm::vec3 gun(const World& world)
{
    return Turret::pivot(world.train.carPose(world.track, world.train.carCount() - 1).body);
}

// Angle between a pupil and the line from the eye to the target.
float squint(const BossLogic& boss, const BossFace& face, size_t eye, const glm::vec3& target)
{
    const glm::mat4 m = boss.headTransform() * models::bossParts(face.pose()).eyes[eye];
    const glm::vec3 line = glm::normalize(target - glm::vec3(m[3]));
    return std::acos(glm::clamp(glm::dot(glm::normalize(glm::vec3(m[2])), line), -1.0f, 1.0f));
}

Watch watch(const std::string& track, bool underFire)
{
    World world = makeWorld(track);
    BossLogic boss;
    boss.start(world);
    BossFace face;
    Player player{{-30.0f, 62.0f, -184.0f}};
    Watch seen;
    bool wasOpen = false;
    std::array<float, 9> jaws{}; // of the last 0.15 seconds
    float calm = 0.0f; // seconds that it has done nothing but look
    int followed = 0;
    int looks = 0;
    for (int step = 0; step < 60 * 240 && boss.state() != State::Inactive; ++step) {
        world.time += kDt;
        world.train.update(world.track, kDt);
        const GameInput input = player.play(boss, step);
        const BossLogic::Events events = boss.update(world, input, 0.0f, kDt);
        if (underFire && step % 5 == 0)
            face.hurt();
        face.update(boss, events, gun(world), kDt);
        if (boss.state() == State::Inactive)
            break;

        const bool above = (boss.headTransform() * glm::vec4(models::kBossEye, 1.0f)).y > 0.0f;
        const bool open = face.eyesOpen() > kOpen;
        CHECK(face.eyesOpen() >= 0.0f && face.eyesOpen() <= 1.0f);
        CHECK(face.pose().jaw >= 0.0f && face.pose().jaw < 0.9f);
        seen.above += above ? kDt : 0.0f;
        seen.open += above && open ? kDt : 0.0f;
        seen.blinks += wasOpen && !open;
        wasOpen = open;
        seen.roars += face.pose().jaw > 0.5f ? kDt : 0.0f;
        float& before = jaws[static_cast<size_t>(step) % jaws.size()];
        if (before - face.pose().jaw > 0.35f) {
            ++seen.snaps;
            jaws.fill(0.0f);
        }
        before = face.pose().jaw;
        // Weak eyes are never mistaken for eyes that are merely open.
        if (boss.weakSpotsOpen() && boss.stateTime() > 1.0f)
            CHECK(face.dazed() == 1.0f);
        else if (boss.state() == State::Idle && boss.stateTime() > 0.3f)
            CHECK(face.dazed() == 0.0f && face.pose().pupil < 1.8f);

        calm = boss.state() == State::Idle ? calm + kDt : 0.0f;
        if (calm > 0.5f) {
            for (size_t eye = 0; eye < 2; ++eye)
                followed += squint(boss, face, eye, gun(world)) < 0.12f;
            looks += 2;
        }
    }
    const float share = seen.open / seen.above;
    std::printf("%-12s%s: eyes open %2.0f %% of %3.0f s above the water, %d times shut, jaws wide for %4.1f s, %d snaps, on the prey %3d %%\n", track.c_str(),
                underFire ? " under fire" : "", static_cast<double>(100.0f * share), static_cast<double>(seen.above), seen.blinks,
                static_cast<double>(seen.roars), seen.snaps, 100 * followed / std::max(looks, 1));
    CHECK(share > 0.8f);
    CHECK(seen.blinks >= 4);
    CHECK(seen.snaps >= 2);
    CHECK(4 * followed > 3 * looks);
    return seen;
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    // The lids used to be open only while the weak spots were, about 30 % of the time.
    for (const char* track : {"archipelago", "loop0", "spiral", "reset"}) {
        watch(track, false);
        watch(track, true);
    }
    return 0;
}
