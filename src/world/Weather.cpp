#include "world/Weather.h"

#include <algorithm>

namespace {

constexpr float kChangeTime = 5.0f; // seconds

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
}

void Weather::update(float dt)
{
    m_dusk = approach(m_dusk, m_mood == Mood::Sunset ? 0.0f : 1.0f, dt / kChangeTime);
    m_storm = approach(m_storm, m_mood == Mood::Storm ? 1.0f : 0.0f, dt / kChangeTime);
}
