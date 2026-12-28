#include "app/App.h"

#include "app/Audio.h"
#include "app/Benchmark.h"
#include "app/FramePacer.h"
#include "app/Tour.h"
#include "app/TourCaption.h"
#include "app/WindowIcon.h"
#include "core/Assets.h"
#include "core/Models.h"
#include "game/BombView.h"
#include "game/InkDrops.h"
#include "game/SeaTrainMode.h"
#include "game/Terrain.h"
#include "game/VortexView.h"
#include "gfx/Framebuffer.h"
#include "render/GpuTimer.h"
#include "render/LightBeam.h"
#include "render/ParticleSystem.h"
#include "render/PerformanceTricks.h"
#include "render/Quality.h"
#include "render/SceneRenderer.h"
#include "render/Showcase.h"
#include "render/Sky.h"
#include "render/Storm.h"
#include "render/Water.h"
#include "ui/ComicStyle.h"
#include "ui/EditorPanel.h"
#include "ui/SketchTool.h"
#include "ui/StickerTool.h"
#include "ui/TrackOverlay.h"
#include "world/TrackHistory.h"
#include "world/World.h"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h> // SetKeyOwner

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr float kFixedDt = Ticker::kTick; // of pictures and films, which are the same every time
constexpr float kMinPointPixels = 9.0f; // radius of a control point in the world view, however far away
constexpr float kTanHalfFov = 0.466f; // of the world view

void onGlfwError(int code, const char* message)
{
    std::fprintf(stderr, "GLFW error %d: %s\n", code, message);
}

// What the orbit view may not go through. A lighthouse counts as a steep cone, so that the eye
// slides over it.
Camera::GroundFn cameraGround(const World& world, const Terrain& terrain)
{
    std::vector<glm::vec4> cones; // x, z, top, radius
    for (const IslandSite& site : world.sites) {
        const glm::vec3& p = site.position;
        if (site.lighthouseHeight > 0.0f)
            cones.emplace_back(p.x, p.z, terrain.height(p.x, p.z) + site.lighthouseHeight + 2.0f, 0.15f * site.lighthouseHeight);
    }
    return [&terrain, cones](float x, float z) {
        float height = terrain.height(x, z);
        for (const glm::vec4& cone : cones) {
            const float outside = std::max(glm::distance(glm::vec2(x, z), glm::vec2(cone)) - cone.w, 0.0f);
            height = std::max(height, cone.z - 3.0f * outside);
        }
        return height;
    };
}

} // namespace

struct App::Scene {
    World world;
    WorldRenderer worldRenderer;
    SceneRenderer sceneRenderer;
    Sky sky;
    Water water;
    PostProcess post;
    LightBeam beam;
    Storm storm;
    ParticleSystem particles;
    EditorPanel editor;
    Audio audio;
    SeaTrainMode game;
    SceneStats stats; // of the last finished frame

    Terrain terrain{world.sites};
    TrackHistory history{world.track};
    TrackOverlay overlay;
    SketchTool sketch;
    StickerTool stickerTool;
    Showcase showcase;
    InkBombs shownBombs;
    int bombsToShow = 0;
    float nextBombIn = 0.0f;
    Vortex shownVortex;
    GpuTimer gpuTimer;
    DynamicResolution resolution;

    Scene(const std::string& scoreFile, const std::string& stickerFolder, Audio::Output output)
        : worldRenderer(world, stickerFolder), audio(output), game(world, scoreFile)
    {
        water.setSky(sky.cubemap());
        particles.onWaterHit = [this](const glm::vec3& p, float radius) {
            water.addDrop({p.x, p.z}, 1.2f, -2.0f * radius);
        };
    }
};

class App::TourStage final : public tour::Stage {
public:
    explicit TourStage(App& app) : m_app(app), m_scene(*app.m_scene) {}

    void simulate(float dt) override { m_app.simulate(dt); }
    void mute(bool on) override
    {
        m_scene.audio.muted = on;
        if (!on)
            m_scene.water.forgetOldRipples();
    }
    void tidyUp() override
    {
        m_scene.particles.clear();
        m_scene.water.calm();
        m_scene.showcase.mend();
        m_app.stopWhirlpoolShow();
        m_app.m_steamTimer = 0.0f;
    }
    void setQuality(Quality quality) override { m_app.m_quality = quality; }
    int railSamples() const override { return m_scene.worldRenderer.railSamples(); }
    PassView shownView() const override
    {
        const glm::vec2 size = m_app.windowSize();
        return m_app.currentView(size.x / size.y);
    }

    void playAct(SeaTrainRules::Act act) override
    {
        m_app.setPlaying(true);
        GameContext context = m_app.gameContext();
        m_scene.game.playAct(context, act);
    }
    const BossFight& boss() const override { return m_scene.game.boss(); }
    void stopPlaying() override
    {
        m_app.setPlaying(false);
        m_scene.audio.setMusic(Audio::Music::Calm);
    }

    void throwStone(const glm::vec3& where, float size) override
    {
        m_scene.water.addDrop({where.x, where.z}, 3.0f * size, -3.0f * size);
        m_scene.particles.splash(where, 1.2f * size);
        m_scene.audio.playAt(Sound::Splash, where);
    }
    void openWhirlpool(const glm::vec3& where) override { m_app.stirSea(where); }
    void explode(const glm::vec3& where) override
    {
        m_scene.particles.explosion(where, 3.0f);
        m_scene.world.flock.scare(where, 80.0f);
        m_scene.audio.playAt(Sound::Explosion, where);
    }
    void shatterCreature() override { m_scene.showcase.shatter(); }

private:
    App& m_app;
    Scene& m_scene;
};

App::App(const AppOptions& options) : m_options(options), m_settings(loadSettings(options.settingsFile))
{
    m_settings.style = options.style.value_or(m_settings.style);
    m_camera.mode = options.camera.value_or(CameraMode::Orbit);
    m_showUi = options.showUi;
    m_view.controlPoints = options.showUi;
    try {
        createWindow();
        initUi();
        const bool silent = !options.interactive() || std::getenv("SEATRAIN_SILENT"); // nobody listens to pictures and tests
        const Audio::Output output = !options.record ? (silent ? Audio::Output::Nowhere : Audio::Output::Device) : savesSound(*options.record) ? Audio::Output::Offline : Audio::Output::Nowhere;
        m_scene = std::make_unique<Scene>(options.scoreFile, options.stickerFolder, output);
        World& world = m_scene->world;
        if (!options.stickerFile.empty())
            world.stickers = m_savedStickers = stickers::load(options.stickerFile);
        m_camera.setGround(cameraGround(world, m_scene->terrain));
        if (options.track.empty())
            world.train.place(world.track, 0.29f * world.track.length()); // on the climb in front of the first view
        else
            world.track.load(assetPath("tracks/" + options.track));
        m_scene->history = TrackHistory(world.track);
        world.weather.jumpTo(options.mood);
        applySettings();
        frameTrack();
        if (options.start != StartScreen::Editor)
            setPlaying(true);
        if (options.start == StartScreen::Game) {
            GameContext context = gameContext();
            if (options.lastBattle)
                m_scene->game.playLastBattle(context);
            else if (options.opening)
                m_scene->game.playOpening(context);
            else if (options.park)
                m_scene->game.playPark(context, options.ride);
            else
                m_scene->game.play(context, Difficulty::Normal);
        }
        Scene& s = *m_scene;
        m_tourStage = std::make_unique<TourStage>(*this);
        m_tour = std::make_unique<Tour>(tour::Targets{
            world, m_camera, m_chaseView, s.water.settings, m_post, m_view, s.showcase.settings, s.sketch, m_headlight, s.sceneRenderer.shadows,
            s.sceneRenderer.parallax, s.sceneRenderer.rockRelief, performanceTricks(s.sceneRenderer, s.water.settings, m_view), m_settings, s.stats, *m_tourStage},
            options.shortTour ? tour::Cut::Short : tour::Cut::Full);
        m_tourWanted = options.tour;
        if (options.decorate && !m_playing)
            toggleDecorating();
    } catch (...) {
        shutdown(); // the destructor does not run when a constructor throws
        throw;
    }
}

App::~App()
{
    shutdown();
}

