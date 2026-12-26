// Whole rounds with the real boss, played through a mouse pointer that cannot leave the window.
#include "check.h"

#include "core/Assets.h"
#include "core/Picking.h"
#include "game/AimBot.h"
#include "game/BestScores.h"
#include "game/BossLogic.h"
#include "game/ChaseCamera.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

constexpr float kDt = 1.0f / 60.0f;
using Act = SeaTrainRules::Act;
using Outcome = SeaTrainRules::Outcome;

// Moves like a hand: at a limited speed, and only as far as the edge of the picture.
struct Pointer {
    glm::vec2 window{1280.0f, 720.0f};
    glm::vec2 position{640.0f, 360.0f};

    void moveTowards(const PassView& view, const glm::vec3& goal)
    {
        const glm::vec4 eye = view.view * glm::vec4(goal, 1.0f);
        const glm::vec4 clip = view.projection * eye;
        glm::vec2 wanted(eye.x < 0.0f ? 0.0f : window.x, 0.5f * window.y); // behind: to that side
        if (clip.w > 0.01f)
            wanted = (glm::vec2(clip.x, -clip.y) / clip.w * 0.5f + 0.5f) * window;
        wanted = glm::clamp(wanted, glm::vec2(0.0f), window);
        constexpr float kSpeed = 1400.0f; // pixels per second
        const glm::vec2 way = wanted - position;
        const float length = glm::length(way);
        position += way * std::min(kSpeed * kDt / std::max(length, 1e-3f), 1.0f);
    }

    Ray ray(const PassView& view) const { return screenRay(position, window, view.view, view.projection); }
};

struct Round {
    Outcome outcome = Outcome::Lost;
    float seconds = 0.0f;
    float bossSeconds = 0.0f;
    int breaks = 0;
    int repairs = 0;
    int falls = 0;
    int bombs = 0;
    int bombsShot = 0;
    int bombHits = 0;
    int places = 1;
    int score = 0;
    float health = 0.0f;
    float inPicture = 0.0f; // share of the boss act
};

