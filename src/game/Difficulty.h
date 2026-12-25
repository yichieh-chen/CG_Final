#pragma once

#include <array>
#include <cstddef>

enum class Difficulty { Easy, Normal, Hard };

// Everything that a difficulty changes. The rest of the rules is the same for all of them.
struct DifficultySettings {
    const char* name;
    int monsterHealth;   // bullets
    float inkSpeed;      // times the speed on Normal
    float attackPause;   // times the pause between two throws on Normal
    float trainHealth;   // times the damage that the train on Normal can take
    float bossHealth;    // damage on its weak spots
};

inline constexpr std::array<DifficultySettings, 3> kDifficulties{{
    {"EASY", 8, 0.8f, 1.5f, 1.6f, 18.0f},
    {"NORMAL", 12, 1.0f, 1.0f, 1.0f, 24.0f},
    {"HARD", 15, 1.15f, 0.8f, 0.8f, 30.0f},
}};

constexpr const DifficultySettings& settingsOf(Difficulty difficulty)
{
    return kDifficulties[static_cast<std::size_t>(difficulty)];
}