void App::createWindow()
{
    glfwSetErrorCallback(onGlfwError);
    if (!glfwInit())
        throw std::runtime_error("cannot initialise GLFW");
    m_glfwReady = true;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    if (m_options.screenshotPath.empty()) // a picture has exactly the size asked for
        glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, m_options.record ? GLFW_FALSE : GLFW_TRUE);
    m_window = glfwCreateWindow(m_options.width, m_options.height, "Sea Train", nullptr, nullptr);
    if (!m_window)
        throw std::runtime_error("This computer cannot open a window with OpenGL 4.1.\nA newer driver of the graphics card may help.");

    glfwSetWindowUserPointer(m_window, this);
    glfwSetDropCallback(m_window, [](GLFWwindow* window, int count, const char** paths) {
        auto& dropped = static_cast<App*>(glfwGetWindowUserPointer(window))->m_dropped;
        dropped.insert(dropped.end(), paths, paths + count);
    });
    glfwMakeContextCurrent(m_window);
    if (!gladLoadGL(glfwGetProcAddress))
        throw std::runtime_error("cannot load OpenGL functions");
    glfwSwapInterval(1);

    unsigned char pixels[4 * 16 * 16] = {};
    pixels[3] = 1; // Windows ignores the alpha of a picture without any, and would show a black square
    const GLFWimage nothing{16, 16, pixels};
    m_noCursor = glfwCreateCursor(&nothing, 0, 0);
    setWindowIcon(m_window);
    if (m_options.interactive()) {
        m_keys = std::make_unique<KeyGuard>(m_window);
        fitWindow();
        setFullscreen(m_settings.fullscreen);
    }
    // The size of a video must not depend on the desktop, and nobody may cover it with another window.
    if (m_options.record) {
        m_canvas = std::make_unique<Framebuffer>(m_options.record->width, m_options.record->height, std::vector<GLenum>{GL_RGBA8}, 0);
        Framebuffer::replaceDefault(m_canvas.get());
    }
}

void App::initUi()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    m_uiReady = true;
    ImGui::GetIO().IniFilename = nullptr; // same layout on every launch
    useComicStyle();
    if (m_options.record) { // room for every letter: one that is thrown out comes back a little different
        ImGui::GetIO().Fonts->TexMinWidth = 2048;
        ImGui::GetIO().Fonts->TexMinHeight = 2048;
    }
    ImGui::GetIO().Fonts->AddFontDefaultVector(); // stays sharp at the sizes of the HUD
    if (!ImGui_ImplGlfw_InitForOpenGL(m_window, true) || !ImGui_ImplOpenGL3_Init("#version 410 core"))
        throw std::runtime_error("cannot initialise Dear ImGui");
}

void App::shutdown()
{
    m_tour.reset();
    m_tourStage.reset();
    m_scene.reset(); // needs the context
    Framebuffer::replaceDefault(nullptr);
    m_canvas.reset();
    if (m_uiReady) {
        if (ImGui::GetIO().BackendRendererUserData)
            ImGui_ImplOpenGL3_Shutdown();
        if (ImGui::GetIO().BackendPlatformUserData)
            ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        m_uiReady = false;
    }
    m_keys.reset();
    if (m_window) {
        glfwDestroyWindow(m_window);
        m_window = nullptr;
    }
    if (m_glfwReady) {
        glfwTerminate();
        m_glfwReady = false;
    }
    m_noCursor = nullptr; // glfwTerminate() has destroyed it
}

void App::watchWindow()
{
    if (!m_options.screenshotPath.empty())
        return;
    const bool inFront = glfwGetWindowAttrib(m_window, GLFW_FOCUSED) == GLFW_TRUE;
    if (m_keys)
        m_keys->watch(inFront);
    // A window that never gets the focus, as without a window manager, cannot lose it either.
    m_hadFocus = m_hadFocus || inFront;
    const bool focused = inFront || !m_hadFocus;
    if (m_focused && !focused && m_playing && !m_tour->running())
        m_scene->game.setPaused(true);
    m_focused = focused;
    updatePointer(); // first: after a change of the window it has to wait for the next frame
    setFullscreen(m_settings.fullscreen);

    // On a dense screen the content is to be larger, as far as the units of the window are not larger already.
    float content = 1.0f;
    int points = 0;
    int pixels = 0;
    glfwGetWindowContentScale(m_window, &content, nullptr);
    glfwGetWindowSize(m_window, &points, nullptr);
    glfwGetFramebufferSize(m_window, &pixels, nullptr);
    if (points <= 0 || pixels <= 0)
        return; // minimised
    const float scale = glm::clamp(content * static_cast<float>(points) / static_cast<float>(pixels), 1.0f, 4.0f);
    if (scale != m_uiScale) {
        ImGuiStyle& style = ImGui::GetStyle();
        style.ScaleAllSizes(scale / m_uiScale);
        style.FontScaleDpi = scale;
        m_uiScale = scale;
    }
}

// On a dense screen the window is larger than asked for, on a small one the desktop may be too small.
void App::fitWindow()
{
    GLFWmonitor* monitor = monitorOfWindow();
    if (!monitor)
        return;
    int desktop[4] = {}; // position and size, without the task bar
    int frame[4] = {};   // left, top, right, bottom
    glm::ivec2 size(0);
    glfwGetMonitorWorkarea(monitor, &desktop[0], &desktop[1], &desktop[2], &desktop[3]);
    glfwGetWindowFrameSize(m_window, &frame[0], &frame[1], &frame[2], &frame[3]);
    glfwGetWindowSize(m_window, &size.x, &size.y);
    const glm::ivec2 room(desktop[2] - frame[0] - frame[2], desktop[3] - frame[1] - frame[3]);
    if (size.x <= 0 || size.y <= 0 || room.x <= 0 || room.y <= 0)
        return;
    const glm::vec2 share = glm::vec2(room) / glm::vec2(size);
    size = glm::ivec2(std::min(std::min(share.x, share.y), 1.0f) * glm::vec2(size));
    glfwSetWindowSize(m_window, size.x, size.y);
    glfwSetWindowPos(m_window, desktop[0] + frame[0] + (room.x - size.x) / 2, desktop[1] + frame[1] + (room.y - size.y) / 2);
}

// GLFW keeps a window in full screen above all others and hides it when it loses the focus. Both
// belong together: without the hiding, a program chosen with Alt+Tab would stay behind the game.
void App::setFullscreen(bool on)
{
    if (on == (glfwGetWindowMonitor(m_window) != nullptr))
        return;
    if (m_captured)
        freePointer(); // or the move of the window would look like one of the hand
    if (!on) {
        glfwSetWindowMonitor(m_window, nullptr, m_windowed[0], m_windowed[1], m_windowed[2], m_windowed[3], GLFW_DONT_CARE);
        return;
    }
    glfwGetWindowPos(m_window, &m_windowed[0], &m_windowed[1]);
    glfwGetWindowSize(m_window, &m_windowed[2], &m_windowed[3]);
    GLFWmonitor* monitor = monitorOfWindow();
    if (const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr) // the current one, so nothing flickers
        glfwSetWindowMonitor(m_window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
}

// The one that shows the middle of the window.
GLFWmonitor* App::monitorOfWindow() const
{
    int x = 0;
    int y = 0;
    glfwGetWindowPos(m_window, &x, &y);
    x += static_cast<int>(0.5f * windowSize().x);
    y += static_cast<int>(0.5f * windowSize().y);
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    GLFWmonitor* best = glfwGetPrimaryMonitor();
    for (int i = 0; i < count; ++i) {
        int left = 0;
        int top = 0;
        glfwGetMonitorPos(monitors[i], &left, &top);
        const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
        if (mode && x >= left && x < left + mode->width && y >= top && y < top + mode->height)
            best = monitors[i];
    }
    return best;
}

void App::updatePointer()
{
    const bool capture = m_playing && !m_tour->running() && !m_scene->game.usesPointer() && m_focused;
    if (capture && !m_captured)
        capturePointer();
    if (!capture && m_captured)
        freePointer();
    if (!m_captured)
        return;
    glm::dvec2 at(0.0);
    glfwGetCursorPos(m_window, &at.x, &at.y);
    if (glfwGetInputMode(m_window, GLFW_CURSOR) == GLFW_CURSOR_CAPTURED)
        m_crosshair.place(at, windowSize());
    else
        m_crosshair.follow(at, windowSize(), m_settings.mouseSpeed);
}

// At the speed of the desktop the crosshair is where the pointer is. That is the safest way, also for
// a touch screen or a remote desktop. For another speed GLFW counts the steps of a pointer without borders.
void App::capturePointer()
{
    m_captured = true;
    m_pending = {}; // the click on the button was not meant for the gun
    // Dear ImGui would release the pointer again when it sets its own cursor.
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    if (m_settings.mouseSpeed == 1.0f) {
        const glm::dvec2 at(m_crosshair.position(windowSize()));
        glfwSetCursorPos(m_window, at.x, at.y);
        glfwSetCursor(m_window, m_noCursor); // the crosshair takes its place
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_CAPTURED);
    } else {
        glm::dvec2 at(0.0);
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glfwGetCursorPos(m_window, &at.x, &at.y);
        m_crosshair.hold(at);
    }
}

void App::freePointer()
{
    m_captured = false;
    glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    glfwSetCursor(m_window, nullptr);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    if (!m_focused)
        return; // it belongs to another program now
    const glm::vec2 at = m_crosshair.position(windowSize());
    glfwSetCursorPos(m_window, static_cast<double>(at.x), static_cast<double>(at.y));
    io.AddMousePosEvent(at.x, at.y); // GLFW reports only what the hand does
}

