#pragma once

#include "game/GameMode.h"
#include "game/InkBombs.h"

// What one sees and hears of the ink bombs, besides the ink itself (see InkDrops.h).
namespace bombview {

void playEvents(GameContext& context, const std::vector<InkBombs::Event>& events);
void emitTrails(GameContext& context, const InkBombs& bombs, float dt); // what flying bombs lose
void addTargetRings(GameContext& context, const InkBombs& bombs);

} // namespace bombview
