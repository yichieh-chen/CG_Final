#pragma once

#include <array>
#include <cstddef>

// The order of the enemies in the second act. They come in waves with a rest after each one. The ordinary
// monsters begin, then they take turns with the flying fish, and in the last wave both come together.
class Waves {
public:
    struct Wave {
        float rest;  // seconds before it
        int monsters;
        int atOnce;  // so many of them fight at the same time
        int schools; // of flying fish, which need some time to come
    };
    static constexpr std::array<Wave, 3> kWaves{{{2.2f, 4, 2, 0}, {0.8f, 0, 0, 1}, {2.2f, 4, 3, 1}}};
    static constexpr int kMonsters = kWaves[0].monsters + kWaves[1].monsters + kWaves[2].monsters;
    static constexpr int kSchools = kWaves[0].schools + kWaves[1].schools + kWaves[2].schools;

    enum class Call { Nothing, Monster, School };

    void start();
    // Who comes now, when so many are fighting.
    Call step(float dt, int monsters, int schools);
    void postpone(Call call); // there was no place for it
    bool over() const { return m_wave == kWaves.size(); } // nobody else will come
    bool resting() const { return m_time < 0.0f; }

private:
    void begin(std::size_t wave);

    std::size_t m_wave = 0;
    float m_time = 0.0f;   // since it began; negative during the rest before it
    float m_nextIn = 0.0f; // least time until somebody else comes
    int m_monsters = 0;    // still to come
    int m_schools = 0;
};
