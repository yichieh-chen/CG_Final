#include "game/BossFace.h"

#include <algorithm>
#include <cmath>

namespace {

using State = BossLogic::State;

constexpr float kLidsShut = -0.2f; // where the edges of both lids meet
constexpr float kIris = 0.7f;      // radius as a share of the eye

const glm::vec2 kWidestGaze(0.8f, 0.6f);

constexpr float kRoarTime = 1.2f;
constexpr float kFlinchTime = 0.22f;
constexpr float kFlinchPause = 1.0f; // bullets hit much faster than that
constexpr float kBlinkTime = 0.2f;

models::BossPose look(float jaw, float upperLid, float lowerLid, float frown, float brow, float pupil)
{
    models::BossPose pose;
    pose.jaw = jaw;
    pose.upperLid = upperLid;
    pose.lowerLid = lowerLid;
    pose.frown = frown;
    pose.brow = brow;
    pose.pupil = pupil;
    return pose;
}

const models::BossPose kAsleep = look(0.0f, kLidsShut, kLidsShut, 0.25f, -0.5f, 1.0f);
const models::BossPose kGrim = look(0.10f, 0.36f, -0.80f, 0.42f, -0.2f, 1.0f);
const models::BossPose kThreat = look(0.20f, 0.62f, -0.90f, 0.55f, -0.1f, 0.7f);
const models::BossPose kRoar = look(0.62f, 1.00f, -1.00f, 0.50f, 0.3f, 0.6f);
const models::BossPose kSpit = look(0.58f, 0.45f, -0.60f, 0.60f, -0.4f, 0.5f);
const models::BossPose kStir = look(0.34f, 0.30f, -0.42f, 0.62f, 0.5f, 0.6f); // it has something in mind
const models::BossPose kBite = look(0.0f, 0.28f, -0.55f, 0.60f, -0.5f, 0.7f);
const models::BossPose kDazed = look(0.50f, 1.25f, -1.10f, -0.25f, 1.0f, 2.6f);
const models::BossPose kFading = look(0.45f, -0.05f, -0.30f, -0.45f, 0.4f, 1.8f);

const models::BossPose& mood(const BossLogic& boss)
{
    const float progress = boss.stateProgress();
    switch (boss.state()) {
    case State::Inactive: return kAsleep;
    case State::Rising: return progress < 0.3f ? kAsleep : kThreat;
    case State::Diving: return progress < 0.5f ? kBite : kAsleep;
    case State::Telegraph:
        if (boss.attack() == BossLogic::Attack::Bombs)
            return kSpit; // the mouth fills with ink
        return boss.attack() == BossLogic::Attack::Whirlpool ? kStir : kThreat;
    case State::Strike:
        if (boss.attack() == BossLogic::Attack::Bombs || boss.recoil() > 0.0f)
            return kSpit;
        if (boss.attack() == BossLogic::Attack::Whirlpool)
            return kStir;
        return progress < 0.6f ? kRoar : kBite; // snaps shut with the blow
    case State::Recover: return boss.weakSpotsOpen() ? kDazed : kGrim;
    case State::Dying: return progress < 0.3f ? kDazed : kFading;
    case State::Idle: break;
    }
    return kGrim;
}

float approach(float value, float target, float step)
{
    return value + glm::clamp(target - value, -step, step);
}

} // namespace

float BossFace::eyesOpen() const
{
    const float top = std::min(std::sin(m_pose.upperLid), kIris);
    const float bottom = std::max(std::sin(m_pose.lowerLid), -kIris);
    return glm::clamp((top - bottom) / (2.0f * kIris), 0.0f, 1.0f);
}

void BossFace::hurt()
{
    if (m_flinchIn > 0.0f)
        return;
    m_flinch = 1.0f;
    m_flinchIn = kFlinchPause;
}

float BossFace::blink(float dt)
{
    m_blinkIn -= dt;
    if (m_blinkIn < -kBlinkTime)
        m_blinkIn = m_random.range(2.0f, 5.0f);
    return m_blinkIn < 0.0f ? std::sin(-m_blinkIn / kBlinkTime * 3.14159265f) : 0.0f;
}

