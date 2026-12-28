#pragma once

#include "game/GameMode.h"
#include "game/Terrain.h"
#include "park/Attraction.h"
#include "park/Route.h"

#include <optional>
#include <string>
#include <vector>

// The campaign "The Lost Park". The dragon has drunk the ink of the world. On the map the player picks up to three
// rides, a railway grows between them, and the train brings the colour back: every ride is a game of its own.
class ParkMode : public GameMode {
public:
    explicit ParkMode(const World& world);
    ~ParkMode() override;

    void enter(GameContext& context) override; // to the map
    void enterRide(GameContext& context, park::RideId ride); // straight into that game
    void leave(GameContext& context) override; // the caller gives back track, train and weather
    void update(GameContext& context, const GameInput& input, float dt) override; // dt of the player
    void drawHud(const GameContext& context, float width, float height) override;

    float timeScale() const { return m_paused ? 0.0f : m_scale; } // of the world in the next step
    PassView view(float aspect) const;
    void setView(const PassView& view) { m_view = view; }
    bool paused() const { return m_paused; }
    void setPaused(bool paused) { m_paused = paused && m_phase != Phase::Map; }
    void goBack(); // Esc
    bool wantsTitle() const { return m_wantsTitle; }
    void setDifficulty(Difficulty difficulty) { m_difficulty = difficulty; } // of the rides that begin from now on
    GameInput autoplay();

private:
    enum class Phase { Map, Travel, Card, Ride, Restored, Lost, Finale };
    class LiveFx;
    struct Popup {
        glm::vec3 where{0.0f};
        std::string text;
        ImU32 color = 0;
        float size = 1.0f;
        float age = 0.0f;
        bool star = false;
        float turn = 0.0f;
    };
    struct Bottle {
        float place = 0.0f; // arc length from the start of the route
        int lane = 0;       // -1, 0, 1
        bool rock = false;  // hurts the row
        bool gone = false;
    };

    void go(Phase phase);
    void showMap(GameContext& context);
    void choose(GameContext& context, park::RideId ride);
    void depart(GameContext& context);
    void beginRide(GameContext& context, park::RideId ride);
    void beginRound(GameContext& context);
    void finishRide(GameContext& context);
    void nextStop(GameContext& context);
    void updateMap(GameContext& context, const park::Input& input);
    void updateTravel(GameContext& context, const park::Input& input, float dt);
    void updateRide(GameContext& context, const park::Input& input, float dt);
    void updateLook(GameContext& context, float dt);
    void updateCamera(float dt, const World& world);
    void addProps(World& world);
    void scatterBottles();
    park::Stage stageOf(const GameContext& context, park::RideId ride);
    park::Shot travelShot(const World& world) const;
    int restoredCount() const;
    bool dragonOpen() const { return restoredCount() >= 3; }
    float travelled(const World& world) const;
    void addScore(int points, const glm::vec3& where);

    void drawMap(const hud::Canvas& c);
    void drawTravel(const hud::Canvas& c) const;
    void drawCard(const hud::Canvas& c) const;
    void drawRideStatus(const hud::Canvas& c) const;
    void drawRestored(const hud::Canvas& c);
    void drawLost(const hud::Canvas& c);
    void drawFinale(const hud::Canvas& c);
    void drawPause(const hud::Canvas& c);
    void drawPopups(const hud::Canvas& c) const;

    Terrain m_terrain;
    park::RoutePlanner m_planner;
    std::unique_ptr<LiveFx> m_fx;
    Rng m_rng{7};
    std::array<std::unique_ptr<park::Attraction>, park::kStops> m_rides;
    std::array<float, park::kStops> m_restored{}; // 0..1
    std::array<int, park::kStops> m_stars{};
    std::vector<glm::vec3> m_trail; // ink that the train has left: x, z, radius

    Difficulty m_difficulty = Difficulty::Normal;
    Phase m_phase = Phase::Map;
    float m_phaseTime = 0.0f; // of the player
    std::vector<park::RideId> m_chosen;
    park::Route m_route;
    size_t m_nextStop = 0;
    park::RideId m_ride = park::RideId::Rockets;
    int m_round = 0;
    int m_hearts = 3;
    int m_score = 0;
    int m_rideScore = 0;
    int m_row = 0;       // hits without a miss
    int m_trips = 0;
    bool m_single = false; // entered with enterRide()
    std::vector<Bottle> m_bottles;
    int m_bottlesTaken = 0;
    std::vector<Popup> m_popups;
    float m_scale = 1.0f;
    float m_worldTime = 0.0f;

    park::Shot m_shot;
    PassView m_view;
    float m_aspect = 16.0f / 9.0f;
    bool m_paused = false;
    bool m_wantsTitle = false;
    bool m_auto = false;
    bool m_keptPressed = false; // while everything stood still
    bool m_keptAction = false;
    bool m_keptReleased = false;
    // Wishes of the pages, carried out in the next step.
    std::optional<park::RideId> m_clicked;
    bool m_go = false;
    bool m_again = false;
    bool m_onwards = false;
    float m_lean = 0.0f;
};
