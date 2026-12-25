#pragma once

#include "game/SeaTrainRules.h"

#include <optional>
#include <vector>

struct ImDrawList;
struct ImFont;

// Everything the picture on top of the game shows. Drawn with Dear ImGui only.
class SeaTrainHud {
public:
    struct Popup {
        glm::vec3 position{0.0f};
        int points = 0;
        float age = 0.0f;
    };
    struct State {
        State(const SeaTrainRules& r, const PassView& v, const std::vector<Popup>& p) : rules(r), view(v), popups(p) {}

        const SeaTrainRules& rules;
        const PassView& view;
        const std::vector<Popup>& popups;
        glm::vec3 aimDirection{0.0f, 0.0f, 1.0f};
        std::optional<float> bossHealth; // 0..1 while the boss is there
        std::optional<glm::vec3> bossHint;
        bool trackBroken = false;
        float hitMarker = 0.0f;   // 1 right after a hit
        float damageFlash = 0.0f; // 1 right after damage
        float time = 0.0f;
        int bestScore = 0;
        bool newBest = false;
        bool paused = false;
    };
    enum class Action { None, Restart, Resume, Leave };

    static constexpr float kPopupLife = 1.2f;

    Action draw(const State& state, float width, float height);

private:
    struct Canvas;

    void drawMarkers(const Canvas& c, const State& state) const;
    void drawArrows(const Canvas& c, const State& state) const;
    void drawPopups(const Canvas& c, const State& state) const;
    void drawStatus(const Canvas& c, const State& state) const;
    void drawBanner(const Canvas& c, const State& state) const;
    void drawCrosshair(const Canvas& c, const State& state) const;
    Action drawResults(const Canvas& c, const State& state) const;
    Action drawPause(const Canvas& c) const;
};