glm::vec2 App::windowSize() const
{
    if (m_canvas)
        return outputSize();
    int width = 0;
    int height = 0;
    glfwGetWindowSize(m_window, &width, &height);
    return {std::max(width, 1), std::max(height, 1)};
}

glm::ivec2 App::outputSize() const
{
    glm::ivec2 size(0);
    if (m_canvas)
        size = {m_canvas->width(), m_canvas->height()};
    else
        glfwGetFramebufferSize(m_window, &size.x, &size.y);
    return size;
}

PassView App::currentView(float aspect) const
{
    if (m_playing && m_scene->game.atTitle())
        return m_scene->game.titleView(aspect);
    return m_playing && m_chaseView ? m_scene->game.chaseView(aspect) : m_camera.view(aspect);
}

glm::vec2 App::pointer() const
{
    if (m_captured || !ImGui::IsMousePosValid()) // nowhere: another program has the focus
        return m_crosshair.position(windowSize());
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    return {mouse.x, mouse.y};
}

Ray App::mouseRay() const
{
    const glm::vec2 size = windowSize();
    const PassView view = currentView(size.x / size.y);
    return screenRay(pointer(), size, view.view, view.projection);
}

void App::run()
{
    if (!m_options.screenshotPath.empty()) {
        m_scene->world.train.running = true;
        for (float t = 0.0f; t < m_options.screenshotTime; t += kFixedDt)
            update(kFixedDt);
        for (int i = 0; i < 3; ++i) { // ImGui needs a few frames to settle its layout
            glfwPollEvents();
            render();
        }
        saveScreenshot();
        return;
    }

    if (m_options.benchmark) {
        runBenchmark();
        return;
    }
    if (m_options.record) {
        record();
        return;
    }

    double previous = glfwGetTime();
    FramePacer pacer;
    while (!glfwWindowShouldClose(m_window)) {
        glfwPollEvents();
        watchWindow();
        const double now = glfwGetTime();
        const FramePacer::Steps steps = pacer.next(now - previous);
        watchSpeed(now - previous);
        previous = now;
        for (int i = 0; i < steps.count; ++i)
            update(steps.dt);
        render();
        m_cpuMilliseconds += 0.1 * (1000.0 * (glfwGetTime() - now) - m_cpuMilliseconds);
        glfwSwapBuffers(m_window);
    }
}

// Neither the clock nor the mouse, the settings of the player or the speed of the computer has a part in it.
void App::record()
{
    Scene& s = *m_scene;
    const RecordOptions& options = *m_options.record;
    m_settings = Settings();
    m_settings.style = m_options.style.value_or(m_settings.style);
    m_settings.dynamicResolution = false;
    applySettings();
    s.world.train.running = true;
    s.water.exact = true;
    s.audio.waitUntilLoaded();
    m_tour->showKeys = false;

    constexpr float kMinute = 60.0f;
    const int whole = m_options.tour ? m_tour->steps(*m_options.tour) : std::numeric_limits<int>::max();
    if (whole == 0)
        throw std::runtime_error("the tour has no such stop");
    const float seconds = options.seconds > 0.0f ? options.seconds : m_options.tour ? m_tour->length() : kMinute;
    const int steps = std::min(static_cast<int>(std::lround(seconds * Recorder::kStepsPerSecond)), whole);
    Recorder::Program program;
    program.step = [this] { update(kFixedDt); };
    program.sound = [&s](float* stereo, int samples) { s.audio.render(stereo, samples); };
    program.draw = [this, settled = false]() mutable {
        glfwPollEvents();
        for (; !settled; settled = true) { // Dear ImGui needs a few frames to settle its layout
            render();
            render();
        }
        render();
        return readPicture();
    };
    program.dependentSteps = [this] { return m_tour->countedSteps(); };
    program.skip = [this, whole](int step) { // a stop is the same whatever came before it
        int left = 0;
        while (m_tourWanted && *m_tourWanted + 1 < static_cast<int>(m_tour->stops().size()) && whole - m_tour->steps(*m_tourWanted + 1) <= step)
            left = whole - m_tour->steps(++*m_tourWanted);
        return left;
    };
    Recorder(options, steps).run(program);
}

// The same scene and camera path once with all performance tricks, once without each of them and
// once without any. Then with all tricks at each quality level.
void App::runBenchmark()
{
    glfwSwapInterval(0);
    Scene& s = *m_scene;
    m_view.controlPoints = false;
    m_showUi = false;
    const std::vector<PerformanceTrick> tricks = performanceTricks(s.sceneRenderer, s.water.settings, m_view);
    const int trickCount = static_cast<int>(tricks.size());
    const int runCount = trickCount + 3; // the last one repeats the first, to show the noise
    const std::vector<Quality> others = {Quality::Medium, Quality::Low}; // all runs before are at High

    // Draws a run and measures all but its first frames. False when the user closes the window.
    const auto measure = [&](benchmark::Run& run) {
        s.world.time = 0.0f;
        s.world.train.place(s.world.track, 0.0f);
        s.world.train.running = true;
        s.particles.clear();
        double begin = 0.0;
        for (int i = -benchmark::kWarmUpFrames; i < run.frames; ++i) {
            glfwPollEvents();
            if (glfwWindowShouldClose(m_window))
                return false;
            if (i == 0) {
                glFinish();
                s.gpuTimer.resetSum();
                begin = glfwGetTime();
            }
            const double frameBegin = glfwGetTime();
            update(kFixedDt);
            FrameContext frame = frameContext();
            frame.width = std::max(frame.width, 1);
            frame.height = std::max(frame.height, 1);
            const float t = static_cast<float>(std::max(i, 0)) / static_cast<float>(run.frames);
            frame.camera = benchmark::cameraAt(t, static_cast<float>(frame.width) / static_cast<float>(frame.height), s.world.track);
            renderScene(frame, editView(frame.camera, static_cast<float>(frame.height)));
            s.gpuTimer.endFrame();
            if (i >= 0) {
                run.cpuMilliseconds += 1000.0 * (glfwGetTime() - frameBegin) / run.frames;
                run.drawCalls += static_cast<double>(s.stats.drawCalls) / run.frames;
                run.triangles += static_cast<double>(s.stats.triangles) / run.frames;
            }
            glfwSwapBuffers(m_window);
        }
        glFinish();
        run.frameMilliseconds = 1000.0 * (glfwGetTime() - begin) / run.frames;
        s.gpuTimer.finish();
        for (size_t i = 0; i < run.gpu.size(); ++i)
            run.gpu[i] = s.gpuTimer.sum()[i] / std::max(s.gpuTimer.summedFrames(), 1);
        return true;
    };

    int frames = m_options.benchmarkFrames;
    if (frames <= 0) {
        benchmark::Run trial{"", 30};
        if (!measure(trial))
            return;
        frames = benchmark::framesPerRun(trial.frameMilliseconds, runCount + static_cast<int>(others.size()));
    }
    std::vector<benchmark::Run> runs;
    for (int i = 0; i < runCount; ++i) {
        const bool one = i > 0 && i <= trickCount;
        const bool allOff = i == trickCount + 1;
        for (int k = 0; k < trickCount; ++k)
            *tricks[static_cast<size_t>(k)].on = !allOff && k != i - 1;
        std::string name = "All tricks on";
        if (one)
            name = std::string("Without: ") + tricks[static_cast<size_t>(i - 1)].name;
        else if (allOff)
            name = "All tricks off";
        else if (i > 0)
            name += ", again";
        benchmark::Run run{name, frames};
        std::fprintf(stderr, "Run %d of %d: %s, %d frames\n", i + 1, runCount, run.name.c_str(), frames);
        if (!measure(run))
            return;
        runs.push_back(run);
    }
    for (const PerformanceTrick& trick : tricks)
        *trick.on = true;
    std::vector<benchmark::LevelRun> levels = {{Quality::High, runs.back()}};
    for (const Quality level : others) {
        m_quality = level;
        std::fprintf(stderr, "Quality %s, %d frames\n", qualityName(level), frames);
        benchmark::Run run{qualityName(level), frames};
        if (!measure(run))
            return;
        levels.push_back({level, run});
    }

    benchmark::Machine machine;
    const auto text = [](GLenum name) { return std::string(reinterpret_cast<const char*>(glGetString(name))); };
    machine.gpu = text(GL_RENDERER);
    machine.driver = text(GL_VERSION);
    glfwGetFramebufferSize(m_window, &machine.width, &machine.height);
    const std::string report = benchmark::report(machine, runs) + benchmark::levelReport(machine, levels);
    std::fputs(report.c_str(), stdout);
    std::ofstream file(m_options.benchmarkPath);
    file << report;
    file.close();
    if (!file)
        throw std::runtime_error("cannot write " + m_options.benchmarkPath);
}

