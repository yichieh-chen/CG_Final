#pragma once

#include "game/Terrain.h"
#include "park/Attraction.h"
#include "park/Route.h"

#include <utility>
#include <vector>

// The way from one ride to the next. The train collects ink on it: a full tank is one more heart in the next ride.
// Four kinds of them take turns. A mistake costs a little ink and never a heart.
namespace park {

class Journey {
public:
    enum class Kind { Bottles, Lanterns, Gulls, Shadow };
    static constexpr int kKinds = 4;
    enum class State { Off, Running, Result, Over };

    struct Scene {
        World& world;
        Fx& fx;
        Rng& rng;
        const Terrain& terrain;
        std::function<float(const glm::vec2&)> waterHeight;
        PassView view; // for the pointer
        float time = 0.0f;
    };

    // from, to: places on the route. The train already stands at the first one.
    void begin(Scene& scene, const Route& route, float from, float to, Kind kind, Difficulty difficulty);
    void update(Scene& scene, const Input& input, float dt, float playerDt); // sets the speed of the train
    void end(World& world); // at any time: the train is back on its rails
    void skip(Scene& scene); // to the next ride at once, without what the tank would have given

    State state() const { return m_state; }
    bool over() const { return m_state == State::Over; } // the ride may begin
    int hearts() const { return m_state >= State::Result && !m_skipped && full() ? 1 : 0; } // that the next ride gets
    bool full() const { return m_ink >= 0.999f; }
    float ink() const { return m_ink; } // 0..1
    Kind kind() const { return m_kind; }
    float pace() const { return m_pace; }
    bool dashing() const { return m_dash > 0.0f; }
    float lean() const { return m_lean; }
    float travelled(const World& world) const; // since the beginning
    static const char* how(Kind kind); // one line with the keys

    std::vector<glm::vec3> takePaint() { return std::exchange(m_paint, {}); } // where something grey has got its colour back since the last call
    std::vector<glm::vec3> colours(const World& world) const; // x, z and radius: what has to be seen keeps its colour
    Shot shot(const World& world, const Terrain& terrain) const;
    void addProps(World& world, const Scene& scene) const;
    struct Next { // the ride at the end
        const char* name = "";
        ImU32 color = 0;
    };
    void drawHud(const hud::Canvas& c, const Next& next, bool paused); // the button in it is carried out by the next update()
    Input autoplay(const Scene& scene);

private:
    struct Item {
        enum class Type { Bottle, Barrel, Wall, Lantern, Balloon, Ring };
        Type type = Type::Bottle;
        float place = 0.0f; // from the beginning of the journey
        float across = 0.0f; // to the right
        float height = 0.0f; // above the rails; of a lantern: above the sea
        glm::vec3 at{0.0f};
        bool gone = false;
        float since = 1e3f;  // seconds since it was taken, painted or missed
        int color = 0;
    };
    struct Gull {
        float age = 0.0f;
        float side = 1.0f;
        float phase = 0.0f;
        float height = 0.0f;
        bool shooed = false;
        bool away = false; // with the bottle
        float since = 0.0f;
        glm::vec3 at{0.0f};
        glm::vec3 way{0.0f};
    };
    struct Drop { // ink on its way into the tank
        glm::vec3 from{0.0f};
        float age = 0.0f;
        float amount = 0.0f;
        int color = 0;
    };

    void scatterBottles(Scene& scene);
    void scatterLanterns(Scene& scene);
    void scatterRings(Scene& scene);
    void updateBottles(Scene& scene, const Input& input, float dt);
    void updateLanterns(Scene& scene, const Input& input);
    void updateGulls(Scene& scene, const Input& input, float dt);
    void updateShadow(Scene& scene, const Input& input, float dt);
    void addInk(Scene& scene, float amount, const glm::vec3& where, int color);
    void spill(Scene& scene, float amount, const glm::vec3& where, const char* word);
    void look(const Scene& scene); // notes what the pages show
    void hop(World& world) const; // every car where the first one has jumped
    glm::vec3 spot(const World& world, float place, float across, float height) const;
    glm::vec3 funnel(const World& world) const;
    glm::vec3 gullAt(const Scene& scene, const Gull& gull) const;

    State m_state = State::Off;
    Kind m_kind = Kind::Bottles;
    Difficulty m_difficulty = Difficulty::Normal;
    float m_from = 0.0f;   // arc length of the track
    float m_length = 1.0f; // of the way
    float m_pace = 34.0f;
    float m_age = 0.0f;    // of the player
    float m_resultAge = 0.0f;
    float m_ink = 0.0f;
    float m_shown = 0.0f;  // on the gauge
    float m_pulse = 0.0f;
    float m_loss = 0.0f;   // the gauge has just lost something
    float m_unit = 0.1f;   // ink of one bottle, lantern, gull or ring
    bool m_skipped = false;
    bool m_wantsSkip = false;
    float m_skipHeld = 0.0f;
    std::vector<Item> m_items;
    std::vector<Drop> m_drops;
    std::vector<glm::vec3> m_paint;
    float m_lean = 0.0f;
    float m_jump = -1.0f;  // way since the train has jumped; below 0: it has not
    bool m_jumpWanted = false;
    int m_jumped = 0;      // walls
    glm::vec2 m_pointer{0.0f};
    std::vector<Gull> m_gulls;
    float m_nextGull = 0.0f;
    int m_gullsCome = 0;
    int m_done = 0;        // lanterns, gulls or rings, for the hints
    float m_dash = 0.0f;   // seconds left
    float m_rest = 0.0f;   // until the next one
    bool m_dashHeld = false;
    float m_danger = 0.0f; // 0..1, how close the shadow is
    float m_bite = 1e3f;   // seconds since
    float m_autoDelay = 0.0f;
    glm::vec2 m_autoPointer{640.0f, 380.0f};
    // For the pages, see look()
    enum class Call { None, Jump, Dash, Click, Paint, Left, Right };
    Call m_call = Call::None;
    std::vector<ImVec2> m_marks; // canvas units
    float m_way = 0.0f;
};

// Over the train, from behind. fast: a wider look for a dash.
Shot chaseShot(const World& world, const Terrain& terrain, float lean, bool fast);

} // namespace park
