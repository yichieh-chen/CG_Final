#include "world/Boats.h"

#include "world/World.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kTwoPi = 6.28318531f;
constexpr float kShallow = -4.0f;        // the shore line for boats
constexpr float kFromShore = 15.0f;
constexpr float kFromTrack = 38.0f;      // clear of the widest supports
constexpr float kFromBattle = 79.0f;     // monsters come up within 68 units of the track, further from a high one, and the boss a little beyond
constexpr float kBattleArea = 195.0f;    // but not beyond this square; as in SeaTrainRules::findSeaSpot()
constexpr float kLaneWidth = 11.0f;     // enough to pass each other where the course is steep
constexpr float kCruise = 5.5f;          // units per second
constexpr float kFlight = 12.0f;
constexpr float kBerth = 24.0f;          // between two boats in the shelter
constexpr float kBuoyFromTrack = 24.0f;
constexpr glm::vec2 kStage{8.0f, 142.0f}; // where the editor shows its creatures, Showcase::kCenter
constexpr float kFromStage = 50.0f;

float wrapAngle(float a)
{
    return a - kTwoPi * std::floor(a / kTwoPi + 0.5f);
}

glm::vec2 towards(float bearing)
{
    return {std::cos(bearing), std::sin(bearing)};
}

// One of the rays that share the full circle.
float bearingOf(size_t ray, size_t count)
{
    return kTwoPi * static_cast<float>(ray) / static_cast<float>(count);
}

// Between the values of two such rays.
template <size_t kRayCount>
float valueAt(const std::array<float, kRayCount>& values, float bearing)
{
    const float at = (wrapAngle(bearing) / kTwoPi + 1.0f) * static_cast<float>(kRayCount);
    const auto i = static_cast<size_t>(at);
    return glm::mix(values[i % kRayCount], values[(i + 1) % kRayCount], at - std::floor(at));
}

glm::vec2 flat(const glm::vec3& p)
{
    return {p.x, p.z};
}

// They meet each other on the way.
float cruise(size_t index)
{
    return index % 2 == 0 ? kCruise : -kCruise;
}

// Where something afloat is: on the sea, and tilted like it, but not like the front of the big wave. half = how
// far it reaches along Z and X.
glm::mat4 afloat(const glm::vec2& p, float heading, const glm::vec2& half, const glm::vec2& extraTilt, const Boats::HeightFn& sea)
{
    const glm::vec2 ahead(std::sin(heading), std::cos(heading)), side(ahead.y, -ahead.x);
    const float bow = sea(p + half.x * ahead), stern = sea(p - half.x * ahead);
    const float left = sea(p + half.y * side), right = sea(p - half.y * side);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), {p.x, 0.25f * (bow + stern + left + right), p.y});
    m = glm::rotate(m, heading, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec2 slope = glm::clamp(0.5f * glm::vec2(bow - stern, left - right) / half, -0.7f, 0.7f);
    m = glm::rotate(m, extraTilt.x - std::atan(slope.x), glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::rotate(m, extraTilt.y + std::atan(slope.y), glm::vec3(0.0f, 0.0f, 1.0f));
}

} // namespace

