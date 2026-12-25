#pragma once

#include "game/BossFight.h"
#include "game/ChaseCamera.h"
#include "game/GameMode.h"
#include "game/SeaTrainHud.h"
#include "game/SeaTrainRules.h"

#include <optional>
#include <vector>

// Shows a round of SeaTrainRules: props, effects, sound, the boss, the view
// from behind the gun and the picture on top.
class SeaTrainMode : public GameMode {
public:
    explicit SeaTrainMode(const World& world);

    void enter(GameContext& context) override;
    void leave(GameContext& context) override; // the world is again as it was before enter()
    void update(GameContext& context, const GameInput& input, float dt) override; // after the train has moved
    void drawHud(const GameContext& context, float width, float height) override;

    // The camera with which the picture under the HUD is drawn.
    void setView(const PassView& view) { m_view = view; }
    PassView chaseView(float aspect) const { return m_camera.view(aspect); }

    bool paused() const { return m_paused; }
    void togglePause() { m_paused = !m_paused && m_rules.act() != SeaTrainRules::Act::Results; }
    bool wantsToLeave() const { return m_wantsToLeave; }
    bool usesPointer() const { return m_paused || m_rules.act() == SeaTrainRules::Act::Results; } // buttons are showing

    GameInput autoplay(); // input of the automatic player

private:
    struct Saved {
        std::vector<ControlPoint> points;
        unsigned trackRevision = 0;
        CurveType curveType = CurveType::BSpline;
        Train train;
    };

    void startRound(GameContext& context);
    void updateBoss(GameContext& context, const GameInput& input, float dt);
    SeaTrainRules::BossLink bossLink(GameContext& context);
    void playEvents(GameContext& context);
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
    float m_hitMarker = 0.0f;
    float m_damageFlash = 0.0f;
    float m_time = 0.0f;
    float m_hurtSoundIn = 0.0f; // bullets hit faster than a monster can cry out
    int m_shots = 0;
    int m_step = 0;
    std::uint32_t m_round = 0;
    int m_bestScore = 0;
    bool m_newBest = false;
    bool m_paused = false;
    glm::vec3 m_mendFrom{0.0f}; // of the automatic player's drag
    float m_mendStart = -1.0f;  // negative: not dragging
    bool m_restart = false;
    bool m_wantsToLeave = false;
};
