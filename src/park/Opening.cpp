#include "park/Opening.h"

#include "app/Audio.h"
#include "core/ModelKit.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

using glm::vec2;
using glm::vec3;
using glm::vec4;

namespace park {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kDragonSize = 1.3f;
constexpr float kApart = 96.0f;     // from the dragon to the ride beside it
constexpr float kTrainSpeed = 42.0f;
constexpr float kLampOn = 1.5f;     // seconds in its scene
constexpr float kSetOff = 0.5f;
constexpr float kWipe = 0.26f;      // seconds on each side of a cut
const std::array<vec3, 5> kInks{{{1.0f, 0.10f, 0.10f}, {1.0f, 0.55f, 0.03f}, {0.05f, 0.80f, 0.55f}, {0.10f, 0.35f, 1.0f}, {0.85f, 0.10f, 0.90f}}};

const vec3& inkOf(int i) { return kInks[static_cast<size_t>(i) % kInks.size()]; }
float ease(float from, float to, float t) { return glm::smoothstep(from, to, t); }
vec3 middleOf(RideId ride) { return vec3(padOf(ride)[3]); }
vec2 flat(const vec3& p) { return {p.x, p.z}; }
vec3 away(const vec3& from, const vec3& to) // level
{
    const vec3 way(to.x - from.x, 0.0f, to.z - from.z);
    return glm::length(way) > 1e-3f ? glm::normalize(way) : vec3(0.0f, 0.0f, 1.0f);
}
vec3 beside(const vec3& way) { return {way.z, 0.0f, -way.x}; }

float toSegment(const vec2& p, const vec2& a, const vec2& b)
{
    const vec2 way = b - a;
    const float t = glm::clamp(glm::dot(p - a, way) / std::max(glm::dot(way, way), 1e-3f), 0.0f, 1.0f);
    return glm::distance(p, a + t * way);
}

bool openSea(const Terrain& terrain, const vec3& p, float radius)
{
    for (int ring = 0; ring < 3; ++ring) {
        for (int i = 0; i < 12; ++i) {
            const float a = kPi * static_cast<float>(i) / 6.0f, r = 0.5f * static_cast<float>(ring) * radius;
            if (terrain.height(p.x + r * std::sin(a), p.z + r * std::cos(a)) > -5.0f)
                return false;
        }
    }
    return true;
}

models::BossPose face(float jaw, float upperLid, float lowerLid, float frown, float brow, float pupil)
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
const models::BossPose kThreat = face(0.2f, 0.7f, -0.95f, 0.55f, 0.0f, 0.7f);
const models::BossPose kRoar = face(0.78f, 1.05f, -1.05f, 0.5f, 0.4f, 0.6f);
const models::BossPose kDrink = face(0.7f, 0.75f, -0.8f, 0.6f, -0.1f, 0.8f);

vec3 along(const vec3& a, const vec3& b, const vec3& c, const vec3& d, float t)
{
    const float u = 1.0f - t;
    return u * u * u * a + 3.0f * u * u * t * b + 3.0f * u * t * t * c + t * t * t * d;
}

} // namespace

const std::vector<Opening::Caption>& Opening::captions()
{
    static const std::vector<Caption> all{
        {"ONCE, THE SEA PARK WAS FULL OF COLOR.", 0.8f, startOf(Scene::Sea) - 0.3f},
        {"THEN THE INK DRAGON DRANK IT ALL.", startOf(Scene::Drink) + 0.3f, startOf(Scene::Alone) - 0.5f},
        {"ONE LITTLE TRAIN STILL HAS INK LEFT.", startOf(Scene::Alone) + 0.5f, startOf(Scene::Map) + 0.8f},
        // One after another, and then all of them stay.
        {"RESTORE THE RIDES.", startOf(Scene::Map) + 1.4f, length()},
        {"BEAT THE DRAGON.", startOf(Scene::Map) + 2.2f, length()},
        {"BRING BACK THE COLOR!", startOf(Scene::Map) + 3.0f, length()},
    };
    return all;
}

// ---------------------------------------------------------------- the places

bool Opening::railsClear(const vec3& eye, const vec3& target) const
{
    return std::none_of(m_rails.begin(), m_rails.end(), [&](const vec3& p) { return glm::distance(flat(p), flat(eye)) < 24.0f || toSegment(flat(p), flat(eye), flat(glm::mix(eye, target, 0.72f))) < 13.0f; });
}

// Beside a ride, turned as little as possible away from the wished angle so that no island and no other ride is in the way.
vec3 Opening::viewpoint(const Terrain& terrain, RideId ride, float angle, float distance, float height) const
{
    const glm::mat4 pad = padOf(ride);
    const vec3 target = vec3(pad[3]) + vec3(0.0f, 20.0f, 0.0f);
    vec3 best(0.0f);
    for (int i = 0; i < 49; ++i) { // the second time with the rails in the way

        const float turned = angle + 0.26f * static_cast<float>((i % 25 + 1) / 2) * (i % 2 ? 1.0f : -1.0f);
        const vec3 eye = vec3(pad * vec4(distance * std::sin(turned), height, distance * std::cos(turned), 1.0f));
        if (i == 0)
            best = eye;
        bool free = terrain.height(eye.x, eye.z) < height - 6.0f && terrain.clearLine(eye, target) && (i > 24 || railsClear(eye, target));
        for (int k = 0; k < kStops && free; ++k)
            free = static_cast<RideId>(k) == ride || toSegment(flat(middleOf(static_cast<RideId>(k))), flat(eye), flat(target)) > 34.0f;
        if (free)
            return eye;
    }
    best.y = std::max(best.y, terrain.height(best.x, best.z) + 8.0f);
    return best;
}

