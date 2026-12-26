#pragma once

#include "core/MarchingCubes.h"
#include "game/InkBombs.h"
#include "game/SeaTrainRules.h"

#include <vector>

// The charges of everything that is made of ink. WorldRenderer turns all of
// them into one implicit surface, so drops that come close flow together.
namespace ink {

// A flying drop: a core with smaller drops that circle it, break away and fall back.
// Reaches as far as bullets can hit it.
void addDrop(std::vector<Metaball>& balls, const SeaTrainRules::Projectile& drop);

// The boss sits in a ring of boiling ink, which sinks and shrinks with it.
// neck is the origin of its head; strength goes from 1 to 0 while it dies.
void addBossPool(std::vector<Metaball>& balls, const glm::vec3& neck, float strength, float time);

// Bombs like comets with a tail of drops, what bursts out of them, and the stains they leave.
void addBombs(std::vector<Metaball>& balls, const InkBombs& bombs);

// Ink that wells up in a mouth; full goes from 0 to 1.
void addMouthful(std::vector<Metaball>& balls, const glm::mat4& mouth, float full, float time);

} // namespace ink
