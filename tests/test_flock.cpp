#include "check.h"
#include "core/Assets.h"
#include "core/Models.h"
#include "game/Terrain.h"
#include "world/World.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr float kDt = 1.0f / 60.0f;

glm::vec3 middle(const Flock& flock)
{
    glm::vec3 sum(0.0f);
    for (const Gull& gull : flock.gulls())
        sum += gull.position;
    return sum / static_cast<float>(flock.gulls().size());
}

float spread(const Flock& flock)
{
    const glm::vec3 center = middle(flock);
    float sum = 0.0f;
    for (const Gull& gull : flock.gulls())
        sum += glm::distance(gull.position, center);
    return sum / static_cast<float>(flock.gulls().size());
}

// Distance from each bird to the next one: the smallest and the mean over the flock.
glm::vec2 spacing(const Flock& flock)
{
    float smallest = std::numeric_limits<float>::max();
    float sum = 0.0f;
    for (const Gull& a : flock.gulls()) {
        float nearest = std::numeric_limits<float>::max();
        for (const Gull& b : flock.gulls()) {
            if (&a != &b)
                nearest = std::min(nearest, glm::distance(a.position, b.position));
        }
        smallest = std::min(smallest, nearest);
        sum += nearest;
    }
    return {smallest, sum / static_cast<float>(flock.gulls().size())};
}

void checkBirds(const World& world, const Terrain& terrain)
{
    CHECK(world.flock.gulls().size() == static_cast<size_t>(Flock::kCount));
    for (const Gull& gull : world.flock.gulls()) {
        for (int k = 0; k < 3; ++k)
            CHECK(std::isfinite(gull.position[k]) && std::isfinite(gull.velocity[k]) && std::isfinite(gull.up[k]));
        CHECK(gull.position.y >= Flock::kLowest && gull.position.y <= Flock::kHighest);
        CHECK(std::abs(gull.position.x) < 220.0f && std::abs(gull.position.z) < 220.0f);
        CHECK(!terrain.solid(gull.position));
        const Frame frame = gull.frame();
        CHECK(std::abs(glm::determinant(glm::mat3(frame.matrix())) - 1.0f) < 1e-3f);
        CHECK(frame.up.y > 0.2f); // never on its back
        CHECK(gull.beat >= 0.0f && gull.beat <= 1.0f && gull.alarm >= 0.0f && gull.alarm <= 1.0f);
    }
}

float nearestToTrain(const World& world)
{
    float nearest = std::numeric_limits<float>::max();
    for (int car = 0; car < world.train.carCount(); ++car) {
        const glm::vec3 center = world.train.carPose(world.track, car).center;
        for (const Gull& gull : world.flock.gulls())
            nearest = std::min(nearest, glm::distance(gull.position, center));
    }
    return nearest;
}

void step(World& world)
{
    world.time += kDt;
    world.train.update(world.track, kDt);
    world.flock.update(world, kDt);
}

void testCalm()
{
    for (const char* name : {"archipelago", "sea_loop", "big_drop"}) {
        World world;
        world.track.load(assetPath(std::string("tracks/") + name + ".txt"));
        world.train.place(world.track, 0.0f);
        world.train.running = true;
        const Terrain terrain(world.sites);
        float closest = 1e9f;
        float meanSpacing = 0.0f;
        float widest = 0.0f;
        float train = 1e9f;
        float aligned = 0.0f;
        int gliding = 0;
        float leaning = 0.0f;
        constexpr int kSteps = 60 * 100;
        for (int i = 0; i < kSteps; ++i) {
            step(world);
            checkBirds(world, terrain);
            train = std::min(train, nearestToTrain(world));
            if (i < 60 * 5)
                continue;
            const glm::vec2 s = spacing(world.flock);
            closest = std::min(closest, s.x);
            meanSpacing += s.y;
            widest = std::max(widest, spread(world.flock));
            glm::vec3 heading(0.0f);
            for (const Gull& gull : world.flock.gulls()) {
                heading += glm::normalize(gull.velocity);
                gliding += gull.beat < 0.1f;
                leaning = std::max(leaning, 1.0f - gull.up.y);
            }
            aligned += glm::length(heading) / static_cast<float>(Flock::kCount);
        }
        const float counted = static_cast<float>(kSteps - 60 * 5);
        std::printf("%-12s closest %.1f, spacing %.1f, spread up to %.0f, alignment %.2f, gliding %.0f%%, train %.1f\n", name,
                    static_cast<double>(closest), static_cast<double>(meanSpacing / counted), static_cast<double>(widest),
                    static_cast<double>(aligned / counted), static_cast<double>(100.0f * static_cast<float>(gliding) / (counted * Flock::kCount)),
                    static_cast<double>(train));
        CHECK(closest > 1.5f);
        CHECK(meanSpacing / counted > 6.0f);
        CHECK(widest < 60.0f);
        CHECK(aligned / counted > 0.8f);
        CHECK(gliding > 0 && leaning > 0.02f);
        CHECK(train > 7.0f);
    }
}