void Opening::layOut(const World& world, const Terrain& terrain)
{
    m_middle = vec3(0.0f);
    for (int i = 0; i < kRides; ++i)
        m_middle += middleOf(static_cast<RideId>(i)) / static_cast<float>(kRides);
    m_reach = 0.0f;
    for (int i = 0; i < kRides; ++i)
        m_reach = std::max(m_reach, glm::distance(m_middle, middleOf(static_cast<RideId>(i))));

    // The dragon comes up in open water beside a ride; the camera sees both from the side.
    m_lair = middleOf(RideId::Dragon);
    m_side = 1.0f;
    // The whole park is seen past one of its rides, against the evening sky.
    float score = -1e9f;
    const vec3 sun = away(vec3(0.0f), world.sunDirection);
    for (int i = 0; i < kRides; ++i) {
        const vec3 at = middleOf(static_cast<RideId>(i));
        for (int k = -6; k <= 6; ++k) {
            const float a = 0.12f * static_cast<float>(k);
            const vec3 look = std::cos(a) * sun + std::sin(a) * beside(sun);
            for (const float side : {-1.0f, 1.0f}) {
                const vec3 eye = at - 92.0f * look + 34.0f * side * beside(look) + vec3(0.0f, 36.0f, 0.0f);
                if (terrain.height(eye.x, eye.z) > 0.0f || !terrain.clearLine(eye, at + vec3(0.0f, 20.0f, 0.0f)))
                    continue;
                float seen = -0.5f * glm::distance(flat(eye), flat(m_middle)) / m_reach - 0.8f * std::abs(a);
                for (int j = 0; j < kStops; ++j) {
                    const vec3 way = middleOf(static_cast<RideId>(j)) - eye;
                    const float ahead = glm::dot(way, look), off = glm::dot(way, beside(look));
                    if (ahead > 40.0f && std::abs(off) < 0.75f * ahead)
                        seen += j < kRides ? 1.0f : 0.0f;
                    if (ahead > -20.0f && ahead < 75.0f && std::abs(off) < 50.0f)
                        seen -= 3.0f; // in the way
                }
                if (seen > score) {
                    score = seen;
                    m_front = static_cast<RideId>(i);
                    m_wideEye = eye;
                    m_wideTarget = eye + 100.0f * look + vec3(0.0f, -7.0f, 0.0f);
                }
            }
        }
    }

    float best = -1e9f;
    for (int i = 0; i < kRides; ++i) {
        const RideId ride = static_cast<RideId>(i);
        const vec3 at = middleOf(ride);
        for (int k = 0; k < 24; ++k) {
            const float a = kPi * static_cast<float>(k) / 12.0f;
            const vec3 way(std::sin(a), 0.0f, std::cos(a));
            const vec3 lair = at + kApart * way;
            if (!openSea(terrain, lair, 36.0f) || std::any_of(m_rails.begin(), m_rails.end(), [&](const vec3& p) { return glm::distance(flat(p), flat(lair)) < 34.0f; }))
                continue;
            float room = 1e9f;
            for (int j = 0; j < kStops; ++j) {
                if (j != i)
                    room = std::min(room, glm::distance(middleOf(static_cast<RideId>(j)), lair));
            }
            if (room < 66.0f)
                continue;
            for (const float side : {-1.0f, 1.0f}) {
                const vec3 eye = 0.5f * (at + lair) + 112.0f * side * beside(way) + vec3(0.0f, 14.0f, 0.0f);
                float view = 1e9f;
                for (int j = 0; j < kStops; ++j) {
                    if (j != i)
                        view = std::min(view, std::min(toSegment(flat(middleOf(static_cast<RideId>(j))), flat(eye), flat(at)), toSegment(flat(middleOf(static_cast<RideId>(j))), flat(eye), flat(lair))));
                }
                if (view < 40.0f || !railsClear(eye, at) || !railsClear(eye, lair) || !terrain.clearLine(eye, at + vec3(0.0f, 16.0f, 0.0f)) || !terrain.clearLine(eye, lair + vec3(0.0f, 16.0f, 0.0f)) || terrain.height(eye.x, eye.z) > 5.0f)
                    continue;
                // The wheel is the ride that everybody knows at once, and the evening light should fall on what we look at.
                const float worth = std::min(room, 130.0f) + std::min(view, 80.0f) + (ride == RideId::FerrisWheel ? 40.0f : 0.0f) + 45.0f * glm::dot(side * beside(way), world.sunDirection);
                if (worth > best) {
                    best = worth;
                    m_lair = lair;
                    m_victim = ride;
                    m_side = side;
                }
            }
        }
    }

    // It comes up towards the middle of the park, or as nearly as nothing stands between it and the camera.
    m_facing = away(m_lair, m_middle);
    const float wanted = std::atan2(m_facing.x, m_facing.z);
    for (int i = 0; i < 25; ++i) {
        const float a = wanted + 0.26f * static_cast<float>((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f);
        const vec3 way(std::sin(a), 0.0f, std::cos(a)), eye = riseEye(way), high = m_lair + 94.0f * way;
        bool free = terrain.height(eye.x, eye.z) < 0.0f && terrain.clearLine(eye, m_lair + vec3(0.0f, 20.0f, 0.0f)) && railsClear(eye, m_lair) && railsClear(high, m_lair);
        for (int k = 0; k < kStops && free; ++k)
            free = toSegment(flat(middleOf(static_cast<RideId>(k))), flat(eye), flat(m_lair)) > 36.0f && toSegment(flat(middleOf(static_cast<RideId>(k))), flat(high), flat(m_lair)) > 36.0f;
        if (free) {
            m_facing = way;
            break;
        }
    }

    size_t count = 0;
    for (const RideId ride : {RideId::Coaster, RideId::PirateShip, RideId::Rockets, RideId::GhostHouse, RideId::FerrisWheel}) {
        if (ride != m_victim && count < m_next.size())
            m_next[count++] = ride;
    }
    for (int i = 0; i < kRides; ++i)
        m_eyes[static_cast<size_t>(i)] = viewpoint(terrain, static_cast<RideId>(i), 0.55f, 74.0f, 15.0f);
}

// Where the train passes between the wheel and the camera, which floats low over the water.
float Opening::placePass(const Track& track, const Terrain& terrain, float best)
{
    const vec3 wheel = middleOf(RideId::FerrisWheel);
    for (float s = 0.0f; s < track.length(); s += 5.0f) {
        const vec3 rail = track.frameAt(s).position;
        const vec3 out = away(wheel, rail);
        for (const float back : {30.0f, 38.0f}) {
            for (const float turn : {0.0f, 0.35f, -0.35f}) {
                const vec3 eye = vec3(rail.x, 0.0f, rail.z) + back * (std::cos(turn) * out + std::sin(turn) * beside(out)) + vec3(0.0f, std::max(rail.y - 3.0f, 4.0f), 0.0f);
                float cost = glm::distance(flat(rail), flat(wheel)) + 2.0f * std::abs(rail.y - 9.0f) + 0.3f * back + 60.0f * std::abs(glm::dot(track.frameAt(s).tangent, out)) + 150.0f * std::abs(track.frameAt(s).tangent.y);
                cost += openSea(terrain, eye, 16.0f) ? 0.0f : 150.0f;
                cost += terrain.clearLine(eye, wheel + vec3(0.0f, 12.0f, 0.0f)) ? 0.0f : 300.0f;
                for (float other = 0.0f; other < track.length(); other += 10.0f) // supports in front of the lens
                    cost += glm::distance(flat(track.frameAt(other).position), flat(eye)) < 22.0f ? 40.0f : 0.0f;
                if (cost < best) {
                    best = cost;
                    m_pass = s;
                    m_passEye = eye;
                }
            }
        }
    }
    return best;
}

// A level stretch over open water, with nothing but the sea behind the train.
float Opening::placeAlone(const World& world, const Terrain& terrain)
{
    float best = -1e9f, place = 0.0f;
    for (float s = 0.0f; s < world.track.length(); s += 8.0f) {
        const Frame frame = world.track.frameAt(s), later = world.track.frameAt(s + 60.0f);
        for (const float side : {-1.0f, 1.0f}) {
            const vec3 way = away(vec3(0.0f), frame.tangent);
            const vec3 eye = frame.position + 40.0f * way + 34.0f * side * beside(way) + vec3(0.0f, 4.0f, 0.0f);
            float score = -30.0f * std::abs(frame.tangent.y) - 40.0f * (1.0f - glm::dot(frame.tangent, later.tangent)) - 0.8f * std::abs(frame.position.y - 11.0f);
            for (int i = 0; i < 12; ++i) { // what stands around
                const float a = kPi * static_cast<float>(i) / 6.0f;
                const vec3 p = frame.position + 42.0f * vec3(std::sin(a), 0.0f, std::cos(a));
                score -= terrain.height(p.x, p.z) > -4.0f ? 12.0f : 0.0f;
            }
            const vec3 behind = frame.position + 3.5f * (frame.position - eye);
            for (float t = 0.0f; t < 1.0f; t += 0.1f) {
                const vec3 p = glm::mix(frame.position, behind, t);
                score -= terrain.height(p.x, p.z) > 0.0f ? 5.0f : 0.0f;
            }
            for (int i = 0; i < kRides; ++i)
                score -= 1.5f * std::max(60.0f - toSegment(flat(middleOf(static_cast<RideId>(i))), flat(frame.position), flat(behind)), 0.0f);
            for (int i = 0; i < kStops; ++i)
                score -= std::max(70.0f - glm::distance(flat(middleOf(static_cast<RideId>(i))), flat(frame.position)), 0.0f);
            if (terrain.height(eye.x, eye.z) > 0.0f || !terrain.clearLine(eye, frame.position + vec3(0.0f, 5.0f, 0.0f)))
                score -= 200.0f;
            if (score > best) {
                best = score;
                place = s;
                m_aloneSide = side;
            }
        }
    }
    return place;
}

// ---------------------------------------------------------------- beginning and end

void Opening::begin(GameContext& context, const RoutePlanner& planner, Terrain& terrain)
{
    if (m_active)
        stop(context, terrain, false);
    World& world = context.world;
    m_saved = Saved{world.track.points(), world.track.curveType(), world.train, world.weather, world.bossRage};
    m_active = true;
    m_gaveTrack = false;
    m_time = m_t = 0.0f;
    m_before = -1.0f;
    m_clock = 6.0f;
    m_scene = Scene::Park;
    m_life.fill(1.0f);
    m_life[static_cast<size_t>(RideId::Dragon)] = 0.0f;
    m_depth = -70.0f;
    m_arms.clear();
    m_ribbons.clear();
    m_bursts.clear();
    m_trail.clear();
    m_lamp = 0.0f;
    m_rng = Rng{23};
    m_pass = 0.0f;
    m_passEye = middleOf(RideId::FerrisWheel) + vec3(70.0f, 8.0f, 0.0f);
    // Of a few railways the one that passes the wheel best.
    float best = 1e9f;
    Track railway = world.track;
    for (const std::vector<RideId>& rides : std::vector<std::vector<RideId>>{{RideId::FerrisWheel, RideId::InkCircle, RideId::GhostHouse}, {RideId::FerrisWheel, RideId::GhostHouse, RideId::InkCircle},
             {RideId::FerrisWheel, RideId::Rockets, RideId::GhostHouse}, {RideId::FerrisWheel, RideId::Rockets, RideId::PirateShip}, {RideId::FerrisWheel, RideId::GhostHouse, RideId::Coaster}, {RideId::FerrisWheel}}) {
        const Route route = planner.plan(rides);
        if (route.points.empty())
            continue;
        railway.setCurveType(CurveType::BSpline);
        railway.setPoints(route.points);
        const float cost = placePass(railway, terrain, best);
        if (cost < best) {
            best = cost;
            world.track = railway;
        }
        if (best < 80.0f)
            break;
    }
    if (best == 1e9f)
        placePass(world.track, terrain, best);
    terrain.follow(world.track);
    m_rails.clear();
    for (float s = 0.0f; s < world.track.length(); s += 8.0f)
        m_rails.push_back(world.track.frameAt(s).position);
    layOut(world, terrain);
    world.train.loose.clear();
    world.train.lean = world.train.boost = 0.0f;
    context.water.calm();
    context.particles.clear();
}

void Opening::stop(GameContext& context, Terrain& terrain, bool finished)
{
    if (!m_active)
        return;
    m_active = false;
    World& world = context.world;
    if (!m_gaveTrack) {
        world.track.setCurveType(m_saved->curveType);
        world.track.setPoints(m_saved->points);
        terrain.follow(world.track);
    }
    if (finished) {
        world.train.running = false;
        world.train.cruiseSpeed = m_saved->train.cruiseSpeed;
        world.train.boost = m_saved->train.boost;
        world.train.lean = m_saved->train.lean;
    } else {
        world.train = m_saved->train;
        context.particles.clear();
    }
    world.weather = m_saved->weather;
    if (finished) // as in the last picture
        world.weather.jumpTo(world.weather.mood());
    world.bossRage = m_saved->rage;
    world.props.clear();
    world.dynamicMeshes.clear();
    world.ink.clear();
    context.water.calm();
    m_arms.clear();
    m_ribbons.clear();
    m_saved.reset();
}

// The train is already at this speed.
void Opening::running(World& world, float speed) const
{
    world.train.cruiseSpeed = speed;
    world.train.running = true;
    for (int i = 0; i < 150; ++i)
        world.train.update(world.track, 1.0f / 60.0f);
}

// Every scene begins with a cut.
void Opening::enter(GameContext& context, Terrain& terrain)
{
    World& world = context.world;
    Audio& audio = context.audio;
    m_ribbons.clear();
    m_bursts.clear();
    const auto dragonAt = [this](float yaw, float open) {
        m_yaw = yaw;
        m_arms.clear();
        for (int i = 0; i < 6; ++i) {
            const float side = i % 2 ? -1.0f : 1.0f, out = yaw + side * (open + 0.62f * static_cast<float>(i / 2));
            m_arms.emplace_back(m_lair + vec3(27.0f * std::sin(out), -10.0f, 27.0f * std::cos(out)), out, 66.0f - 4.0f * static_cast<float>(i / 2), 4.0f, 1.7f * static_cast<float>(i));
        }
    };
    const auto yawTo = [](const vec3& from, const vec3& to) { return std::atan2(to.x - from.x, to.z - from.z); };
    switch (m_scene) {
    case Scene::Park:
        world.weather.jumpTo(Weather::Mood::Sunset);
        world.train.setCarCount(4);
        audio.setMusic(Audio::Music::Calm);
        audio.play(Sound::Win, 0.5f);
        break;
    case Scene::Pass:
        // The locomotive is in front of the wheel in the middle of the scene.
        world.train.place(world.track, m_pass);
        running(world, kTrainSpeed);
        world.train.nudge(world.track, -kTrainSpeed * (2.5f + 0.48f * kSeconds[1]) + 0.025f * kTrainSpeed * kTrainSpeed);
        audio.play(Sound::Whistle, 0.8f);
        break;
    case Scene::Sea:
        world.weather.jumpTo(Weather::Mood::Storm);
        world.weather.holdLightning(0.5f);
        world.train.running = false;
        audio.setMusic(Audio::Music::Boss);
        audio.play(Sound::Whirlpool);
        break;
    case Scene::Rise: {
        dragonAt(std::atan2(m_facing.x, m_facing.z), 0.85f);
        m_depth = -66.0f;
        m_pose = m_mood = kThreat;
        break;
    }
    case Scene::Drink: {
        const vec3 ride = middleOf(m_victim);
        dragonAt(yawTo(m_lair, ride), 1.9f); // nothing in front of the mouth
        for (Tentacle& arm : m_arms)
            for (int i = 0; i < 90; ++i)
                arm.update({1.0f, 0.2f, 0.45f, 2.2f, 0.4f}, yawTo(m_lair, arm.root()), 3.0f, 1.0f / 60.0f);
        m_depth = 0.0f;
        m_pose = m_mood = kDrink;
        const vec3 to = away(m_lair, ride), side = beside(to);
        for (int i = 0; i < 5; ++i) {
            const float k = static_cast<float>(i) - 2.0f;
            Ribbon r;
            r.from = ride + vec3(0.0f, 14.0f + 6.0f * static_cast<float>(i % 3), 0.0f) + 5.0f * k * side;
            r.over = r.from + vec3(0.0f, 34.0f + 6.0f * k, 0.0f) - 10.0f * to + 7.0f * k * side;
            r.color = i;
            m_ribbons.push_back(r);
        }
        audio.play(Sound::Whirlpool, 0.7f);
        break;
    }
    case Scene::First:
    case Scene::Second:
    case Scene::Third: {
        const RideId ride = m_next[static_cast<size_t>(m_scene) - static_cast<size_t>(Scene::First)];
        const vec3 at = middleOf(ride), to = away(at, m_lair), side = beside(to);
        for (int i = 0; i < 3; ++i) {
            const float k = static_cast<float>(i) - 1.0f;
            Ribbon r;
            r.from = at + vec3(0.0f, 16.0f, 0.0f) + 9.0f * k * side;
            r.over = r.from + vec3(0.0f, 34.0f + 8.0f * k, 0.0f) + 8.0f * k * side;
            r.before = r.over + 70.0f * to + vec3(0.0f, 26.0f, 0.0f);
            r.to = r.before + 90.0f * to;
            r.color = i + static_cast<int>(ride);
            m_ribbons.push_back(r);
        }
        break;
    }
    case Scene::Empty:
        for (int i = 0; i < kRides; ++i) {
            const vec3 at = middleOf(static_cast<RideId>(i));
            Ribbon r;
            r.from = at + vec3(0.0f, 16.0f, 0.0f);
            r.over = r.from + vec3(0.0f, 60.0f, 0.0f);
            r.before = m_lair + vec3(0.0f, 90.0f, 0.0f);
            r.to = m_lair + vec3(0.0f, 26.0f, 0.0f);
            r.color = i;
            if (m_life[static_cast<size_t>(i)] > 0.0f)
                m_ribbons.push_back(r);
        }
        break;
    case Scene::Alone:
        world.weather = m_saved->weather;
        world.weather.jumpTo(m_saved->weather.mood());
        world.bossRage = m_saved->rage;
        world.track.setCurveType(m_saved->curveType);
        world.track.setPoints(m_saved->points);
        terrain.follow(world.track);
        m_gaveTrack = true;
        world.train.setCarCount(m_saved->train.carCount());
        m_alone = placeAlone(world, terrain);
        world.train.place(world.track, m_alone);
        world.train.running = false;
        context.water.calm();
        context.particles.clear();
        audio.setMusic(Audio::Music::None);
        m_life.fill(0.0f);
        m_arms.clear();
        break;
    case Scene::Map:
        world.train.cruiseSpeed = 36.0f;
        audio.setMusic(Audio::Music::Calm);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- the dragon

glm::mat4 Opening::head() const
{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), m_lair + vec3(0.0f, m_depth + 0.7f * std::sin(1.3f * m_clock), 0.0f));
    m = glm::rotate(m, m_yaw, vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, m_pitch, vec3(1.0f, 0.0f, 0.0f));
    return glm::scale(m, vec3(kDragonSize));
}

vec3 Opening::mouth() const { return vec3(head() * vec4(0.0f, 17.5f, 15.0f, 1.0f)); }

void Opening::moveDragon(float dt)
{
    const auto follow = [dt](float& value, float target, float speed) { value += (target - value) * (1.0f - std::exp(-speed * dt)); };
    follow(m_pose.jaw, m_mood.jaw, 11.0f);
    follow(m_pose.upperLid, m_mood.upperLid, 14.0f);
    follow(m_pose.lowerLid, m_mood.lowerLid, 14.0f);
    follow(m_pose.frown, m_mood.frown, 8.0f);
    follow(m_pose.brow, m_mood.brow, 8.0f);
    follow(m_pose.pupil, m_mood.pupil, 6.0f);
    for (size_t i = 0; i < m_arms.size(); ++i) {
        const vec3 out = away(m_lair, m_arms[i].root());
        const float turn = 2.4f * m_clock + 1.3f * static_cast<float>(i);
        const bool up = m_depth > -40.0f;
        m_arms[i].update({up ? 1.0f : 0.0f, 0.16f + 0.1f * std::sin(turn), 0.42f, 2.2f, 0.4f}, std::atan2(out.x, out.z), 3.2f, dt);
    }
}

void Opening::addDragon(World& world) const
{
    if (m_arms.empty())
        return;
    const glm::mat4 h = head();
    const models::BossParts parts = models::bossParts(m_pose);
    const vec4 skin(1.0f), eyes(1.5f, 0.55f, 0.3f, 1.0f);
    const auto part = [&](ModelId model, const glm::mat4& m, const vec4& tint, bool emissive) { world.props.push_back({model, m, tint, 0.0f, emissive}); };
    part(ModelId::BossHead, h, skin, false);
    part(ModelId::BossJaw, h * parts.jaw, skin, false);
    for (size_t i = 0; i < 2; ++i) {
        part(ModelId::BossEye, h * parts.eyes[i], eyes, true);
        part(ModelId::BossPupil, h * parts.pupils[i], vec4(1.0f), true);
        part(ModelId::BossLid, h * parts.upperLids[i], skin, false);
        part(ModelId::BossLid, h * parts.lowerLids[i], skin, false);
        part(ModelId::BossBrow, h * parts.brows[i], skin, false);
    }
    for (const Tentacle& arm : m_arms)
        world.dynamicMeshes.push_back(arm.mesh());
}

// Drops fly along with the ink.
void Opening::pull(Fx& fx, const Ribbon& r, float dt)
{
    if (r.end <= r.begin + 0.02f || m_rng.uniform() > 40.0f * dt)
        return;
    const float t = m_rng.range(r.begin, r.end);
    fx.shatter(along(r.from, r.over, r.before, r.to, t), 2.6f, 1, 1.3f * inkOf(r.color), 1.1f);
}

// ---------------------------------------------------------------- the scenes

bool Opening::every(float period) const { return m_before >= 0.0f && std::floor(m_t / period) != std::floor(m_before / period); }

vec3 Opening::riseEye(const vec3& way) const { return m_lair + 92.0f * way + 20.0f * beside(way) + vec3(0.0f, 7.0f, 0.0f); }

float Opening::rise() const { return m_active && m_scene == Scene::Map ? ease(2.3f, 5.6f, m_t) : 0.0f; }
float Opening::home() const { return m_active && m_scene == Scene::Map ? ease(3.0f, 5.2f, m_t) : 0.0f; }
bool Opening::wide() const { return m_scene == Scene::Park || m_scene == Scene::Empty || rise() > 0.25f; }

bool Opening::update(GameContext& context, Fx& fx, Terrain& terrain, float dt, float slowed, float aspect)
{
    World& world = context.world;
    if (m_time <= 0.0f)
        enter(context, terrain);
    m_time += dt;
    m_clock += slowed;
    m_before = m_t;
    m_t += dt;
    m_shot.cut = m_time <= dt;
    if (m_t >= kSeconds[static_cast<size_t>(m_scene)]) {
        if (m_scene == Scene::Map)
            return false;
        m_t -= kSeconds[static_cast<size_t>(m_scene)];
        m_before = -1.0f;
        m_scene = static_cast<Scene>(static_cast<int>(m_scene) + 1);
        enter(context, terrain);
        m_shot.cut = true;
    }

    const float t = m_t;
    m_shot.roll = 0.0f;
    m_shot.fov = 0.9f;
    const auto lifeOf = [this](RideId ride) -> float& { return m_life[static_cast<size_t>(ride)]; };
    // The colour is torn out of a ride: it breaks down within a moment.
    const auto breakDown = [&](RideId ride, float at) {
        lifeOf(ride) = std::min(lifeOf(ride), 1.0f - ease(at, at + 0.3f, t));
        if (!passed(at + 0.1f))
            return;
        const vec3 p = middleOf(ride) + vec3(0.0f, 20.0f, 0.0f);
        for (int i = 0; i < 5; ++i)
            fx.shatter(p, 13.0f, 26, 1.2f * inkOf(i), 1.6f);
        fx.shake(0.45f);
        fx.soundAt(Sound::TrackBreak, p, 0.8f);
    };
    const auto wideShot = [&] { // the whole park; the same picture before and after
        const vec3 way = away(m_wideEye, m_wideTarget);
        m_shot.eye = m_wideEye + 5.0f * t * way;
        m_shot.target = m_wideTarget + 5.0f * t * way;
        m_shot.fov = 0.92f;
    };
    // Bursts in the sky of the picture: so far away, and so high above the eye.
    const auto fireworks = [&](float period, float distance, float size) {
        for (Burst& b : m_bursts)
            b.age += slowed;
        if (m_before >= 0.0f && !every(period))
            return;
        const vec3 way = away(m_shot.eye, m_shot.target);
        const int n = static_cast<int>(m_bursts.size());
        const float across = 0.62f * (std::fmod(0.31f + 0.618f * static_cast<float>(n), 1.0f) * 2.0f - 1.0f); // never twice in the same place
        const vec3 p = m_shot.eye + distance * (way + across * beside(way)) + vec3(0.0f, distance * m_rng.range(0.24f, 0.42f), 0.0f);
        m_bursts.push_back({p, n, size * m_rng.range(0.8f, 1.2f), m_before < 0.0f ? 0.25f : 0.0f});
        fx.soundAt(Sound::Explosion, p, 0.5f);
        fx.shatter(p, 3.0f, 30, 1.4f * inkOf(n), 1.6f);
    };

    switch (m_scene) {
    case Scene::Park:
        wideShot();
        fireworks(0.3f, 250.0f, 40.0f);
        break;
    case Scene::Pass: {
        const vec3 wheel = middleOf(RideId::FerrisWheel);
        m_shot.eye = m_passEye + 2.0f * t * away(m_passEye, wheel);
        m_shot.target = wheel + vec3(0.0f, 21.0f, 0.0f);
        m_shot.fov = 0.9f;
        fireworks(0.36f, 190.0f, 28.0f);
        break;
    }
    case Scene::Play: {
        const vec3 at = middleOf(RideId::PirateShip);
        m_shot.eye = at + 0.86f * (m_eyes[static_cast<size_t>(RideId::PirateShip)] - at) + vec3(0.0f, -3.0f + 1.5f * t, 0.0f);
        m_shot.target = at + vec3(0.0f, 17.0f, 0.0f);
        m_shot.roll = 0.05f;
        fireworks(0.36f, 170.0f, 25.0f);
        break;
    }
    case Scene::Sea: {
        const vec3& park = m_facing;
        m_shot.eye = m_lair + (94.0f - 9.0f * t) * park + vec3(0.0f, 46.0f - 5.0f * t, 0.0f);
        m_shot.target = m_lair + vec3(0.0f, 2.0f, 0.0f);
        m_shot.roll = -0.10f + 0.05f * t;
        fx.whirlpool(m_lair, 40.0f, ease(0.0f, 1.3f, t));
        if (t > 1.0f)
            fx.shake(1.6f * dt);
        break;
    }
    case Scene::Rise: {
        const vec3& park = m_facing;
        m_depth = -66.0f + 66.0f * hud::easeOutBack(ease(0.0f, 1.0f, std::min(t / 1.05f, 1.0f)));
        m_pitch = glm::mix(-0.35f, 0.12f, ease(1.0f, 1.45f, t));
        m_mood = t < 1.25f ? kThreat : kRoar;
        m_shot.eye = riseEye(park) - 7.0f * ease(1.2f, 2.8f, t) * park;
        m_shot.target = m_lair + vec3(0.0f, 25.0f, 0.0f);
        m_shot.fov = 0.95f - 0.12f * ease(1.25f, 1.5f, t);
        m_shot.roll = 0.06f;
        fx.whirlpool(m_lair, 40.0f, 1.0f - ease(0.2f, 1.6f, t));
        if (t < 0.9f && every(0.07f)) {
            const float a = m_rng.range(0.0f, 2.0f * kPi);
            fx.splash(m_lair + 24.0f * vec3(std::sin(a), 0.0f, std::cos(a)), 3.4f);
        }
        if (passed(0.12f))
            fx.soundAt(Sound::Splash, m_lair, 1.0f);
        if (t > 0.45f && t < 0.95f)
            fx.slowMotion(0.3f, 0.05f);
        // The second flash of the bolt stands behind the dragon when it roars.
        if (passed(0.85f))
            world.weather.strikeNow();
        else if (t < 0.85f)
            world.weather.holdLightning(0.5f);
        if (passed(1.25f)) {
            fx.impact(0.13f);
            fx.hitStop(0.13f);
            fx.shake(1.0f);
            fx.sound(Sound::BossRoar);
            fx.word("ROAAAR!", m_lair - 40.0f * beside(park) + vec3(0.0f, 47.0f, 0.0f), hud::kRed, 1.5f);
        }
        if (t > 1.25f && t < 2.4f) {
            fx.speedLines(0.8f);
            fx.shake(1.5f * dt);
        }
        break;
    }
    case Scene::Drink: {
        const vec3 ride = middleOf(m_victim), to = away(m_lair, ride), side = beside(to);
        // side points the other way round than in layOut(), where the way was from the ride
        m_shot.eye = 0.5f * (ride + m_lair) - (122.0f - 5.0f * t) * m_side * side - 9.0f * to + vec3(0.0f, 14.0f, 0.0f);
        m_shot.target = 0.5f * (ride + m_lair) - 9.0f * to + vec3(0.0f, 25.0f, 0.0f);
        m_shot.fov = 0.84f;
        m_pitch = -0.16f + 0.05f * std::sin(9.0f * t);
        m_mood = kDrink;
        m_mood.jaw += 0.1f * std::sin(15.0f * t);
        for (Ribbon& r : m_ribbons) {
            const float k = static_cast<float>(r.color) - 2.0f;
            r.to = mouth();
            r.before = r.to + 40.0f * to + vec3(0.0f, 14.0f + 4.0f * k, 0.0f) + 6.0f * k * side;
            const float late = 0.13f * static_cast<float>(r.color);
            r.end = ease(0.05f + late, 0.95f + late, t);
            r.begin = ease(2.0f + 0.5f * late, 3.0f, t);
            pull(fx, r, dt);
        }
        fx.speedLines(0.25f);
        breakDown(m_victim, 1.75f);
        break;
    }
    case Scene::First:
    case Scene::Second:
    case Scene::Third: {
        const RideId ride = m_next[static_cast<size_t>(m_scene) - static_cast<size_t>(Scene::First)];
        const vec3 at = middleOf(ride);
        m_shot.eye = m_eyes[static_cast<size_t>(ride)] + 6.0f * t * away(at, m_eyes[static_cast<size_t>(ride)]);
        m_shot.target = at + vec3(0.0f, 20.0f, 0.0f);
        m_shot.roll = m_scene == Scene::Second ? -0.09f : 0.09f;
        for (Ribbon& r : m_ribbons) {
            r.end = 1.0f;
            r.begin = ease(0.35f, 0.9f, t);
            pull(fx, r, dt);
        }
        breakDown(ride, 0.3f);
        break;
    }
    case Scene::Empty: {
        wideShot();
        int last = 0;
        for (int i = 0; i < kRides; ++i) {
            if (m_life[static_cast<size_t>(i)] > 0.0f)
                breakDown(static_cast<RideId>(i), 0.45f + 0.4f * static_cast<float>(last++ % 3));
        }
        for (Ribbon& r : m_ribbons) {
            r.end = 1.0f;
            r.begin = ease(0.3f, 1.5f, t);
            pull(fx, r, dt);
        }
        m_depth = -66.0f * ease(1.2f, 2.2f, t);
        break;
    }
    case Scene::Alone:
    case Scene::Map: {
        const Frame frame = world.track.frameAt(m_alone);
        const vec3 way = away(vec3(0.0f), frame.tangent), side = m_aloneSide * beside(way);
        const glm::mat4 engine = world.train.carPose(world.track, 0).body;
        const vec3 lamp = vec3(engine * vec4(models::kHeadlight, 1.0f));
        const float since = m_scene == Scene::Alone ? t : kSeconds[static_cast<size_t>(Scene::Alone)] + t;
        const vec3 train = world.train.carPose(world.track, 0).center;
        m_shot.eye = frame.position + (40.0f - 1.6f * since) * way + (34.0f - 1.3f * since) * side + vec3(0.0f, 2.5f, 0.0f);
        m_shot.target = frame.position + vec3(0.0f, 7.5f, 0.0f);
        m_shot.fov = 0.72f;
        if (m_scene == Scene::Alone) {
            m_lamp = t < kLampOn ? 0.0f : hud::easeOutBack(std::min((t - kLampOn) / 0.35f, 1.0f));
            const vec2 spot = onCanvas(viewOf(m_shot, aspect), train + vec3(0.0f, 1.0f, 0.0f));
            fx.dark(0.8f * ease(0.0f, 0.25f, t) * (1.0f - ease(2.6f, 3.5f, t)), spot, t < kLampOn ? 0.0f : 190.0f + 420.0f * ease(kLampOn, 3.4f, t));
            if (passed(kLampOn)) {
                fx.sound(Sound::PowerUp, 0.7f);
            }
            const vec3 funnel(engine * vec4(models::kFunnelTop, 1.0f));
            if (passed(kLampOn + 0.75f)) {
                fx.sound(Sound::Whistle);
                fx.word("TOOT!", funnel + vec3(0.0f, 7.0f, 0.0f), hud::kOrange, 1.1f);
            }
            if (t > kLampOn + 0.7f && every(0.06f) && t < kLampOn + 1.5f)
                fx.puff(funnel, {0.0f, 13.0f, 0.0f}, 1.3f);
            if (t < kLampOn && every(0.4f))
                fx.puff(funnel, {0.0f, 3.0f, 0.0f}, 0.6f);
        } else {
            world.train.running = t > kSetOff;
            // The camera flies ahead of it, so that the colour behind it is seen, before it rises.
            const float turn = ease(kSetOff, 1.9f, t);
            const vec3 now = away(vec3(0.0f), vec3(engine[2]));
            m_shot.target = glm::mix(m_shot.target, train + vec3(0.0f, 4.0f, 0.0f), turn);
            m_shot.eye = glm::mix(m_shot.eye, train + 48.0f * now + 30.0f * side + vec3(0.0f, 26.0f, 0.0f), ease(0.6f, 2.6f, t));
            m_shot.fov = glm::mix(0.72f, 0.95f, ease(0.8f, 2.4f, t));
            m_lamp = 1.0f - ease(1.7f, 2.3f, t);
        }
        m_lampAt = onCanvas(viewOf(m_shot, aspect), lamp);
        if (m_scene == Scene::Map && (m_trail.empty() || glm::distance(flat(train), vec2(m_trail.back())) > 20.0f))
            m_trail.emplace_back(train.x, train.z, 0.0f);
        for (vec3& p : m_trail)
            p.z = std::min(p.z + 30.0f * dt, 21.0f);
        break;
    }
    case Scene::Count:
        break;
    }
    if (!m_arms.empty() && m_scene != Scene::Empty)
        moveDragon(slowed);
    if (m_scene >= Scene::Sea && m_scene < Scene::Alone && m_scene != Scene::Rise)
        world.weather.holdLightning(0.5f);
    if (m_scene >= Scene::Rise && m_scene < Scene::Alone)
        world.bossRage = 0.6f;
    return true;
}

// ---------------------------------------------------------------- the picture

void Opening::look(PageLook& look, const World& world) const
{
    look.spots.clear();
    look.paper = m_scene >= Scene::Drink ? 1.0f : 0.0f;
    look.skyInk = m_scene >= Scene::Drink ? 0.0f : 1.0f;
    const auto spot = [&](const vec3& p, float radius) {
        if (radius > 0.0f)
            look.spots.emplace_back(p.x, p.z, radius);
    };
    switch (m_scene) {
    case Scene::Drink: { // the colour runs to the dragon
        spot(m_lair, 700.0f * std::pow(0.085f, ease(0.9f, 2.7f, m_t)));
        look.skyInk = 1.0f - 0.9f * ease(0.8f, 2.4f, m_t);
        for (const Ribbon& r : m_ribbons) { // and stays on the way there
            if (r.color % 2 || r.end - r.begin < 0.05f)
                continue;
            for (int i = 0; i < 5; ++i)
                spot(along(r.from, r.over, r.before, r.to, glm::mix(r.begin, r.end, static_cast<float>(i) / 4.0f)), 13.0f);
        }
        break;
    }
    case Scene::First:
    case Scene::Second:
    case Scene::Third:
        spot(middleOf(m_next[static_cast<size_t>(m_scene) - static_cast<size_t>(Scene::First)]), 170.0f * (1.0f - ease(0.1f, 0.75f, m_t)));
        break;
    case Scene::Empty:
        spot(m_lair, 3.2f * m_reach * (1.0f - ease(0.2f, 1.9f, m_t)) - 8.0f);
        break;
    case Scene::Alone:
    case Scene::Map:
        spot(world.train.carPose(world.track, 0).center, m_scene == Scene::Map ? 24.0f : 13.0f + 11.0f * m_lamp);
        break;
    default:
        break;
    }
    look.spots.insert(look.spots.end(), m_trail.begin(), m_trail.end());
}

void Opening::addProps(World& world) const
{
    addDragon(world);
    static const std::shared_ptr<const MeshData> rays = [] {
        MeshData mesh;
        constexpr int kRays = 34;
        for (int i = 0; i < kRays; ++i) {
            const float z = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / kRays, a = 2.39996f * static_cast<float>(i);
            const vec3 way(std::sqrt(1.0f - z * z) * std::cos(a), z, std::sqrt(1.0f - z * z) * std::sin(a));
            mesh.append(models::kit::tube({12.0f * way, 21.0f * way, 29.0f * way}, {0.15f, 0.6f, 1.0f}, 6, vec3(1.0f)));
            mesh.append(models::kit::icosphere(1, vec3(1.0f)), glm::scale(glm::translate(glm::mat4(1.0f), 29.0f * way), vec3(1.6f)));
        }
        return std::make_shared<const MeshData>(std::move(mesh));
    }();
    for (const Burst& b : m_bursts) {
        if (b.age > 1.5f)
            continue;
        const float open = 1.0f - std::pow(1.0f - std::min(b.age / 0.6f, 1.0f), 3.0f);
        for (int i = 0; i < 2; ++i) { // a second colour inside
            const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), b.at - vec3(0.0f, 5.0f * b.age * b.age, 0.0f)), 0.7f * static_cast<float>(i) + 0.2f * b.age, vec3(0.3f, 1.0f, 0.2f));
            Prop prop = meshProp(rays, glm::scale(m, vec3(b.size / 30.0f * std::max(open, 0.02f) * (i ? 0.55f : 1.0f))), vec4((i ? 2.6f : 2.0f) * inkOf(b.color + 2 * i) + 0.12f, 1.0f), true);
            prop.dissolve = ease(0.75f, 1.5f, b.age);
            world.props.push_back(prop);
        }
    }
    for (const Ribbon& r : m_ribbons) {
        if (r.end <= r.begin + 0.01f)
            continue;
        constexpr int kRings = 26;
        std::vector<vec3> points;
        std::vector<float> radii;
        for (int i = 0; i <= kRings; ++i) {
            const float f = static_cast<float>(i) / kRings, t = glm::mix(r.begin, r.end, f);
            const float wave = 11.0f * t - 7.0f * m_clock + 1.3f * static_cast<float>(r.color);
            points.push_back(along(r.from, r.over, r.before, r.to, t) + 2.0f * std::sin(kPi * t) * vec3(std::sin(wave), std::cos(1.3f * wave), std::cos(wave)));
            const float ends = std::min(std::min(6.0f * f, 7.0f * (1.0f - f)), 1.0f);
            radii.push_back(ends * (1.5f + 0.75f * std::sin(26.0f * t - 16.0f * m_clock + static_cast<float>(r.color))) * (m_scene == Scene::Empty ? 1.7f : 1.0f));
        }
        world.dynamicMeshes.push_back(models::kit::tube(points, radii, 8, inkOf(r.color)));
    }
}

