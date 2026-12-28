#pragma once

#include "game/SeaTrainRules.h"

// Plays a round by itself, for tests and for screenshots. eye is where the
// player's ray starts; boss is the point the boss wants the player to look at.
GameInput aimBotInput(const SeaTrainRules& rules, const glm::vec3& eye, const std::optional<glm::vec3>& boss);
