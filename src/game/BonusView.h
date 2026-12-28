#pragma once

#include "game/Bonuses.h"
#include "game/GameMode.h"

// What one sees and hears of the bonuses on the sea.
namespace bonusview {

glm::vec3 colorOf(Bonuses::Kind kind);

// Every bonus turns its front to the gun, or nobody could read it. A shining hoop turns around it.
void addProps(World& world, const Bonuses& bonuses, const glm::vec3& gun);
void addCatch(World& world, Bonuses::Kind kind, const glm::vec3& position, float age); // the hoop flies apart
void appear(GameContext& context, Bonuses::Kind kind, const glm::vec3& position);
void burst(GameContext& context, Bonuses::Kind kind, const glm::vec3& position); // it has been shot
void sink(GameContext& context, const glm::vec3& position);

} // namespace bonusview
