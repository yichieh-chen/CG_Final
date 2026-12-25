#include "app/App.h"

#include "app/Audio.h"
#include "core/Assets.h"
#include "core/Models.h"
#include "game/SeaTrainMode.h"
#include "render/ParticleSystem.h"
#include "render/SceneRenderer.h"
#include "render/Sky.h"
#include "render/Water.h"
#include "ui/EditorPanel.h"
#include "world/World.h"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h> // SetKeyOwner

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

constexpr float kFixedDt = 1.0f / 60.0f;
// After a stall, drop time instead of running a long burst of catch-up steps.
constexpr double kMaxFrameTime = 0.1;
constexpr float kPickRadius = 3.5f;

void onGlfwError(int code, const char* message)
{
    std::fprintf(stderr, "GLFW error %d: %s\n", code, message);
}

} // namespace

struct App::Scene {
    World world;
    WorldRenderer worldRenderer{world};
    SceneRenderer sceneRenderer;
    Sky sky;
    Water water;
    PostProcess post;
    ParticleSystem particles;
    EditorPanel editor;
    Audio audio;
    SeaTrainMode game;
    SceneStats stats; // of the last finished frame

    explicit Scene(const std::string& scoreFile) : game(world, scoreFile)
    {
        sky.bake(world.sunDirection);
        water.setSky(sky.cubemap());
        particles.onWaterHit = [this](const glm::vec3& p, float radius) {
            water.addDrop({p.x, p.z}, 1.2f, -2.0f * radius);
        };
    }
};

App::App(const AppOptions& options) : m_options(options)
{
    m_camera.mode = options.camera.value_or(CameraMode::Orbit);
    m_showUi = options.showUi;
    m_view.controlPoints = options.showUi;
    try {
        createWindow();
        initUi();
        m_scene = std::make_unique<Scene>(options.scoreFile);
        if (!options.track.empty())
            m_scene->world.track.load(assetPath("tracks/" + options.track));
        if (options.start != StartScreen::Editor)
            setPlaying(true);
        if (options.start == StartScreen::Game) {
            GameContext context = gameContext();
            m_scene->game.play(context, Difficulty::Normal);
        }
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
    glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE); // full screen stays while another window has the focus
    if (m_options.screenshotPath.empty()) // a picture has exactly the size asked for
        glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    m_window = glfwCreateWindow(m_options.width, m_options.height, "Sea Train", nullptr, nullptr);
    if (!m_window)
        throw std::runtime_error("cannot create an OpenGL 4.1 core window");

    glfwMakeContextCurrent(m_window);
    if (!gladLoadGL(glfwGetProcAddress))
        throw std::runtime_error("cannot load OpenGL functions");
    glfwSwapInterval(1);

    unsigned char pixels[4 * 16 * 16] = {};
    const GLFWimage nothing{16, 16, pixels};
    m_noCursor = glfwCreateCursor(&nothing, 0, 0);
}

void App::initUi()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    m_uiReady = true;
    ImGui::GetIO().IniFilename = nullptr; // same layout on every launch
    ImGui::StyleColorsDark();
    ImGui::GetIO().Fonts->AddFontDefaultVector(); // stays sharp at the sizes of the HUD
    if (!ImGui_ImplGlfw_InitForOpenGL(m_window, true) || !ImGui_ImplOpenGL3_Init("#version 410 core"))
        throw std::runtime_error("cannot initialise Dear ImGui");
}

