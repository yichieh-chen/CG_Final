#pragma once

#include <cstdint>

// Small generator with the same output on every platform, unlike the
// distributions of <random>.
class Rng {
public:
    explicit Rng(std::uint32_t seed) : m_state(seed * 0x9E3779B9u + 0x6D2B79F5u) {}

    std::uint32_t next() // SplitMix32
    {
        std::uint32_t z = (m_state += 0x9E3779B9u);
        z = (z ^ (z >> 16)) * 0x21F0AAADu;
        z = (z ^ (z >> 15)) * 0x735A2D97u;
        return z ^ (z >> 15);
    }
    float uniform() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
    float range(float low, float high) { return low + (high - low) * uniform(); }

private:
    std::uint32_t m_state;
};
