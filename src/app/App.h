#pragma once

#include <string>

struct GLFWwindow;

struct AppOptions {
    // When set, render a few frames, save the last one as PNG and exit.
    std::string screenshotPath;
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
    void createWindow();
    void initUi();
    void shutdown();

    void update(float dt); // called at a fixed 60 Hz
    void render();
    void drawUi();
    void saveScreenshot() const;

    AppOptions m_options;
    GLFWwindow* m_window = nullptr;
    bool m_glfwReady = false;
    bool m_uiReady = false;
    double m_simTime = 0.0;
};