// Carries over what the player has chosen.
void App::applySettings()
{
    Scene& s = *m_scene;
    if (m_quality != m_settings.quality || s.resolution.enabled != m_settings.dynamicResolution)
        s.resolution.reset();
    m_quality = m_settings.quality;
    s.resolution.enabled = m_settings.dynamicResolution;
    s.audio.masterVolume = m_settings.masterVolume;
    s.audio.musicVolume = m_settings.musicVolume;
    s.audio.effectsVolume = m_settings.effectsVolume;
    s.world.weather.lightning = m_settings.lightning;
}

void App::changeSettings()
{
    applySettings();
    m_settingsUnsaved = true;
}

// Only the main loop calls this. A picture for a file, a recording and the benchmark must not depend on the speed
// of the machine.
void App::watchSpeed(double seconds)
{
    if (glfwGetWindowAttrib(m_window, GLFW_ICONIFIED) == GLFW_TRUE)
        return; // nothing has been drawn
    double work = m_scene->gpuTimer.lastFrame();
    if (m_settings.qualityBy == Settings::ChosenBy::Nobody && !m_tour->running())
        findQuality(work, seconds);
    if (work <= 0.0) { // not every driver can tell
        GLFWmonitor* monitor = monitorOfWindow();
        const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
        const int rate = mode && mode->refreshRate > 0 ? std::min(mode->refreshRate, 60) : 60; // a faster one need not be filled
        work = DynamicResolution::workWithoutTimer(1000.0 * seconds, 1000.0 / rate);
    }
    m_scene->resolution.update(work, seconds);
}

// Tries the levels on the title page until one of them is fast enough, and keeps it.
void App::findQuality(double workMilliseconds, double seconds)
{
    Scene& s = *m_scene;
    if (!m_playing || !s.game.atTitle() || s.game.settingsOpen()) { // too early for an answer; the next time on this page
        m_trial = QualityTrial();
        m_quality = m_settings.quality;
        return;
    }
    s.resolution.reset(); // or a smaller picture would be measured
    const std::optional<Quality> best = m_trial.update(workMilliseconds, seconds);
    m_quality = best.value_or(m_trial.level());
    if (!best)
        return;
    m_settings.quality = *best;
    m_settings.qualityBy = Settings::ChosenBy::Computer;
    changeSettings();
}

GameContext App::gameContext()
{
    Scene& s = *m_scene;
    return {s.world, s.water, s.particles, m_post, s.audio, m_settings, m_tick};
}

void App::setPlaying(bool playing)
{
    if (playing == m_playing)
        return;
    m_playing = playing;
    m_pending = {};
    m_dashing = m_dragging = false;
    stopSketch();
    stopDecorating();
    m_crosshair.center();
    GameContext context = gameContext();
    if (playing) {
        stopWhirlpoolShow();
        m_editCamera = m_camera;
        m_chaseView = !m_options.camera;
        m_scene->game.enter(context);
    } else {
        m_scene->game.leave(context);
        m_camera = m_editCamera;
    }
}

void App::handleKeys()
{
    if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
        m_settings.fullscreen = !m_settings.fullscreen;
        changeSettings();
    }
    if (m_tour->running()) {
        m_tour->handleKeys();
        return;
    }
    if (ImGui::GetIO().WantTextInput)
        return;
    // Reserve Tab for the next frame: Dear ImGui would move the focus into a field of the
    // panel with it, and the field would then swallow all keys.
    ImGui::SetKeyOwner(ImGuiKey_Tab, ImGui::GetID("mode switch"));
    const bool escape = m_playing && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !m_scene->game.goBack();
    const bool tab = ImGui::IsKeyPressed(ImGuiKey_Tab, false);
    if (tab && m_playing && m_scene->game.inPark())
        m_scene->game.goBack();
    else if (tab && m_playing && !m_scene->game.usesPointer())
        m_scene->game.setPaused(true); // Shift is near: a slip must not end the round, so its menu has to be left too
    else if (escape || tab)
        setPlaying(!m_playing);
    else if (m_playing)
        handlePlayKeys();
    else
        handleEditKeys();
}

void App::handlePlayKeys()
{
    if (m_scene->game.inPark()) { // where the rides have the keys
        m_chaseView = true;
        m_pending.action |= ImGui::IsKeyPressed(ImGuiKey_Space, false);
        return;
    }
    const auto view = [this](CameraMode mode) {
        m_chaseView = false;
        m_camera.mode = mode;
        m_camera.resetRideLook();
    };
    if (ImGui::IsKeyPressed(ImGuiKey_1, false))
        view(CameraMode::Orbit);
    if (ImGui::IsKeyPressed(ImGuiKey_2, false))
        m_chaseView = true;
    if (ImGui::IsKeyPressed(ImGuiKey_3, false))
        view(CameraMode::Ride);
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false))
        m_scene->game.setPaused(!m_scene->game.paused());
}

void App::handleEditKeys()
{
    const auto pressed = [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); };
    if (pressed(ImGuiKey_1))
        m_camera.mode = CameraMode::Orbit;
    if (pressed(ImGuiKey_2))
        m_camera.mode = CameraMode::TopDown;
    if (pressed(ImGuiKey_3)) {
        m_camera.mode = CameraMode::Ride;
        m_camera.resetRideLook();
    }
    if (pressed(ImGuiKey_F1))
        m_showUi = !m_showUi;
    if (pressed(ImGuiKey_Space))
        m_scene->world.train.running = !m_scene->world.train.running;
    m_dashing = ImGui::IsKeyDown(ImGuiKey_LeftShift) && m_scene->world.train.running;
    if (pressed(ImGuiKey_F))
        frameTrack();

    if (pressed(ImGuiKey_C) && !ImGui::GetIO().KeyCtrl)
        toggleDecorating();
    if (StickerTool& tool = m_scene->stickerTool; tool.active()) { // these keys mean the stickers now
        World& world = m_scene->world;
        const ImGuiIO& io = ImGui::GetIO();
        if (pressed(ImGuiKey_Escape))
            toggleDecorating();
        else if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z))))
            tool.redo(world);
        else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z))
            tool.undo(world);
        else if (pressed(ImGuiKey_Delete) || pressed(ImGuiKey_Backspace))
            tool.remove(world);
        constexpr float kTurnRate = 1.6f; // radians per second
        const float turn = (ImGui::IsKeyDown(ImGuiKey_Q) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(ImGuiKey_E) ? 1.0f : 0.0f);
        if (turn != 0.0f)
            tool.turn(world, turn * kTurnRate * io.DeltaTime);
        return;
    }
    if (pressed(ImGuiKey_K) || (m_scene->sketch.active() && pressed(ImGuiKey_Escape)))
        toggleSketch();
    if (m_dragging || m_scene->sketch.active()) // one edit at a time
        return;
    Track& track = m_scene->world.track;
    TrackHistory& history = m_scene->history;
    int& selected = m_view.selectedPoint;
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))
            selected = history.redo(track);
        else if (ImGui::IsKeyPressed(ImGuiKey_Z))
            selected = history.undo(track);
    } else if (pressed(ImGuiKey_N) || pressed(ImGuiKey_Insert)) {
        selected = track.insertAfter(selected >= 0 ? selected : static_cast<int>(track.points().size()) - 1);
    } else if (pressed(ImGuiKey_Delete) && selected >= 0 && track.removePoint(selected)) {
        selected = -1;
    }
}

float App::panelShare() const
{
    return m_options.showUi && m_showUi ? std::min(EditorPanel::kWidth / windowSize().x, 0.6f) : 0.0f;
}

// Top view: the whole track, next to the panel. World view: the selected point or the first view.
void App::frameTrack()
{
    const Track& track = m_scene->world.track;
    const glm::vec2 size = windowSize();
    if (m_camera.mode == CameraMode::Orbit) {
        if (m_view.selectedPoint >= 0)
            m_camera.setTarget(track.points()[static_cast<size_t>(m_view.selectedPoint)].position);
        else
            m_camera.resetOrbit();
    }
    glm::vec2 lo(1e9f);
    glm::vec2 hi(-1e9f);
    for (const ControlPoint& point : track.points()) {
        lo = glm::min(lo, glm::vec2(point.position.x, point.position.z));
        hi = glm::max(hi, glm::vec2(point.position.x, point.position.z));
    }
    m_camera.frameTop(lo, hi, size.x / size.y, panelShare());
}

// Without a new track everything looks as before.
void App::stopSketch()
{
    SketchTool& sketch = m_scene->sketch;
    if (!sketch.active())
        return;
    const bool drawn = sketch.flowing();
    sketch.cancel();
    if (drawn)
        lookAtNewTrack();
    else
        m_camera = m_beforeSketch;
}

