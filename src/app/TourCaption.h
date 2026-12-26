#pragma once

#include "app/TourStops.h"
#include "game/HudCanvas.h"

#include <optional>
#include <string>
#include <vector>

// The writing over the pictures of the tour, in the lettering of the game.
namespace tour {

struct Caption {
    const Stop* stop = nullptr;
    int number = 1; // of the stop, from 1
    int count = 1;
    float seconds = 0.0f; // since the stop has begun
    std::string tag; // the state that is shown now, for example "ARC LENGTH OFF"
    Tone tone = Tone::Plain;
    float tagAge = 0.0f; // seconds
    const std::vector<std::vector<float>>* traces = nullptr; // of the gauges of the stop, one value per step
    bool held = false;
    PassView view; // of the picture below
    std::optional<Hand> hand;
    std::vector<Label> labels;
};

void drawCaption(const Caption& caption, float width, float height);
float captionHeight(float width, float height); // at the lower edge; nothing important should be under it

// Whether the texts of a stop have room.
bool fits(const Stop& stop, float width, float height);

} // namespace tour
