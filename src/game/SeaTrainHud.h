#pragma once

#include "game/BestScores.h"
#include "game/SeaTrainRules.h"

#include <optional>
#include <string>
#include <vector>

namespace hud {
struct Canvas;
}

// Everything the picture on top of the game shows. Drawn with Dear ImGui only.
class SeaTrainHud {
public:
    struct Popup {
        glm::vec3 position{0.0f};
        int points = 0;
        float age = 0.0f;
        bool doubled = false; // by the bonus
    };
    // A bonus that has just been shot: its picture flies from there to the display of the train.
    struct Catch {
        Bonuses::Kind kind = Bonuses::Kind::Repair;
        glm::vec3 position{0.0f};
        float age = 1e3f; // seconds
    };
    // Something that has just happened, in large letters.
    struct Callout {
        std::string text;
        std::string detail;
        bool reward = false;
        float age = 1e3f; // seconds; it disappears after kCalloutLife
        bool aside = false; // small, at the left, where it does not hide the boss
    };
    struct State {
        State(const SeaTrainRules& r, const PassView& v, const std::vector<Popup>& p) : rules(r), view(v), popups(p) {}

        const SeaTrainRules& rules;
        const PassView& view;
        const std::vector<Popup>& popups;
        glm::vec3 aimDirection{0.0f, 0.0f, 1.0f};
        std::optional<float> bossHealth; // 0..1 while the boss is there
        std::optional<glm::vec3> bossHint;
        std::optional<glm::vec3> bossFocus; // the hint, or else its head
        bool trackBroken = false;
        float heartHealth = 0.0f; // of the whirlpool, 0..1; its place is in the rules
        float hitMarker = 0.0f;   // 1 right after a hit
        float damageFlash = 0.0f; // 1 right after damage
        float time = 0.0f;
        const Callout* callout = nullptr;
        const Catch* caught = nullptr;
        float endingTime = 0.0f; // since the round has been decided
        const BestScores* best = nullptr;
        bool newBest = false;
        bool title = false;
        std::string titleNote; // small, in a corner
        bool paused = false;
        bool park = false; // the last battle there: it has pages, a score and an ending of its own
    };
    enum class Action { None, Start, Restart, Resume, Title, Tour, Settings, Leave, Quit, Park };

    static constexpr float kPopupLife = 1.2f;
    static constexpr float kCalloutLife = 2.6f;
    static constexpr float kCatchFlight = 0.65f; // seconds until the picture has arrived

    // difficulty is the choice on the title, which the player changes there.
    Action draw(const State& state, Difficulty& difficulty, float width, float height);

private:
    using Canvas = hud::Canvas;

    void drawMarkers(const Canvas& c, const State& state) const;
    void drawArrows(const Canvas& c, const State& state) const;
    void drawPopups(const Canvas& c, const State& state) const;
    void drawStatus(const Canvas& c, const State& state) const;
    void drawBonuses(const Canvas& c, const State& state) const;
    void drawBanner(const Canvas& c, const State& state) const;
    void drawSchools(const Canvas& c, const SeaTrainRules& rules) const;
    void drawCallout(const Canvas& c, const State& state) const;
    void drawCrosshair(const Canvas& c, const State& state) const;
    Action drawTitle(const Canvas& c, const State& state, Difficulty& difficulty) const;
    Action drawResults(const Canvas& c, const State& state) const;
    Action drawPause(const Canvas& c) const;
};
