#include "game/Waves.h"

namespace {

constexpr float kRest = 2.2f;
constexpr float kLongestWave = 16.0f; // then the next one begins although enemies are left
constexpr float kBetween = 1.6f;      // two enemies of a wave
constexpr float kFishAfter = 4.0f;    // the monsters of the same wave

} // namespace

void Waves::start()
{
    begin(0);
}

void Waves::begin(std::size_t wave)
{
    m_wave = wave;
    m_time = -kRest;
    m_nextIn = 0.0f;
    m_monsters = over() ? 0 : kWaves[wave].monsters;
    m_schools = over() ? 0 : kWaves[wave].schools;
}

Waves::Call Waves::step(float dt, int monsters, int schools)
{
    if (over())
        return Call::Nothing;
    m_time += dt;
    m_nextIn -= dt;
    const Wave& wave = kWaves[m_wave];
    const bool beaten = m_monsters + m_schools + monsters + schools == 0;
    if (beaten || m_time > kLongestWave) {
        begin(m_wave + 1);
        return Call::Nothing;
    }
    if (resting() || m_nextIn > 0.0f)
        return Call::Nothing;
    if (m_monsters > 0 && monsters < wave.atOnce) {
        --m_monsters;
        m_nextIn = kBetween;
        return Call::Monster;
    }
    if (m_schools > 0 && (wave.monsters == 0 || m_time > kFishAfter)) {
        --m_schools;
        m_nextIn = kBetween;
        return Call::School;
    }
    return Call::Nothing;
}

void Waves::postpone(Call call)
{
    ++(call == Call::Monster ? m_monsters : m_schools);
    m_nextIn = 0.3f;
}
