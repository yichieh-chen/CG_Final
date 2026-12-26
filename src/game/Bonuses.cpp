#include "game/Bonuses.h"

#include <algorithm>
#include <cmath>

// Faster and faster.
bool Bonuses::Item::blinksOff() const
{
    const float t = kWarning - left();
    return t > 0.0f && std::fmod((1.8f + 0.6f * t) * t, 1.0f) > 0.62f;
}

void Bonuses::start(std::uint32_t seed)
{
    *this = Bonuses();
    m_rng = Rng(seed);
    m_last = m_rng.uniform() < 0.5f ? Kind::Spread : Kind::Double;
}

float Bonuses::repairShare(float health)
{
    constexpr float kNearlyFull = 0.9f;
    return health > kNearlyFull ? 0.0f : std::min(1.6f * (1.0f - health), 0.85f);
}

float Bonuses::duration(Kind kind)
{
    switch (kind) {
    case Kind::Repair: break; // works at once
    case Kind::Spread: return kSpreadTime;
    case Kind::Double: return kDoubleTime;
    }
    return 0.0f;
}

const Bonuses::Item& Bonuses::add(int id, const glm::vec3& position, float health)
{
    const bool repair = m_rng.uniform() < repairShare(health);
    if (!repair)
        m_last = m_last == Kind::Spread ? Kind::Double : Kind::Spread;
    m_items.push_back({id, repair ? Kind::Repair : m_last, position, 0.0f});
    m_called = false;
    return m_items.back();
}

void Bonuses::take(size_t index)
{
    const Kind kind = m_items[index].kind;
    m_left[static_cast<size_t>(kind)] = duration(kind);
    m_items.erase(m_items.begin() + static_cast<std::ptrdiff_t>(index));
}

void Bonuses::step(float dt)
{
    if (m_called)
        m_dueIn -= dt;
    for (float& left : m_left)
        left = std::max(left - dt, 0.0f);
    for (Item& item : m_items)
        item.age += dt;
}