Round play(const std::string& track, Difficulty difficulty, std::uint32_t seed, float throttle)
{
    World world;
    world.track.load(assetPath("tracks/" + track + ".txt"));
    world.train.running = true;
    world.train.place(world.track, 0.0f);
    SeaTrainRules rules(world);
    rules.start(world, seed, difficulty);
    const WaterSettings water;
    ChaseCamera camera;
    camera.reset(Turret::pivot(rules.gunCar()), rules.gunCar());
    BossLogic boss;
    Pointer pointer;
    Round round;
    float brokenFor = 0.0f;
    bool holding = false;
    int seen = 0;
    int samples = 0;

    while (rules.act() != Act::Results) {
        world.time += kDt;
        world.train.update(world.track, kDt);
        if (rules.act() == Act::Boss && boss.state() == BossLogic::State::Inactive && !rules.ending())
            boss.start(world, rules.settings().bossHealth);

        const PassView view = camera.view(pointer.window.x / pointer.window.y);
        const glm::vec3 head = glm::vec3(boss.headTransform() * glm::vec4(0.0f, 19.0f, 4.0f, 1.0f));
        const bool fighting = boss.state() != BossLogic::State::Inactive;
        const bool weak = fighting && !boss.trackBroken() && boss.hint();
        const std::optional<glm::vec3> shootAt = !fighting ? std::nullopt : weak ? boss.hint() : std::optional<glm::vec3>(head);

        GameInput input;
        const bool pressedBefore = holding;
        if (boss.trackBroken()) {
            brokenFor += kDt;
            constexpr float kNotice = 0.8f;
            if (brokenFor > kNotice)
                pointer.moveTowards(view, boss.dragging() ? boss.repairTarget() : boss.brokenPoint());
            holding = brokenFor > kNotice && boss.capturingMouse();
            input.fire = holding;
        } else {
            brokenFor = 0.0f;
            holding = false;
            const GameInput bot = aimBotInput(rules, camera.eye(), shootAt);
            pointer.moveTowards(view, bot.aim.at(100.0f));
            input.fire = rules.targetLocked() && rules.onTarget();
            input.accelerate = throttle > 0.0f;
        }
        input.firePressed = input.fire && !pressedBefore;
        input.aim = pointer.ray(view);

        if (fighting) {
            const BossLogic::Events events = boss.update(world, input, 0.0f, kDt);
            round.breaks += events.trackBroken;
            round.repairs += events.trackRepaired;
            round.falls += events.trainFell;
            round.places += events.dived;
            const glm::vec3 engine = rules.cars().front().center;
            if (events.trainFell) {
                rules.trainFell(engine);
                rules.updateCars(world);
                camera.reset(Turret::pivot(rules.gunCar()), rules.gunCar());
            }
            if (events.trackRepaired)
                rules.trackRepaired(engine);
            for (const InkBombs::Event& bomb : events.bombs) {
                round.bombs += bomb.type == InkBombs::Event::Type::Spat;
                if (bomb.type == InkBombs::Event::Type::HitTrain) {
                    ++round.bombHits;
                    rules.bombHit(bomb.position);
                }
            }
            if (events.finished)
                rules.bossDefeated();
            const glm::vec4 clip = view.projection * view.view * glm::vec4(boss.home() + glm::vec3(0.0f, 19.0f, 0.0f), 1.0f);
            if (boss.state() != BossLogic::State::Rising && boss.state() != BossLogic::State::Diving) {
                seen += clip.w > 0.0f && std::max(std::abs(clip.x), std::abs(clip.y)) < clip.w;
                ++samples;
            }
            round.bossSeconds += kDt;
        }

        SeaTrainRules::BossLink link;
        if (boss.state() != BossLogic::State::Inactive) { // as SeaTrainMode does it
            link.hit = [&](const glm::vec3& p, float radius, float damage) {
                const BossLogic::Hit hit = boss.hit(p, radius, damage);
                round.bombsShot += hit == BossLogic::Hit::BombBurst;
                return hit == BossLogic::Hit::Miss ? 0 : 10;
            };
            for (const InkBombs::Bomb& bomb : boss.bombs().flying())
                link.threats.push_back(bomb.motion);
            if (boss.vortex().beating())
                link.heart = boss.vortex().heart();
            link.heldFor = boss.vortex().heldFor();
            link.holdFire = boss.capturingMouse();
            link.dying = boss.healthFraction() <= 0.0f;
            link.weak = !boss.trackBroken() && boss.hint();
            link.center = link.weak ? boss.hint() : std::optional<glm::vec3>(head);
            link.radius = link.weak ? 7.0f : 13.0f;
        }
        rules.step(world, water, input, link, kDt);
        rules.takeEvents();
        camera.update(Turret::pivot(rules.gunCar()), rules.gunCar(), input.aim.direction, rules.terrain(),
                      boss.capturingMouse(), kDt, boss.focus());
        CHECK(rules.roundTime() < 400.0f);
    }
    round.outcome = rules.outcome();
    round.seconds = rules.roundTime();
    round.score = rules.score();
    round.health = rules.health();
    round.inPicture = samples > 0 ? static_cast<float>(seen) / static_cast<float>(samples) : 0.0f;
    std::printf("%-12s %-6s: %s in %3.0f s (boss %2.0f s, %d places, in the picture %2.0f %%), %d breaks, %d repairs, %d falls, %d of %d bombs shot, %d hit, health %.2f, %d points\n",
                track.c_str(), rules.settings().name, round.outcome == Outcome::Won ? "won" : round.outcome == Outcome::Lost ? "lost" : "escaped",
                static_cast<double>(round.seconds), static_cast<double>(round.bossSeconds), round.places, static_cast<double>(100.0f * round.inPicture),
                round.breaks, round.repairs, round.falls, round.bombsShot, round.bombs, round.bombHits, static_cast<double>(round.health), round.score);
    return round;
}

void testRounds()
{
    for (const std::uint32_t seed : {1u, 2u}) {
        const Round normal = play("archipelago", Difficulty::Normal, seed, 0.0f);
        CHECK(normal.outcome == Outcome::Won);
        CHECK(normal.seconds < 180.0f);
        CHECK(normal.bombs >= 12 && normal.bombsShot > normal.bombs / 2 && normal.bombHits < normal.bombs / 4);
        CHECK(normal.bossSeconds > 50.0f && normal.bossSeconds < 90.0f);
        CHECK(normal.repairs >= 2 && normal.repairs >= normal.breaks - 1); // the pointer at the edge does not stop a repair
        CHECK(normal.inPicture > 0.6f);
    }
    play("archipelago", Difficulty::Normal, 1, 1.0f);
    const Round easy = play("archipelago", Difficulty::Easy, 1, 0.0f);
    const Round hard = play("archipelago", Difficulty::Hard, 1, 0.0f);
    CHECK(easy.outcome == Outcome::Won);
    CHECK(easy.health >= hard.health);
}

void testDifficulties()
{
    for (size_t i = 1; i < kDifficulties.size(); ++i) {
        const DifficultySettings& easier = kDifficulties[i - 1];
        const DifficultySettings& harder = kDifficulties[i];
        CHECK(easier.monsterHealth < harder.monsterHealth && easier.inkSpeed < harder.inkSpeed);
        CHECK(easier.attackPause > harder.attackPause && easier.trainHealth > harder.trainHealth);
        CHECK(easier.bossHealth < harder.bossHealth);
    }
}

void write(const std::string& path, const std::string& text)
{
    std::ofstream(path, std::ios::binary) << text;
}

