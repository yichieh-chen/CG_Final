// Hell: harder than Hard in every ride, and still to be won by who is good at it. The dolls of the ghost house are only a little above Hard.
#include "core/Assets.h"
#include "park_player.h"

#include <array>
#include <cstdlib>

namespace {

using Make = std::function<std::unique_ptr<park::Attraction>()>;

const std::array<Make, park::kStops> kMakers{park::makeRockets, park::makePirateShip, park::makeFerrisWheel, park::makeCoaster, park::makeGhostHouse, park::makeInkCircle,
                                             [] { return park::makeDragon([](park::RideId) { return true; }); }};

void check(const Make& make, int games = 8)
{
    const int hearts = make()->id() == park::RideId::Dragon ? 5 : 3;
    const auto best = make();
    const parktest::Result good = parktest::playRide(*best, 1, 200.0f, nullptr, Difficulty::Hell);
    CHECK(good.finished && good.hurts < hearts);
    const parktest::Standing skilled = parktest::standing(make, parktest::kSkilled, Difficulty::Hell, hearts, games);
    const parktest::Standing average = parktest::standing(make, parktest::kAverage, Difficulty::Hell, hearts, games);
    const parktest::Standing hard = parktest::standing(make, parktest::kAverage, Difficulty::Hard, hearts, games);
    std::printf("HELL %s: best %d, skilled %.1f lost %.2f, average %.1f lost %.2f; on Hard %.1f lost %.2f\n", best->name(), good.hurts, static_cast<double>(skilled.hurts),
                static_cast<double>(skilled.lost), static_cast<double>(average.hurts), static_cast<double>(average.lost), static_cast<double>(hard.hurts), static_cast<double>(hard.lost));
    CHECK(skilled.lost <= 0.75f);
    CHECK(average.hurts > hard.hurts);
}

} // namespace

int main(int argc, char** argv)
{
    initAssets(argv[0]);
    if (argc > 1) {
        check(kMakers.at(static_cast<std::size_t>(std::atoi(argv[1]))), argc > 2 ? std::atoi(argv[2]) : 8); // which ride, how many games
        return 0;
    }
    constexpr std::array<int, park::kStops> kGames{4, 30, 30, 8, 30, 10, 4}; // the slow ones less often
    for (std::size_t i = 0; i < kMakers.size(); ++i)
        check(kMakers[i], kGames[i]);
}
