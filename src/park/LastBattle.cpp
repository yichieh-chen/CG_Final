#include "park/LastBattle.h"

#include "app/Audio.h"
#include "game/AimBot.h"
#include "game/BonusView.h"
#include "game/GunView.h"
#include "render/ParticleSystem.h"
#include "render/Water.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace park;

namespace {

constexpr int kCars = 4;
constexpr float kBossRadius = 13.0f;
constexpr float kWeakSpotRadius = 7.0f;
constexpr float kEndDistance = 88.0f; // of the last view: the arms reach far
constexpr float kWarnTime = 40.0f; // seconds before the dragon gets away
const glm::vec3 kInkColor(0.45f, 0.06f, 0.85f);

struct Tuning {
    float health; // of the dragon: damage on its weak spots
    float seconds;
    float armour; // times what a train can take in a round of the arcade
    float charge; // seconds in which the meter fills by itself
    int bomb;     // bullets for one of them
    float mend;   // how fast the world runs while the rails are broken
};
constexpr std::array<Tuning, 4> kTuning{{{30.0f, 260.0f, 1.6f, 20.0f, 1, 0.6f}, {47.0f, 220.0f, 0.78f, 24.0f, 3, 0.77f}, {60.0f, 197.0f, 0.62f, 30.0f, 4, 0.87f}, {74.0f, 165.0f, 0.5f, 34.0f, 6, 1.0f}}};

const Tuning& tuningOf(Difficulty difficulty) { return kTuning[static_cast<size_t>(difficulty)]; }

} // namespace

LastBattle::LastBattle(const World& world) : m_rules(world) {}

void LastBattle::prepare(GameContext& context, const Route& route)
{
    stop(context);
    World& world = context.world;
    world.track.setCurveType(CurveType::BSpline);
    world.track.setPoints(route.points);
    world.buildings = buildings();
    world.train.setCarCount(kCars);
    world.train.usePhysics = false;
    world.train.useArcLength = true;
    world.train.lean = world.train.boost = 0.0f;
    world.train.place(world.track, 0.0f);
    world.train.running = true;
    world.weather.goTo(Weather::Mood::Storm);
    context.audio.setMusic(Audio::Music::Boss);
    m_rules.start(world, 1); // sets the speed and learns the hills
    m_rules.takeEvents();
    m_camera.reset(Turret::pivot(m_rules.gunCar()), m_rules.gunCar());
    m_state = State::Ready;
}

void LastBattle::begin(GameContext& context, const Setup& setup)
{
    m_setup = setup;
    World& world = context.world;
    const Tuning& tuning = tuningOf(setup.difficulty);
    m_boss.stop(context);
    m_boss = BossFight();
    m_rules.start(world, setup.seed, setup.difficulty);
    m_rules.fightBoss(tuning.seconds, tuning.armour * (setup.help ? 1.33f : 1.0f), 0.02f);
    m_rescue.start(setup.restored, setup.seed - 1); // after a defeat another one begins
    m_boss.start(context, tuning.health, true);
    m_boss.rules().hardenBombs(tuning.bomb);
    m_camera.reset(Turret::pivot(m_rules.gunCar()), m_rules.gunCar());
    m_popups.clear();
    m_callout = {};
    m_catch = {};
    m_head.reset();
    m_time = m_endTime = m_endingTime = m_hitMarker = m_damageFlash = 0.0f;
    m_shots = m_falls = m_bombHits = 0;
    m_escaped = false;
    m_mendStart = -1.0f;
    m_state = State::Fighting;
}

void LastBattle::stop(GameContext& context)
{
    World& world = context.world;
    m_boss.stop(context);
    m_state = State::Off;
    world.buildings.clear();
    world.gapBegin = world.gapEnd = 0.0f;
    world.train.boost = 0.0f;
    world.train.setCarCount(2);
    world.dynamicMeshes.clear();
}

float LastBattle::quality() const { return glm::clamp(0.4f + 0.7f * m_rules.health(), 0.0f, 1.0f); }