void Boats::update(const World& world, const HeightFn& ground, const HeightFn& sea, float dt)
{
    const bool first = m_shores.empty();
    if (first) {
        measureShores(world, ground);
        constexpr std::array<float, kCount> kStart{{0.45f, 1.55f, 3.5f, 5.1f}};
        for (size_t i = 0; i < m_boats.size(); ++i) {
            m_boats[i].bearing = kStart[i];
            m_boats[i].speed = cruise(i);
        }
    }
    std::array<bool, kCount> jumps{};
    const bool broken = world.gapBegin != world.gapEnd; // for a while only; then it is as it was
    if (first || (!broken && world.track.revision() != m_trackRevision)) {
        m_trackRevision = world.track.revision();
        for (Boat& boat : m_boats)
            boat.detour += courseAt(boat.bearing);
        plotCourse(world);
        placeBuoys(world);
        // A boat goes over to the new course, or it is there at once when that is a long way off.
        for (size_t i = 0; i < m_boats.size(); ++i) {
            float& detour = m_boats[i].detour;
            detour -= courseAt(m_boats[i].bearing);
            jumps[i] = first || std::abs(detour) > 30.0f;
            if (jumps[i])
                detour = 0.0f;
        }
    }

    const float storm = world.weather.storm();
    for (size_t i = 0; i < m_boats.size(); ++i) {
        sail(world, i, jumps[i], dt);
        Boat& boat = m_boats[i];
        const float phase = 2.1f * static_cast<float>(i);
        const float leaning = -0.13f * glm::dot(kWindDirection, {std::cos(boat.heading), -std::sin(boat.heading)}) * std::min(std::abs(boat.speed) / kCruise, 1.3f);
        const float roll = (0.05f + 0.10f * storm) * std::sin((1.5f + 0.4f * storm) * world.time + phase);
        const float pitch = (0.025f + 0.05f * storm) * std::sin(1.15f * world.time + 1.7f * phase);
        boat.hull = afloat(boat.position, boat.heading, {0.35f * models::kBoatLength, 2.4f}, {pitch, leaning + roll}, sea);
        // Reefed they reach less high above the boom. While they change sides they must not become quite flat.
        const float side = std::copysign(std::max(std::abs(boat.sailSide), 0.15f), boat.sailSide);
        const glm::vec3 foot(0.0f, models::kSailFoot, 0.0f);
        boat.sails = glm::translate(glm::scale(glm::translate(boat.hull, foot), {side, boat.sailHeight, 1.0f}), -foot);
    }
    for (size_t i = 0; i < m_buoys.size(); ++i) {
        Buoy& buoy = m_buoys[i];
        const float phase = 1.7f * static_cast<float>(i);
        const float swing = 0.05f + 0.08f * storm;
        const glm::vec2 tilt(swing * std::sin(1.6f * world.time + phase), swing * std::sin(1.3f * world.time + 2.0f * phase));
        buoy.pose = afloat(buoy.position, phase + 0.2f * std::sin(0.3f * world.time + phase), {2.2f, 2.2f}, tilt, sea);
        // One flash of 0.6 s in every 2.6 s, for each of them at another moment.
        const float t = glm::fract(world.time / 2.6f + 0.37f * static_cast<float>(i)) * 2.6f;
        buoy.light = glm::smoothstep(0.0f, 0.08f, t) * (1.0f - glm::smoothstep(0.6f, 0.75f, t));
    }
}

bool Boats::awayFromBuoys(const glm::vec2& p, float distance) const
{
    return std::none_of(m_buoys.begin(), m_buoys.end(), [&](const Buoy& buoy) { return glm::distance(buoy.position, p) < distance; });
}

void Boats::measureShores(const World& world, const HeightFn& ground)
{
    for (const IslandSite& site : world.sites) {
        Shore shore;
        for (size_t i = 0; i < kShoreRays; ++i) {
            const glm::vec2 direction = towards(bearingOf(i, kShoreRays));
            float distance = 1.6f * site.params.radius;
            while (distance > 0.0f && ground(flat(site.position) + distance * direction) < kShallow)
                distance -= 1.0f;
            shore[i] = distance;
        }
        m_shores.push_back(shore);
    }
}

// Negative over shallow water and land.
float Boats::beyondShore(const IslandSite& site, const Shore& shore, const glm::vec2& p) const
{
    const glm::vec2 way = p - flat(site.position);
    return glm::length(way) - valueAt(shore, std::atan2(way.y, way.x));
}

