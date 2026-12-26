#include "check.h"
#include "core/Assets.h"
#include "world/Train.h"

#include <algorithm>
#include <cmath>

namespace {

const char* const kFiles[] = {"figure8", "loop0", "reset", "spiral", "sqiggle"};
constexpr float kDt = 1.0f / 60.0f;

Track loadTrack(const std::string& name)
{
    Track track;
    track.load(assetPath("tracks/" + name + ".txt"));
    return track;
}

glm::vec3 origin(const glm::mat4& m)
{
    return glm::vec3(m[3]);
}

float distanceToTrack(const Track& track, const glm::vec3& p)
{
    float best = 1e9f;
    for (float s = 0.0f; s < track.length(); s += 0.25f)
        best = std::min(best, glm::distance(track.frameAt(s).position, p));
    return best;
}

void testCars()
{
    for (const char* name : kFiles) {
        const Track track = loadTrack(name);
        Train train;
        train.setCarCount(4);
        for (int step = 0; step < 60; ++step) {
            train.place(track, track.length() * static_cast<float>(step) / 60.0f);
            TrainCarPose ahead;
            for (int car = 0; car < train.carCount(); ++car) {
                const TrainCarPose pose = train.carPose(track, car);
                const glm::vec3 front = origin(pose.frontBogie);
                const glm::vec3 rear = origin(pose.rearBogie);
                CHECK(std::abs(glm::distance(front, rear) - Train::kBogieSpacing) < 0.01f);
                CHECK(glm::distance(0.5f * (front + rear), origin(pose.body)) < 0.001f);
                CHECK(glm::dot(glm::normalize(front - rear), glm::vec3(pose.body[2])) > 0.999f);
                CHECK(glm::dot(glm::vec3(pose.body[1]), glm::vec3(pose.frontBogie[1])) > 0.5f);
                CHECK(std::abs(glm::determinant(glm::mat3(pose.body)) - 1.0f) < 0.001f);
                if (step % 15 == 0)
                    CHECK(distanceToTrack(track, front) < 0.13f && distanceToTrack(track, rear) < 0.13f);
                if (car > 0) {
                    CHECK(std::abs(glm::distance(origin(ahead.rearBogie), front) -
                                   (Train::kCarLength + Train::kCarGap - Train::kBogieSpacing)) < 0.01f);
                    const float half = 0.5f * Train::kCarLength;
                    const glm::vec3 tail = origin(ahead.body) - half * glm::vec3(ahead.body[2]);
                    const glm::vec3 nose = origin(pose.body) + half * glm::vec3(pose.body[2]);
                    CHECK(glm::distance(tail, nose) > Train::kCarGap - 0.02f);
                    CHECK(glm::distance(tail, nose) < Train::kCarGap + 2.5f);
                }
                ahead = pose;
            }
        }
    }
    Train train;
    train.setCarCount(0);
    CHECK(train.carCount() == 1);
    train.setCarCount(50);
    CHECK(train.carCount() == 8);
}

void testCruise()
{
    const Track track = loadTrack("spiral");
    Train train;
    train.place(track, 10.0f);
    train.update(track, kDt);
    CHECK(train.speed() == 0.0f && std::abs(train.position() - 10.0f) < 0.01f);

    train.running = true;
    for (int i = 0; i < 180; ++i)
        train.update(track, kDt);
    for (int i = 0; i < 600; ++i) {
        const float before = train.position();
        train.update(track, kDt);
        float moved = train.position() - before;
        if (moved < 0.0f)
            moved += track.length();
        CHECK(std::abs(moved - train.cruiseSpeed * kDt) < 0.01f);
    }
    CHECK(train.speed() == train.cruiseSpeed && train.acceleration() == 0.0f);

    train.running = false;
    train.place(track, 3.0f);
    train.nudge(track, -8.0f);
    CHECK(std::abs(train.position() - (track.length() - 5.0f)) < 0.01f);
    train.nudge(track, 10.0f);
    CHECK(std::abs(train.position() - 5.0f) < 0.01f);
}

// Moving by parameter takes as long per lap, but the speed changes on the way.
void testParameterMode()
{
    const Track track = loadTrack("figure8");
    Train train;
    train.useArcLength = false;
    train.running = true;
    for (int i = 0; i < 120; ++i)
        train.update(track, kDt);
    float slowest = 1e9f;
    float fastest = 0.0f;
    float travelled = 0.0f;
    const int steps = static_cast<int>(track.length() / train.cruiseSpeed / kDt);
    for (int i = 0; i < steps; ++i) {
        train.update(track, kDt);
        slowest = std::min(slowest, train.speed());
        fastest = std::max(fastest, train.speed());
        travelled += train.speed() * kDt;
    }
    CHECK(std::abs(travelled - track.length()) < 0.02f * track.length());
    CHECK(fastest > 1.2f * slowest);
}

void testPhysics()
{
    for (const char* name : kFiles) {
        const Track track = loadTrack(name);
        for (const float dt : {kDt, 0.1f}) {
            Train train;
            train.usePhysics = true;
            train.running = true;
            train.place(track, 0.0f);
            float fastest = 0.0f;
            float travelled = 0.0f;
            const int steps = static_cast<int>(300.0f / dt);
            for (int i = 0; i < steps; ++i) {
                const float before = train.speed();
                train.update(track, dt);
                CHECK(std::isfinite(train.speed()) && std::isfinite(train.position()));
                CHECK(std::abs(train.acceleration() - (train.speed() - before) / dt) < 0.01f);
                if (static_cast<float>(i) * dt > 3.0f)
                    CHECK(train.speed() >= 4.0f);
                fastest = std::max(fastest, train.speed());
                travelled += train.speed() * dt;
            }
            CHECK(travelled > 5.0f * track.length());
            CHECK(fastest < 60.0f);
        }
    }

    // Rolling free, the speed never exceeds what the height already lost allows.
    for (const char* name : {"spiral", "loop0"}) {
        const Track track = loadTrack(name);
        Train train;
        train.usePhysics = true;
        train.running = true;
        train.setCarCount(1);
        train.cruiseSpeed = 20.0f;
        train.place(track, 0.0f);
        float top = 0.0f;
        float fastest = 0.0f;
        bool waved = false;
        for (int i = 0; i < 60 * 180; ++i) {
            train.update(track, kDt);
            const float height = origin(train.carPose(track, 0).body).y;
            top = std::max(top, height);
            CHECK(train.speed() * train.speed() <= 20.0f * 20.0f + 2.0f * 15.0f * (top - height + 0.5f));
            fastest = std::max(fastest, train.speed());
            waved = waved || train.descending();
            if (train.descending())
                CHECK(track.frameAt(train.position() - 3.0f).tangent.y < 0.0f);
        }
        CHECK(fastest > 25.0f);
        CHECK(waved == (std::string(name) == "loop0"));
    }
}

void testRiderView()
{
    for (const char* name : kFiles) {
        const Track track = loadTrack(name);
        Train train;
        train.running = true;
        for (int i = 0; i < 120; ++i)
            train.update(track, kDt);
        Frame previous = train.riderFrame(track);
        for (int i = 0; i < 1500; ++i) {
            train.update(track, kDt);
            const Frame eye = train.riderFrame(track);
            CHECK(std::abs(glm::determinant(glm::mat3(eye.matrix())) - 1.0f) < 0.001f);
            CHECK(glm::dot(eye.tangent, previous.tangent) > 0.995f);
            CHECK(glm::dot(eye.up, previous.up) > 0.99f);
            CHECK(glm::distance(eye.position, previous.position) < 1.2f);
            CHECK(glm::dot(eye.tangent, track.frameAt(train.position()).tangent) > 0.8f);
            previous = eye;
        }
    }
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testCars();
    testCruise();
    testParameterMode();
    testPhysics();
    testRiderView();
    return 0;
}
