#pragma once

#include "app/TourStops.h"
#include "core/Ticker.h"

#include <optional>
#include <string>
#include <vector>

// The program presents itself: one stop after another for every graded technique, with a camera
// move, switches that go on and off by themselves and a caption. The table is in TourStops.
// Time counts in sixtieths of a second and every stop sets up its whole scene, so a tour is always the same,
// and a stop looks the same from wherever one comes.
class Tour {
public:
    explicit Tour(tour::Targets targets, tour::Cut cut = tour::Cut::Full);

    void start(int stop = 0); // remembers how everything is
    void end();               // and gives it back
    bool running() const { return m_saved.has_value(); }

    void update(float dt);    // one step of at most 1/60 s, instead of a step of the world
    void handleKeys();        // inside a frame of Dear ImGui
    void draw(float width, float height) const; // the same

    bool showsGame() const { return running() && current().act.has_value(); }
    bool held() const { return m_held; } // the mouse moves the camera
    int stop() const { return m_index; }
    float seconds() const;    // since the stop has begun
    const std::vector<tour::Stop>& stops() const { return m_stops; }
    float length() const;     // seconds of the whole tour
    int steps(int first = 0) const; // from this stop to the end
    // Some gauges count what is drawn. When they look at the picture of this step, the pictures of so
    // many steps after it depend on it: to the end of the stop.
    int countedSteps() const;
    bool showKeys = true; // what one can press, at the first stop

    enum class Command { None, Next, Back, Hold, End };
    void order(Command command) { m_command = command; } // carried out by the next step

private:
    // How everything was before the tour.
    struct Saved {
        std::vector<ControlPoint> points;
        CurveType curveType = CurveType::BSpline;
        Train train;
        Flock flock;
        Boats boats;
        Weather weather;
        float time = 0.0f;
        Camera camera;
        bool chaseView = false;
        WaterSettings water;
        PostSettings post;
        WorldViewSettings view;
        ShowcaseSettings showcase;
        bool headlight = false;
        bool shadows = false;
        bool parallax = false;
        bool rockRelief = false;
        std::vector<bool> tricks;
    };

    const tour::Stop& current() const { return m_stops[static_cast<size_t>(m_index)]; }
    static int stepsOf(const tour::Stop& stop);
    void obey(Command command);
    void begin(int index);
    void clearStage();
    void setScene(const tour::Stop& stop);
    void loadTrack(const char* name);
    bool isDue(float at, const tour::Condition& when) const;
    void doCues();
    void moveCamera(float dt);
    void hold(bool on);
    void recordGauges();

    tour::Targets m_targets;
    std::vector<tour::Stop> m_stops;
    std::optional<Saved> m_saved;
    Command m_command = Command::None;

    int m_index = 0;
    Ticker m_clock; // since the stop has begun
    size_t m_cue = 0; // the next one
    std::string m_tag;
    tour::Tone m_tone = tour::Tone::Plain;
    float m_tagTick = 0.0f; // when it came
    const char* m_item = "";
    float m_itemTick = 0.0f;
    std::vector<std::vector<float>> m_traces; // of the gauges, one value per step

    bool m_held = false;
    int m_shot = -1; // none yet
    CameraPose m_shown;  // what the camera was told last
    CameraPose m_offset; // from the path: what the mouse has done while the tour was held

    std::string m_track; // the one that was loaded last
    unsigned m_trackRevision = 0;
};
