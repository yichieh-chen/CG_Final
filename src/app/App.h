#pragma once

#include "app/AimPointer.h"
#include "app/Camera.h"
#include "app/KeyGuard.h"
#include "app/Recorder.h"
#include "core/Picking.h"
#include "core/Ticker.h"
#include "game/GameMode.h"
#include "game/Settings.h"
#include "park/Attraction.h"
#include "render/PostProcess.h"
#include "render/WorldRenderer.h"
#include "world/Weather.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

struct GLFWcursor;
struct GLFWmonitor;
struct GLFWwindow;
class Framebuffer;
class Tour;

enum class StartScreen { Title, Editor, Game };

struct AppOptions {
    // When set, simulate for a while without showing it, save one picture and exit.
    std::string screenshotPath;
    float screenshotTime = 2.0f; // simulated seconds
    int width = 1280;
    int height = 720;
    std::optional<CameraMode> camera; // unset: orbit while editing, behind the gun while playing
    bool showUi = true;
    StartScreen start = StartScreen::Title; // Game: on Normal; for a screenshot a computer player takes over
    bool park = false; // with Game: the lost park, beginning with this ride or with its map
    std::optional<park::RideId> ride;
    bool lastBattle = false; // or with its end
    bool opening = false;    // or with the film before the map
    std::string track; // file name in assets/tracks; empty = the default track
    Weather::Mood mood = Weather::Mood::Sunset; // while editing
    std::string scoreFile; // where the best scores are kept; empty = nowhere
    std::string settingsFile; // the same for the settings
    std::string stickerFile;   // the same for the stickers on the train
    std::string stickerFolder; // with pictures of the user
    std::optional<ArtStyle> style; // instead of the one in the settings
    bool decorate = false;     // begin with the stickers, while editing
    std::optional<int> tour; // begins with this stop of the guided tour, counted from 0
    bool shortTour = false;
    std::optional<RecordOptions> record; // saves a video, in a window that nobody sees

    bool benchmark = false; // measure the performance tricks and exit
    std::string benchmarkPath = "benchmark.txt";
    int benchmarkFrames = 0; // per run; 0 = as many as fit into two minutes

    bool interactive() const { return screenshotPath.empty() && !benchmark && !record; } // somebody sits in front of it
};

// Owns the window, the OpenGL context, the UI context and the main loop.
class App {
public:
    explicit App(const AppOptions& options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void run();

private:
    struct Scene; // everything that needs the OpenGL context
    class TourStage; // what the guided tour may do with the application

    void createWindow();
    void initUi();
    void shutdown();

    // What the player did since the last step, which may be some pictures ago.
    struct PendingInput {
        bool pressed = false;
        bool released = false;
        bool action = false;
    };

    void setPlaying(bool playing);
    void watchWindow(); // focus, scale, full screen and pointer; once per frame
    void fitWindow();   // into the desktop
    void setFullscreen(bool on);
    GLFWmonitor* monitorOfWindow() const;
    void updatePointer(); // keeps it in the window while the crosshair stands for it
    void capturePointer();
    void freePointer();
    GameContext gameContext();

    void handleInput();
    void handleKeys();
    void handleEditKeys();
    void handlePlayKeys();
    void updateEditing(const Ray& ray);
    std::vector<int> pointsUnderMouse(const Ray& ray) const; // control points, the topmost first
    WorldViewSettings editView(const PassView& camera, float height) const; // m_view with what depends on the camera
    float panelShare() const; // of the window width
    void frameTrack();
    void toggleSketch();
    void stopSketch();
    void lookAtNewTrack();
    void toggleDecorating();
    void stopDecorating();
    void lookAtCar(int car, bool otherSide);
    void updateDecorating();
    void addDroppedPictures();
    void saveStickers();
    void lookAtShowcase();
    void lookAtDeviation(); // where evenly spaced samples cut a bend short the most
    void lookAt(const glm::vec3& target, float yaw, float pitch, float distance); // from the world view, beside the panel
    void update(float dt); // at most 1/60 s
    void simulate(float dt); // one step of the world
    void startTour(int stop);
    void endTour();
    void updateEditMode(float dt);
    void updatePlayMode(float dt);
    void updateBoats(float dt);
    void showBombs(); // starts the show for the editor
    void updateBombShow(float dt);
    void showWhirlpool(); // the same
    void stirSea(const glm::vec3& where); // a whirlpool begins there
    void stopWhirlpoolShow();
    void updateWhirlpoolShow(float dt);
    void emitSteam(float dt);
    void updateAudio();
    GameInput gameInput();
    void applySettings();
    void watchSpeed(double seconds); // once per picture, with the time since the last one
    void findQuality(double workMilliseconds, double seconds);
    void changeSettings(); // after the player has changed m_settings
    FrameContext frameContext() const; // of the current view
    void render();
    void renderScene(const FrameContext& frame, const WorldViewSettings& view);
    void runBenchmark();
    void record();
    void drawUi();
    void drawOverlay();
    void drawTour();
    bool drawModeButton(const char* label) const;
    Picture readPicture() const; // of the last frame
    void saveScreenshot() const;
    PassView currentView(float aspect) const;
    Ray mouseRay() const;
    glm::vec2 windowSize() const;
    glm::ivec2 outputSize() const; // of the window or the recorded picture, in pixels
    glm::vec2 pointer() const; // in the window: the crosshair or the arrow of the desktop

    AppOptions m_options;
    GLFWwindow* m_window = nullptr;
    bool m_glfwReady = false;
    bool m_uiReady = false;
    GLFWcursor* m_noCursor = nullptr; // a transparent picture
    bool m_captured = false;
    AimPointer m_crosshair;
    std::unique_ptr<KeyGuard> m_keys; // while somebody plays
    bool m_focused = true;
    bool m_hadFocus = false;
    float m_uiScale = 1.0f;
    float m_panelScale = 1.0f; // the scale for which the windows of the editor have their size
    int m_windowed[4] = {}; // position and size to return to from the full screen
    std::unique_ptr<Framebuffer> m_canvas; // takes the place of the window in a recording
    std::unique_ptr<Scene> m_scene;
    std::unique_ptr<TourStage> m_tourStage;
    std::unique_ptr<Tour> m_tour;
    std::optional<int> m_tourWanted; // starts with the next step, at this stop
    bool m_titleAfterTour = false;

    Camera m_camera;
    Settings m_settings;
    bool m_settingsUnsaved = false;
    PostSettings m_post;
    WorldViewSettings m_view;
    Quality m_quality = Quality::High; // drawn with; the tour and the trial borrow it
    QualityTrial m_trial; // at the very first start
    bool m_playing = false;
    bool m_chaseView = true;  // while playing; off: m_camera
    Camera m_editCamera;      // comes back after playing
    Camera m_beforeSketch;    // comes back when no track has been drawn
    PendingInput m_pending;
    std::vector<std::string> m_dropped; // files that the user has dropped on the window
    std::vector<Sticker> m_savedStickers;
    bool m_ranBeforeDecorating = false;
    bool m_headlight = true;
    bool m_showUi = true;
    bool m_dashing = false;
    bool m_dragging = false;
    PointDrag m_drag;
    int m_pointBelow = -1;    // what a second click on a stack of control points selects
    double m_cpuMilliseconds = 0.0;
    float m_steamTimer = 0.0f;
    Ticker m_ticker; // for what is thrown all the time
    bool m_tick = true;
};