void LastBattle::update(GameContext& context, Fx& fx, const GameInput& input, float playerDt, float dt)
{
    World& world = context.world;
    if (m_state != State::Fighting && m_state != State::Finishing) {
        if (m_state != State::Off)
            m_rules.updateCars(world); // the gun still stands there
        return;
    }
    m_time += playerDt;
    m_aim = input.aim.direction;
    Rescue::Scene scene{context, fx, m_boss, m_rules};

    if (m_boss.active())
        updateBoss(context, fx, input, dt);
    m_rules.step(world, context.water.settings, input, link(context), dt);
    if (m_state == State::Fighting) {
        const float before = m_rescue.meter();
        if (!m_rules.ending())
            m_rescue.charge(dt / tuningOf(m_setup.difficulty).charge);
        if (before < 1.0f && m_rescue.ready())
            fx.sound(Sound::Pickup);
        if (input.action && !m_rules.ending())
            m_rescue.call();
        m_rescue.update(scene, dt);
        if (m_rules.dashing())
            fx.speedLines(0.9f);
        if (m_boss.active() && m_boss.healthFraction() <= 0.0f)
            finishingBlow(context, fx);
    } else {
        m_endTime += dt;
        world.flock.scare(m_endEye, 70.0f); // no gull in front of the last picture
        m_rescue.salute(scene, m_endTime, dt);
        if (!m_boss.active())
            m_state = State::Won;
    }
    m_endingTime = m_rules.ending() ? m_endingTime + playerDt : 0.0f;
    playEvents(context, fx);
    if (m_state == State::Fighting && m_rules.act() == SeaTrainRules::Act::Results) {
        m_escaped = m_rules.outcome() == SeaTrainRules::Outcome::Escaped;
        m_boss.stop(context); // it has dived; the rails are whole again
        m_state = State::Lost;
    }

    m_hitMarker = std::max(m_hitMarker - 4.0f * playerDt, 0.0f);
    m_damageFlash = std::max(m_damageFlash - 2.0f * playerDt, 0.0f);
    for (SeaTrainHud::Popup& p : m_popups)
        p.age += playerDt;
    m_popups.erase(std::remove_if(m_popups.begin(), m_popups.end(), [](const SeaTrainHud::Popup& p) { return p.age >= SeaTrainHud::kPopupLife; }), m_popups.end());
    m_callout.age += playerDt;
    m_catch.age += playerDt;
    if (m_state == State::Fighting)
        m_camera.update(Turret::pivot(m_rules.gunCar()), m_rules.gunCar(), m_aim, m_rules.terrain(), m_boss.active() && m_boss.capturingMouse(), playerDt, m_boss.focus(),
                        ChaseCamera::passage(world, m_rules.terrain()), ChaseCamera::railsAround(world));
}

void LastBattle::updateBoss(GameContext& context, Fx& fx, const GameInput& input, float dt)
{
    if (m_rules.ending() && m_state == State::Fighting)
        m_boss.retreat();
    m_dragon = m_boss.logic().home();
    const BossFight::StepResult result = m_boss.update(context, m_rules.terrain(), input, dt);
    const glm::vec3 engine = m_rules.cars().front().center;
    if (result.trainFell) {
        const float before = m_rules.health();
        m_rules.trainFell(engine);
        const bool free = ++m_falls == 1 && m_setup.difficulty < Difficulty::Hard;
        if (free) // the first time costs nothing
            m_rules.mend(before - m_rules.health());
        m_rules.updateCars(context.world);
        m_camera.reset(Turret::pivot(m_rules.gunCar()), m_rules.gunCar());
        fx.flash({0.85f, 0.04f, 0.1f}, 0.5f); // while the train is put back on the rails
        fx.shake(0.8f);
        m_callout = {"OFF THE RAILS!", free ? "This one was free. Next time drag the glowing point back." : "Drag the glowing point back in time.", false, 0.0f};
    }
    if (m_boss.trackBroken() && !m_rules.ending())
        fx.slowMotion(tuningOf(m_setup.difficulty).mend, 0.1f); // more time for the hand
    if (result.trackRepaired) {
        m_rules.trackRepaired(engine);
        m_rescue.charge(0.08f);
    }
    for (const glm::vec3& p : result.bombHits) {
        const float before = m_rules.health();
        m_rules.bombHit(p);
        if (++m_bombHits == 1 && m_setup.difficulty < Difficulty::Hard) {
            m_rules.mend(before - m_rules.health());
            m_callout = {"INK BOMB!", "This one was free. Next time press SHIFT and dash away.", false, 0.0f};
        }
        fx.shake(0.45f);
    }
    if (result.newPhase) {
        const bool last = m_boss.logic().phase() == 2;
        m_callout = {last ? "IT IS FURIOUS!" : "IT IS ANGRY!", last ? "Now it opens whirlpools!" : "Now it spits ink bombs!", false, 0.0f};
        fx.shake(0.5f);
    }
    if (result.tornLoose)
        m_callout = {"TORN LOOSE!", "The dash was stronger than the whirlpool.", true, 0.0f};
}

