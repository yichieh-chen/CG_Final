#include "app/App.h"

#include "core/Models.h"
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

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <stdexcept>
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
    SceneStats stats; // of the last finished frame

    Scene()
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
    m_camera.mode = options.camera;
    m_showUi = options.showUi;
    m_view.controlPoints = options.showUi;
    try {
        createWindow();
        initUi();
        m_scene = std::make_unique<Scene>();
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
    m_window = glfwCreateWindow(m_options.width, m_options.height, "Sea Train", nullptr, nullptr);
    if (!m_window)
        throw std::runtime_error("cannot create an OpenGL 4.1 core window");

    glfwMakeContextCurrent(m_window);
    if (!gladLoadGL(glfwGetProcAddress))
        throw std::runtime_error("cannot load OpenGL functions");
    glfwSwapInterval(1);
}

void App::initUi()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    m_uiReady = true;
    ImGui::GetIO().IniFilename = nullptr; // same layout on every launch
    ImGui::StyleColorsDark();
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
}

glm::vec2 App::windowSize() const
{
    int width = 0;
    int height = 0;
    glfwGetWindowSize(m_window, &width, &height);
    return {std::max(width, 1), std::max(height, 1)};
}

Ray App::mouseRay() const
{
    const glm::vec2 size = windowSize();
    const PassView view = m_camera.view(size.x / size.y);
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

void App::handleKeys()
{
    if (ImGui::GetIO().WantTextInput)
        return;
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
    updateEditing(mouseRay());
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
    World& world = m_scene->world;
    world.time += dt;
    world.train.boost += ((m_dashing ? 25.0f : 0.0f) - world.train.boost) * std::min(4.0f * dt, 1.0f);
    m_post.dashStrength += ((m_dashing ? 1.0f : 0.0f) - m_post.dashStrength) * std::min(6.0f * dt, 1.0f);
    world.train.update(world.track, dt);
    m_scene->water.update(dt);
    m_scene->particles.update(dt);

    m_steamTimer -= dt;
    if (world.train.running && world.train.speed() > 1.0f && m_steamTimer <= 0.0f) {
        const glm::mat4 body = world.train.carPose(world.track, 0).body;
        const glm::vec3 funnel(body * glm::vec4(models::kFunnelTop, 1.0f));
        const glm::vec3 velocity = 0.35f * world.train.speed() * glm::vec3(body[2]) + glm::vec3(0.0f, 6.0f, 0.0f);
        m_scene->particles.steamPuff(funnel, velocity, 1.6f);
        m_steamTimer = glm::clamp(5.0f / world.train.speed(), 0.08f, 0.5f);
    }
}

void App::render()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    handleInput();

    Scene& s = *m_scene;
    m_camera.setRideFrame(s.world.train.riderFrame(s.world.track));
    m_view.hideTrain = m_camera.mode == CameraMode::Ride;

    FrameContext frame;
    glfwGetFramebufferSize(m_window, &frame.width, &frame.height);
    if (frame.width == 0 || frame.height == 0) { // minimised
        ImGui::EndFrame();
        glfwWaitEventsTimeout(0.05);
        return;
    }
    frame.camera = m_camera.view(static_cast<float>(frame.width) / static_cast<float>(frame.height));
    frame.sunDirection = s.world.sunDirection;
    frame.time = s.world.time;

    const glm::mat4 engine = s.world.train.carPose(s.world.track, 0).body;
    Headlight light;
    light.position = glm::vec3(engine * glm::vec4(models::kHeadlight, 1.0f));
    light.direction = glm::normalize(glm::vec3(engine[2]) - 0.12f * glm::vec3(engine[1]));
    light.intensity = m_headlight ? 1.6f : 0.0f;
    s.sceneRenderer.setHeadlight(light);

    WorldViewSettings view = m_view;
    view.controlPoints = m_view.controlPoints && m_camera.mode != CameraMode::Ride;
    const RenderList& items = s.worldRenderer.build(s.world, view);
    s.sceneRenderer.stats() = {};
    s.sceneRenderer.renderShadowMap(items, frame);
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

    drawUi();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void App::drawUi()
{
    if (!m_showUi)
        return;
    Scene& s = *m_scene;
    EditorPanel::Targets targets{s.world, m_camera, s.water, s.sceneRenderer, m_post, m_view, m_headlight,
                                 s.stats, s.worldRenderer.railFrames(), s.particles.count()};
    s.editor.draw(targets);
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
