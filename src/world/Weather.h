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
    float flash() const { return 0.0f; }    // 0..1, lightning at this moment

private:
    Mood m_mood = Mood::Sunset;
    float m_dusk = 0.0f;
    float m_storm = 0.0f;
};