// The last hit. The picture stands still, then all rides fire while the dragon sinks.
void LastBattle::finishingBlow(GameContext& context, Fx& fx)
{
    m_state = State::Finishing;
    m_endTime = 0.0f;
    m_popups.clear();
    const glm::vec3 head = m_head.value_or(m_dragon + glm::vec3(0.0f, 20.0f, 0.0f));
    // From where the train is, but closer, and with nothing in between.
    const glm::vec3 train = m_rules.cars().back().center;
    const float first = std::atan2(train.x - m_dragon.x, train.z - m_dragon.z);
    m_endEye = m_dragon + glm::vec3(kEndDistance * std::sin(first), 40.0f, kEndDistance * std::cos(first));
    for (const float turn : {0.0f, 0.4f, -0.4f, 0.8f, -0.8f, 1.2f, -1.2f, 1.7f, -1.7f}) {
        const glm::vec3 eye = m_dragon + glm::vec3(kEndDistance * std::sin(first + turn), 40.0f, kEndDistance * std::cos(first + turn));
        const std::vector<glm::vec3> rails = [&] {
            std::vector<glm::vec3> points;
            for (float s = 0.0f; s < context.world.track.length(); s += 5.0f)
                points.push_back(context.world.track.frameAt(s).position);
            return points;
        }();
        const bool free = std::none_of(rails.begin(), rails.end(), [&eye](const glm::vec3& p) { return glm::distance(p, eye) < 11.0f; });
        if (free && m_rules.terrain().height(eye.x, eye.z) < eye.y - 8.0f && m_rules.terrain().clearLine(eye, head)) {
            m_endEye = eye;
            break;
        }
    }
    fx.slowMotion(0.12f, 1.5f);
    fx.hitStop(0.18f);
    fx.impact(0.22f);
    fx.shake(1.0f);
    fx.word("KA-BOOM!", head + glm::vec3(0.0f, 26.0f, 0.0f), hud::kRed, 1.7f);
    fx.explosion(head, 6.0f);
    fx.shatter(head, 8.0f, 160, {1.0f, 0.62f, 0.08f}, 1.4f);
    fx.sound(Sound::Explosion);
    fx.sound(Sound::TrackBreak, 0.8f);
}

Shot LastBattle::endShot() const
{
    Shot shot;
    shot.eye = m_endEye;
    const glm::vec3 away = shot.eye - m_dragon;
    const float back = 1.0f + 0.05f * std::min(m_endTime, 6.0f);
    shot.eye = m_dragon + glm::vec3(back * away.x, away.y + 1.5f * std::min(m_endTime, 6.0f), back * away.z);
    shot.target = m_dragon + glm::vec3(0.0f, 21.0f, 0.0f);
    shot.fov = 0.86f;
    shot.follow = 5.0f;
    return shot;
}

