#pragma once

#include "game/FlyingFish.h"
#include "game/GameMode.h"

// What one sees of a school of flying fish.
namespace fishview {

void addProps(World& world, const FishSchool& school); // the bodies with their beating wings
void emitTrails(GameContext& context, const FishSchool& school, int step); // foam over them, drops or a red tail behind them
void leap(GameContext& context, const glm::vec3& position, const glm::vec3& velocity);
void dive(GameContext& context, const glm::vec3& position);
void burst(GameContext& context, const glm::vec3& position); // into comic pieces

} // namespace fishview
