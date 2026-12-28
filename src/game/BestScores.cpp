#include "game/BestScores.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <utility>

BestScores::BestScores(std::string path) : m_path(std::move(path))
{
    if (!m_path.empty())
        load();
}

void BestScores::load()
{
    std::ifstream file(m_path);
    std::string line;
    // A line that makes no sense is skipped, so that damage to one score spares the others.
    for (int lines = 0; lines < 100 && std::getline(file, line); ++lines) {
        std::istringstream words(line);
        std::string name;
        long long score = 0;
        if (!(words >> name >> score) || score < 0 || score > kHighest)
            continue;
        for (std::size_t i = 0; i < kDifficulties.size(); ++i) {
            if (name == kDifficulties[i].name)
                m_scores[i] = static_cast<int>(score);
        }
    }
}

bool BestScores::save() const
{
    std::ofstream file(m_path, std::ios::trunc);
    for (std::size_t i = 0; i < kDifficulties.size(); ++i)
        file << kDifficulties[i].name << ' ' << m_scores[i] << '\n';
    file.flush();
    return file.good();
}

bool BestScores::submit(Difficulty difficulty, int score)
{
    int& best = m_scores[static_cast<std::size_t>(difficulty)];
    if (score <= best || score > kHighest)
        return false;
    best = score;
    if (!m_path.empty() && !save())
        std::fprintf(stderr, "Cannot save the best scores in %s\n", m_path.c_str());
    return true;
}
