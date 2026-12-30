#pragma once

#include "game/GameMode.h"
#include "game/Terrain.h"
#include "park/Attraction.h"
#include "park/Journey.h"
#include "park/LastBattle.h"
#include "park/Opening.h"
#include "park/Route.h"
#include "park/Sights.h"

#include <future>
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
    void enterBattle(GameContext& context); // the last one, with all rides restored
    void playOpening(GameContext& context); // the film; from the map, and back to it
    void leave(GameContext& context) override; // the caller gives back track, train and weather
    void update(GameContext& context, const GameInput& input, float dt) override; // dt of the player
    void drawHud(const GameContext& context, float width, float height) override;

    float timeScale() const { return m_paused ? 0.0f : m_scale; } // of the world in the next step
    PassView view(float aspect) const;
    void setView(const PassView& view) { m_view = view; }
    bool paused() const { return m_paused; }
    void setPaused(bool paused) { m_paused = paused && m_phase != Phase::Map; }
    void goBack(); // Esc
    bool atFinale() const { return m_phase == Phase::Finale; }
    bool atLoss() const { return m_phase == Phase::Lost; }
    bool atMap() const { return m_phase == Phase::Map; }
    const park::Opening& opening() const { return m_opening; }
    int starsOf(park::RideId ride) const { return m_stars[static_cast<size_t>(ride)]; }
    const LastBattle& battle() const { return m_battle; }
    bool wantsTitle() const { return m_wantsTitle; }
    void setDifficulty(Difficulty difficulty) { m_difficulty = difficulty; } // of the rides that begin from now on
    Difficulty difficulty() const { return m_difficulty; } // the player may have changed it on the map
    bool fromGun() const { return m_phase == Phase::Battle && !m_paused && m_battle.fromGun(); } // the pointer is a crosshair
    const glm::vec3& aim() const { return m_battle.aim(); }
    GameInput autoplay();

private:
    enum class Phase { Opening, Map, Travel, Card, Ride, Restored, Lost, HandOver, Battle, Finale };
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
    struct Drop { // of ink that the train has left on the sea
        glm::vec3 spot{0.0f}; // x, z, radius
        float age = 0.0f;
    };

    void go(Phase phase);
    void showMap(GameContext& context);
    void updateOpening(GameContext& context, const park::Input& input, float dt, float slowed);
    void choose(GameContext& context, park::RideId ride);
    void planRoute(GameContext& context); // for m_chosen, on another thread; updateMap() takes it over
    void takeRoute(GameContext& context, park::Route route);
    void depart(GameContext& context);
    void beginJourney(GameContext& context, float from); // to m_nextStop
    park::Journey::Scene journeyOf(const GameContext& context);
    void moveSea(GameContext& context); // the detailed part of it, to where something goes on
    void leaveInk(const glm::vec3& at, float radius);
    void beginRide(GameContext& context, park::RideId ride);
    void beginRound(GameContext& context);
    void finishRide(GameContext& context);
    void nextStop(GameContext& context);
    void handOver(GameContext& context); // from the ride of the dragon to the last battle
    void beginBattle(GameContext& context);
    void updateBattle(GameContext& context, const GameInput& input, float playerDt, float dt);
    bool dragonWaits() const { return m_dragonHurt; } // it has fled from its ride and is not beaten yet
    int& losses() { return m_losses[m_inBattle ? kBattle : static_cast<size_t>(m_ride)]; }
    int losses() const { return m_losses[m_inBattle ? kBattle : static_cast<size_t>(m_ride)]; }
    const char* advice() const; // what to do now, for the pages
    void updateMap(GameContext& context, const park::Input& input);
    void updateTravel(GameContext& context, const park::Input& input, float dt, float playerDt);
    void updateRide(GameContext& context, const park::Input& input, float dt);
    void updateLook(GameContext& context, float dt);
    void updateCamera(float dt, const World& world);
    void addProps(World& world);
    park::Stage stageOf(const GameContext& context, park::RideId ride);
    int restoredCount() const;
    bool dragonOpen() const { return restoredCount() >= 3; }
    void addScore(int points, const glm::vec3& where);

    void drawMap(const hud::Canvas& c);
    void drawTravel(const hud::Canvas& c);
    void drawCard(const hud::Canvas& c) const;
    void drawRideStatus(const hud::Canvas& c) const;
    void drawRestored(const hud::Canvas& c);
    void drawHandOver(const hud::Canvas& c) const;
    void drawLost(const hud::Canvas& c);
    void drawFinale(const hud::Canvas& c);
    void drawPause(const hud::Canvas& c);
    void drawPopups(const hud::Canvas& c) const;

    static constexpr size_t kBattle = park::kStops; // in m_losses

    Terrain m_terrain;
    park::RoutePlanner m_planner;
    park::Opening m_opening;
    std::unique_ptr<LiveFx> m_fx;
    Rng m_rng{7};
    std::array<std::unique_ptr<park::Attraction>, park::kStops> m_rides;
    std::array<float, park::kStops> m_restored{}; // 0..1
    std::array<int, park::kStops> m_stars{};
    LastBattle m_battle;
    park::Route m_lastRoute; // its railway
    bool m_inBattle = false; // also on its pages
    bool m_dragonHurt = false;
    int m_dragonStars = 0;   // of its ride; they count when it is beaten
    std::array<int, park::kStops + 1> m_losses{}; // since the last success
    std::uint32_t m_battles = 0;
    std::vector<Drop> m_trail;
    std::vector<park::Sight> m_sights;
    std::vector<char> m_seen; // by the train, for each of them

    Difficulty m_difficulty = Difficulty::Normal;
    Phase m_phase = Phase::Map;
    float m_phaseTime = 0.0f; // of the player
    std::vector<park::RideId> m_chosen;
    park::Route m_route;
    std::future<park::Route> m_planning;
    std::vector<park::RideId> m_planned; // what that is for
    size_t m_nextStop = 0;
    park::RideId m_ride = park::RideId::Rockets;
    int m_round = 0;
    int m_hearts = 3;
    int m_mostHearts = 3;
    int m_score = 0;
    int m_rideScore = 0;
    int m_row = 0;       // hits without a miss
    int m_trips = 0;
    bool m_single = false; // entered with enterRide()
    park::Journey m_journey;
    int m_journeys = 0;
    bool m_tankHeart = false; // the tank was full: the next ride has a heart more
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
    bool m_toMap = false;
    bool m_skip = false; // the film
    bool m_film = false; // play it
    bool m_unfolds = false; // the page of the map, after the film
};
