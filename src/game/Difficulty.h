#pragma once

#include <array>
#include <cstddef>

enum class Difficulty { Easy, Normal, Hard, Hell }; // Hell has no button of its own: hold the one of Hard

// Everything that a difficulty changes. The rest of the rules is the same for all of them.
struct DifficultySettings {
    const char* name;
    int monsterHealth;   // bullets
    float inkSpeed;      // times the speed on Normal
    float attackPause;   // times the pause between two throws on Normal
    float trainHealth;   // times the damage that the train on Normal can take
    float bossHealth;    // damage on its weak spots
    int goal;            // points for the best rank
};

inline constexpr std::array<DifficultySettings, 4> kDifficulties{{
    {"EASY", 8, 0.8f, 1.5f, 1.6f, 18.0f, 45000},
    {"NORMAL", 12, 1.0f, 1.0f, 1.0f, 24.0f, 55000},
    {"HARD", 15, 1.15f, 0.8f, 0.8f, 30.0f, 60000},
    {"HELL", 18, 1.3f, 0.65f, 0.6f, 38.0f, 65000},
}};

constexpr const DifficultySettings& settingsOf(Difficulty difficulty)
{
    return kDifficulties[static_cast<std::size_t>(difficulty)];
}