// In every direction from the middle of the sea, the course runs beyond the last thing that is in the way.
void Boats::plotCourse(const World& world)
{
    std::array<glm::vec2, kRays> rays;
    for (size_t i = 0; i < kRays; ++i)
        rays[i] = towards(bearingOf(i, kRays));
    m_course.fill(0.0f);
    // Nothing goes through this circle, as far as it lies inside the square.
    const auto keepOut = [&](const glm::vec2& center, float radius, float square) {
        for (size_t i = 0; i < kRays; ++i) {
            const float along = glm::dot(center, rays[i]);
            const float rest = radius * radius - glm::dot(center, center) + along * along;
            if (rest <= 0.0f || along + std::sqrt(rest) <= 0.0f)
                continue;
            const float border = square / std::max(std::abs(rays[i].x), std::abs(rays[i].y));
            if (along - std::sqrt(rest) < border)
                m_course[i] = std::max(m_course[i], std::min(along + std::sqrt(rest), border));
        }
    };
    constexpr float kEverywhere = 1000.0f;
    for (float s = 0.0f; s < world.track.length(); s += 6.0f) {
        const glm::vec3 p = world.track.frameAt(s).position;
        keepOut(flat(p), kFromTrack, kEverywhere);
        keepOut(flat(p), kFromBattle + 1.3f * std::max(p.y - 12.0f, 0.0f), kBattleArea);
    }
    keepOut(kStage, kFromStage, kEverywhere);
    for (size_t k = 0; k < world.sites.size(); ++k)
        for (size_t i = 0; i < kShoreRays; ++i)
            keepOut(flat(world.sites[k].position) + m_shores[k][i] * towards(bearingOf(i, kShoreRays)), kFromShore, kEverywhere);

    // Like a rubber band: it never turns steeply towards the middle.
    const float fall = std::exp(-0.9f * bearingOf(1, kRays));
    for (size_t i = 0; i < 2 * kRays; ++i)
        m_course[(i + 1) % kRays] = std::max(m_course[(i + 1) % kRays], fall * m_course[i % kRays]);
    for (size_t i = 2 * kRays; i > 0; --i)
        m_course[(i - 1) % kRays] = std::max(m_course[(i - 1) % kRays], fall * m_course[i % kRays]);
    constexpr float kSmoothingLoss = 4.0f;
    for (int pass = 0; pass < 8; ++pass) {
        const std::array<float, kRays> old = m_course;
        for (size_t i = 0; i < kRays; ++i)
            m_course[i] = 0.25f * old[(i + kRays - 1) % kRays] + 0.5f * old[i] + 0.25f * old[(i + 1) % kRays];
    }
    for (float& distance : m_course)
        distance += kSmoothingLoss;
}

// Every buoy has a place that it likes best, and goes around its island to the next free one when the track is there.
void Boats::placeBuoys(const World& world)
{
    struct Anchor {
        size_t site;
        float degrees;
    };
    constexpr std::array<Anchor, 8> kAnchors{{{0, -75.0f}, {0, -140.0f}, {0, 65.0f}, {1, -100.0f}, {2, 175.0f}, {2, -75.0f}, {3, 110.0f}, {4, 40.0f}}};
    constexpr float kOffShore = 4.5f;
    constexpr float kApart = 24.0f;
    std::vector<glm::vec2> track;
    for (float s = 0.0f; s < world.track.length(); s += 4.0f)
        track.push_back(flat(world.track.frameAt(s).position));
    const auto isFree = [&](const glm::vec2& p, size_t home) {
        for (size_t k = 0; k < world.sites.size(); ++k)
            if (k != home && beyondShore(world.sites[k], m_shores[k], p) < kOffShore)
                return false;
        return awayFromBuoys(p, kApart) && std::none_of(track.begin(), track.end(), [&](const glm::vec2& q) { return glm::distance(p, q) < kBuoyFromTrack; });
    };
    m_buoys.clear();
    for (const Anchor& anchor : kAnchors) {
        if (anchor.site >= world.sites.size())
            continue;
        const Shore& shore = m_shores[anchor.site];
        const auto first = static_cast<int>(std::lround(glm::radians(anchor.degrees) / bearingOf(1, kShoreRays)));
        for (int step = 0; step < static_cast<int>(kShoreRays); ++step) {
            const int i = first + (step % 2 == 0 ? step / 2 : -(step + 1) / 2);
            const auto ray = static_cast<size_t>(i + 2 * static_cast<int>(kShoreRays)) % kShoreRays;
            const glm::vec2 p = flat(world.sites[anchor.site].position) + (shore[ray] + kOffShore) * towards(bearingOf(ray, kShoreRays));
            if (isFree(p, anchor.site)) {
                m_buoys.push_back({p});
                break;
            }
        }
    }
}

