// By how much the game goes on from one picture to the next, on monitors and computers of every speed.
#include "app/FramePacer.h"
#include "check.h"
#include "core/Ticker.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <vector>

namespace {

constexpr double kTick = 1.0 / 60.0;
constexpr int kSettled = 16; // pictures until the pacer knows the monitor

struct Picture {
    int steps;
    double time; // by which the game goes on
};

// Every interval comes from the caller. The clock is read up to a millisecond too early or too late.
std::vector<Picture> play(int count, const std::function<double(int)>& interval)
{
    std::mt19937 random(7);
    std::uniform_real_distribution<double> error(-0.001, 0.001);
    FramePacer pacer;
    std::vector<Picture> pictures;
    double shown = 0.0;
    double read = 0.0;
    for (int i = 0; i < count; ++i) {
        shown += interval(i);
        const double now = std::max(shown + error(random), read);
        const FramePacer::Steps steps = pacer.next(now - read);
        read = now;
        CHECK(steps.count >= 0 && steps.dt >= 0.0f && steps.dt <= Ticker::kTick);
        pictures.push_back({steps.count, static_cast<double>(steps.dt) * steps.count});
    }
    return pictures;
}

std::vector<Picture> playAt(double rate, double seconds)
{
    return play(static_cast<int>(rate * seconds), [rate](int) { return 1.0 / rate; });
}

double total(const std::vector<Picture>& pictures, size_t first = 0)
{
    double sum = 0.0;
    for (size_t i = first; i < pictures.size(); ++i)
        sum += pictures[i].time;
    return sum;
}

bool near(double a, double b, double tolerance)
{
    return std::abs(a - b) <= tolerance;
}

// The common monitors: no picture shows nothing new, none leaps.
void testSixty()
{
    for (const double rate : {58.5, 59.94, 60.0, 60.05, 61.5})
        for (const Picture& p : playAt(rate, 60.0))
            CHECK(p.steps == 1 && p.time == static_cast<double>(Ticker::kTick));
    // The same for whole fractions of that.
    const std::vector<Picture> thirty = playAt(30.0, 60.0);
    for (size_t i = kSettled; i < thirty.size(); ++i)
        CHECK(thirty[i].steps == 2 && thirty[i].time == 2.0 * static_cast<double>(Ticker::kTick));
}

void testFastMonitors()
{
    for (const double rate : {75.0, 90.0, 100.0, 120.0, 144.0, 165.0, 240.0}) {
        const std::vector<Picture> pictures = playAt(rate, 60.0);
        for (size_t i = kSettled; i < pictures.size(); ++i)
            CHECK(pictures[i].steps == 1 && near(pictures[i].time * rate, 1.0, 0.04));
        CHECK(near(total(pictures), 60.0, 0.2));
    }
    // More steps than 250 in a second are not worth the work.
    for (const double rate : {360.0, 1000.0, 5000.0}) {
        const std::vector<Picture> pictures = playAt(rate, 20.0);
        int steps = 0;
        for (const Picture& p : pictures)
            steps += p.steps;
        CHECK(steps > 20 * 60 && steps <= 20 * 250 + 1 && near(total(pictures), 20.0, 0.2));
    }
}

void testSlowComputers()
{
    // Every other picture misses its turn on the monitor, or some do.
    for (const int every : {2, 3, 7}) {
        const std::vector<Picture> pictures = play(6000, [every](int i) { return i % every == 0 ? 2.0 * kTick : kTick; });
        const double expected = 6000.0 * kTick * (1.0 + 1.0 / every);
        CHECK(near(total(pictures) / expected, 1.0, 0.03));
        const double mean = expected / 6000.0;
        for (size_t i = kSettled; i < pictures.size(); ++i)
            CHECK(near(pictures[i].time / mean, 1.0, 0.12)); // even, not one step and then two
    }
    // Below ten pictures in a second the game becomes slower instead of falling behind more and more.
    for (const Picture& p : playAt(5.0, 60.0))
        CHECK(p.steps <= 6);
}

// Something is loaded, or the window is moved: the game goes on where it was.
void testPause()
{
    for (const double rate : {60.0, 144.0})
        for (const double pause : {0.05, 0.3, 5.0}) {
            const auto interval = [&](int i) { return i == 100 ? pause : 1.0 / rate; };
            const std::vector<Picture> pictures = play(200, interval);
            for (size_t i = kSettled; i < pictures.size(); ++i)
                CHECK(pictures[i].time <= 1.3 / rate + 0.001);
            CHECK(total(pictures, 100) <= 104.0 / rate + 0.01);
        }
}

void testTicker()
{
    // With steps of one tick each step counts, and nothing else is ever left.
    Ticker even;
    for (int i = 0; i < 100000; ++i) {
        CHECK(even.ticks() == static_cast<float>(i));
        CHECK(even.step(Ticker::kTick) && even.count() == i + 1);
    }
    // With shorter steps there are as many ticks in a minute, one after another.
    for (const int rate : {61, 75, 100, 120, 144, 165, 180, 240, 250}) {
        Ticker ticker;
        int ticks = 0;
        int since = 0;
        int longest = 0;
        for (int i = 1; i <= 60 * rate; ++i) {
            const float before = ticker.ticks();
            ++since;
            if (ticker.step(1.0f / static_cast<float>(rate))) {
                ++ticks;
                longest = std::max(longest, since);
                since = 0;
            }
            CHECK(ticker.count() == ticks && ticker.ticks() > before);
        }
        CHECK(std::abs(ticks - 3600) <= 2 && near(ticker.ticks(), 3600.0, 2.0) && longest <= rate / 60 + 1);
    }
}

} // namespace

int main()
{
    testSixty();
    testFastMonitors();
    testSlowComputers();
    testPause();
    testTicker();
    return 0;
}
