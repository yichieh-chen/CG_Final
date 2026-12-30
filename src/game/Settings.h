#pragma once

#include "render/ArtStyle.h"
#include "render/Quality.h"

#include <string>

// What a player can change on the settings page. Kept in a small text file next to the program.
struct Settings {
    Quality quality = Quality::High;
    // Who has chosen it. Nobody: the file does not name a level, as at the very first start; the title page then
    // finds one that suits the computer.
    enum class ChosenBy { Player, Computer, Nobody };
    ChosenBy qualityBy = ChosenBy::Player;
    ArtStyle style = ArtStyle::Comic;
    bool dynamicResolution = false;
    float masterVolume = 0.8f;
    float musicVolume = 0.5f;
    float effectsVolume = 1.0f; // everything but the music
    float mouseSpeed = 1.0f;    // times the speed of the pointer on the desktop
    bool lightning = true;
    bool fullscreen = false;
    bool hints = true; // for new players; the game turns them off after the first finished round

    static constexpr float kSlowestMouse = 0.2f;
    static constexpr float kFastestMouse = 2.0f;
};

// The file has one "name value" per line. Playing never depends on it: what is missing or makes no
// sense keeps its default, and a number out of range becomes the nearest one that is allowed.
Settings loadSettings(const std::string& path); // an empty path gives the defaults
bool saveSettings(const Settings& settings, const std::string& path);