float Boats::courseAt(float bearing) const
{
    return valueAt(m_course, bearing);
}

// The bearing of the best place behind an island: the wind does not get there, and the way is not too long.
float Boats::shelterFor(const World& world, const Boat& boat) const
{
    float best = boat.bearing;
    float lowest = 1e9f;
    for (size_t i = 0; i < kRays; ++i) {
        const float bearing = bearingOf(i, kRays);
        const glm::vec2 p = m_course[i] * towards(bearing);
        float lee = 0.0f;
        for (const IslandSite& site : world.sites) {
            const glm::vec2 way = p - flat(site.position);
            const float behind = glm::dot(way, kWindDirection), beside = std::abs(way.x * kWindDirection.y - way.y * kWindDirection.x);
            const float radius = site.params.radius;
            if (behind > 0.0f)
                lee = std::max(lee, (1.0f - glm::smoothstep(0.1f, 1.0f, beside / radius)) * (1.0f - glm::smoothstep(20.0f, 80.0f, behind - radius)));
        }
        const float cost = std::abs(wrapAngle(bearing - boat.bearing)) * m_course[i] / 500.0f + 3.0f * (1.0f - lee);
        if (cost < lowest) {
            lowest = cost;
            best = bearing;
        }
    }
    return best;
}

void Boats::sail(const World& world, size_t index, bool jump, float dt)
{
    Boat& boat = m_boats[index];
    const bool hiding = world.weather.mood() == Weather::Mood::Storm;
    float wanted = cruise(index);
    if (hiding) {
        // Side by side, so that those at the ends look out from behind the island.
        const float aside = kBerth * (static_cast<float>(index) - 0.5f * (kCount - 1));
        wanted = glm::clamp(0.4f * (wrapAngle(shelterFor(world, boat) - boat.bearing) * boat.distance + aside), -kFlight, kFlight);
    }
    boat.speed += glm::clamp(wanted - boat.speed, -2.5f * dt, 2.5f * dt);

    boat.detour -= std::min(1.5f * dt, 1.0f) * boat.detour;
    const float lane = kLaneWidth * static_cast<float>(index) + boat.detour;
    const float steepness = (courseAt(boat.bearing + 0.01f) - courseAt(boat.bearing - 0.01f)) / 0.02f;
    const glm::vec2 out = towards(boat.bearing);
    const glm::vec2 way = steepness * out + (courseAt(boat.bearing) + lane) * glm::vec2(-out.y, out.x); // per radian
    boat.velocity = boat.speed / glm::length(way) * way;
    boat.bearing = wrapAngle(boat.bearing + boat.speed * dt / glm::length(way));
    boat.distance = courseAt(boat.bearing) + lane;
    boat.position = boat.distance * towards(boat.bearing);

    // At rest it lies with its bow to the wind, as at an anchor.
    const glm::vec2 ahead = std::abs(boat.speed) > 1.0f ? boat.velocity : -kWindDirection;
    const float course = std::atan2(ahead.x, ahead.y);
    boat.heading = jump ? course : wrapAngle(boat.heading + glm::clamp(1.5f * wrapAngle(course - boat.heading), -0.9f, 0.9f) * dt);

    const float across = glm::dot(kWindDirection, {std::cos(boat.heading), -std::sin(boat.heading)});
    if (std::abs(across) > 0.15f)
        boat.sailSide += glm::clamp(std::copysign(1.0f, across) - boat.sailSide, -1.6f * dt, 1.6f * dt);
    boat.sailHeight = 1.0f - 0.55f * world.weather.storm();
}
