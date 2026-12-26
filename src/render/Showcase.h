#pragma once

#include "core/Ticker.h"
#include "render/RenderTypes.h"

#include <array>
#include <string>
#include <vector>

class ParticleSystem;

struct ShowcaseSettings {
    bool visible = false;
    int creature = 0;            // 0 = sea monster, 1 = boss head, 2 = flying fish, 3 = the bonuses
    bool compareLevels = false;  // all four subdivision levels side by side
    bool wireframe = false;
    float dissolve = 0.0f;       // 0 = intact, 1 = gone
};

// Creatures and bonuses of the game on stone stands in the sea, so that the subdivision, the pixel
// shatter and the beating wings of the flying fish can be shown in the editor.
class Showcase {
public:
    static constexpr int kLevels = 4; // 0..3
    static const glm::vec3 kCenter;   // open water in front of the first view, in the sun
    static constexpr glm::vec3 kBossMouth{0.0f, 12.0f, 7.5f}; // of the boss head on its stand, from the center

    ShowcaseSettings settings;

    void shatter() { m_shatterTime = 0.0f; } // breaks the creature and brings it back
    void mend() { m_shatterTime = -1.0f; settings.dissolve = 0.0f; } // at once
    bool shattering() const { return m_shatterTime >= 0.0f; }
    void update(float dt, ParticleSystem& particles);

    // Adds what is visible; level is the subdivision when only one creature stands there.
    void append(RenderList& items, int level);

    struct Tag {
        glm::vec3 position; // above the creature
        std::string text;   // name or level, and number of triangles
    };
    std::vector<Tag> tags(int level) const;
    float halfWidth() const; // of the whole exhibition

private:
    struct Exhibit {
        glm::vec3 stand;
        int level; // or which bonus
    };
    struct CreatureMesh {
        Mesh surface;
        Mesh edges; // the same shape in white, for the wireframe
    };
    bool isFish() const { return settings.creature == 2; }
    bool isBonus() const { return settings.creature == 3; }
    int standCount() const;
    std::vector<Exhibit> exhibits(int level) const;
    const CreatureMesh& load(int level);
    void addFish(RenderList& items, const glm::mat4& stand);
    void add(RenderList& items, const CreatureMesh& mesh, const glm::mat4& model) const;

    std::array<std::array<CreatureMesh, kLevels>, 2> m_creatures;
    std::array<CreatureMesh, 3> m_bonuses;
    CreatureMesh m_fish;
    CreatureMesh m_fishWing;
    Mesh m_stand;
    float m_time = 0.0f;         // for the wings and the turning bonuses
    float m_shatterTime = -1.0f; // negative = not running
    Ticker m_ticker;             // for the chips
};
