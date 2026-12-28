#pragma once

#include <algorithm>

// Counts sixtieths of a second, however long the steps are in which time goes on. For what needs equal steps, and
// for what is thrown or drawn all the time and must not become more on a faster monitor.
class Ticker {
public:
    static constexpr float kTick = 1.0f / 60.0f;

    // Goes on by a step of at most one tick. True when that completes one.
    bool step(float dt)
    {
        m_part += dt / kTick;
        if (m_part < 0.999f)
            return false;
        m_part = std::max(m_part - 1.0f, 0.0f);
        ++m_count;
        return true;
    }

    int count() const { return m_count; }
    float part() const { return m_part; } // of the next one that has gone by
    float ticks() const { return static_cast<float>(m_count) + m_part; }
private:
    int m_count = 0;
    float m_part = 0.0f;
};