SeaTrainRules::BossLink LastBattle::link(GameContext& context)
{
    m_head.reset();
    SeaTrainRules::BossLink link;
    if (!m_boss.active())
        return link;
    m_head = glm::vec3(m_boss.logic().headTransform() * glm::vec4(0.0f, 19.0f, 4.0f, 1.0f));
    link.hit = [this, &context](const glm::vec3& p, float radius, float damage) {
        const size_t bombs = m_boss.bombs().size();
        const bool beating = m_boss.logic().vortex().beating();
        const bool open = m_boss.logic().weakSpotsOpen();
        const int points = m_boss.hit(context, p, radius, damage);
        if (beating && !m_boss.logic().vortex().beating()) {
            m_callout = {"HEART BURST!", "The train is free again.", true, 0.0f};
            context.audio.play(Sound::PowerUp);
            m_rescue.charge(0.1f);
        } else if (m_boss.bombs().size() < bombs) {
            m_rescue.charge(0.03f);
        } else if (points > 0) {
            m_rescue.charge(open ? 0.004f : 0.0012f);
        }
        return points;
    };
    link.holdFire = m_boss.capturingMouse();
    link.dying = m_boss.healthFraction() <= 0.0f;
    link.weak = !m_boss.trackBroken() && m_boss.hint();
    link.center = link.weak ? m_boss.hint() : m_head;
    link.radius = link.weak ? kWeakSpotRadius : kBossRadius;
    for (const InkBombs::Bomb& bomb : m_boss.bombs())
        link.threats.push_back(bomb.motion);
    const Vortex& vortex = m_boss.logic().vortex();
    if (vortex.beating())
        link.heart = vortex.heart();
    link.heldFor = vortex.heldFor();
    return link;
}

void LastBattle::popup(const glm::vec3& position, int points)
{
    for (SeaTrainHud::Popup& p : m_popups) {
        if (p.age < 0.6f && glm::distance(p.position, position) < 14.0f) { // quick hits add up in one number
            p.points += points;
            p.age = std::min(p.age, 0.15f);
            p.doubled = m_rules.doubleScore();
            return;
        }
    }
    m_popups.push_back({position, points, 0.0f, m_rules.doubleScore()});
}

void LastBattle::playEvents(GameContext& context, Fx& fx)
{
    using Type = SeaTrainRules::Event::Type;
    for (const SeaTrainRules::Event& event : m_rules.takeEvents()) {
        const glm::vec3& p = event.position;
        if (event.points > 0 && m_state == State::Fighting)
            popup(p + glm::vec3(0.0f, 4.0f, 0.0f), event.points);
        if (gunview::playEvent(context, m_rules, event, m_shots))
            continue;
        switch (event.type) {
        case Type::TreasureTaken:
            fx.shatter(p, 2.0f, 40, {1.0f, 0.62f, 0.08f});
            fx.soundAt(Sound::Pickup, p);
            m_hitMarker = 1.0f;
            break;
        case Type::TrainHit:
            fx.shatter(p, 2.4f, 45, kInkColor);
            fx.explosion(p, 1.4f);
            fx.soundAt(Sound::Explosion, p);
            m_damageFlash = 1.0f;
            break;
        case Type::TrainFell:
            m_damageFlash = 1.0f;
            break;
        case Type::BonusCame:
            bonusview::appear(context, event.bonus, p);
            break;
        case Type::BonusTaken:
            bonusview::burst(context, event.bonus, p);
            m_catch = {event.bonus, p, 0.0f};
            m_hitMarker = 1.0f;
            break;
        case Type::BonusGone:
            bonusview::sink(context, p);
            break;
        case Type::Dash:
            fx.sound(Sound::Whistle, 0.8f);
            break;
        case Type::BossHit:
        case Type::TrackRepaired:
            m_hitMarker = 1.0f;
            break;
        default:
            break;
        }
    }
}

void LastBattle::addProps(World& world, float playerTime) const
{
    if (m_state == State::Off)
        return;
    gunview::addGun(world, m_rules);
    if (m_state != State::Fighting && m_state != State::Finishing)
        return;
    gunview::addShots(world, m_rules, m_shots);
    m_boss.addInk(world.ink, playerTime);
    for (const SeaTrainRules::Treasure& treasure : m_rules.treasures()) {
        const float grow = SeaTrainRules::kTreasureScale * std::min(treasure.age / 0.3f, 1.0f);
        const Frame frame = world.track.frameAtParam(treasure.param);
        glm::mat4 m = frame.matrix();
        m[3] = glm::vec4(treasure.position, 1.0f);
        Prop chest;
        chest.model = ModelId::Treasure;
        chest.transform = glm::scale(glm::rotate(m, 2.2f * treasure.age, glm::vec3(0.0f, 1.0f, 0.0f)), glm::vec3(std::max(grow, 0.01f)));
        world.props.push_back(chest);
    }
    bonusview::addProps(world, m_rules.bonuses(), Turret::pivot(m_rules.gunCar()));
    bonusview::addCatch(world, m_catch.kind, m_catch.position, m_catch.age);
    m_rescue.addProps(world, m_boss);
}

