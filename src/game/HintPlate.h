#pragma once

#include "game/Hints.h"
#include "game/SeaTrainHud.h"

// Draws a hint: a picture of the key or the mouse and a few words on a plate that is readable in front
// of any sky. It turns transparent when the crosshair or a target comes near.
void drawHint(const hud::Canvas& canvas, const Hints::Shown& hint, const SeaTrainHud::State& state);
