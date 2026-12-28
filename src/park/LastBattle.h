#pragma once

#include "game/BossFight.h"
#include "game/ChaseCamera.h"
#include "game/SeaTrainHud.h"
#include "game/SeaTrainRules.h"
#include "park/Rescue.h"
#include "park/Route.h"

#include <array>
#include <optional>
#include <vector>

// The end of the campaign: the gun on the train against the dragon, on a railway through the park. The fight is
// that of the third act of a round (SeaTrainRules, BossFight); new are the place, the help of the rides and the
// ending. ParkMode owns one.
class LastBattle {
public:
    enum class State { Off, Ready, Fighting, Finishing, Won, Lost };
    struct Setup {
        Difficulty difficulty = Difficulty::Normal;
        std::array<bool, park::kRides> restored{};
        bool help = false; // a thicker train, after two defeats
        std::uint32_t seed = 1;
    };

    explicit LastBattle(const World& world);

    void prepare(GameContext& context, const park::Route& route); // the railway, the train and the weather, without the dragon
    void begin(GameContext& context, const Setup& setup);
    void stop(GameContext& context); // at any time; no trace of the dragon is left, and the rails are whole
    // dt has passed for the world, playerDt for the player.
    void update(GameContext& context, park::Fx& fx, const GameInput& input, float playerDt, float dt);
    void addProps(World& world, float playerTime) const;
    void drawHud(const hud::Canvas& canvas, const PassView& view, float width, float height, bool paused);
    GameInput autoplay();

    State state() const { return m_state; }
    bool active() const { return m_state != State::Off; }
    bool fromGun() const { return m_state == State::Fighting; } // the view and the pointer are those of the gun
    bool escaped() const { return m_escaped; }
    PassView view(float aspect) const { return m_camera.view(aspect); }
    park::Shot endShot() const; // of the finishing blow
    const glm::vec3& aim() const { return m_aim; }
    glm::vec3 dragon() const { return m_boss.active() ? m_boss.logic().home() : m_dragon; } // also after its end
    float quality() const; // 0..1
    const SeaTrainRules& rules() const { return m_rules; }
    const BossFight& boss() const { return m_boss; }
    const park::Rescue& rescue() const { return m_rescue; }
    int falls() const { return m_falls; }
    int bombHits() const { return m_bombHits; }

private:
    void updateBoss(GameContext& context, park::Fx& fx, const GameInput& input, float dt);
    SeaTrainRules::BossLink link(GameContext& context);
    void playEvents(GameContext& context, park::Fx& fx);
    void finishingBlow(GameContext& context, park::Fx& fx);
    void popup(const glm::vec3& position, int points);
    void drawHelp(const hud::Canvas& c) const;

    SeaTrainRules m_rules;
    BossFight m_boss;
    ChaseCamera m_camera;
    SeaTrainHud m_hud;
    park::Rescue m_rescue;
    State m_state = State::Off;
    std::optional<glm::vec3> m_head;
    glm::vec3 m_dragon{0.0f};
    glm::vec3 m_endEye{0.0f};
    glm::vec3 m_aim{0.0f, 0.0f, 1.0f};
    std::vector<SeaTrainHud::Popup> m_popups;
    SeaTrainHud::Callout m_callout;
    SeaTrainHud::Catch m_catch;
    Setup m_setup;
    float m_time = 0.0f;       // of the player
    float m_endTime = 0.0f;    // since the last hit
    float m_endingTime = 0.0f; // since a defeat
    float m_hitMarker = 0.0f;
    float m_damageFlash = 0.0f;
    int m_shots = 0;
    int m_falls = 0;
    int m_bombHits = 0;
    bool m_escaped = false;
    // Of the automatic player
    glm::vec3 m_mendFrom{0.0f};
    float m_mendStart = -1.0f;
};
