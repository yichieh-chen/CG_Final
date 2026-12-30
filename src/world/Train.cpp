#include "world/Train.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kGravity = 15.0f;
constexpr float kRollingFriction = 0.012f; // share of the weight
constexpr float kDrag = 0.0015f;           // deceleration per squared speed; limits the top speed
constexpr float kDriveAcceleration = 20.0f; // of the chain, the brakes and the cruise control
constexpr float kMinSpeed = 4.0f;
constexpr float kClimbSlope = 0.05f;
constexpr float kMaxStep = 1.0f / 120.0f;
constexpr float kHandsRate = 1.2f; // per second

constexpr float kCarPitch = Train::kCarLength + Train::kCarGap;
// From a car's rear bogie to the next car's front bogie.
constexpr float kCouplingSpacing = kCarPitch - Train::kBogieSpacing;

float approach(float value, float target, float step)
{
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

// Arc length of the first point behind `from` at the given straight-line distance.
float behind(const Track& track, float from, float distance)
{
    const glm::vec3 origin = track.frameAt(from).position;
    const auto reached = [&](float back) {
        return glm::distance(track.frameAt(from - back).position, origin) >= distance;
    };
    constexpr float kStride = 0.25f;
    const float limit = std::min(4.0f * distance, 0.5f * track.length());
    float enough = distance;
    while (!reached(enough)) {
        enough += kStride;
        if (enough > limit)
            return from - distance; // the curve is too tight for a rigid car
    }
    float tooClose = std::max(enough - kStride, 0.0f);
    for (int i = 0; i < 14; ++i) {
        const float middle = 0.5f * (tooClose + enough);
        (reached(middle) ? enough : tooClose) = middle;
    }
    return from - enough;
}

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback)
{
    const float len = glm::length(v);
    return len > 1e-4f ? v / len : fallback;
}

Frame orient(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& roughUp, const Frame& fallback)
{
    Frame f;
    f.position = position;
    f.tangent = normalizeOr(forward, fallback.tangent);
    f.right = normalizeOr(glm::cross(roughUp, f.tangent), fallback.right);
    f.up = glm::cross(f.tangent, f.right);
    return f;
}

struct CarFrames {
    Frame front;
    Frame rear;
    Frame body;
    float frontS = 0.0f; // not wrapped
    float rearS = 0.0f;
};

CarFrames carFrames(const Track& track, float headS, int car)
{
    float frontS = headS;
    float rearS = behind(track, frontS, Train::kBogieSpacing);
    for (int i = 0; i < car; ++i) {
        frontS = behind(track, rearS, kCouplingSpacing);
        rearS = behind(track, frontS, Train::kBogieSpacing);
    }
    CarFrames c;
    c.frontS = frontS;
    c.rearS = rearS;
    c.front = track.frameAt(frontS);
    c.rear = track.frameAt(rearS);
    c.body = orient(0.5f * (c.front.position + c.rear.position), c.front.position - c.rear.position,
                    c.front.up + c.rear.up, c.rear);
    return c;
}

glm::mat4 tipped(const Frame& frame, float lean)
{
    if (lean == 0.0f)
        return frame.matrix();
    constexpr float kRail = 2.5f; // from the middle of the track
    const glm::vec3 rail(std::copysign(kRail, lean), 0.0f, 0.0f);
    return glm::translate(glm::rotate(glm::translate(frame.matrix(), rail), -lean, glm::vec3(0.0f, 0.0f, 1.0f)), -rail);
}

} // namespace

void Train::setCarCount(int count)
{
    m_carCount = std::clamp(count, 1, 8);
}

float Train::meanHeight(const Track& track, float s) const
{
    float sum = 0.0f;
    for (int i = 0; i < m_carCount; ++i)
        sum += track.frameAt(s - 0.5f * kBogieSpacing - static_cast<float>(i) * kCarPitch).position.y;
    return sum / static_cast<float>(m_carCount);
}

void Train::moveTo(const Track& track, float s)
{
    const float before = m_s;
    m_s = track.arcLengthAt(track.paramAt(s));
    const double laps = std::round((s - m_s) / std::max(track.length(), 1e-3f));
    m_rolled += static_cast<double>(m_s) - static_cast<double>(before) + laps * static_cast<double>(track.length());
    // Two thresholds, so that the riders do not wave on every small bump.
    const float slope = track.frameAt(m_s - 0.5f * kBogieSpacing).tangent.y;
    m_descending = slope < (m_descending ? -0.1f : -0.25f);
}

