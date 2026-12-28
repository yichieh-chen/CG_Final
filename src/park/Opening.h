#pragma once

#include "game/GameMode.h"
#include "game/Tentacle.h"
#include "game/Terrain.h"
#include "park/Attraction.h"
#include "park/Route.h"
#include "render/PostProcess.h"

#include <array>
#include <optional>
#include <vector>

namespace park {

// The film before the campaign: the park in all its colours, the dragon that drinks them, and the one little train
// that still has ink. ParkMode owns one, draws the rides for it and shows its map at the end. All places come from
// padOf(), the sites of the world and the railway, so that nothing here knows how large the park is.
class Opening {
public:
    enum class Scene { Park, Pass, Play, Sea, Rise, Drink, First, Second, Third, Empty, Alone, Map, Count };
    static constexpr std::array<float, static_cast<size_t>(Scene::Count)> kSeconds{3.1f, 2.5f, 2.1f, 1.8f, 3.0f, 3.1f, 1.0f, 1.0f, 1.0f, 2.9f, 3.4f, 7.1f};
    static constexpr float kDeaf = 0.6f; // seconds in which the key that has opened the film does nothing
    static constexpr float length()
    {
        float sum = 0.0f;
        for (const float s : kSeconds)
            sum += s;
        return sum;
    }
    static constexpr float startOf(Scene scene)
    {
        float sum = 0.0f;
        for (size_t i = 0; i < static_cast<size_t>(scene); ++i)
            sum += kSeconds[i];
        return sum;
    }
    struct Caption {
        const char* text;
        float from, to; // seconds in the film
    };
    static const std::vector<Caption>& captions();

    void begin(GameContext& context, const RoutePlanner& planner, Terrain& terrain);
    // dt is that of the player, slowed that of the world. Returns false when the film is over.
    bool update(GameContext& context, Fx& fx, Terrain& terrain, float dt, float slowed, float aspect);
    // Gives everything back. finished: the last picture was the map, so the little train stays where it is.
    void stop(GameContext& context, Terrain& terrain, bool finished);

    bool active() const { return m_active; }
    float time() const { return m_time; }
    Scene scene() const { return m_scene; }
    const Shot& shot() const { return m_shot; }
    float rise() const;   // 0..1, how far the camera is on its way to the map
    float home() const;   // 0..1, how far the rides look as the player has left them
    bool wide() const;    // seen from far away the picture still needs its lines
    float restored(RideId ride) const { return m_life[static_cast<size_t>(ride)]; }
    float clock() const { return m_clock; } // for the rides
    void look(PageLook& look, const World& world) const;
    void addProps(World& world) const;
    void drawHud(const hud::Canvas& c) const;
    const std::vector<glm::vec3>& trail() const { return m_trail; } // ink of the train: x, z, radius

private:
    struct Ribbon {
        glm::vec3 from{0.0f}, over{0.0f}, before{0.0f}, to{0.0f};
        int color = 0;
        float begin = 0.0f, end = 1.0f; // the part of the way that has ink
    };

    struct Burst { // of the fireworks
        glm::vec3 at{0.0f};
        int color = 0;
        float size = 30.0f, age = 0.0f;
    };

    bool passed(float at) const { return m_t >= at && m_before < at; } // in this step, in seconds of the scene
    bool every(float period) const;
    void enter(GameContext& context, Terrain& terrain);
    void layOut(const World& world, const Terrain& terrain); // finds the places of the camera
    glm::vec3 viewpoint(const Terrain& terrain, RideId ride, float angle, float distance, float height) const;
    float placePass(const Track& track, const Terrain& terrain, float best); // returns the new best, lower is better
    float placeAlone(const World& world, const Terrain& terrain);
    bool railsClear(const glm::vec3& eye, const glm::vec3& target) const; // no beams in front of the lens
    glm::vec3 riseEye(const glm::vec3& way) const;
    glm::mat4 head() const;
    glm::vec3 mouth() const;
    void moveDragon(float dt);
    void addDragon(World& world) const;
    void pull(Fx& fx, const Ribbon& ribbon, float dt);
    void running(World& world, float speed) const;

    struct Saved {
        std::vector<ControlPoint> points;
        CurveType curveType = CurveType::BSpline;
        Train train;
        Weather weather;
        float rage = 0.0f;
    };
    std::optional<Saved> m_saved;
    bool m_active = false;
    bool m_gaveTrack = false; // the railway is again the one of the map
    float m_time = 0.0f;      // of the player, since the beginning
    float m_t = 0.0f;         // and in this scene
    float m_before = 0.0f;
    float m_clock = 0.0f;     // of the world
    Scene m_scene = Scene::Park;
    Shot m_shot;
    std::array<float, kStops> m_life{}; // 0 = a grey ruin

    // Places
    glm::vec3 m_middle{0.0f}; // of the park
    float m_reach = 200.0f;   // and how far its rides are from there
    glm::vec3 m_lair{0.0f};   // where the dragon comes up
    RideId m_victim = RideId::FerrisWheel; // the ride beside it
    std::array<RideId, 3> m_next{};        // that lose their colour in a picture of their own
    std::array<glm::vec3, kRides> m_eyes{};
    RideId m_front = RideId::InkCircle; // in front of the view over the whole park
    glm::vec3 m_wideEye{0.0f}, m_wideTarget{0.0f};
    float m_pass = 0.0f;      // where the train passes the wheel, as arc length
    glm::vec3 m_passEye{0.0f};
    std::vector<glm::vec3> m_rails; // of the film, every few steps
    glm::vec3 m_facing{0.0f, 0.0f, 1.0f}; // from the dragon to the camera when it comes up
    float m_side = 1.0f;      // of the camera, beside dragon and ride
    float m_alone = 0.0f;     // place of the little train on its railway
    float m_aloneSide = 1.0f;

    // The dragon
    float m_depth = -70.0f; // height of its neck
    float m_yaw = 0.0f, m_pitch = 0.0f;
    models::BossPose m_pose, m_mood;
    std::vector<Tentacle> m_arms;

    std::vector<Ribbon> m_ribbons;
    std::vector<Burst> m_bursts;
    std::vector<glm::vec3> m_trail;
    float m_lamp = 0.0f; // 0..1
    glm::vec2 m_lampAt{-1e4f}; // canvas units
    Rng m_rng{23};
};

} // namespace park
