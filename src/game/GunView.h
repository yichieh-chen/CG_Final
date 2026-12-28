#pragma once

#include "game/SeaTrainRules.h"

// The gun on the last car and its bullets, for every mode that lets it fire.
namespace gunview {

void addGun(World& world, const SeaTrainRules& rules);
void addShots(World& world, const SeaTrainRules& rules, int shots); // the flash at the muzzle and the bullets; shots: fired so far
// Shows and sounds events of the gun. False for all others.
bool playEvent(GameContext& context, const SeaTrainRules& rules, const SeaTrainRules::Event& event, int& shots);

} // namespace gunview
