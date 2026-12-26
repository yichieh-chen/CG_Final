#include "world/Weather.h"

#include "core/Rng.h"

#include <glm/glm.hpp>

#include <algorithm>

namespace {

constexpr float kChangeTime = 5.0f; // seconds
constexpr float kThunderstorm = 0.8f; // a storm as strong as this has lightning,
constexpr float kFirstStrike = 1.0f;  // for the first time after so many seconds
constexpr float kShortestPause = 6.0f;
constexpr float kLongestPause = 11.0f;
// With two flashes per strike there are never more than two within a second. Three are the limit
// for people who are sensitive to light.
constexpr float kStrikeTime = 1.5f;

float approach(float value, float target, float step)
{
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

} // namespace

void Weather::jumpTo(Mood mood)
{
    m_mood = mood;
    m_dusk = mood == Mood::Sunset ? 0.0f : 1.0f;
    m_storm = mood == Mood::Storm ? 1.0f : 0.0f;
    m_strike.age = Strike{}.age;
    m_untilStrike = kFirstStrike;
}

void Weather::update(float dt)
{
    m_dusk = approach(m_dusk, m_mood == Mood::Sunset ? 0.0f : 1.0f, dt / kChangeTime);
    m_storm = approach(m_storm, m_mood == Mood::Storm ? 1.0f : 0.0f, dt / kChangeTime);

    m_strike.age += dt;
    if (m_mood != Mood::Storm || m_storm < kThunderstorm) {
        m_untilStrike = kFirstStrike;
        return;
    }
    m_untilStrike -= dt;
    if (m_untilStrike <= 0.0f)
        strikeNow();
}

float Weather::rainfall() const
{
    return rain ? glm::smoothstep(0.35f, 1.0f, m_storm) : 0.0f;
}

float Weather::flash() const
{
    if (!lightning)
        return 0.0f;
    const auto pulse = [age = m_strike.age](float begin, float end, float gone) {
        return glm::smoothstep(begin, begin + 0.04f, age) * (1.0f - glm::smoothstep(end, gone, age));
    };
    return std::max(0.8f * pulse(0.0f, 0.12f, 0.24f), pulse(0.28f, 0.46f, 1.0f));
}

float Weather::glow() const
{
    const float calm = glm::smoothstep(0.0f, 1.0f, m_strike.age) * (1.0f - glm::smoothstep(1.0f, 3.0f, m_strike.age));
    return lightning ? flash() : 0.3f * calm;
}

void Weather::strikeNow()
{
    if (m_strike.age < kStrikeTime)
        return;
    ++m_strike.number;
    m_strike.age = 0.0f;
    m_untilStrike = Rng(static_cast<std::uint32_t>(m_strike.number)).range(kShortestPause, kLongestPause);
}

void Weather::holdLightning(float seconds)
{
    m_untilStrike = std::max(m_untilStrike, seconds);
}