void App::toggleSketch()
{
    SketchTool& sketch = m_scene->sketch;
    if (sketch.active()) {
        stopSketch();
        return;
    }
    constexpr glm::vec2 kMap(190.0f, 150.0f); // half of what is shown: the islands and room around them
    const glm::vec2 size = windowSize();
    m_beforeSketch = m_camera;
    m_camera.mode = CameraMode::TopDown;
    m_camera.frameTop(-kMap, kMap, size.x / size.y, panelShare());
    m_dragging = false;
    sketch.start(m_scene->world);
}

void App::toggleDecorating()
{
    Scene& s = *m_scene;
    if (s.stickerTool.active()) {
        stopDecorating();
        return;
    }
    stopSketch();
    m_dragging = m_dashing = false;
    m_view.selectedPoint = m_view.hoveredPoint = -1;
    Train& train = s.world.train;
    m_ranBeforeDecorating = std::exchange(train.running, false);
    // Not inside a mountain: go on until the whole train is under the open sky.
    const auto hidden = [&] {
        for (int car = 0; car < train.carCount(); ++car) {
            const glm::vec3 center = train.carPose(s.world.track, car).center;
            if (s.terrain.height(center.x, center.z) > center.y)
                return true;
        }
        return false;
    };
    constexpr float kStep = 4.0f;
    for (float gone = 0.0f; gone < s.world.track.length() && hidden(); gone += kStep)
        train.nudge(s.world.track, kStep);
    s.worldRenderer.stickerBook().refresh();
    s.stickerTool.start(s.world);
    lookAtCar(s.stickerTool.car(), false);
}

void App::stopDecorating()
{
    if (!m_scene->stickerTool.active())
        return;
    m_scene->stickerTool.stop();
    m_scene->world.train.running = m_scene->world.train.running || m_ranBeforeDecorating;
    saveStickers();
}

// From the side on which the camera is already, unless the other one is asked for.
void App::lookAtCar(int car, bool otherSide)
{
    Scene& s = *m_scene;
    s.stickerTool.setCar(car);
    const TrainCarPose pose = s.world.train.carPose(s.world.track, car);
    const glm::vec3 center(pose.body * glm::vec4(0.0f, 4.0f, 0.0f, 1.0f));
    glm::vec3 side(pose.body[0]);
    m_camera.mode = CameraMode::Orbit;
    const CameraPose from = m_camera.pose();
    if ((glm::dot(side, m_camera.view(1.0f).eye - center) < 0.0f) != otherSide)
        side = -side;
    side = glm::normalize(side + 0.25f * glm::vec3(pose.body[2])); // a little of its front, too
    lookAt(center, std::atan2(side.x, side.z), 0.22f, 19.0f);
    CameraPose goal = m_camera.pose();
    goal.yaw = from.yaw + std::remainder(goal.yaw - from.yaw, 6.2831853f); // the short way round
    if (m_options.interactive()) {
        m_camera.setPose(from);
        m_camera.glideTo(goal, 0.8f);
    }
}

void App::addDroppedPictures()
{
    const std::vector<std::string> paths = std::exchange(m_dropped, {});
    if (paths.empty() || m_playing || m_tour->running())
        return;
    Scene& s = *m_scene;
    if (!s.stickerTool.active())
        toggleDecorating();
    const glm::vec2 size = windowSize();
    for (const std::string& path : paths) {
        const std::string name = s.worldRenderer.stickerBook().add(path);
        if (!name.empty()) // on the train when it was dropped there, and in any case into the sheet
            s.stickerTool.putAt(s.world, m_camera.view(size.x / size.y), size, pointer(), name);
    }
}

void App::updateDecorating()
{
    Scene& s = *m_scene;
    if (m_camera.mode != CameraMode::Orbit) { // another view was chosen
        stopDecorating();
        return;
    }
    const glm::vec2 size = windowSize();
    const ImGuiIO& io = ImGui::GetIO();
    StickerTool::Mouse mouse;
    mouse.position = pointer();
    mouse.pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.WantCaptureMouse;
    mouse.down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    // Not io.WantCaptureMouse: that stays on while a sticker is on its way from the sheet to the train.
    mouse.overUi = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    mouse.wheel = io.MouseWheel;
    if (!s.stickerTool.update(s.world, m_camera.view(size.x / size.y), size, mouse) && !mouse.overUi && io.MouseWheel != 0.0f)
        m_camera.zoom(io.MouseWheel);
    if (!mouse.down && !ImGui::IsKeyDown(ImGuiKey_Q) && !ImGui::IsKeyDown(ImGuiKey_E)) {
        s.stickerTool.commit(s.world);
        saveStickers();
    }
}

void App::saveStickers()
{
    const std::vector<Sticker>& now = m_scene->world.stickers;
    if (!m_options.interactive() || m_options.stickerFile.empty() || now == m_savedStickers)
        return;
    m_savedStickers = now;
    if (!stickers::save(now, m_options.stickerFile))
        std::fprintf(stderr, "Cannot save the stickers in %s\n", m_options.stickerFile.c_str());
}

// The top view tilts into a view from the side that shows the whole track.
void App::lookAtNewTrack()
{
    constexpr float kYaw = -0.22f, kPitch = 0.62f, kSteep = 1.5f;
    const CameraPose top = m_camera.pose();
    const Track& track = m_scene->world.track;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (float s = 0.0f; s < track.length(); s += 4.0f) {
        lo = glm::min(lo, track.frameAt(s).position);
        hi = glm::max(hi, track.frameAt(s).position);
    }
    const glm::vec2 size = windowSize();
    const glm::vec3 half = 0.5f * (hi - lo);
    const float wide = half.x * std::cos(kYaw) - half.z * std::sin(kYaw), deep = half.z * std::cos(kYaw) - half.x * std::sin(kYaw);
    const float across = wide / (kTanHalfFov * size.x / size.y * (1.0f - panelShare()));
    const float upwards = (deep * std::sin(kPitch) + half.y) / kTanHalfFov;
    lookAt(0.5f * (lo + hi), kYaw, kPitch, 1.05f * std::max(across, upwards) + 0.7f * deep * std::cos(kPitch));
    const CameraPose goal = m_camera.pose();
    m_camera.setOrbit(top.target, 0.0f, kSteep, top.distance / kTanHalfFov);
    m_camera.glideTo(goal, 1.6f);
}

void App::lookAt(const glm::vec3& target, float yaw, float pitch, float distance)
{
    const glm::vec2 size = windowSize();
    const glm::vec3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
    m_camera.setOrbit(target - panelShare() * kTanHalfFov * size.x / size.y * distance * right, yaw, pitch, distance);
    m_camera.mode = CameraMode::Orbit;
}

void App::lookAtShowcase()
{
    const glm::vec2 size = windowSize();
    const float visible = kTanHalfFov * size.x / size.y * (1.0f - panelShare()); // half the width at distance 1
    lookAt(Showcase::kCenter + glm::vec3(0.0f, 8.0f, 0.0f), 0.12f, 0.14f, std::max(1.2f * m_scene->showcase.halfWidth() / visible, 38.0f));
}

void App::lookAtDeviation()
{
    const Track& track = m_scene->world.track;
    const SampleMarks& marks = m_scene->worldRenderer.sampleMarks();
    if (!marks.comparing())
        return;
    const float spacing = track.length() / static_cast<float>(marks.even().samples.frames.size());
    const float place = marks.even().deviation.place;
    const Frame here = track.frameAt(place);
    if (m_camera.mode == CameraMode::TopDown) {
        const glm::vec2 middle(here.position.x, here.position.z);
        const glm::vec2 size = windowSize();
        m_camera.frameTop(middle - 1.5f * spacing, middle + 1.5f * spacing, size.x / size.y, panelShare());
        return;
    }
    // From outside the bend and square to its plane: from above when it is level, from the side of a hill or a loop.
    const glm::vec3 inwards = track.frameAt(place + 3.0f).tangent - track.frameAt(place - 3.0f).tangent;
    glm::vec3 square = glm::cross(here.tangent, inwards);
    if (std::abs(square.y) > 0.5f * glm::length(square) ? square.y < 0.0f : glm::dot(square, here.position) < 0.0f)
        square = -square;
    glm::vec3 towardsEye = glm::length(square) > 1e-3f ? glm::normalize(square) - 0.7f * glm::normalize(inwards) : here.up;
    towardsEye.y = std::max(towardsEye.y, 0.3f);
    towardsEye = glm::normalize(towardsEye);
    lookAt(here.position, std::atan2(towardsEye.x, towardsEye.z), std::asin(towardsEye.y), std::clamp(3.0f * spacing, 35.0f, 90.0f));
}

