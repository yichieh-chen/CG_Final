#pragma once

#include "game/Difficulty.h"

#include <array>
#include <string>

// The best score of each difficulty, kept in a small text file with one "name score" per line.
// Playing never depends on the file: what cannot be read counts as no score yet, and what cannot
// be written is only remembered until the program ends.
class BestScores {
public:
    static constexpr int kHighest = 99999999; // anything above is a damaged file

    explicit BestScores(std::string path = {}); // reads the file; an empty path keeps nothing

    int of(Difficulty difficulty) const { return m_scores[static_cast<std::size_t>(difficulty)]; }
    bool submit(Difficulty difficulty, int score); // true for a new best, which is saved at once

private:
    void load();
    bool save() const;

    std::string m_path;
    std::array<int, kDifficulties.size()> m_scores{};
};