void Opening::drawHud(const hud::Canvas& c) const
{
    const float u = c.u;
    ImDrawList& list = *c.list;
    const float toMap = ease(5.0f, 6.0f, m_scene == Scene::Map ? m_t : 0.0f);

    if (m_lamp > 0.0f && m_lampAt.x > -1e3f) { // the lamp glints
        const ImVec2 p(m_lampAt.x * u, m_lampAt.y * u);
        for (const bool border : {true, false}) {
            ImVec2 points[16];
            for (int i = 0; i < 16; ++i) {
                const float a = 0.3927f * static_cast<float>(i) + 0.25f * std::sin(1.7f * m_time);
                const float r = (i % 4 == 0 ? 46.0f + 6.0f * std::sin(9.0f * m_time) : i % 4 == 2 ? 24.0f : 9.0f) * m_lamp * u + (border ? 4.0f * u : 0.0f);
                points[i] = ImVec2(p.x + r * std::cos(a), p.y + r * std::sin(a));
            }
            list.AddConcavePolyFilled(points, 16, border ? hud::kInk : hud::kGold);
        }
        list.AddCircleFilled(p, 8.0f * m_lamp * u, hud::kPaper, 20);
    }

    // The gutter around the panel. Each panel is cut a little differently; at the end the border leaves.
    if (toMap < 1.0f) {
        const float k = static_cast<float>(m_scene);
        const auto edge = [&](float n) { return (15.0f + 9.0f * std::sin(2.4f * k + 1.9f * n)) * u - 60.0f * toMap * u; };
        const ImVec2 inner[4] = {{edge(0), edge(1)}, {c.width - edge(2), edge(3)}, {c.width - edge(4), c.height - edge(5)}, {edge(6), c.height - edge(7)}};
        const float far = 90.0f * u;
        const ImVec2 outer[4] = {{-far, -far}, {c.width + far, -far}, {c.width + far, c.height + far}, {-far, c.height + far}};
        for (int i = 0; i < 4; ++i)
            list.AddQuadFilled(outer[i], outer[(i + 1) % 4], inner[(i + 1) % 4], inner[i], hud::kPaper);
        list.AddPolyline(inner, 4, hud::kInk, 6.0f * u, ImDrawFlags_Closed);
    }

    // A strip of paper wipes over the cuts between the chapters.
    for (const Scene cut : {Scene::Sea, Scene::Drink, Scene::Alone}) {
        const float d = (m_time - startOf(cut)) / kWipe;
        if (std::abs(d) >= 1.0f)
            continue;
        const float w = c.width + 0.5f * c.height, x = 0.5f * c.width - 0.5f * w + 1.25f * d * w * std::abs(d);
        c.slab(x - 14.0f * u, -2.0f * u, w + 28.0f * u, c.height + 4.0f * u, hud::kInk);
        c.slab(x, -2.0f * u, w, c.height + 4.0f * u, cut == Scene::Alone ? hud::kPaper : hud::kRed);
        for (const float side : {0.0f, 1.0f}) // teeth of dots
            for (int row = 0; row < 13; ++row)
                list.AddCircleFilled(ImVec2(x + side * w + hud::kSlant * (0.5f - (static_cast<float>(row) + 0.5f) / 13.0f) * c.height, (static_cast<float>(row) + 0.5f) / 13.0f * c.height), 17.0f * u, hud::kInk, 16);
    }

    // Boxes of the narrator
    const std::vector<Caption>& all = captions();
    for (size_t i = 0; i < all.size(); ++i) {
        const Caption& caption = all[i];
        if (m_time < caption.from || m_time > caption.to)
            continue;
        const bool list3 = i >= 3;
        const float in = hud::easeOutBack(std::min((m_time - caption.from) / 0.3f, 1.0f));
        const float out = list3 ? 1.0f - ease(length() - 0.25f, length(), m_time) : std::min((caption.to - m_time) / 0.2f, 1.0f);
        const float size = (list3 ? 50.0f : 46.0f) * u, h = 74.0f * u;
        const float w = c.measure(caption.text, size).x + 70.0f * u;
        const float y = list3 ? (46.0f + 90.0f * static_cast<float>(i - 3)) * u : c.height - 122.0f * u;
        const float x = (list3 ? (58.0f - 18.0f * static_cast<float>(i - 3)) * u : 0.5f * (c.width - w)) + (in - 1.0f) * 0.7f * c.width;
        const int first = list.VtxBuffer.Size;
        const ImU32 color = i == 1 ? hud::kInk : i == 3 ? hud::kOrange : i == 4 ? hud::kRed : i == 5 ? hud::kTeal : hud::kPaper;
        c.slab(x + 7.0f * u, y + 8.0f * u, w, h, hud::withAlpha(hud::kInk, 0.55f));
        c.slab(x - 5.0f * u, y - 5.0f * u, w + 10.0f * u, h + 10.0f * u, i == 1 ? hud::kPaper : hud::kInk);
        c.slab(x, y, w, h, color);
        c.text(x + 0.5f * w, y + 0.5f * (h - size), size, i == 1 ? hud::kPaper : list3 && i != 5 ? hud::kPaper : hud::kInk, caption.text, hud::Canvas::Align::Center);
        c.transform(first, {0.0f, 0.0f}, {0.0f, 0.0f}, 1.0f, out);
    }

    const char* skip = "[SPACE] SKIP";
    c.keyLine(c.width - 44.0f * u - c.keyLineWidth(skip, 20.0f * u), 48.0f * u, 20.0f * u, hud::kPaper, skip);
}

} // namespace park