// Runs inside an ImGui frame, whose input state it uses.
void App::handleInput()
{
    addDroppedPictures();
    handleKeys();
    const bool touring = m_tour->running();
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureMouse && (!touring || m_tour->held())) {
        const glm::vec2 delta(io.MouseDelta.x, io.MouseDelta.y);
        const glm::vec2 size = windowSize();
        if (!touring && m_scene->sketch.active() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
            toggleSketch();
        const bool top = !m_playing && m_camera.mode == CameraMode::TopDown; // cannot turn, so both buttons move it
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) && !top)
            m_camera.rotate(delta);
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (top && ImGui::IsMouseDown(ImGuiMouseButton_Right)))
            m_camera.pan(delta, size.y);
        if (io.MouseWheel != 0.0f && !m_scene->stickerTool.active()) // which decides itself what the wheel does
            m_camera.zoom(io.MouseWheel, 2.0f * (pointer() - 0.5f * size) / size.y);
    }
    if (touring)
        return;
    if (m_playing) {
        m_pending.pressed |= ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.WantCaptureMouse;
        m_pending.released |= ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    } else if (m_scene->stickerTool.active()) {
        updateDecorating();
    } else {
        updateEditing(mouseRay());
    }
}

GameInput App::gameInput()
{
    if (m_tour->running() || (m_options.start == StartScreen::Game && !m_options.interactive()))
        return m_scene->game.autoplay();
    const ImGuiIO& io = ImGui::GetIO();
    GameInput input;
    input.aim = mouseRay();
    input.mouseOverUi = io.WantCaptureMouse;
    input.firePressed = std::exchange(m_pending.pressed, false);
    input.grabReleased = std::exchange(m_pending.released, false);
    input.fire = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    input.vertical = io.KeyCtrl;
    input.pointer = pointer() * (720.0f / windowSize().y);
    input.action = std::exchange(m_pending.action, false);
    input.actionHeld = ImGui::IsKeyDown(ImGuiKey_Space);
    input.left = ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow);
    input.right = ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow);
    input.accelerate = ImGui::IsKeyDown(ImGuiKey_W);
    input.brake = ImGui::IsKeyDown(ImGuiKey_S);
    input.dash = ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);
    return input;
}

WorldViewSettings App::editView(const PassView& camera, float height) const
{
    WorldViewSettings view = m_view;
    view.eye = camera.eye;
    view.minPointSize = 2.0f * kMinPointPixels / (camera.projection[1][1] * height);
    view.controlPoints = m_view.controlPoints && !m_playing && m_camera.mode != CameraMode::Ride && !m_scene->stickerTool.active();
    view.samplePoints = m_view.samplePoints && !m_playing;
    view.onlooker = m_playing && !m_chaseView;
    view.boats = m_view.boats && !m_scene->game.inPark(); // they would sail through the rides
    return view;
}

std::vector<int> App::pointsUnderMouse(const Ray& ray) const
{
    const glm::vec2 size = windowSize();
    const PassView camera = m_camera.view(size.x / size.y);
    const WorldViewSettings view = editView(camera, size.y);
    const Track& track = m_scene->world.track;
    if (!view.controlPoints || ImGui::GetIO().WantCaptureMouse)
        return {};
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (m_camera.mode == CameraMode::TopDown)
        return TrackOverlay::pointsAt({mouse.x, mouse.y}, track, camera, size, m_view.selectedPoint);
    std::vector<glm::vec3> centers;
    std::vector<float> radii;
    for (const ControlPoint& p : track.points()) {
        radii.push_back(controlPointRadius(view, static_cast<int>(centers.size()), p.position));
        centers.push_back(p.position);
    }
    return pickAll(ray, centers, radii);
}

void App::updateEditing(const Ray& ray)
{
    Track& track = m_scene->world.track;
    int& selected = m_view.selectedPoint;
    const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (m_dragging && !down) {
        if (m_pointBelow >= 0)
            selected = m_pointBelow;
        m_dragging = false;
    }
    if (!m_dragging && !ImGui::IsAnyItemActive())
        m_scene->history.commit(track);
    SketchTool& sketch = m_scene->sketch;
    if (sketch.active()) {
        if (m_camera.mode != CameraMode::TopDown) {
            sketch.cancel();
        } else if (sketch.update(m_scene->world, ray, down && !ImGui::GetIO().WantCaptureMouse)) {
            selected = -1;
            m_scene->audio.play(Sound::Whistle);
        }
        if (sketch.takeFinished())
            lookAtNewTrack();
        m_view.hoveredPoint = -1;
        return;
    }

    const std::vector<int> under = pointsUnderMouse(ray);
    m_view.hoveredPoint = m_dragging ? selected : under.empty() ? -1 : under.front();

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().WantCaptureMouse) {
        const auto again = std::find(under.begin(), under.end(), selected);
        m_pointBelow = again != under.end() && under.size() > 1 ? (again + 1 != under.end() ? *(again + 1) : under.front()) : -1;
        const int hit = again != under.end() ? selected : under.empty() ? -1 : under.front();
        selected = hit;
        if (hit >= 0) {
            m_drag.begin(track.points()[static_cast<size_t>(hit)].position);
            m_dragging = true;
        } else if (const auto t = intersectPlane(ray, glm::vec3(0.0f, kWaterLevel, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f))) {
            const glm::vec3 p = ray.at(*t);
            m_scene->water.addDrop({p.x, p.z}, 3.0f, -3.0f);
            m_scene->particles.splash(p, 1.2f);
            m_scene->world.flock.scare(p, 80.0f);
        }
    }
    // A click that only selects must not move the point, so the drag starts after a few pixels.
    if (m_dragging && down && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        m_pointBelow = -1;
        ControlPoint point = track.points()[static_cast<size_t>(selected)];
        const glm::vec3 moved = Track::clampToEditArea(m_drag.update(ray, ImGui::GetIO().KeyCtrl));
        if (moved != point.position) {
            point.position = moved;
            track.setPoint(selected, point);
        }
    }
}

void App::update(float dt)
{
    if (m_tourWanted)
        startTour(*std::exchange(m_tourWanted, std::nullopt));
    if (!m_tour->running()) {
        simulate(dt);
        return;
    }
    m_tour->update(dt);
    if (!m_tour->running())
        endTour();
}

void App::startTour(int stop)
{
    if (!m_tour->running()) // it may only change to another stop
        m_titleAfterTour = m_playing;
    m_trial = QualityTrial(); // from the beginning when the title page is back
    setPlaying(false);
    stopSketch(); // or its map would be the view after the tour
    stopDecorating();
    m_dashing = false; // the key may still be down
    m_scene->audio.setMusic(Audio::Music::Calm);
    m_tour->start(stop);
}

// The tour itself has given everything back.
void App::endTour()
{
    m_scene->audio.setMusic(Audio::Music::None);
    if (m_titleAfterTour)
        setPlaying(true);
}

void App::simulate(float dt)
{
    m_tick = m_ticker.step(dt);
    if (m_playing && m_scene->game.wantsToQuit())
        glfwSetWindowShouldClose(m_window, GLFW_TRUE);
    if (m_playing && m_scene->game.wantsTour())
        m_tourWanted = 0;
    if (m_playing && m_scene->game.wantsToLeave())
        setPlaying(false);
    if (m_playing)
        updatePlayMode(dt);
    else
        updateEditMode(dt);
    m_camera.update(dt);
    m_camera.setRideFrame(m_scene->world.train.riderFrame(m_scene->world.track)); // the ears go along, also when nothing is drawn
    if (!(m_playing && m_scene->game.paused())) {
        m_scene->world.weather.update(dt);
        m_scene->water.settings.storm = m_scene->world.weather.storm();
        m_scene->storm.update(frameContext());
    }
    updateAudio();
}

void App::updateEditMode(float dt)
{
    World& world = m_scene->world;
    world.time += dt;
    world.train.boost += ((m_dashing ? 25.0f : 0.0f) - world.train.boost) * std::min(4.0f * dt, 1.0f);
    m_post.dashStrength += ((m_dashing ? 1.0f : 0.0f) - m_post.dashStrength) * std::min(6.0f * dt, 1.0f);
    world.train.update(world.track, dt);
    world.flock.update(world, dt);
    updateBoats(dt);
    m_scene->water.update(dt);
    m_scene->particles.update(dt);
    m_scene->showcase.update(dt, m_scene->particles);
    updateBombShow(dt);
    updateWhirlpoolShow(dt);
    emitSteam(dt);
}

void App::updateBoats(float dt)
{
    Scene& s = *m_scene;
    s.world.boats.update(s.world, [&s](const glm::vec2& p) { return s.terrain.height(p.x, p.y); },
                         [&s](const glm::vec2& p) {
                             return sineWaveHeight(s.water.settings, p, s.world.time) + s.water.bigWaveHeight(p) + s.water.whirlpool.height(p);
                         }, dt);
}

void App::updatePlayMode(float dt)
{
    Scene& s = *m_scene;
    const bool running = !s.game.paused();
    const float slowed = dt * s.game.timeScale(); // the world may run slower than the player
    if (running) {
        s.world.time += slowed;
        s.world.train.update(s.world.track, slowed);
    }
    GameContext context = gameContext();
    s.game.update(context, gameInput(), dt); // also while paused, for a restart
    if (running) {
        s.world.flock.update(s.world, slowed);
        updateBoats(slowed);
        s.water.update(slowed);
        s.particles.update(slowed);
        emitSteam(slowed);
    }
}

