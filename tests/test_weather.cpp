#include "check.h"
#include "world/Weather.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr float kStep = 1.0f / 60.0f;

bool near(float a, float b, float tolerance) { return std::abs(a - b) < tolerance; }

void run(Weather& weather, float seconds)
{
    for (int i = 0; i < static_cast<int>(std::lround(seconds / kStep)); ++i)
        weather.update(kStep);
}

// Moments in which a strike begins, in seconds.
std::vector<float> strikes(Weather& weather, float seconds)
{
    std::vector<float> times;
    for (int i = 0; i < static_cast<int>(seconds / kStep); ++i) {
        const int before = weather.strike().number;
        weather.update(kStep);
        if (weather.strike().number != before)
            times.push_back(static_cast<float>(i) * kStep);
    }
    return times;
}

void testMoods()
{
    Weather weather;
    CHECK(weather.dusk() == 0.0f && weather.storm() == 0.0f);
    weather.goTo(Weather::Mood::Dusk);
    run(weather, 2.5f);
    CHECK(near(weather.dusk(), 0.5f, 0.01f) && weather.storm() == 0.0f);
    run(weather, 3.0f);
    CHECK(weather.dusk() == 1.0f);
    weather.goTo(Weather::Mood::Storm); // it stays dark
    run(weather, 2.5f);
    CHECK(weather.dusk() == 1.0f && near(weather.storm(), 0.5f, 0.01f));
    weather.goTo(Weather::Mood::Sunset); // the sun returns, also from the middle of a change
    run(weather, 5.1f);
    CHECK(weather.dusk() == 0.0f && weather.storm() == 0.0f);
    weather.jumpTo(Weather::Mood::Storm);
    CHECK(weather.dusk() == 1.0f && weather.storm() == 1.0f);
}

void testRain()
{
    Weather weather;
    weather.goTo(Weather::Mood::Storm);
    run(weather, 1.5f);
    CHECK(weather.storm() > 0.2f && weather.rainfall() == 0.0f); // first the clouds, then the rain
    run(weather, 4.0f);
    CHECK(weather.rainfall() == 1.0f);
    weather.rain = false;
    CHECK(weather.rainfall() == 0.0f);
    weather.rain = true;
    weather.goTo(Weather::Mood::Dusk);
    run(weather, 5.1f);
    CHECK(weather.rainfall() == 0.0f);
}

void testRhythm()
{
    Weather weather;
    CHECK(strikes(weather, 60.0f).empty()); // no storm, no lightning
    weather.goTo(Weather::Mood::Storm);
    const std::vector<float> times = strikes(weather, 600.0f);
    CHECK(times.front() > 3.0f && times.front() < 7.0f); // soon, but not before the clouds are there
    float shortest = 100.0f;
    float longest = 0.0f;
    for (size_t i = 1; i < times.size(); ++i) {
        shortest = std::min(shortest, times[i] - times[i - 1]);
        longest = std::max(longest, times[i] - times[i - 1]);
    }
    CHECK(shortest > 5.9f && longest < 11.1f);
    CHECK(longest - shortest > 3.0f); // irregular

    Weather again;
    strikes(again, 60.0f);
    again.goTo(Weather::Mood::Storm);
    CHECK(strikes(again, 600.0f) == times);

    weather.jumpTo(Weather::Mood::Storm);
    CHECK(near(strikes(weather, 3.0f).at(0), 1.0f, 0.05f)); // a moment to look around

    weather.goTo(Weather::Mood::Sunset);
    run(weather, 1.5f);
    CHECK(strikes(weather, 60.0f).empty());
    CHECK(weather.flash() == 0.0f);
}

// Nobody may be shown more than three flashes within a second, however often the button is pressed.
void testFlashes()
{
    Weather weather;
    weather.jumpTo(Weather::Mood::Storm);
    std::vector<float> begins;
    float before = 0.0f;
    float brightest = 0.0f;
    for (int i = 0; i < 60 * 120; ++i) {
        if (i > 60 * 60)
            weather.strikeNow();
        weather.update(kStep);
        const float now = weather.flash();
        CHECK(now >= 0.0f && now <= 1.0f);
        CHECK(now - before < 0.7f); // soft: no jump from dark to bright from one picture to the next
        if (before < 0.4f && now >= 0.4f)
            begins.push_back(static_cast<float>(i) * kStep);
        before = now;
        brightest = std::max(brightest, now);
    }
    CHECK(brightest > 0.95f);
    CHECK(begins.size() > 60);
    for (size_t i = 2; i < begins.size(); ++i)
        CHECK(begins[i] - begins[i - 2] > 1.0f);
}

// Without the switch the thunder still rolls, but nothing flashes: the clouds glow a little, and slowly.
void testCalm()
{
    Weather weather;
    weather.lightning = false;
    weather.jumpTo(Weather::Mood::Storm);
    float before = 0.0f;
    float brightest = 0.0f;
    for (int i = 0; i < 60 * 60; ++i) {
        weather.update(kStep);
        CHECK(weather.flash() == 0.0f);
        CHECK(std::abs(weather.glow() - before) < 0.02f);
        before = weather.glow();
        brightest = std::max(brightest, before);
    }
    CHECK(weather.strike().number > 4);
    CHECK(brightest > 0.2f && brightest < 0.35f);
}

void testHold()
{
    // Wherever the hold begins, the next second stays dark.
    for (int start = 0; start < 60 * 12; start += 7) {
        Weather weather;
        weather.jumpTo(Weather::Mood::Storm);
        for (int i = 0; i < start; ++i)
            weather.update(kStep);
        const int number = weather.strike().number;
        weather.holdLightning(1.0f);
        run(weather, 0.95f);
        CHECK(weather.strike().number == number);
        run(weather, 11.2f);
        CHECK(weather.strike().number > number); // but it is only put off
    }
}

} // namespace

int main()
{
    testMoods();
    testRain();
    testRhythm();
    testFlashes();
    testCalm();
    testHold();
    return 0;
}
