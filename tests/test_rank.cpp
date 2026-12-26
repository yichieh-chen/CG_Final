// The rank of a round and the line that says how to get a better one.
#include "check.h"

#include "game/Rank.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int order(char rank)
{
    const char* found = std::strchr("DCBAS", rank);
    CHECK(found != nullptr && rank != '\0');
    return static_cast<int>(found - "DCBAS");
}

std::vector<RoundResult> manyResults(int goal)
{
    std::vector<RoundResult> results;
    for (const RoundOutcome outcome : {RoundOutcome::Won, RoundOutcome::Escaped, RoundOutcome::Lost})
        for (int score = 0; score <= 13; ++score)
            for (int accuracy = 0; accuracy <= 10; ++accuracy)
                for (int train = 0; train <= 10; ++train)
                    results.push_back({score * goal / 10, 0.1f * static_cast<float>(accuracy), 0.1f * static_cast<float>(train), outcome});
    return results;
}

// More of one part never costs a rank.
void testMonotone()
{
    for (const DifficultySettings& settings : kDifficulties) {
        for (const RoundResult& result : manyResults(settings.goal)) {
            const int rank = order(rankOf(result, settings));
            RoundResult better = result;
            better.score += settings.goal / 7;
            CHECK(order(rankOf(better, settings)) >= rank);
            better = result;
            better.accuracy += 0.13f;
            CHECK(order(rankOf(better, settings)) >= rank);
            better = result;
            better.train += 0.13f;
            CHECK(order(rankOf(better, settings)) >= rank);
            better = result;
            better.outcome = RoundOutcome::Won;
            CHECK(order(rankOf(better, settings)) >= rank);
        }
    }
}

void testLimits()
{
    for (const DifficultySettings& settings : kDifficulties) {
        const int plenty = 3 * settings.goal;
        CHECK(rankOf({}, settings) == 'D');
        CHECK(rankOf({plenty, 1.0f, 1.0f, RoundOutcome::Won}, settings) == 'S');
        CHECK(rankOf({plenty, 1.0f, 1.0f, RoundOutcome::Escaped}, settings) == 'B');
        CHECK(rankOf({plenty, 1.0f, 1.0f, RoundOutcome::Lost}, settings) == 'C');
        // An S needs all three parts, not two and a half.
        CHECK(rankOf({settings.goal * 9 / 10, 1.0f, 1.0f, RoundOutcome::Won}, settings) == 'A');
        CHECK(rankOf({plenty, 0.69f, 1.0f, RoundOutcome::Won}, settings) == 'A');
        CHECK(rankOf({plenty, 1.0f, 0.7f, RoundOutcome::Won}, settings) == 'A');
        // To hold the button all the time is not enough for a good rank, however long it goes on.
        CHECK(order(rankOf({plenty, 0.25f, 1.0f, RoundOutcome::Won}, settings)) < order('B'));
    }
    for (size_t i = 1; i < kRanks.size(); ++i) {
        const RankMarks& lower = kRanks[i - 1];
        const RankMarks& higher = kRanks[i];
        CHECK(order(lower.rank) + 1 == order(higher.rank));
        CHECK(lower.score < higher.score && lower.accuracy < higher.accuracy && lower.train < higher.train);
    }
}

bool names(const std::string& line, const char* word)
{
    return line.find(word) != std::string::npos;
}

// Who does exactly what the line says gets the rank that it promises, or an even better one.
void testWayToNextRank()
{
    for (const DifficultySettings& settings : kDifficulties) {
        for (const RoundResult& result : manyResults(settings.goal)) {
            const char rank = rankOf(result, settings);
            const RankMarks& next = rankAfter(rank);
            const std::string line = wayToNextRank(result, settings);
            CHECK(line.front() == next.rank && line.size() < 80);
            if (rank == 'S') {
                CHECK(next.rank == 'S');
                continue;
            }
            CHECK(order(next.rank) == order(rank) + 1);
            RoundResult better = result;
            if (names(line, "victory") || names(line, "dragon"))
                better.outcome = RoundOutcome::Won;
            if (names(line, "surviv")) {
                better.outcome = RoundOutcome::Escaped;
                better.train = std::max(better.train, next.train); // it says nothing about a train that is lost
            }
            if (names(line, "points"))
                better.score = static_cast<int>(std::lround(next.score * static_cast<float>(settings.goal)));
            if (names(line, "hit"))
                better.accuracy = next.accuracy;
            if (names(line, "of the train"))
                better.train = next.train;
            CHECK(order(rankOf(better, settings)) >= order(next.rank));
        }
    }
    const DifficultySettings& normal = settingsOf(Difficulty::Normal);
    CHECK(wayToNextRank({normal.goal, 0.6f, 1.0f, RoundOutcome::Won}, normal) == "S: 70 % of the shots must hit");
}

} // namespace

int main()
{
    testMonotone();
    testLimits();
    testWayToNextRank();
    std::puts("rank tests passed");
    return 0;
}
