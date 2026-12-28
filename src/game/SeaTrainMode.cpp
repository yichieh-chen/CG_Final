#include "game/SeaTrainMode.h"

#include "app/Audio.h"
#include "core/Models.h"
#include "game/AimBot.h"
#include "game/BonusView.h"
#include "game/FishView.h"
#include "game/HintPlate.h"
#include "game/HudCanvas.h"
#include "game/InkDrops.h"
#include "render/ParticleSystem.h"
#include "render/PostProcess.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace {

constexpr glm::vec3 kMonsterColor{0.27f, 0.08f, 0.55f};
constexpr glm::vec3 kInkColor{0.45f, 0.06f, 0.85f};
constexpr glm::vec3 kTracerColor{1.0f, 0.62f, 0.16f};
constexpr glm::vec3 kCaseColor{0.95f, 0.55f, 0.12f};
constexpr float kBossRadius = 13.0f;
constexpr float kWeakSpotRadius = 7.0f;
constexpr glm::vec3 kTitleTarget{0.0f, 26.0f, 0.0f};

SeaTrainHud::Callout bonusCallout(Bonuses::Kind kind)
{
    char detail[64];
    switch (kind) {
    case Bonuses::Kind::Repair:
        return {"REPAIR KIT!", "The train gets a quarter of its health back", true, 0.0f};
    case Bonuses::Kind::Spread:
        std::snprintf(detail, sizeof(detail), "Three bullets at once for %.0f seconds", static_cast<double>(Bonuses::kSpreadTime));
        return {"SPREAD SHOT!", detail, true, 0.0f};
    case Bonuses::Kind::Double:
        break;
    }
    std::snprintf(detail, sizeof(detail), "Every point counts twice for %.0f seconds", static_cast<double>(Bonuses::kDoubleTime));
    return {"DOUBLE SCORE!", detail, true, 0.0f};
}

} // namespace

SeaTrainMode::SeaTrainMode(const World& world, std::string scoreFile) : m_rules(world), m_best(std::move(scoreFile)), m_park(world)
{
}

void SeaTrainMode::enter(GameContext& context)
{
    World& world = context.world;
    m_saved = Saved{world.track.points(), world.track.revision(), world.track.curveType(), world.train, world.weather.mood()};
    m_wantsToLeave = m_wantsToQuit = m_wantsTour = false;
    showTitle(context);
}

void SeaTrainMode::playPark(GameContext& context, std::optional<park::RideId> ride)
{
    m_boss.stop(context);
    m_title = m_paused = m_restart = m_toTitle = m_toPark = m_settingsOpen = false;
    m_inPark = true;
    context.particles.clear();
    context.water.calm();
    context.post.dashStrength = 0.0f;
    m_park.setDifficulty(m_difficulty);
    if (ride)
        m_park.enterRide(context, *ride);
    else
        m_park.enter(context);
}

void SeaTrainMode::play(GameContext& context, Difficulty difficulty)
{
    m_difficulty = difficulty;
    startRound(context);
}

void SeaTrainMode::playAct(GameContext& context, SeaTrainRules::Act act)
{
    m_boss.stop(context);
    m_boss = BossFight();
    m_bossHead.reset();
    m_aim = glm::vec3(0.0f, 0.0f, 1.0f);
    m_shots = m_step = 0;
    m_hurtSoundIn = 0.0f;
    m_mendStart = -1.0f;
    const std::uint32_t round = std::exchange(m_round, 0u);
    const Difficulty difficulty = std::exchange(m_difficulty, Difficulty::Normal);
    startRound(context);
    m_round = round;
    m_difficulty = difficulty;
    if (act == SeaTrainRules::Act::Treasure)
        return;
    m_rules.skipTo(act);
    playEvents(context);
}

void SeaTrainMode::prepareTrain(World& world) const
{
    world.train.setCarCount(std::max(world.train.carCount(), 2)); // the gun needs the caboose
    world.train.usePhysics = false;
    world.train.useArcLength = true;
    world.train.running = true;
}