void App::shutdown()
{
    m_scene.reset(); // needs the context
    if (m_uiReady) {
        if (ImGui::GetIO().BackendRendererUserData)
            ImGui_ImplOpenGL3_Shutdown();
        if (ImGui::GetIO().BackendPlatformUserData)
            ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        m_uiReady = false;
    }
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
    // A window that never gets the focus, as without a window manager, cannot lose it either.
    m_hadFocus = m_hadFocus || glfwGetWindowAttrib(m_window, GLFW_FOCUSED) == GLFW_TRUE;
    const bool focused = !m_hadFocus || glfwGetWindowAttrib(m_window, GLFW_FOCUSED) == GLFW_TRUE;
    if (m_focused && !focused && m_playing)
        m_scene->game.setPaused(true);
    m_focused = focused;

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

void App::toggleFullscreen()
{
    if (m_fullscreen) {
        glfwSetWindowMonitor(m_window, nullptr, m_windowed[0], m_windowed[1], m_windowed[2], m_windowed[3], GLFW_DONT_CARE);
        m_fullscreen = false;
        return;
    }
    glfwGetWindowPos(m_window, &m_windowed[0], &m_windowed[1]);
    glfwGetWindowSize(m_window, &m_windowed[2], &m_windowed[3]);

    // The monitor that shows the middle of the window. Its current mode is kept, so nothing flickers.
    const int x = m_windowed[0] + m_windowed[2] / 2;
    const int y = m_windowed[1] + m_windowed[3] / 2;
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
    const GLFWvidmode* mode = best ? glfwGetVideoMode(best) : nullptr;
    if (!mode)
        return;
    glfwSetWindowMonitor(m_window, best, 0, 0, mode->width, mode->height, mode->refreshRate);
    m_fullscreen = true;
}

void App::updatePointer()
{
    const bool capture = m_playing && !m_scene->game.usesPointer() && m_focused && m_options.screenshotPath.empty();
    ImGuiIO& io = ImGui::GetIO();
    if (capture && m_captured && ImGui::IsMousePosValid())
        m_aimAt = glm::clamp(glm::vec2(io.MousePos.x, io.MousePos.y), glm::vec2(0.0f), windowSize());
    if (capture == m_captured)
        return;
    m_captured = capture;
    if (capture) {
        // Dear ImGui would release the pointer again when it sets its own cursor.
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        const glm::vec2 at = m_aimAt.value_or(0.5f * windowSize());
        glfwSetCursorPos(m_window, static_cast<double>(at.x), static_cast<double>(at.y));
        io.AddMousePosEvent(at.x, at.y); // GLFW reports only what the hand does
        glfwSetCursor(m_window, m_noCursor); // the crosshair takes its place
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_CAPTURED);
        m_pending = {}; // the click on the button was not meant for the gun
    } else {
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        glfwSetCursor(m_window, nullptr);
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    }
}

glm::vec2 App::windowSize() const
{
    int width = 0;
    int height = 0;
    glfwGetWindowSize(m_window, &width, &height);
    return {std::max(width, 1), std::max(height, 1)};
}

PassView App::currentView(float aspect) const
{
    if (m_playing && m_scene->game.atTitle())
        return m_scene->game.titleView(aspect);
    return m_playing && m_chaseView ? m_scene->game.chaseView(aspect) : m_camera.view(aspect);
}

Ray App::mouseRay() const
{
    const glm::vec2 size = windowSize();
    const PassView view = currentView(size.x / size.y);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    return screenRay({mouse.x, mouse.y}, size, view.view, view.projection);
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

    double previous = glfwGetTime();
    double accumulator = 0.0;
    while (!glfwWindowShouldClose(m_window)) {
        glfwPollEvents();
        watchWindow();
        const double now = glfwGetTime();
        accumulator += std::min(now - previous, kMaxFrameTime);
        previous = now;
        while (accumulator >= kFixedDt) {
            update(kFixedDt);
            accumulator -= kFixedDt;
        }
        render();
        glfwSwapBuffers(m_window);
    }
}

GameContext App::gameContext()
{
    Scene& s = *m_scene;
    return {s.world, s.water, s.particles, m_post, s.audio};
}