void LastBattle::drawHud(const hud::Canvas& c, const PassView& view, float width, float height, bool paused)
{
    if (m_state != State::Fighting)
        return;
    SeaTrainHud::State state(m_rules, view, m_popups);
    state.park = true;
    state.aimDirection = m_aim;
    if (m_boss.active()) {
        state.bossHealth = m_boss.healthFraction();
        state.bossHint = m_boss.hint();
        state.bossFocus = m_boss.focus();
        state.trackBroken = m_boss.trackBroken();
        state.heartHealth = m_boss.logic().vortex().health();
    }
    state.hitMarker = m_hitMarker;
    state.damageFlash = m_damageFlash;
    state.time = m_time;
    m_callout.aside = state.trackBroken; // nothing may cover the glowing point
    state.callout = m_rescue.cryAge() > 1.6f ? &m_callout : nullptr;
    state.caught = &m_catch;
    state.endingTime = m_endingTime;
    state.paused = paused;
    m_hud.draw(state, m_setup.difficulty, width, height);
    if (!paused && !m_rules.ending())
        drawHelp(c);
}

// The meter of the rides, the strip when one of them comes, and the time that is left.
void LastBattle::drawHelp(const hud::Canvas& c) const
{
    using hud::Canvas;
    constexpr const char* kNames[] = {"ROCKET RANGE", "PIRATE SHIP", "FERRIS WHEEL", "RUNAWAY COASTER", "GHOST HOUSE", "INK CIRCLE", ""};
    constexpr ImU32 kColors[] = {hud::kRed, hud::kOrange, hud::kPink, hud::kBlue, hud::kViolet, hud::kTeal, hud::kPaper} /* as on the map */;
    const float u = c.u;
    const auto i = static_cast<size_t>(m_rescue.next());
    const float right = c.width - 34.0f * u, bottom = c.height - 34.0f * u;
    const float w = 290.0f * u;
    const bool ready = m_rescue.ready() || m_rescue.waiting();
    const float beat = ready ? 0.5f + 0.5f * std::sin(9.0f * m_time) : 0.0f;
    c.text(right, bottom - 92.0f * u, 22.0f * u, ready ? kColors[i] : hud::kPaper, kNames[i], Canvas::Align::Right);
    c.bar(right - w, bottom - 66.0f * u, w, 24.0f * u, m_rescue.meter(), ready && beat > 0.5f ? hud::kPaper : kColors[i], 0);
    if (m_rescue.waiting()) {
        c.text(right, bottom - 29.0f * u, 19.0f * u, hud::kPaper, "WAITS FOR THE DRAGON", Canvas::Align::Right);
    } else if (ready) {
        const char* key = "[SPACE] call it!";
        c.keyLine(right - c.keyLineWidth(key, 24.0f * u), bottom - 18.0f * u, 24.0f * u, hud::kPaper, key, m_time);
        if (m_rescue.calls() < 2) // what this is
            c.text(right, bottom - 122.0f * u, 18.0f * u, hud::kPaper, Rescue::deed(m_rescue.next()), Canvas::Align::Right);
    } else {
        c.text(right, bottom - 29.0f * u, 17.0f * u, hud::kPaper, "THE NEXT HELP", Canvas::Align::Right);
    }
    if (m_rescue.shields() > 0) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "GUARDS  %d", m_rescue.shields());
        c.text(324.0f * u, bottom - 92.0f * u, 22.0f * u, hud::kPink, buffer, Canvas::Align::Right);
    }

    // What to do now, and with which key. At the bottom, where it hides neither the dragon nor a callout.
    const bool mending = m_boss.trackBroken();
    const char* line = !m_boss.active() ? nullptr
                     : mending ? "[DRAG] pull the glowing point to the rails"
                     : m_rules.heart() ? "[MOUSE] shoot the red heart, or dash: [SHIFT]"
                     : !m_rules.threats().empty() ? "[SHIFT] dash away from the ink bombs"
                     : m_boss.hint() ? "[MOUSE] its mouth is open: shoot into it!"
                     : ready ? "[SPACE] call your ride to help!"
                     : m_time < 12.0f ? "[MOUSE] hold the button and shoot the dragon"
                                      : nullptr;
    if (line) {
        const float size = 25.0f * u, wide = c.keyLineWidth(line, size) + 52.0f * u, x = 0.5f * (c.width - wide), y = c.height - 62.0f * u;
        c.slab(x - 4.0f * u, y - 4.0f * u, wide + 8.0f * u, 48.0f * u, hud::kInk);
        c.slab(x, y, wide, 40.0f * u, hud::kDark);
        c.keyLine(x + 26.0f * u, y + 20.0f * u, size, hud::kPaper, line, m_time);
    }

    const float left = m_rules.bossTime() - m_rules.actTime();
    if (left < kWarnTime) {
        char buffer[48];
        std::snprintf(buffer, sizeof(buffer), "IT GETS AWAY IN %d", std::max(static_cast<int>(std::ceil(left)), 0));
        c.text(0.5f * c.width + 250.0f * u, 42.0f * u, 24.0f * u, left < 15.0f && std::sin(10.0f * m_time) > 0.0f ? hud::kRed : hud::kGold, buffer);
    }

    // Slides through in the colour of the ride.
    constexpr float kStrip = 1.6f; // seconds
    const float t = m_rescue.cryAge() / kStrip;
    if (t >= 1.0f)
        return;
    const auto k = static_cast<size_t>(m_rescue.last());
    const float in = hud::easeOutBack(std::min(t / 0.16f, 1.0f)), out = std::max((t - 0.84f) / 0.16f, 0.0f);
    const float x = (in - 1.0f + out * out) * c.width, y = 74.0f * u, h = 58.0f * u; // above the head of the dragon
    c.slab(x - 60.0f * u, y - 6.0f * u, c.width + 120.0f * u, h + 12.0f * u, hud::kInk);
    c.slab(x - 60.0f * u, y, c.width + 120.0f * u, h, kColors[k]);
    c.text(x + 0.48f * c.width, y + 5.0f * u, 46.0f * u, hud::kPaper, Rescue::cry(m_rescue.last()), Canvas::Align::Right);
    c.text(x + 0.51f * c.width, y + 19.0f * u, 23.0f * u, hud::kPaper, Rescue::deed(m_rescue.last()));
}

