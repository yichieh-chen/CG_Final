#include "app/App.h"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <miniaudio.h>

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
constexpr int kScreenshotFrame = 5;

void onGlfwError(int code, const char* message)
{
    std::fprintf(stderr, "GLFW error %d: %s\n", code, message);
}

} // namespace

App::App(const AppOptions& options) : m_options(options)
{
    try {
        createWindow();
        initUi();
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
    m_window = glfwCreateWindow(1280, 720, "Sea Train", nullptr, nullptr);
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

void App::run()
{
    double previous = glfwGetTime();
    double accumulator = 0.0;
    int frame = 0;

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

        if (!m_options.screenshotPath.empty() && ++frame == kScreenshotFrame) {
            saveScreenshot(); // read before the swap: the back buffer is undefined after it
            return;
        }
        glfwSwapBuffers(m_window);
    }
}

void App::update(float dt)
{
    m_simTime += dt;
}

void App::render()
{
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(m_window, &width, &height);
    glViewport(0, 0, width, height);

    const glm::vec3 dusk(0.96f, 0.55f, 0.38f);
    glClearColor(dusk.r, dusk.g, dusk.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    drawUi();
}

void App::drawUi()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
    ImGui::Begin("Sea Train", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Text("OpenGL     %s", reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    ImGui::Text("Renderer   %s", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    ImGui::Text("GLFW       %s", glfwGetVersionString());
    ImGui::Text("Dear ImGui %s", ImGui::GetVersion());
    ImGui::Text("GLM        %d.%d.%d", GLM_VERSION_MAJOR, GLM_VERSION_MINOR, GLM_VERSION_PATCH);
    ImGui::Text("miniaudio  %s", ma_version_string());
    ImGui::Separator();
    ImGui::Text("Sim time   %.1f s, %.0f FPS", m_simTime, ImGui::GetIO().Framerate);
    ImGui::End();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void App::saveScreenshot() const
{
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(m_window, &width, &height);
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    stbi_flip_vertically_on_write(1);
    if (!stbi_write_png(m_options.screenshotPath.c_str(), width, height, 3, pixels.data(), width * 3))
        throw std::runtime_error("cannot write " + m_options.screenshotPath);
}