// The boss head of the showcase spits a salvo, as in the game.
void App::showBombs()
{
    Scene& s = *m_scene;
    s.showcase.settings.visible = true;
    s.showcase.settings.creature = 1;
    s.bombsToShow = InkBombs::kSalvo;
    s.nextBombIn = 0.5f;
    lookAtShowcase();
    m_camera.zoom(-5.0f); // the bombs fly high
}

void App::updateBombShow(float dt)
{
    Scene& s = *m_scene;
    s.world.props.clear();
    if (m_tour->running())
        return; // it has ink of its own
    GameContext context = gameContext();
    s.nextBombIn -= dt;
    if (s.bombsToShow > 0 && s.nextBombIn <= 0.0f) {
        s.nextBombIn = 0.27f; // this and the flight are as in the game
        const float direction = 0.55f * (static_cast<float>(--s.bombsToShow) - 2.5f);
        const glm::vec3 beside = 24.0f * glm::vec3(std::sin(direction), 0.0f, std::cos(direction));
        s.shownBombs.throwAt(Showcase::kCenter + Showcase::kBossMouth, {Showcase::kCenter + beside}, 2.7f);
    }
    bombview::playEvents(context, s.shownBombs.update(s.world, dt));
    bombview::emitTrails(context, s.shownBombs, dt);
    s.world.ink.clear();
    bombview::addTargetRings(context, s.shownBombs);
    ink::addBombs(s.world.ink, s.shownBombs);
}

// The attack of the last phase, on open water and without a train to hold.
void App::showWhirlpool()
{
    m_scene->showcase.settings.visible = false; // it would stand in the middle
    stirSea(Showcase::kCenter);
    lookAt(Showcase::kCenter, 0.12f, 0.45f, 58.0f);
}

void App::stirSea(const glm::vec3& where)
{
    constexpr float kHeartHeight = 5.0f;
    m_scene->shownVortex.stir({{where.x, where.z}, kHeartHeight}, 1);
}

void App::stopWhirlpoolShow()
{
    GameContext context = gameContext();
    m_scene->shownVortex = {};
    vortexview::clear(context);
}

void App::updateWhirlpoolShow(float dt)
{
    constexpr float kBurstAfter = 7.0f; // as if somebody had shot at the heart
    Vortex& vortex = m_scene->shownVortex;
    if (!vortex.there())
        return;
    GameContext context = gameContext();
    vortexview::playEvents(context, vortex, vortex.advance(dt));
    if (vortex.age() > kBurstAfter && vortex.hit(vortex.heart(), 0.0f) == Vortex::Hit::Burst)
        vortexview::burst(context, vortex);
    vortexview::show(context, vortex, m_camera.view(1.0f).eye, dt);
}

void App::emitSteam(float dt)
{
    const World& world = m_scene->world;
    m_steamTimer -= dt;
    if (!world.train.running || world.train.speed() <= 1.0f || m_steamTimer > 0.0f)
        return;
    const glm::mat4 body = world.train.carPose(world.track, 0).body;
    const glm::vec3 funnel(body * glm::vec4(models::kFunnelTop, 1.0f));
    const glm::vec3 velocity = 0.35f * world.train.speed() * glm::vec3(body[2]) + glm::vec3(0.0f, 6.0f, 0.0f);
    m_scene->particles.steamPuff(funnel, velocity, m_playing ? 1.0f : 1.6f); // targets must stay in sight
    m_steamTimer = glm::clamp(5.0f / world.train.speed(), 0.08f, 0.5f);
}

void App::updateAudio()
{
    Scene& s = *m_scene;
    const glm::vec2 size = windowSize();
    const PassView view = currentView(size.x / size.y);
    const glm::mat3 toWorld = glm::transpose(glm::mat3(view.view));
    s.audio.setListener(view.eye, -toWorld[2], toWorld[1]);
    const bool paused = m_playing && s.game.paused();
    s.audio.setPaused(paused);
    const bool moving = s.world.train.running && !paused;
    s.audio.setTrain(s.world.train.carPose(s.world.track, 0).center, moving ? s.world.train.speed() : 0.0f);
    const float height = glm::clamp(1.0f - view.eye.y / 220.0f, 0.2f, 1.0f);
    s.audio.setSea(height);
    s.audio.setRain(height * s.world.weather.rainfall());
    const Whirlpool& whirlpool = s.water.whirlpool;
    const Water::Crest wave = s.water.bigWave({view.eye.x, view.eye.z});
    const auto closeTo = [&](const glm::vec2& place, float reach) { // 1 up to that distance
        return paused ? 0.0f : std::min(reach / (glm::distance(view.eye, glm::vec3(place.x, 0.0f, place.y)) + 1.0f), 1.0f);
    };
    s.audio.setWhirlpool(whirlpool.strength * closeTo(whirlpool.center, 100.0f));
    s.audio.setBigWave(wave.stands * closeTo(wave.nearest, 45.0f));
    if (s.storm.thunder())
        s.audio.playAt(Sound::Thunder, *s.storm.thunder(), 1.4f); // its rolling has to pass the music
}

FrameContext App::frameContext() const
{
    const World& world = m_scene->world;
    const Weather& weather = world.weather;
    FrameContext frame;
    const glm::ivec2 output = outputSize();
    frame.outputWidth = output.x;
    frame.outputHeight = output.y;
    frame.budget = budgetOf(m_quality);
    const glm::ivec2 size = pictureSize(frame.budget, m_scene->resolution.scale(), output);
    frame.width = size.x;
    frame.height = size.y;
    frame.complete = m_options.record.has_value();
    frame.camera = currentView(static_cast<float>(std::max(frame.outputWidth, 1)) / static_cast<float>(std::max(frame.outputHeight, 1)));
    frame.sunDirection = world.sunDirection;
    frame.time = world.time;
    frame.seaCenter = world.seaCenter;
    frame.dusk = weather.dusk();
    frame.storm = weather.storm();
    // A plan of the track has no sky to flash, and a paused picture must not stay lit.
    const bool plan = frame.camera.projection[3][3] == 1.0f;
    const bool paused = m_playing && m_scene->game.paused();
    if (!plan && !paused) {
        frame.flash = weather.flash();
        frame.glow = weather.glow();
    }
    frame.strikes = weather.strike().number;
    frame.strikeAge = weather.strike().age;
    frame.bolt = m_scene->storm.bolt();
    frame.wind = weather.wind ? 1.0f + weather.storm() : 0.0f;
    frame.cloudsMove = weather.clouds;
    frame.rain = weather.rainfall();
    if (weather.beams)
        frame.beams = LightBeam::turned(m_scene->worldRenderer.lamps(), world.time);
    if (m_view.boats)
        for (const Boat& boat : world.boats.boats())
            frame.wakes.emplace_back(boat.position - 0.45f * models::kBoatLength * glm::vec2(std::sin(boat.heading), std::cos(boat.heading)), boat.velocity);
    frame.fromGun = m_playing && m_chaseView && m_scene->game.fromGun();
    frame.style = m_tour->running() ? ArtStyle::Comic : m_settings.style; // the tour explains the comic look
    switch (frame.style) {
    case ArtStyle::Comic: frame.comic = {m_post.bands ? 1.0f : 0.0f, m_post.dots ? 1.0f : 0.0f}; break;
    case ArtStyle::Woodblock: frame.comic = {1.0f, 0.0f}; break;
    case ArtStyle::Realistic:
    case ArtStyle::Pencil: frame.comic = {0.0f, 0.0f}; break;
    }
    return frame;
}

void App::render()
{
    ImGui_ImplOpenGL3_NewFrame();
    if (m_canvas) { // without the mouse and the clock
        ImGui::GetIO().DisplaySize = ImVec2(windowSize().x, windowSize().y);
        ImGui::GetIO().DeltaTime = 1.0f / static_cast<float>(m_options.record->fps);
    } else {
        ImGui_ImplGlfw_NewFrame();
    }
    ImGui::NewFrame();
    handleInput();

    Scene& s = *m_scene;
    m_camera.setRideFrame(s.world.train.riderFrame(s.world.track));

    FrameContext frame = frameContext();
    if (frame.width == 0 || frame.height == 0) { // minimised
        ImGui::EndFrame();
        glfwWaitEventsTimeout(0.05);
        return;
    }
    if (m_playing && m_chaseView && !s.game.usesPointer())
        frame.aim = s.game.aim();

    WorldViewSettings view = editView(frame.camera, static_cast<float>(frame.outputHeight));
    view.hideTrain = m_camera.mode == CameraMode::Ride && !(m_playing && m_chaseView);
    view.controlPoints = view.controlPoints && m_camera.mode == CameraMode::Orbit; // the overlay draws those of the top view
    view.flatMarks = m_camera.mode == CameraMode::TopDown;
    renderScene(frame, view);

    s.game.setView(frame.camera);
    const Quality before = m_settings.quality;
    drawUi();
    if (m_settings.quality != before)
        m_settings.qualityBy = Settings::ChosenBy::Player;
    if (s.game.takeSettingsChange())
        changeSettings();
    if (m_settingsUnsaved && !ImGui::IsAnyItemActive()) { // a slider has come to rest
        m_settingsUnsaved = false;
        if (!m_options.settingsFile.empty() && !saveSettings(m_settings, m_options.settingsFile))
            std::fprintf(stderr, "Cannot save the settings in %s\n", m_options.settingsFile.c_str());
    }
    ImGui::Render();
    s.gpuTimer.begin(FramePass::Interface);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    s.gpuTimer.endFrame();
}