void App::setPlaying(bool playing)
{
    if (playing == m_playing)
        return;
    m_playing = playing;
    m_pending = {};
    m_dashing = m_dragging = false;
    m_aimAt.reset();
    GameContext context = gameContext();
    if (playing) {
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
    if (ImGui::IsKeyPressed(ImGuiKey_F11, false))
        toggleFullscreen();
    if (ImGui::GetIO().WantTextInput)
        return;
    // Reserve Tab for the next frame: Dear ImGui would move the focus into a field of the
    // panel with it, and the field would then swallow all keys.
    ImGui::SetKeyOwner(ImGuiKey_Tab, ImGui::GetID("mode switch"));
    const bool escape = m_playing && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !m_scene->game.goBack();
    if (escape || ImGui::IsKeyPressed(ImGuiKey_Tab, false))
        setPlaying(!m_playing);
    else if (m_playing)
        handlePlayKeys();
    else
        handleEditKeys();
}

void App::handlePlayKeys()
{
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
}

// Runs inside an ImGui frame, whose input state it uses.
void App::handleInput()
{
    handleKeys();
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureMouse) {
        const glm::vec2 delta(io.MouseDelta.x, io.MouseDelta.y);
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right))
            m_camera.rotate(delta);
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle))
            m_camera.pan(delta, windowSize().y);
        if (io.MouseWheel != 0.0f)
            m_camera.zoom(io.MouseWheel);
    }
    if (m_playing) {
        m_pending.pressed |= ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.WantCaptureMouse;
        m_pending.released |= ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    } else {
        updateEditing(mouseRay());
    }
}

GameInput App::gameInput()
{
    if (m_options.start == StartScreen::Game && !m_options.screenshotPath.empty())
        return m_scene->game.autoplay();
    const ImGuiIO& io = ImGui::GetIO();
    GameInput input;
    input.aim = mouseRay();
    input.mouseOverUi = io.WantCaptureMouse;
    input.firePressed = std::exchange(m_pending.pressed, false);
    input.grabReleased = std::exchange(m_pending.released, false);
    input.fire = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    input.vertical = io.KeyCtrl;
    input.accelerate = ImGui::IsKeyDown(ImGuiKey_W);
    input.brake = ImGui::IsKeyDown(ImGuiKey_S);
    input.dash = ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);
    return input;
}

void App::updateEditing(const Ray& ray)
{
    Track& track = m_scene->world.track;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        m_dragging = false;

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().WantCaptureMouse) {
        int hit = -1;
        if (m_view.controlPoints && m_camera.mode != CameraMode::Ride) {
            std::vector<glm::vec3> centers;
            for (const ControlPoint& p : track.points())
                centers.push_back(p.position);
            hit = pickNearest(ray, centers, kPickRadius);
        }
        m_view.selectedPoint = hit;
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
    if (m_dragging && m_view.selectedPoint >= 0) {
        ControlPoint point = track.points()[static_cast<size_t>(m_view.selectedPoint)];
        const glm::vec3 moved = m_drag.update(ray, ImGui::GetIO().KeyCtrl);
        if (moved != point.position) {
            point.position = moved;
            track.setPoint(m_view.selectedPoint, point);
        }
    }
}

void App::update(float dt)
{
    if (m_playing && m_scene->game.wantsToQuit())
        glfwSetWindowShouldClose(m_window, GLFW_TRUE);
    if (m_playing && m_scene->game.wantsToLeave())
        setPlaying(false);
    if (m_playing)
        updatePlayMode(dt);
    else
        updateEditMode(dt);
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
    m_scene->water.update(dt);
    m_scene->particles.update(dt);
    emitSteam(dt);
}

void App::updatePlayMode(float dt)
{
    Scene& s = *m_scene;
    const bool running = !s.game.paused();
    if (running) {
        s.world.time += dt;
        s.world.train.update(s.world.track, dt);
    }
    GameContext context = gameContext();
    s.game.update(context, gameInput(), dt); // also while paused, for a restart
    if (running) {
        s.world.flock.update(s.world, dt);
        s.water.update(dt);
        s.particles.update(dt);
        emitSteam(dt);
    }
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
    const bool moving = s.world.train.running && !(m_playing && s.game.paused());
    s.audio.setTrain(s.world.train.carPose(s.world.track, 0).center, moving ? s.world.train.speed() : 0.0f);
    s.audio.setSea(glm::clamp(1.0f - view.eye.y / 150.0f, 0.2f, 1.0f));
}