// The train goes round without a round being played.
void SeaTrainMode::showTitle(GameContext& context)
{
    World& world = context.world;
    if (std::exchange(m_inPark, false)) {
        m_park.leave(context);
        restoreTrack(world);
        if (m_saved)
            world.train = m_saved->train;
    }
    m_boss.stop(context);
    prepareTrain(world);
    world.train.boost = 0.0f;
    world.ink.clear(); // of the round before, or of the show in the editor
    world.gapBegin = world.gapEnd = 0.0f;
    world.weather.jumpTo(Weather::Mood::Dusk); // the lighthouses are lit
    m_title = true;
    m_paused = m_restart = m_toTitle = m_settingsOpen = false;
    m_time = 0.0f;
    // The train begins a little before the stretch in front of the camera and comes into view at once.
    const glm::vec3 eye = titleView(1.0f).eye;
    const glm::vec3 front = glm::mix(eye, kTitleTarget, 0.5f);
    float nearest = 0.0f;
    for (float s = 0.0f; s < world.track.length(); s += 5.0f) {
        if (glm::distance(world.track.frameAt(s).position, front) < glm::distance(world.track.frameAt(nearest).position, front))
            nearest = s;
    }
    world.train.place(world.track, nearest - 70.0f);
    context.post.dashStrength = 0.0f;
    context.particles.clear();
    context.water.calm();
    context.audio.setMusic(Audio::Music::Calm);
}

void SeaTrainMode::startRound(GameContext& context)
{
    World& world = context.world;
    m_boss.stop(context);
    prepareTrain(world);
    world.train.place(world.track, 0.0f);
    world.weather.jumpTo(Weather::Mood::Sunset);
    m_rules.start(world, ++m_round, m_difficulty);
    m_camera.reset(Turret::pivot(m_rules.gunCar()), m_rules.gunCar());
    m_popups.clear();
    m_callout = {};
    m_catch = {};
    m_hitMarker = m_damageFlash = 0.0f;
    m_time = 0.0f;
    m_title = m_paused = m_restart = m_toTitle = m_newBest = m_autoplayed = false;
    m_hints.startRound();
    context.particles.clear();
    context.water.calm(); // the wave of the last round
    playEvents(context);
    world.props.clear();
    world.dynamicMeshes.clear();
    addProps(world);
}

void SeaTrainMode::restoreTrack(World& world)
{
    if (!m_saved || world.track.revision() == m_saved->trackRevision)
        return;
    world.track.setCurveType(m_saved->curveType);
    world.track.setPoints(m_saved->points);
    m_saved->trackRevision = world.track.revision();
}

void SeaTrainMode::leave(GameContext& context)
{
    if (std::exchange(m_inPark, false))
        m_park.leave(context);
    m_boss.stop(context);
    World& world = context.world;
    world.props.clear();
    world.dynamicMeshes.clear();
    world.ink.clear();
    world.gapBegin = world.gapEnd = 0.0f;
    if (m_saved) {
        restoreTrack(world);
        world.train = m_saved->train;
        world.weather.jumpTo(m_saved->mood);
        m_saved.reset();
    }
    context.post.dashStrength = 0.0f;
    context.particles.clear();
    context.water.calm();
    context.audio.setMusic(Audio::Music::None);
    m_title = m_paused = m_settingsOpen = false;
}

void SeaTrainMode::setPaused(bool paused)
{
    if (m_inPark) {
        m_park.setPaused(paused);
        return;
    }
    if (!m_settingsOpen) // which one leaves first
        m_paused = paused && !m_title && m_rules.act() != SeaTrainRules::Act::Results;
}

bool SeaTrainMode::goBack()
{
    if (m_inPark) {
        m_park.goBack();
        return true;
    }
    if (m_settingsOpen) {
        m_settingsOpen = false;
        return true;
    }
    if (m_title)
        return false;
    if (m_rules.act() == SeaTrainRules::Act::Results)
        m_toTitle = true;
    else
        setPaused(!m_paused);
    return true;
}

