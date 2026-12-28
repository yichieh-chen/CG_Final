#pragma once

#include "game/Settings.h"

namespace hud {
struct Canvas;
}

// The page on which a player changes the settings, in front of the title or of a paused round.
// A change is made at once, so that it can be seen and heard while the page is open.
class SettingsPage {
public:
    void open() { m_row = 0; }

    struct Result {
        bool changed = false;
        bool effectsChanged = false; // their volume: the player should hear one now
        bool back = false;
    };
    Result draw(const hud::Canvas& canvas, Settings& settings);

private:
    int m_row = 0; // the one that the arrow keys change
};
