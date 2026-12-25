#pragma once

#include "app/Camera.h"
#include "core/Picking.h"
#include "render/PostProcess.h"
#include "render/WorldRenderer.h"

#include <memory>
#include <string>

struct GLFWwindow;

struct AppOptions {
    // When set, simulate for a while without showing it, save one picture and exit.
    std::string screenshotPath;
    float screenshotTime = 2.0f; // simulated seconds
    int width = 1280;
    int height = 720;
    CameraMode camera = CameraMode::Orbit;
    bool showUi = true;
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

    void createWindow();
    void initUi();
    void shutdown();

    void handleInput();
    void handleKeys();
    void updateEditing(const Ray& ray);
    void update(float dt); // called at a fixed 60 Hz
    void render();
    void drawUi();
    void saveScreenshot() const;
    Ray mouseRay() const;
    glm::vec2 windowSize() const;

    AppOptions m_options;
    GLFWwindow* m_window = nullptr;
    bool m_glfwReady = false;
    bool m_uiReady = false;
    std::unique_ptr<Scene> m_scene;

    Camera m_camera;
    PostSettings m_post;
    WorldViewSettings m_view;
    bool m_headlight = true;
    bool m_showUi = true;
    bool m_dashing = false;
    bool m_dragging = false;
    PointDrag m_drag;
    float m_steamTimer = 0.0f;
};