void BossFace::update(const BossLogic& boss, const BossLogic::Events& events, const glm::vec3& prey, float dt)
{
    m_time += dt;
    m_flinchIn -= dt;
    m_flinch = std::max(m_flinch - dt / kFlinchTime, 0.0f);
    m_roar = events.newPhase ? 1.5f * kRoarTime : events.roar ? kRoarTime : std::max(m_roar - dt, 0.0f);
    m_dazed = approach(m_dazed, boss.weakSpotsOpen() ? 1.0f : 0.0f, 5.0f * dt);
    m_anger = approach(m_anger, static_cast<float>(boss.phase()), 1.5f * dt);

    const bool roars = m_roar > 0.0f && !boss.weakSpotsOpen();
    models::BossPose wanted = roars ? kRoar : mood(boss);
    if (roars)
        wanted.jaw += 0.05f * std::sin(43.0f * m_time);
    else if (boss.state() == State::Idle || boss.weakSpotsOpen()) // it breathes
        wanted.jaw += 0.07f * std::sin(2.2f * m_time);
    else if (boss.state() == State::Strike && boss.attack() == BossLogic::Attack::Bombs) // it chews between two bombs
        wanted.jaw -= 0.38f * (1.0f - boss.recoil());
    if (!boss.weakSpotsOpen() && boss.state() != State::Dying) {
        wanted.frown += 0.09f * m_anger;
        wanted.upperLid -= 0.03f * m_anger;
        wanted.pupil *= 1.0f - 0.15f * m_anger;
    }

    const auto follow = [dt](float& value, float target, float rate) { value += (target - value) * (1.0f - std::exp(-rate * dt)); };
    follow(m_mood.jaw, wanted.jaw, wanted.jaw > m_mood.jaw ? 9.0f : 24.0f); // it opens slowly and snaps shut
    follow(m_mood.upperLid, wanted.upperLid, 10.0f);
    follow(m_mood.lowerLid, wanted.lowerLid, 10.0f);
    follow(m_mood.frown, wanted.frown, 8.0f);
    follow(m_mood.brow, wanted.brow, 8.0f);
    follow(m_mood.pupil, wanted.pupil, 6.0f);
    lookAt(boss, boss.vortex().stage() == Vortex::Stage::Stirring ? boss.vortex().heart() : prey, dt);

    const float blinking = roars || m_dazed > 0.0f ? 0.0f : blink(dt);
    const float shut = std::max(blinking, 0.85f * m_flinch);
    const float up = 0.3f * (m_mood.gaze[0].y + m_mood.gaze[1].y); // lids follow the pupils
    m_pose = m_mood;
    m_pose.jaw = std::max(m_mood.jaw + 0.12f * m_flinch, 0.0f);
    m_pose.upperLid = glm::mix(m_mood.upperLid + up, kLidsShut, shut);
    m_pose.lowerLid = glm::mix(m_mood.lowerLid + up, kLidsShut, shut);
    m_pose.frown += 0.25f * m_flinch;
    m_pose.brow -= 0.6f * m_flinch;
}

void BossFace::lookAt(const BossLogic& boss, const glm::vec3& prey, float dt)
{
    const glm::vec3 target(glm::inverse(boss.headTransform()) * glm::vec4(prey, 1.0f));
    const float outwards = std::atan2(models::kBossEyeAxis.x, models::kBossEyeAxis.z);
    for (size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0f : -1.0f;
        const glm::vec3 line = glm::vec3(side * target.x, target.y, target.z) - models::kBossEye;
        glm::vec2 gaze(std::atan2(line.x, line.z) - outwards, std::atan2(line.y, glm::length(glm::vec2(line.x, line.z))));
        gaze = glm::clamp(gaze, -kWidestGaze, kWidestGaze);
        if (boss.weakSpotsOpen() || boss.state() == State::Dying) { // the eyes roll, one against the other
            const float turn = 5.5f * m_time + 1.6f * static_cast<float>(i);
            gaze = 0.34f * glm::vec2(std::sin(turn), std::cos(turn)) - glm::vec2(0.5f * outwards, 0.0f);
        }
        m_mood.gaze[i] += (gaze - m_mood.gaze[i]) * (1.0f - std::exp(-12.0f * dt));
    }
}