GameInput LastBattle::autoplay()
{
    if (m_state != State::Fighting)
        return {};
    GameInput input;
    const glm::vec3 eye = m_camera.eye();
    if (m_boss.active() && m_boss.trackBroken()) { // drags the point back at the pace of a person
        constexpr float kNotice = 1.2f;
        constexpr float kDrag = 1.5f;
        if (m_mendStart < 0.0f)
            m_mendStart = m_time;
        const float t = m_time - m_mendStart;
        const glm::vec3 broken = m_boss.logic().brokenPoint();
        if (t <= kNotice || !m_boss.logic().dragging())
            m_mendFrom = broken;
        if (t > kNotice + 0.2f && !m_boss.logic().dragging())
            m_mendStart = m_time - kNotice + 0.09f; // it has slipped
        const glm::vec3 target = t > kNotice ? glm::mix(m_mendFrom, m_boss.logic().repairTarget(), std::min((t - kNotice) / kDrag, 1.0f)) : broken;
        input.aim = {eye, glm::normalize(target - eye)};
        input.fire = t > kNotice - 0.1f;
        input.firePressed = input.fire && t <= kNotice;
    } else {
        m_mendStart = -1.0f;
        const bool weak = m_boss.active() && m_boss.hint();
        input = aimBotInput(m_rules, eye, weak ? m_boss.hint() : m_head);
    }
    input.action = m_rescue.ready() && m_boss.logic().up() && !m_boss.logic().weakSpotsOpen();
    return input;
}