void testScare()
{
    World world;
    const Terrain terrain(world.sites);
    for (int i = 0; i < 60 * 10; ++i)
        step(world);
    const float before = spread(world.flock);
    const glm::vec3 danger = middle(world.flock);
    std::vector<float> distances;
    for (const Gull& gull : world.flock.gulls())
        distances.push_back(glm::distance(gull.position, danger));

    // A shot out of earshot changes nothing.
    world.flock.scare(danger + glm::vec3(0.0f, 0.0f, 500.0f));
    for (const Gull& gull : world.flock.gulls())
        CHECK(gull.alarm == 0.0f);

    world.flock.scare(danger);
    for (int i = 0; i < 90; ++i) {
        step(world);
        checkBirds(world, terrain);
    }
    float fled = 0.0f;
    for (size_t i = 0; i < distances.size(); ++i)
        fled += glm::distance(world.flock.gulls()[i].position, danger) - distances[i];
    const float scattered = spread(world.flock);
    CHECK(fled / static_cast<float>(distances.size()) > 12.0f);
    CHECK(scattered > 1.5f * before);
    for (int i = 0; i < 60 * 15; ++i) {
        step(world);
        checkBirds(world, terrain);
    }
    std::printf("spread %.1f, scared %.1f, later %.1f\n", static_cast<double>(before), static_cast<double>(scattered), static_cast<double>(spread(world.flock)));
    CHECK(spread(world.flock) < 1.3f * before);

    // A splash on the water below them: there is little room above, so they part to the sides.
    const float calm = spread(world.flock);
    const glm::vec3 center = middle(world.flock);
    world.flock.scare({center.x, 0.0f, center.z}, 80.0f);
    float widest = 0.0f;
    for (int i = 0; i < 60 * 4; ++i) {
        step(world);
        checkBirds(world, terrain);
        widest = std::max(widest, spread(world.flock));
    }
    std::printf("spread %.1f, after a splash below %.1f\n", static_cast<double>(calm), static_cast<double>(widest));
    CHECK(widest > 1.5f * calm);

    // A machine gun next to them for a minute, once right on top of a bird.
    for (int i = 0; i < 60 * 60; ++i) {
        if (i % 5 == 0)
            world.flock.scare(i % 200 == 0 ? world.flock.gulls()[7].position : world.train.carPose(world.track, 3).center);
        step(world);
        checkBirds(world, terrain);
    }
}

void testRepeatable()
{
    World a;
    World b;
    for (int i = 0; i < 600; ++i) {
        if (i == 200) {
            a.flock.scare({80.0f, 40.0f, 0.0f}, 200.0f);
            b.flock.scare({80.0f, 40.0f, 0.0f}, 200.0f);
        }
        step(a);
        step(b);
    }
    for (size_t i = 0; i < a.flock.gulls().size(); ++i)
        CHECK(a.flock.gulls()[i].position == b.flock.gulls()[i].position && a.flock.gulls()[i].wingPhase == b.flock.gulls()[i].wingPhase);
}

// Both wings hang on the body and mirror each other.
void testPose()
{
    Gull gull;
    gull.position = {3.0f, 40.0f, -7.0f};
    gull.velocity = {9.0f, 2.0f, 9.0f};
    for (int i = 0; i < 40; ++i) {
        gull.wingPhase = 0.16f * static_cast<float>(i);
        gull.beat = static_cast<float>(i % 5) / 4.0f;
        const GullPose pose = gullPose(gull);
        const glm::mat4 toBody = glm::inverse(pose.body);
        const auto local = [&](const glm::mat4& m, const glm::vec3& p) { return glm::vec3(toBody * m * glm::vec4(p, 1.0f)); };
        const glm::vec3 mirror(-1.0f, 1.0f, 1.0f);
        const glm::vec3 tip(2.3f, 0.0f, -0.3f);
        CHECK(glm::distance(local(pose.innerWings[0], glm::vec3(0.0f)), models::kGullShoulder) < 1e-3f);
        CHECK(glm::distance(local(pose.innerWings[0], models::kGullWrist), local(pose.outerWings[0], glm::vec3(0.0f))) < 1e-3f);
        CHECK(glm::distance(local(pose.outerWings[0], tip), mirror * local(pose.outerWings[1], tip)) < 1e-3f);
        CHECK(local(pose.outerWings[0], tip).x > 2.0f);
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testPose();
    testRepeatable();
    testCalm();
    testScare();
    return 0;
}
