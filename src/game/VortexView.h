#pragma once

#include "game/GameMode.h"
#include "game/Vortex.h"

// What one sees and hears of the whirlpool that the rules describe: the shape of the water, the heart on its
// column of water, flotsam that circles it, spray, and the lines of the pull on the train.
namespace vortexview {

// Every step, also when it has gone. The heart turns its face to the viewer.
void show(GameContext& context, const Vortex& vortex, const glm::vec3& viewer, float dt);
void playEvents(GameContext& context, const Vortex& vortex, const Vortex::Events& events);
void hurt(GameContext& context, const glm::vec3& position);
void burst(GameContext& context, const Vortex& vortex); // the heart, in a big fountain
void clear(GameContext& context);

} // namespace vortexview
