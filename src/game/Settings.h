#pragma once

#include "render/Quality.h"

#include <string>

// What a player can change on the settings page. Kept in a small text file next to the program.
struct Settings {
    Quality quality = Quality::High;
    bool dynamicResolution = false;
    float masterVolume = 0.8f;
    float musicVolume = 0.5f;
    float mouseSpeed = 1.0f;
    bool lightning = true;
    bool fullscreen = false;
};
