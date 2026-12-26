#include "game/Rank.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

int points(const RankMarks& marks, const DifficultySettings& settings)
{
    return static_cast<int>(std::lround(marks.score * static_cast<float>(settings.goal)));
}

std::string percent(float share)
{
    return std::to_string(std::lround(100.0f * share)) + " %";
}

struct Demand {
    std::string sentence; // when nothing else is missing
    std::string item;     // of a list
};

std::vector<Demand> missing(const RoundResult& result, const RankMarks& marks, const DifficultySettings& settings)
{
    const std::string score = std::to_string(points(marks, settings));
    std::vector<Demand> demands;
    const bool lost = result.outcome == RoundOutcome::Lost;
    if (result.outcome > marks.outcome)
        demands.push_back(lost ? Demand{"the train must survive", "a train that survives"} : Demand{"beat the sea dragon", "a victory"});
    if (result.score < points(marks, settings))
        demands.push_back({"it takes " + score + " points", score + " points"});
    if (result.accuracy < marks.accuracy)
        demands.push_back({percent(marks.accuracy) + " of the shots must hit", percent(marks.accuracy) + " hits"});
    if (result.train < marks.train && !lost)
        demands.push_back({percent(marks.train) + " of the train must be left", percent(marks.train) + " of the train"});
    return demands;
}

} // namespace

char rankOf(const RoundResult& result, const DifficultySettings& settings)
{
    char rank = 'D';
    for (const RankMarks& marks : kRanks) {
        if (!missing(result, marks, settings).empty())
            break;
        rank = marks.rank;
    }
    return rank;
}

const RankMarks& rankAfter(char rank)
{
    const auto own = std::find_if(kRanks.begin(), kRanks.end(), [&](const RankMarks& marks) { return marks.rank == rank; });
    if (own == kRanks.end())
        return kRanks.front();
    return own + 1 == kRanks.end() ? *own : *(own + 1);
}

std::string wayToNextRank(const RoundResult& result, const DifficultySettings& settings)
{
    const RankMarks& next = rankAfter(rankOf(result, settings));
    const std::vector<Demand> demands = missing(result, next, settings);
    const std::string rank(1, next.rank);
    if (demands.empty())
        return rank + ": there is nothing better!";
    if (demands.size() == 1)
        return rank + ": " + demands.front().sentence;
    std::string line = rank + " needs " + demands.front().item;
    for (size_t i = 1; i < demands.size(); ++i)
        line += (i + 1 < demands.size() ? ", " : " and ") + demands[i].item;
    return line;
}