void App::render()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    handleInput();

    Scene& s = *m_scene;
    m_camera.setRideFrame(s.world.train.riderFrame(s.world.track));

    FrameContext frame;
    glfwGetFramebufferSize(m_window, &frame.width, &frame.height);
    if (frame.width == 0 || frame.height == 0) { // minimised
        ImGui::EndFrame();
        glfwWaitEventsTimeout(0.05);
        return;
    }
    frame.camera = currentView(static_cast<float>(frame.width) / static_cast<float>(frame.height));
    frame.sunDirection = s.world.sunDirection;
    frame.time = s.world.time;

    const glm::mat4 engine = s.world.train.carPose(s.world.track, 0).body;
    Headlight light;
    light.position = glm::vec3(engine * glm::vec4(models::kHeadlight, 1.0f));
    light.direction = glm::normalize(glm::vec3(engine[2]) - 0.12f * glm::vec3(engine[1]));
    light.intensity = m_headlight ? 1.6f : 0.0f;
    s.sceneRenderer.setHeadlight(light);

    WorldViewSettings view = m_view;
    view.eye = frame.camera.eye;
    const bool riding = m_camera.mode == CameraMode::Ride && !(m_playing && m_chaseView);
    view.hideTrain = riding;
    view.controlPoints = m_view.controlPoints && !riding && !m_playing;
    const RenderList& items = s.worldRenderer.build(s.world, view);
    s.sceneRenderer.stats() = {};
    s.sceneRenderer.renderShadowMap(items, frame);
    if (m_playing && m_chaseView && !s.game.usesPointer())
        frame.aim = s.game.aim();
    const Texture* caustics = s.water.settings.caustics ? &s.water.causticsTexture() : nullptr;
    const auto drawOpaque = [&](const PassView& pass) {
        s.sceneRenderer.draw(items, pass, frame, caustics);
        s.sky.draw(pass);
    };
    s.water.prepare(frame, drawOpaque);
    s.post.begin(frame.width, frame.height);
    drawOpaque(frame.camera);
    s.water.draw(frame);
    s.post.beginParticles(frame, m_post);
    s.particles.draw(frame, s.post.depth());
    s.post.finish(frame, m_post);
    s.stats = s.sceneRenderer.stats();

    s.game.setView(frame.camera);
    drawUi();
    updatePointer();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// Top right corner, independent of the editor panel.
bool App::drawModeButton(const char* label) const
{
    const glm::vec2 size = windowSize();
    const float scale = size.y / 720.0f;
    ImGui::SetNextWindowPos(ImVec2(size.x - 14.0f * scale, 14.0f * scale), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 3.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f * scale, 7.0f * scale));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(28, 16, 36, 255));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(28, 16, 36, 255));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(255, 200, 48, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 244, 222, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 122, 48, 255));
    ImGui::PushFont(nullptr, 20.0f * scale / ImGui::GetStyle().FontScaleDpi);
    ImGui::Begin("##mode", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    const bool pressed = ImGui::Button(label);
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    return pressed;
}

void App::drawUi()
{
    if (!m_options.showUi)
        return;
    Scene& s = *m_scene;
    if (m_playing) {
        const glm::vec2 size = windowSize();
        s.game.drawHud(gameContext(), size.x, size.y);
        return;
    }
    if (m_showUi) {
        EditorPanel::Targets targets{s.world, m_camera, s.water, s.sceneRenderer, m_post, m_view, m_headlight,
                                     s.stats, s.worldRenderer.railFrames(), s.particles.count()};
        s.editor.draw(targets);
        if (m_panelScale != m_uiScale) { // the panel asks for a size in plain pixels
            for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows) {
                if (!(window->Flags & (ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_ChildWindow)))
                    ImGui::SetWindowSize(window, ImVec2(window->SizeFull.x * m_uiScale / m_panelScale, window->SizeFull.y * m_uiScale / m_panelScale));
            }
            m_panelScale = m_uiScale;
        }
    }
    if (drawModeButton("PLAY (Tab)"))
        setPlaying(true);
}

void App::saveScreenshot() const
{
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(m_window, &width, &height);
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    stbi_flip_vertically_on_write(1);
    if (!stbi_write_png(m_options.screenshotPath.c_str(), width, height, 3, pixels.data(), width * 3))
        throw std::runtime_error("cannot write " + m_options.screenshotPath);
}