// Drifts to and fro in front of the evening sun.
PassView SeaTrainMode::titleView(float aspect) const
{
    const float yaw = 3.35f + 0.22f * std::sin(0.11f * m_time);
    const glm::vec3 back(std::sin(yaw), 0.0f, std::cos(yaw));
    const glm::vec3 side(back.z, 0.0f, -back.x);
    const glm::vec3 target = kTitleTarget - 42.0f * side; // leaves room for the lettering
    PassView view;
    view.eye = target + 168.0f * back + glm::vec3(0.0f, 14.0f, 0.0f);
    view.view = glm::lookAt(view.eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
    view.projection = glm::perspective(0.87f, aspect, 0.5f, 1500.0f);
    return view;
}

void SeaTrainMode::update(GameContext& context, const GameInput& input, float dt)
{
    if (m_toTitle || (m_inPark && m_park.wantsTitle()))
        showTitle(context);
    if (m_toPark)
        playPark(context);
    if (m_inPark) {
        m_park.update(context, input, dt);
        return;
    }
    if (m_restart)
        startRound(context);
    if (m_paused)
        return;
    World& world = context.world;
    m_time += dt;
    if (m_title) {
        m_rules.updateCars(world);
        world.props.clear();
        world.dynamicMeshes.clear();
        addGun(world);
        return;
    }
    m_hurtSoundIn -= dt;
    m_step += context.tick;
    m_aim = input.aim.direction;
    world.props.clear();
    world.dynamicMeshes.clear();

    if (m_boss.active())
        updateBoss(context, input, dt);
    m_rules.step(world, context.water.settings, input, bossLink(context), dt);
    m_endingTime = m_rules.ending() ? m_endingTime + dt : 0.0f;

    m_hitMarker = std::max(m_hitMarker - 4.0f * dt, 0.0f);
    m_damageFlash = std::max(m_damageFlash - 2.0f * dt, 0.0f);
    for (SeaTrainHud::Popup& p : m_popups)
        p.age += dt;
    m_popups.erase(std::remove_if(m_popups.begin(), m_popups.end(), [](const SeaTrainHud::Popup& p) { return p.age >= SeaTrainHud::kPopupLife; }), m_popups.end());

    m_callout.age += dt;
    m_catch.age += dt;
    playEvents(context);
    updateHints(context.settings, input, dt);
    if (context.tick)
        emitTrails(context);
    addProps(world);

    const float dash = m_rules.dashing() ? 1.0f : 0.0f;
    context.post.dashStrength += (dash - context.post.dashStrength) * std::min(6.0f * dt, 1.0f);
    m_camera.update(Turret::pivot(m_rules.gunCar()), m_rules.gunCar(), m_aim, m_rules.terrain(), m_boss.active() && m_boss.capturingMouse(), dt, m_boss.focus(),
                    ChaseCamera::passage(world, m_rules.terrain()), ChaseCamera::railsAround(world));
}

void SeaTrainMode::updateBoss(GameContext& context, const GameInput& input, float dt)
{
    if (m_rules.act() == SeaTrainRules::Act::Results) { // it outlasted the player
        m_boss.stop(context);
        return;
    }
    if (m_rules.ending()) // it does not vanish in front of the player when the results come
        m_boss.retreat();
    const BossFight::StepResult result = m_boss.update(context, m_rules.terrain(), input, dt);
    const glm::vec3 engine = m_rules.cars().front().center;
    if (result.trainFell) {
        m_rules.trainFell(engine);
        m_rules.updateCars(context.world);
        m_camera.reset(Turret::pivot(m_rules.gunCar()), m_rules.gunCar());
    }
    if (result.trackRepaired)
        m_rules.trackRepaired(engine);
    for (const glm::vec3& p : result.bombHits)
        m_rules.bombHit(p);
    if (result.newPhase) {
        const bool last = m_boss.logic().phase() == 2;
        m_callout = {last ? "IT IS FURIOUS!" : "IT IS ANGRY!", last ? "Now it opens whirlpools!" : "Now it spits ink bombs!", false, 0.0f};
    }
    if (result.tornLoose)
        m_callout = {"TORN LOOSE!", "The dash was stronger than the whirlpool.", true, 0.0f};
    if (result.defeated)
        m_rules.bossDefeated();
}

SeaTrainRules::BossLink SeaTrainMode::bossLink(GameContext& context)
{
    m_bossHead.reset();
    SeaTrainRules::BossLink link;
    if (!m_boss.active())
        return link;
    for (const Prop& prop : context.world.props) {
        if (prop.model == ModelId::BossHead)
            m_bossHead = glm::vec3(prop.transform * glm::vec4(0.0f, 19.0f, 4.0f, 1.0f));
    }
    link.hit = [this, &context](const glm::vec3& p, float radius, float damage) {
        const size_t bombs = m_boss.bombs().size();
        const Vortex& vortex = m_boss.logic().vortex();
        const bool beating = vortex.beating();
        const int points = m_boss.hit(context, p, radius, damage);
        if (beating && !vortex.beating()) {
            m_hints.learn(Hints::Kind::Whirlpool);
            m_callout = {"HEART BURST!", "The train is free again.", true, 0.0f};
            context.audio.play(Sound::PowerUp);
        } else if (m_boss.bombs().size() < bombs) {
            m_hints.learn(Hints::Kind::Bombs, 0.5f);
        }
        return points;
    };
    link.holdFire = m_boss.capturingMouse();
    link.dying = m_boss.healthFraction() <= 0.0f;
    link.weak = !m_boss.trackBroken() && m_boss.hint();
    link.center = link.weak ? m_boss.hint() : m_bossHead;
    link.radius = link.weak ? kWeakSpotRadius : kBossRadius;
    for (const InkBombs::Bomb& bomb : m_boss.bombs())
        link.threats.push_back(bomb.motion);
    const Vortex& vortex = m_boss.logic().vortex();
    if (vortex.beating())
        link.heart = vortex.heart();
    link.heldFor = vortex.heldFor();
    return link;
}

void SeaTrainMode::popup(const glm::vec3& position, int points)
{
    // Quick hits on one target add up in one number instead of covering each other.
    for (SeaTrainHud::Popup& p : m_popups) {
        if (p.age < 0.6f && glm::distance(p.position, position) < 14.0f) {
            p.points += points;
            p.age = std::min(p.age, 0.15f);
            p.doubled = m_rules.doubleScore();
            return;
        }
    }
    m_popups.push_back({position, points, 0.0f, m_rules.doubleScore()});
}

void SeaTrainMode::playEvents(GameContext& context)
{
    using Type = SeaTrainRules::Event::Type;
    ParticleSystem& particles = context.particles;
    Audio& audio = context.audio;
    const auto ripple = [&](const glm::vec3& p, float radius, float strength) { context.water.addDrop({p.x, p.z}, radius, strength); };

    for (const SeaTrainRules::Event& event : m_rules.takeEvents()) {
        const glm::vec3& p = event.position;
        m_hints.notice(event.type);
        if (event.points > 0 && event.type != Type::SchoolBeaten)
            popup(p + glm::vec3(0.0f, 4.0f, 0.0f), event.points);
        if (event.type == Type::Shot || event.type == Type::ShellExploded || event.type == Type::MonsterBeaten || event.type == Type::InkShot
            || event.type == Type::FishShot || event.type == Type::TrainHit)
            context.world.flock.scare(p);
        switch (event.type) {
        case Type::ActStarted:
            switch (m_rules.act()) {
            case SeaTrainRules::Act::Treasure:
                audio.setMusic(Audio::Music::Calm);
                audio.play(Sound::Whistle);
                break;
            case SeaTrainRules::Act::Monsters:
                audio.setMusic(Audio::Music::Battle);
                context.world.weather.goTo(Weather::Mood::Dusk);
                audio.play(Sound::Whistle);
                break;
            case SeaTrainRules::Act::Boss:
                audio.setMusic(Audio::Music::Boss);
                context.world.weather.goTo(Weather::Mood::Storm);
                m_boss.start(context, m_rules.settings().bossHealth);
                if (!m_boss.active())
                    m_rules.bossDefeated();
                break;
            case SeaTrainRules::Act::Results:
                break;
            }
            break;
        case Type::Shot:
            ++m_shots;
            particles.sparks(p, event.direction, 3);
            particles.shatter(Turret::pivot(m_rules.gunCar()) + glm::vec3(0.0f, 0.6f, 0.0f), 0.5f, 1, kCaseColor, 0.3f); // the empty case
            if (m_shots % 4 == 0)
                particles.steamPuff(p + 0.5f * event.direction, 7.0f * event.direction, 0.45f);
            audio.playAt(m_rules.spreadShot() ? Sound::FanShot : Sound::Gunshot, p, 0.7f);
            break;
        case Type::ShellSplash:
            ripple(p, 2.2f, -1.6f);
            particles.splash(p, 0.7f);
            if (m_shots % 3 == 0)
                audio.playAt(Sound::Splash, p, 0.3f);
            break;
        case Type::ShellExploded:
            particles.sparks(p, glm::vec3(0.0f, 1.0f, 0.0f), 6);
            particles.steamPuff(p, glm::vec3(0.0f, 3.0f, 0.0f), 0.6f);
            break;
        case Type::TreasureTaken:
            particles.shatter(p, 2.0f, 40, {1.0f, 0.62f, 0.08f});
            m_hitMarker = 1.0f;
            audio.playAt(Sound::Pickup, p);
            break;
        case Type::MonsterRose:
            ripple(p, 9.0f, -4.0f);
            particles.splash(p, 3.2f);
            audio.playAt(Sound::Splash, p);
            break;
        case Type::MonsterHit:
            particles.sparks(p, -event.direction, 5);
            particles.shatter(p, 1.2f, 5, kMonsterColor);
            m_hitMarker = 1.0f;
            if (m_hurtSoundIn <= 0.0f) {
                m_hurtSoundIn = 0.3f;
                audio.playAt(Sound::MonsterHurt, p);
            }
            break;
        case Type::MonsterBeaten:
            particles.explosion(p, 2.6f);
            ripple(p, 8.0f, -5.0f);
            m_hitMarker = 1.0f;
            audio.playAt(Sound::MonsterDown, p);
            break;
        case Type::InkThrown:
            particles.shatter(p, 1.2f, 10, kInkColor);
            audio.playAt(Sound::Splash, p, 0.5f);
            break;
        case Type::InkShot:
            particles.shatter(p, 2.0f, 30, kInkColor);
            particles.explosion(p, 1.0f);
            m_hitMarker = 1.0f;
            audio.playAt(Sound::Explosion, p, 0.5f);
            break;
        case Type::InkSplash:
            if (p.y < 2.0f) {
                ripple(p, 3.0f, -2.5f);
                particles.splash(p, 1.3f);
                audio.playAt(Sound::Splash, p, 0.6f);
            } else {
                particles.shatter(p, 1.5f, 24, kInkColor);
            }
            break;
        case Type::TrainHit:
            particles.shatter(p, 2.4f, 45, kInkColor);
            particles.explosion(p, 1.4f);
            m_damageFlash = 1.0f;
            audio.playAt(Sound::Explosion, p);
            break;
        case Type::SchoolCame:
            m_callout = {"FLYING FISH!", "One bullet each. Shoot all six for a bonus!", false, 0.0f};
            break;
        case Type::FishLeapt:
            fishview::leap(context, p, event.direction);
            break;
        case Type::FishDived:
            fishview::dive(context, p);
            break;
        case Type::FishShot:
            fishview::burst(context, p);
            m_hitMarker = 1.0f;
            audio.playAt(Sound::Explosion, p, 0.35f);
            break;
        case Type::FishHitTrain:
            fishview::burst(context, p);
            particles.splash(p, 0.8f);
            m_damageFlash = std::max(m_damageFlash, 0.5f);
            audio.playAt(Sound::Explosion, p, 0.6f);
            break;
        case Type::SchoolBeaten:
            m_callout = {"WHOLE SCHOOL!", "+" + std::to_string(event.points), true, 0.0f};
            audio.play(Sound::PowerUp);
            break;
        case Type::BonusCame:
            bonusview::appear(context, event.bonus, p);
            if (m_rules.bonusesSeen() == 1)
                m_callout = {"BONUS!", "Shoot it before it sinks", false, 0.0f, m_boss.active()};
            break;
        case Type::BonusTaken:
            bonusview::burst(context, event.bonus, p);
            m_callout = bonusCallout(event.bonus);
            m_callout.aside = m_boss.active();
            m_catch = {event.bonus, p, 0.0f};
            m_hitMarker = 1.0f;
            break;
        case Type::BonusGone:
            bonusview::sink(context, p);
            break;
        case Type::Dash:
            audio.play(Sound::Whistle, 0.8f);
            break;
        case Type::BossHit:
            m_hitMarker = 1.0f; // BossFight::hit() shows the rest
            break;
        case Type::TrainFell:
            m_damageFlash = 1.0f;
            break;
        case Type::TrackRepaired:
            m_hitMarker = 1.0f;
            break;
        case Type::RoundEnded: {
            m_newBest = !m_autoplayed && m_best.submit(m_rules.difficulty(), m_rules.score());
            m_popups.clear();
            const bool lost = m_rules.outcome() == SeaTrainRules::Outcome::Lost;
            if (!m_autoplayed && (!lost || m_boss.active())) { // the player has seen every act now
                context.settings.hints = false;
                m_settingsChanged = true;
            }
            if (m_rules.outcome() == SeaTrainRules::Outcome::Won)
                context.world.weather.goTo(Weather::Mood::Sunset); // the storm is over
            audio.setMusic(Audio::Music::Calm);
            audio.play(lost ? Sound::Lose : Sound::Win);
            break;
        }
        }
    }
}

void SeaTrainMode::updateHints(const Settings& settings, const GameInput& input, float dt)
{
    if (!settings.hints || m_autoplayed) {
        m_hints = {}; // turned on again, they start from the beginning
        return;
    }
    using Kind = Hints::Kind;
    const bool boss = m_boss.active();
    const std::vector<SeaTrainRules::Monster>& monsters = m_rules.monsters();
    const bool threatened = std::any_of(monsters.begin(), monsters.end(), [](const SeaTrainRules::Monster& monster) {
        return monster.state == SeaTrainRules::Monster::State::Telegraph;
    });
    m_hints.offer(Kind::Mend, boss && m_boss.trackBroken());
    m_hints.offer(Kind::Whirlpool, boss && m_boss.logic().vortex().beating());
    m_hints.offer(Kind::Bombs, boss && !m_boss.bombs().empty());
    m_hints.offer(Kind::WeakSpot, boss && !m_boss.trackBroken() && m_boss.hint());
    m_hints.offer(Kind::Ink, threatened || !m_rules.ink().empty());
    for (const Kind firstStep : {Kind::Shoot, Kind::Speed, Kind::Dash})
        m_hints.offer(firstStep, !boss); // it leaves no time for them
    m_hints.update(input, dt);
}

void SeaTrainMode::emitTrails(GameContext& context)
{
    ParticleSystem& particles = context.particles;
    if (m_step % 3 == 0) {
        for (const SeaTrainRules::Projectile& ink : m_rules.ink())
            particles.shatter(ink.motion.position, 0.8f, 1, kInkColor);
    }
    for (const FishSchool& school : m_rules.schools())
        fishview::emitTrails(context, school, m_step);
    for (const SeaTrainRules::Monster& monster : m_rules.monsters()) {
        if (monster.state == SeaTrainRules::Monster::State::Dying && monster.dissolve < 0.85f)
            particles.shatter(monster.center() - glm::vec3(0.0f, 2.0f, 0.0f), 0.8f * SeaTrainRules::kMonsterRadius, 9, kMonsterColor);
        const bool moving = monster.state == SeaTrainRules::Monster::State::Rising || monster.state == SeaTrainRules::Monster::State::Leaving;
        if (m_step % (moving ? 6 : 30) == 0)
            context.water.addDrop({monster.position.x, monster.position.z}, 7.0f, moving ? -1.6f : -0.5f);
    }
}

void SeaTrainMode::addGun(World& world) const
{
    const glm::mat4& car = m_rules.gunCar();
    world.props.push_back({ModelId::TurretBase, m_rules.turret().baseMatrix(car)});
    world.props.push_back({ModelId::TurretBarrel, m_rules.turret().barrelMatrix(car)});
    world.props.push_back({ModelId::GunBarrels, m_rules.turret().barrelsMatrix(car)});
}

void SeaTrainMode::addProps(World& world) const
{
    const auto add = [&](ModelId model, const glm::mat4& transform, const glm::vec4& tint = glm::vec4(1.0f)) -> Prop& {
        Prop prop;
        prop.model = model;
        prop.transform = transform;
        prop.tint = tint;
        world.props.push_back(prop);
        return world.props.back();
    };
    const glm::mat4 identity(1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);

    addGun(world);
    const auto pointAlong = [&](const glm::vec3& position, const glm::vec3& direction) {
        const glm::vec3 side = std::abs(direction.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : up;
        return glm::inverse(glm::lookAt(position, position - direction, side)); // +Z along the direction
    };
    const float flash = m_rules.turret().recoil();
    if (flash > 0.35f) {
        const bool fan = m_rules.spreadShot();
        const glm::vec4 hot = fan ? glm::vec4(1.0f, 2.2f, 3.4f, 1.0f) : glm::vec4(3.0f, 2.2f, 1.0f, 1.0f);
        const glm::vec4 warm = fan ? glm::vec4(0.3f, 0.9f, 3.0f, 1.0f) : glm::vec4(2.4f, 1.2f, 0.3f, 1.0f);
        const float size = flash * (0.8f + 0.35f * std::sin(2.4f * static_cast<float>(m_shots))) * (fan ? 1.35f : 1.0f);
        const glm::mat4 muzzle = pointAlong(m_rules.turret().muzzle(m_rules.gunCar()), m_rules.turret().direction(m_rules.gunCar()));
        const glm::mat4 star = glm::rotate(muzzle, 1.3f * static_cast<float>(m_shots), glm::vec3(0.0f, 0.0f, 1.0f));
        for (const float turn : {0.0f, -0.55f, 0.55f}) { // one tongue for each bullet
            if (fan || turn == 0.0f)
                add(ModelId::Marker, glm::scale(glm::translate(glm::rotate(muzzle, turn, up), {0.0f, 0.0f, 1.0f}), size * glm::vec3(0.6f, 0.6f, 2.0f)), hot).emissive = true;
        }
        add(ModelId::Marker, glm::scale(star, size * glm::vec3(1.7f, 0.3f, 0.35f)), warm).emissive = true;
        add(ModelId::Marker, glm::scale(star, size * glm::vec3(0.3f, 1.7f, 0.35f)), warm).emissive = true;
    }

    for (const SeaTrainRules::Shell& shell : m_rules.shells()) {
        const glm::mat4 m = pointAlong(shell.motion.position, glm::normalize(shell.motion.velocity));
        const glm::vec3 color = shell.fan ? 2.4f * bonusview::colorOf(Bonuses::Kind::Spread) : 2.2f * kTracerColor;
        add(ModelId::Bullet, glm::scale(m, {1.5f, 1.5f, 1.8f}), glm::vec4(color, 1.0f)).emissive = true;
    }
    world.ink.clear();
    for (const SeaTrainRules::Projectile& drop : m_rules.ink())
        ink::addDrop(world.ink, drop);
    m_boss.addInk(world.ink, m_time);

    for (const SeaTrainRules::Treasure& treasure : m_rules.treasures()) {
        const float grow = SeaTrainRules::kTreasureScale * std::min(treasure.age / 0.3f, 1.0f);
        glm::mat4 m = glm::translate(identity, treasure.position);
        if (treasure.onRails) {
            const Frame frame = world.track.frameAtParam(treasure.param);
            m = frame.matrix();
            m[3] = glm::vec4(treasure.position, 1.0f);
            m = glm::rotate(m, 2.2f * treasure.age, up);
        } else {
            m = glm::rotate(m, 0.12f * std::sin(1.3f * treasure.age), glm::vec3(0.0f, 0.0f, 1.0f));
            m = glm::rotate(m, 0.5f * treasure.age, up);
        }
        add(ModelId::Treasure, glm::scale(m, glm::vec3(std::max(grow, 0.01f))));
    }

    bonusview::addProps(world, m_rules.bonuses(), Turret::pivot(m_rules.gunCar()));
    bonusview::addCatch(world, m_catch.kind, m_catch.position, m_catch.age);

    for (const FishSchool& school : m_rules.schools())
        fishview::addProps(world, school);

    for (const SeaTrainRules::Monster& monster : m_rules.monsters()) {
        using State = SeaTrainRules::Monster::State;
        const bool angry = monster.state == State::Telegraph;
        const float swell = angry ? 1.0f + 0.07f * std::sin(26.0f * monster.timer) + 0.12f * monster.timer : 1.0f;
        glm::mat4 m = glm::translate(identity, monster.position);
        m = glm::rotate(m, monster.yaw, up);
        m = glm::rotate(m, -monster.tilt + 0.05f * std::sin(1.7f * m_time + static_cast<float>(monster.id)), glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::scale(m, SeaTrainRules::kMonsterScale * glm::vec3(swell, 2.0f - swell, swell));
        glm::vec3 tint(1.0f + 4.0f * monster.flash);
        if (angry)
            tint *= glm::mix(glm::vec3(1.0f), glm::vec3(3.2f, 0.7f, 0.5f), 0.5f + 0.5f * std::sin(20.0f * monster.timer));
        add(ModelId::SeaMonster, m, glm::vec4(tint, 1.0f)).dissolve = monster.dissolve;
    }
}

void SeaTrainMode::drawHud(const GameContext& context, float width, float height)
{
    if (m_settingsOpen) {
        const SettingsPage::Result result = m_settingsPage.draw(hud::Canvas(m_view, width, height), context.settings);
        m_settingsChanged |= result.changed;
        if (result.effectsChanged)
            context.audio.play(Sound::Gunshot);
        if (result.back)
            m_settingsOpen = false;
        return;
    }
    if (m_inPark) {
        m_park.drawHud(context, width, height);
        return;
    }
    SeaTrainHud::State state(m_rules, m_view, m_popups);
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
    state.callout = &m_callout;
    state.caught = &m_catch;
    state.endingTime = m_endingTime;
    state.best = &m_best;
    state.newBest = m_newBest;
    state.title = m_title;
    if (context.settings.qualityBy == Settings::ChosenBy::Computer)
        state.titleNote = std::string("Quality: ") + qualityName(context.settings.quality) + " (chosen for this computer)";
    state.paused = m_paused;
    const SeaTrainHud::Action action = m_hud.draw(state, m_difficulty, width, height);
    if (m_hints.shown() && !usesPointer() && !m_rules.ending())
        drawHint(hud::Canvas(m_view, width, height), *m_hints.shown(), state);
    switch (action) {
    case SeaTrainHud::Action::Start:
    case SeaTrainHud::Action::Restart:
        m_restart = true;
        break;
    case SeaTrainHud::Action::Park:
        m_toPark = true;
        break;
    case SeaTrainHud::Action::Resume:
        m_paused = false;
        break;
    case SeaTrainHud::Action::Title:
        m_toTitle = true;
        break;
    case SeaTrainHud::Action::Settings:
        m_settingsPage.open();
        m_settingsOpen = true;
        break;
    case SeaTrainHud::Action::Leave:
        m_wantsToLeave = true;
        break;
    case SeaTrainHud::Action::Quit:
        m_wantsToQuit = true;
        break;
    case SeaTrainHud::Action::Tour:
        m_wantsTour = true;
        break;
    case SeaTrainHud::Action::None:
        break;
    }
}

GameInput SeaTrainMode::autoplay()
{
    if (m_inPark)
        return m_park.autoplay();
    m_autoplayed = true;
    if (m_boss.active() && m_boss.trackBroken() && m_boss.hint())
        return mendTrack(*m_boss.hint());
    m_mendStart = -1.0f;
    const bool weak = m_boss.active() && m_boss.hint();
    return aimBotInput(m_rules, m_camera.eye(), weak ? m_boss.hint() : m_bossHead);
}

// Drags the glowing point back to where it was, at the pace of a person.
GameInput SeaTrainMode::mendTrack(const glm::vec3& broken)
{
    constexpr float kNotice = 1.2f;
    constexpr float kDrag = 1.5f;
    if (m_mendStart < 0.0f) {
        m_mendStart = m_time;
        m_mendFrom = broken;
    }
    const float t = m_time - m_mendStart;
    glm::vec3 target = broken;
    if (t > kNotice && m_saved) {
        const std::vector<ControlPoint>& points = m_saved->points;
        const auto home = std::min_element(points.begin(), points.end(), [&](const ControlPoint& a, const ControlPoint& b) {
            return glm::distance(a.position, m_mendFrom) < glm::distance(b.position, m_mendFrom);
        });
        target = glm::mix(m_mendFrom, home->position, std::min((t - kNotice) / kDrag, 1.0f));
    } else {
        m_mendFrom = broken; // it is still being thrown
    }
    GameInput input;
    input.aim = {m_camera.eye(), glm::normalize(target - m_camera.eye())};
    input.fire = t > kNotice - 0.1f;
    input.firePressed = input.fire && t <= kNotice;
    return input;
}
