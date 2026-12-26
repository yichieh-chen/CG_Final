#pragma once

#include <glm/glm.hpp>

// The wind blows with the swell; x and z. The same as WIND in wind.glsl.
constexpr glm::vec2 kWindDirection{0.984f, 0.177f};

// The time of the evening and the weather. A game mode only names a mood; the values drift there.
class Weather {
public:
    enum class Mood { Sunset, Dusk, Storm };

    // Switches for the editor panel.
    bool clouds = true;    // they drift
    bool wind = true;      // palms sway
    bool beams = true;     // of the lighthouses
    bool rain = true;
    bool lightning = true; // bright flashes, which some people cannot stand

    void goTo(Mood mood) { m_mood = mood; } // within a few seconds
    void jumpTo(Mood mood);                 // at once
    Mood mood() const { return m_mood; }

    void update(float dt); // fixed step

    float dusk() const { return m_dusk; }   // 0 = the golden evening, 1 = the last light; also during a storm
    float storm() const { return m_storm; } // 0..1
    float rainfall() const;                 // 0..1, how much rain falls; it begins when the clouds have come

    // Lightning, as long as it storms: at irregular moments, but at the same ones in every run.
    struct Strike {
        int number = 0;      // counts up; 0 = none so far
        float age = 1000.0f; // seconds since it began
    };
    const Strike& strike() const { return m_strike; }
    // The light of the last strike at this moment, 0..1. flash() turns the whole picture into silhouettes for
    // two short moments, glow() is what the clouds show. Without the switch there is no flash, and the clouds
    // only glow a little, too slowly to be called one.
    float flash() const;
    float glow() const;
    void strikeNow();                  // unless the last one is hardly over
    void holdLightning(float seconds); // no strike begins before that, while the player has to see something

private:
    Mood m_mood = Mood::Sunset;
    float m_dusk = 0.0f;
    float m_storm = 0.0f;
    Strike m_strike;
    float m_untilStrike = 0.0f; // seconds
};
