#include "game/BossFight.h"

void BossFight::start(GameContext&) {}
void BossFight::stop(GameContext&) {}
BossFight::StepResult BossFight::update(GameContext&, const GameInput&, float) { return {}; }
bool BossFight::hit(GameContext&, const glm::vec3&, float, int) { return false; }
float BossFight::healthFraction() const { return 0.0f; }
bool BossFight::trackBroken() const { return false; }
std::optional<glm::vec3> BossFight::hint() const { return std::nullopt; }
bool BossFight::capturingMouse() const { return false; }