void testBestScores()
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "seatrain_test_scores";
    fs::remove_all(folder);
    fs::create_directories(folder);
    const std::string path = (folder / "scores.txt").string();

    BestScores scores(path); // the file does not exist yet
    CHECK(scores.of(Difficulty::Normal) == 0);
    CHECK(!scores.submit(Difficulty::Normal, 0));
    CHECK(scores.submit(Difficulty::Normal, 500));
    CHECK(!scores.submit(Difficulty::Normal, 400));
    CHECK(scores.submit(Difficulty::Hard, 70));
    const BestScores again(path);
    CHECK(again.of(Difficulty::Easy) == 0 && again.of(Difficulty::Normal) == 500 && again.of(Difficulty::Hard) == 70);

    // Damage costs at most the scores it hits.
    write(path, "NORMAL 12x\nEASY\n\xff\xfe\n\nHARD -5\nNORMAL 99999999999999999999\nMEDIUM 4\nEASY 30 and more\n");
    const BestScores damaged(path);
    CHECK(damaged.of(Difficulty::Easy) == 30 && damaged.of(Difficulty::Normal) == 12 && damaged.of(Difficulty::Hard) == 0);
    write(path, std::string(300000, '\0'));
    CHECK(BestScores(path).of(Difficulty::Normal) == 0);

    // Neither a folder that is missing nor a folder in the place of the file stops the game.
    for (const std::string& bad : {(folder / "missing" / "scores.txt").string(), folder.string(), std::string()}) {
        BestScores lost(bad);
        CHECK(lost.of(Difficulty::Easy) == 0);
        CHECK(lost.submit(Difficulty::Easy, 10) && lost.of(Difficulty::Easy) == 10);
    }
    fs::remove_all(folder);
}

// The view leads towards the boss, but the player can always turn it away.
void testCameraLead()
{
    const World world;
    const Terrain terrain(world.sites);
    const glm::vec3 gun(0.0f, 30.0f, -150.0f);
    const glm::mat4 car(1.0f); // travels along +Z
    const glm::vec3 boss(-100.0f, 19.0f, -150.0f); // to the side
    const auto angle = [&](const ChaseCamera& camera) {
        const glm::vec3 forward = -glm::vec3(glm::transpose(camera.view(1.0f).view)[2]);
        const glm::vec3 line = boss - camera.eye();
        return std::abs(std::remainder(std::atan2(line.x, line.z) - std::atan2(forward.x, forward.z), 6.2831853f));
    };
    const auto run = [&](ChaseCamera& camera, float pointerYaw, bool frozen, float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            const glm::vec3 forward = -glm::vec3(glm::transpose(camera.view(1.0f).view)[2]);
            const float yaw = std::atan2(forward.x, forward.z) + pointerYaw;
            camera.update(gun, car, {std::sin(yaw), -0.2f, std::cos(yaw)}, terrain, frozen, kDt, boss);
        }
    };
    ChaseCamera camera;
    camera.reset(gun, car);
    CHECK(angle(camera) > 1.2f);
    run(camera, 0.0f, false, 1.0f);
    CHECK(angle(camera) > 0.6f); // gently
    run(camera, 0.0f, false, 4.0f);
    CHECK(angle(camera) < 0.4f);
    run(camera, 0.5f, false, 3.0f); // the pointer near the other edge
    CHECK(angle(camera) > 1.2f);
    run(camera, 0.0f, true, 5.0f); // while a point is dragged: only into the picture
    CHECK(angle(camera) > 0.45f && angle(camera) < 0.6f);
}

// While the player drags a broken stretch back, the track before a chest changes its length. The chest stays where it is.
void testChestOnBrokenTrack()
{
    World world;
    world.train.running = true;
    SeaTrainRules rules(world);
    rules.start(world, 3);
    world.train.place(world.track, 0.5f * world.track.length());
    const auto onRails = [&]() -> const SeaTrainRules::Treasure* {
        for (const SeaTrainRules::Treasure& treasure : rules.treasures()) {
            if (treasure.onRails)
                return &treasure;
        }
        return nullptr;
    };
    const auto step = [&] {
        world.time += kDt;
        rules.step(world, {}, {}, {}, kDt);
    };
    for (int i = 0; i < 60 * 10 && !onRails(); ++i)
        step();
    CHECK(onRails());
    const glm::vec3 place = onRails()->position;
    const ControlPoint old = world.track.points()[1];
    constexpr int kSteps = 24;
    for (int i = 1; i <= kSteps; ++i) {
        const float seat = world.track.paramAt(world.train.position());
        world.track.setPoint(1, {old.position + static_cast<float>(i) / kSteps * glm::vec3(15.0f, 15.0f, 0.0f), old.up});
        world.train.relabel(world.track, world.track.arcLengthAt(seat)); // as the boss does it
        step();
        CHECK(onRails());
        CHECK(glm::distance(onRails()->position, place) < 1.1f); // it only bobs
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testDifficulties();
    testChestOnBrokenTrack();
    testBestScores();
    testCameraLead();
    testRounds();
    std::puts("round tests passed");
    return 0;
}
