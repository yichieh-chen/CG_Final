// The rocket range can be won, and loses hearts when nobody plays.
#include "core/Assets.h"
#include "park_player.h"

int main(int, char** argv)
{
    initAssets(argv[0]);
    const auto ride = park::makeRockets();
    CHECK(parktest::playRide(*ride, 1).finished);
}
