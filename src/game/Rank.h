#pragma once

#include "game/Difficulty.h"

#include <array>
#include <string>

enum class RoundOutcome { Won, Escaped, Lost }; // Escaped: the boss outlasted the round

// What counts for the rank of a round.
struct RoundResult {
    int score = 0;
    float accuracy = 0.0f; // 0..1, share of the shots that hit
    float train = 0.0f;    // 0..1, health that is left
    RoundOutcome outcome = RoundOutcome::Lost;
};

// Every rank has a mark on each of the three parts and needs all of them, so the weakest part decides.
struct RankMarks {
    char rank;
    float score; // share of DifficultySettings::goal
    float accuracy;
    float train;
    RoundOutcome outcome; // the worst that is allowed
};
constexpr std::array<RankMarks, 4> kRanks{{ // without any of them it is a D
    {'C', 0.1f, 0.15f, 0.0f, RoundOutcome::Lost},
    {'B', 0.3f, 0.3f, 0.25f, RoundOutcome::Escaped},
    {'A', 0.6f, 0.5f, 0.5f, RoundOutcome::Won},
    {'S', 1.0f, 0.75f, 0.8f, RoundOutcome::Won},
}};

char rankOf(const RoundResult& result, const DifficultySettings& settings);
// The next one, or the best when there is none.
const RankMarks& rankAfter(char rank);
// One line that says all that is missing for the next rank.
std::string wayToNextRank(const RoundResult& result, const DifficultySettings& settings);