void Train::place(const Track& track, float s)
{
    m_speed = 0.0f;
    m_throttle = 0.0f;
    m_acceleration = 0.0f;
    m_descending = false;
    moveTo(track, s);
    m_rolled = m_s;
}

void Train::relabel(const Track& track, float s)
{
    const double rolled = m_rolled;
    moveTo(track, s);
    m_rolled = rolled;
}

void Train::nudge(const Track& track, float distance)
{
    moveTo(track, m_s + distance);
}

void Train::update(const Track& track, float dt)
{
    if (dt > 0.0f)
        m_handsUp = approach(m_handsUp, m_descending ? 1.0f : 0.0f, kHandsRate * dt);
    if (!running || !(dt > 0.0f) || !(track.length() > 0.0f))
        return;
    const float before = m_speed;
    if (usePhysics)
        advanceByPhysics(track, dt);
    else
        advanceByCruise(track, dt);
    m_acceleration = (m_speed - before) / dt;
}

void Train::advanceByCruise(const Track& track, float dt)
{
    m_throttle = approach(m_throttle, std::max(cruiseSpeed + boost, 0.0f), kDriveAcceleration * dt);
    if (useArcLength) {
        m_speed = m_throttle;
        moveTo(track, m_s + m_speed * dt);
        return;
    }
    // The same time per lap as with arc length, but the speed varies along the way.
    const float period = static_cast<float>(track.points().size());
    const float before = track.paramAt(m_s);
    const float after = before + m_throttle * dt * period / track.length();
    float moved = track.arcLengthAt(after) - m_s;
    moved += track.length() * std::floor(after / period);
    m_speed = std::max(moved, 0.0f) / dt;
    moveTo(track, m_s + moved);
}

void Train::advanceByPhysics(const Track& track, float dt)
{
    const int steps = std::max(1, static_cast<int>(std::ceil(dt / kMaxStep)));
    const float h = dt / static_cast<float>(steps);
    const float chainSpeed = std::max(cruiseSpeed + boost, kMinSpeed);
    // Drive wheels keep the train going on level track, slower than the chain.
    const float levelSpeed = std::max(0.5f * chainSpeed, kMinSpeed);

    float s = m_s;
    float height = meanHeight(track, s);
    for (int i = 0; i < steps; ++i) {
        const float ds = std::max(m_speed, 0.5f * kDriveAcceleration * h) * h;
        const float newHeight = meanHeight(track, s + ds);
        const float loss = (kRollingFriction * kGravity + kDrag * m_speed * m_speed) * ds;
        const float squared = m_speed * m_speed - 2.0f * (kGravity * (newHeight - height) + loss);
        float speed = std::sqrt(std::max(squared, 0.0f));

        const bool climbing = newHeight - height > kClimbSlope * ds;
        const float driven = climbing || boost > 0.0f ? chainSpeed : levelSpeed;
        if (speed < driven)
            speed = std::max(speed, std::min(driven, m_speed + kDriveAcceleration * h));
        if (boost < 0.0f && speed > chainSpeed)
            speed = std::max(chainSpeed, speed - kDriveAcceleration * h);

        m_speed = speed;
        height = newHeight;
        s += ds;
    }
    m_throttle = m_speed;
    moveTo(track, s);
}

TrainCarPose Train::carPose(const Track& track, int car) const
{
    if (car >= 0 && static_cast<size_t>(car) < loose.size())
        return loose[static_cast<size_t>(car)];
    const CarFrames c = carFrames(track, m_s, car);
    TrainCarPose pose;
    pose.body = tipped(c.body, lean);
    pose.frontBogie = tipped(c.front, lean);
    pose.rearBogie = tipped(c.rear, lean);
    pose.center = glm::vec3(pose.body * glm::vec4(0.0f, 3.5f, 0.0f, 1.0f));
    pose.frontRolled = m_rolled + static_cast<double>(c.frontS - m_s);
    pose.rearRolled = m_rolled + static_cast<double>(c.rearS - m_s);
    return pose;
}

Frame Train::riderFrame(const Track& track) const
{
    constexpr float kEyeHeight = 6.5f;
    constexpr float kEyeForward = 5.5f;
    constexpr float kLookAhead = 10.0f;
    const CarFrames c = carFrames(track, m_s, 0);
    // A long baseline, from the rear bogie to a point ahead, keeps the view steady.
    const glm::vec3 ahead = track.frameAt(m_s + kLookAhead).position;
    const glm::vec3 eye = c.body.position + kEyeHeight * c.body.up + kEyeForward * c.body.tangent;
    return orient(eye, ahead - c.rear.position, c.body.up, c.body);
}
