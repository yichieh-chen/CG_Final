#pragma once

#include "game/BestScores.h"
#include "game/BossFight.h"
#include "game/ChaseCamera.h"
#include "game/GameMode.h"
#include "game/Hints.h"
#include "game/SeaTrainHud.h"
#include "game/SeaTrainRules.h"
#include "game/SettingsPage.h"
#include "park/ParkMode.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

// Shows the title and rounds of SeaTrainRules: props, effects, sound, the boss,
// the view from behind the gun and the picture on top.
class SeaTrainMode : public GameMode {
public:
    SeaTrainMode(const World& world, std::string scoreFile);

    void enter(GameContext& context) override; // to the title
    void play(GameContext& context, Difficulty difficulty); // starts a round without it
    // Starts with a later act: always the same round, whatever has been played before.
    void playAct(GameContext& context, SeaTrainRules::Act act);
    void leave(GameContext& context) override; // the world is again as it was before enter()
    void update(GameContext& context, const GameInput& input, float dt) override; // after the train has moved
    void drawHud(const GameContext& context, float width, float height) override;

    // The camera with which the picture under the HUD is drawn.
    void setView(const PassView& view)
    {
        m_view = view;
        m_park.setView(view);
    }
    PassView chaseView(float aspect) const { return m_inPark ? m_park.view(aspect) : m_camera.view(aspect); }
    PassView titleView(float aspect) const;

    const glm::vec3& aim() const { return m_inPark ? m_park.aim() : m_aim; } // direction of the crosshair

    bool atTitle() const { return m_title; }
    bool settingsOpen() const { return m_settingsOpen; }
    bool paused() const { return m_inPark ? m_park.paused() : m_paused; }
    // The campaign of the lost park, which has rules, camera and pages of its own.
    void playPark(GameContext& context, std::optional<park::RideId> ride = std::nullopt); // ride: straight into that game
    void playLastBattle(GameContext& context, Difficulty difficulty = Difficulty::Normal); // its end
    void playOpening(GameContext& context); // the same with the film before the map
    bool inPark() const { return m_inPark; }
    bool fromGun() const { return m_inPark ? m_park.fromGun() : !m_title; } // the view and the pointer are those of the gun
    float timeScale() const { return m_inPark ? m_park.timeScale() : 1.0f; } // of the world in the next step
    void setPaused(bool paused);
    bool goBack(); // one step towards the editor: the pause menu, the title; false when it is already there
    bool wantsToLeave() const { return m_wantsToLeave; }
    bool wantsToQuit() const { return m_wantsToQuit; }
    bool takeSettingsChange() { return std::exchange(m_settingsChanged, false); } // the player has changed them since the last call
    bool wantsTour() const { return m_wantsTour; }
    bool usesPointer() const { return m_inPark ? !m_park.fromGun() : m_title || m_paused || m_rules.act() == SeaTrainRules::Act::Results; } // buttons are showing

    GameInput autoplay(); // input of the automatic player
    const ParkMode& park() const { return m_park; }
    const BossFight& boss() const { return m_boss; }

private:
    struct Saved {
        std::vector<ControlPoint> points;
        unsigned trackRevision = 0;
        CurveType curveType = CurveType::BSpline;
        Train train;
        Weather::Mood mood = Weather::Mood::Sunset;
    };

    void restoreTrack(World& world);
    void showTitle(GameContext& context);
    void startRound(GameContext& context);
    void prepareTrain(World& world) const;
    void updateBoss(GameContext& context, const GameInput& input, float dt);
    SeaTrainRules::BossLink bossLink(GameContext& context);
    void playEvents(GameContext& context);
    void updateHints(const Settings& settings, const GameInput& input, float dt);
    void emitTrails(GameContext& context);
    void addProps(World& world) const;
    GameInput mendTrack(const glm::vec3& broken);
    void popup(const glm::vec3& position, int points);

    SeaTrainRules m_rules;
    BossFight m_boss;
    ChaseCamera m_camera;
    SeaTrainHud m_hud;
    PassView m_view;
    glm::vec3 m_aim{0.0f, 0.0f, 1.0f};
    std::optional<Saved> m_saved;
    std::optional<glm::vec3> m_bossHead; // middle of its head while it is there

    std::vector<SeaTrainHud::Popup> m_popups;
    SeaTrainHud::Callout m_callout;
    SeaTrainHud::Catch m_catch;
    float m_hitMarker = 0.0f;
    float m_damageFlash = 0.0f;
    float m_time = 0.0f;
    float m_endingTime = 0.0f; // since the round has been decided
    float m_hurtSoundIn = 0.0f; // bullets hit faster than a monster can cry out
    int m_shots = 0;
    int m_step = 0;
    std::uint32_t m_round = 0;
    BestScores m_best;
    Difficulty m_difficulty = Difficulty::Normal;
    bool m_newBest = false;
    bool m_autoplayed = false; // such a score does not count
    bool m_title = false;
    bool m_paused = false;
    SettingsPage m_settingsPage; // in front of the title or the pause menu
    bool m_settingsOpen = false;
    bool m_settingsChanged = false;
    Hints m_hints;
    glm::vec3 m_mendFrom{0.0f}; // of the automatic player's drag
    float m_mendStart = -1.0f;  // negative: not dragging
    bool m_restart = false;
    bool m_toTitle = false;
    bool m_wantsToLeave = false;
    bool m_wantsToQuit = false;
    bool m_wantsTour = false;
    ParkMode m_park;
    bool m_inPark = false;
    bool m_toPark = false;
    bool m_sawOpening = false; // in this run of the program
};