void App::renderScene(const FrameContext& frame, const WorldViewSettings& view)
{
    Scene& s = *m_scene;
    const glm::mat4 engine = s.world.train.carPose(s.world.track, 0).body;
    Headlight light;
    light.position = glm::vec3(engine * glm::vec4(models::kHeadlight, 1.0f));
    light.direction = glm::normalize(glm::vec3(engine[2]) - 0.2f * glm::vec3(engine[1]));
    light.intensity = m_headlight ? 1.6f * (1.0f - 0.9f * frame.flash) : 0.0f; // lightning outshines it
    s.sceneRenderer.setHeadlight(light);

    RenderList items = s.worldRenderer.build(s.world, view);
    if (!m_playing)
        s.showcase.append(items, view.creatureDetail);
    s.sceneRenderer.stats() = {};
    s.sky.update(frame);
    if (frame.rain > 0.0f)
        s.storm.updateShelter(items);
    s.gpuTimer.begin(FramePass::Ripples);
    s.water.catchUp();
    s.gpuTimer.begin(FramePass::Shadows);
    s.sceneRenderer.renderShadowMap(items, frame);
    const auto drawOpaque = [&](const PassView& pass) {
        s.sceneRenderer.draw(items, pass, frame, s.water.settings.caustics ? &s.water.causticsTexture() : nullptr);
        s.sky.draw(pass, frame);
    };
    s.gpuTimer.begin(FramePass::WaterMaps);
    s.water.prepare(frame, [&](const PassView& pass) {
        const bool mirrored = pass.eye != frame.camera.eye;
        s.gpuTimer.begin(mirrored ? FramePass::Reflection : FramePass::Refraction);
        drawOpaque(pass);
        s.gpuTimer.begin(FramePass::WaterMaps);
    });
    s.gpuTimer.begin(FramePass::Scene);
    s.post.begin(frame);
    drawOpaque(frame.camera);
    s.gpuTimer.begin(FramePass::Water);
    s.water.draw(frame);
    s.gpuTimer.begin(FramePass::Post);
    s.post.beginParticles(frame, m_post);
    s.beam.draw(frame, s.post.depth());
    s.storm.draw(frame, s.post.depth());
    s.particles.draw(frame, s.post.depth());
    s.post.finish(frame, m_post);
    s.gpuTimer.end();
    s.stats = s.sceneRenderer.stats();
    s.stats.drawCalls += s.water.drawCalls();
    s.stats.triangles += s.water.triangles();
    s.stats.pictureSize = {frame.width, frame.height};
}

// Top right corner, independent of the editor panel.
bool App::drawModeButton(const char* label) const
{
    const glm::vec2 size = windowSize();
    const float scale = size.y / 720.0f;
    ImGui::SetNextWindowPos(ImVec2(size.x - 14.0f * scale, 14.0f * scale), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 3.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f * scale, 7.0f * scale));
    ImGui::PushFont(nullptr, 20.0f * scale / ImGui::GetStyle().FontScaleDpi);
    ImGui::Begin("##mode", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    const bool pressed = goldButton(label);
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(2);
    return pressed;
}

void App::drawUi()
{
    if (!m_options.showUi)
        return;
    if (m_tour->running()) {
        drawTour();
        return;
    }
    Scene& s = *m_scene;
    if (m_playing) {
        const glm::vec2 size = windowSize();
        s.game.drawHud(gameContext(), size.x, size.y);
        return;
    }
    drawOverlay();
    if (s.stickerTool.active()) {
        const glm::vec2 size = windowSize();
        s.stickerTool.draw(s.world, m_camera.view(size.x / size.y), size);
        const StickerTool::Request request = s.stickerTool.drawPanel(s.world, s.worldRenderer.stickerBook(), EditorPanel::kWidth - 12.0f, m_panelScale);
        if (request.close)
            toggleDecorating();
        else if (request.lookAt || request.otherSide)
            lookAtCar(request.lookAt.value_or(s.stickerTool.car()), request.otherSide);
    } else if (m_showUi) {
        EditorPanel::Targets targets{s.world, m_camera, s.water, s.sceneRenderer, m_post, m_view, m_headlight, s.history, s.sketch, m_settings,
                                     s.showcase, s.stats, s.gpuTimer, m_cpuMilliseconds, s.worldRenderer.railSamples(), s.worldRenderer.sampleMarks(),
                                     s.particles.count()};
        s.editor.draw(targets, m_panelScale);
        if (targets.settingsChanged)
            changeSettings();
        if (targets.frameTrack)
            frameTrack();
        if (targets.showBombs)
            showBombs();
        if (targets.showWhirlpool)
            showWhirlpool();
        if (targets.lookAtShowcase)
            lookAtShowcase();
        if (targets.lookAtDeviation)
            lookAtDeviation();
        if (targets.toggleSketch)
            toggleSketch();
        if (targets.decorate)
            toggleDecorating();
        if (targets.startTour)
            m_tourWanted = 0;
    }
    if (m_panelScale != m_uiScale) { // the size of an open panel is that for the scale before
        for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows) {
            if (!(window->Flags & (ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_ChildWindow)))
                ImGui::SetWindowSize(window, ImVec2(window->SizeFull.x * m_uiScale / m_panelScale, window->SizeFull.y * m_uiScale / m_panelScale));
        }
        m_panelScale = m_uiScale;
    }
    if (drawModeButton("PLAY (Tab)"))
        setPlaying(true);
}

// Flat drawing over the scene while editing.
void App::drawOverlay()
{
    Scene& s = *m_scene;
    const glm::vec2 size = windowSize();
    const PassView camera = m_camera.view(size.x / size.y);
    const WorldViewSettings view = editView(camera, size.y);
    const float covered = m_tour->running() ? 0.0f : panelShare() * size.x;
    if (m_camera.mode == CameraMode::TopDown) {
        if (!s.sketch.hidesTrack())
            s.overlay.drawTop(s.world, camera, size, view, s.worldRenderer.sampleMarks(), s.sketch.pointsShown());
        if (s.sketch.active())
            s.sketch.draw(camera, size, covered, !m_tour->running());
    } else if (view.controlPoints)
        s.overlay.drawLabels(s.world, camera, size, view);
    if (!m_tour->running())
        s.sketch.drawMessage(camera, size, covered, s.world.time);
    TrackOverlay::drawDeviations(s.world.track, camera, size, s.worldRenderer.sampleMarks());
    if (m_tour->running() && !s.showcase.settings.compareLevels)
        return; // the tour has words of its own
    for (const Showcase::Tag& tag : s.showcase.tags(m_view.creatureDetail))
        TrackOverlay::drawTag(tag.text.c_str(), tag.position, camera, size);
}

// The words of the tour in front of the overlay of the editor or the head-up display of the game.
void App::drawTour()
{
    const glm::vec2 size = windowSize();
    if (!m_playing) {
        drawOverlay();
    } else if (m_chaseView) {
        // The display gets the part above the caption, with a projection that fits this part.
        const float height = size.y - tour::captionHeight(size.x, size.y);
        const float grow = size.y / height;
        PassView view = currentView(size.x / size.y);
        for (int column = 0; column < 4; ++column)
            view.projection[column].y = grow * view.projection[column].y + (1.0f - grow) * view.projection[column].w;
        m_scene->game.setView(view);
        m_scene->game.drawHud(gameContext(), size.x, height);
    }
    m_tour->draw(size.x, size.y);
}

Picture App::readPicture() const
{
    const glm::ivec2 size = outputSize();
    Picture picture{size.x, size.y, std::vector<unsigned char>(3 * static_cast<size_t>(size.x) * static_cast<size_t>(size.y))};
    Framebuffer::bindDefault(size.x, size.y);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, size.x, size.y, GL_RGB, GL_UNSIGNED_BYTE, picture.rgb.data());
    return picture;
}

void App::saveScreenshot() const
{
    savePicture(readPicture(), m_options.screenshotPath);
}
