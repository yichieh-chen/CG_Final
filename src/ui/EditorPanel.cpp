#include "ui/EditorPanel.h"

#include "core/Assets.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <filesystem>

EditorPanel::EditorPanel()
{
    refreshFiles();
}

void EditorPanel::refreshFiles()
{
    m_files.clear();
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(assetPath("tracks"), ignored)) {
        if (entry.path().extension() == ".txt")
            m_files.push_back(entry.path().filename().string());
    }
    std::sort(m_files.begin(), m_files.end());
    m_fileIndex = glm::clamp(m_fileIndex, 0, std::max(0, static_cast<int>(m_files.size()) - 1));
}

void EditorPanel::draw(Targets& t)
{
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300, 640), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Sea Train editor")) {
        int mode = static_cast<int>(t.camera.mode);
        ImGui::RadioButton("World (1)", &mode, static_cast<int>(CameraMode::Orbit));
        ImGui::SameLine();
        ImGui::RadioButton("Top (2)", &mode, static_cast<int>(CameraMode::TopDown));
        ImGui::SameLine();
        ImGui::RadioButton("Train (3)", &mode, static_cast<int>(CameraMode::Ride));
        t.camera.mode = static_cast<CameraMode>(mode);

        if (ImGui::CollapsingHeader("Train", ImGuiTreeNodeFlags_DefaultOpen))
            drawTrain(t);
        if (ImGui::CollapsingHeader("Track", ImGuiTreeNodeFlags_DefaultOpen))
            drawTrack(t);
        if (ImGui::CollapsingHeader("Water"))
            drawWater(t);
        if (ImGui::CollapsingHeader("Rendering"))
            drawRendering(t);

        ImGui::Separator();
        ImGui::Text("%.0f FPS, %d draw calls, %d culled", ImGui::GetIO().Framerate, t.stats.drawCalls, t.stats.culled);
        ImGui::Text("%.2f M triangles, %d particles", static_cast<double>(t.stats.triangles) * 1e-6, t.particleCount);
    }
    ImGui::End();
}

void EditorPanel::drawTrain(Targets& t)
{
    Train& train = t.world.train;
    ImGui::Checkbox("Run (Space)", &train.running);
    ImGui::SameLine();
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
    if (ImGui::Button("<<"))
        train.nudge(t.world.track, -2.0f);
    ImGui::SameLine();
    if (ImGui::Button(">>"))
        train.nudge(t.world.track, 2.0f);
    ImGui::PopItemFlag();
    ImGui::SliderFloat("Speed", &train.cruiseSpeed, 0.0f, 60.0f, "%.0f");
    ImGui::Checkbox("Arc length", &train.useArcLength);
    ImGui::SameLine();
    ImGui::Checkbox("Gravity", &train.usePhysics);
    int cars = train.carCount();
    if (ImGui::SliderInt("Cars", &cars, 1, 8))
        train.setCarCount(cars);
    ImGui::Checkbox("Headlight", &t.headlight);
    ImGui::Text("Current speed %.1f", train.speed());
}

void EditorPanel::drawTrack(Targets& t)
{
    Track& track = t.world.track;
    int& selected = t.view.selectedPoint;

    int type = static_cast<int>(track.curveType());
    if (ImGui::Combo("Curve", &type, "Linear\0Cardinal\0Cubic B-spline\0"))
        track.setCurveType(static_cast<CurveType>(type));

    const int count = static_cast<int>(track.points().size());
    if (ImGui::Button("Add point"))
        selected = track.insertAfter(selected >= 0 ? selected : count - 1);
    ImGui::SameLine();
    ImGui::BeginDisabled(selected < 0 || count <= Track::kMinPoints);
    if (ImGui::Button("Delete point") && track.removePoint(selected))
        selected = -1;
    ImGui::EndDisabled();

    ImGui::BeginDisabled(selected < 0);
    const auto roll = [&](const char* label, const glm::vec3& axis, float degrees) {
        if (ImGui::Button(label)) {
            ControlPoint point = track.points()[static_cast<size_t>(selected)];
            point.up = glm::normalize(glm::vec3(glm::rotate(glm::mat4(1.0f), glm::radians(degrees), axis) * glm::vec4(point.up, 0.0f)));
            track.setPoint(selected, point);
        }
    };
    roll("R+X", {1, 0, 0}, 15.0f);
    ImGui::SameLine();
    roll("R-X", {1, 0, 0}, -15.0f);
    ImGui::SameLine();
    roll("R+Z", {0, 0, 1}, 15.0f);
    ImGui::SameLine();
    roll("R-Z", {0, 0, 1}, -15.0f);
    ImGui::EndDisabled();
    if (selected >= 0 && selected < static_cast<int>(track.points().size())) {
        ControlPoint point = track.points()[static_cast<size_t>(selected)];
        if (ImGui::DragFloat3("Position", &point.position.x, 0.5f, -300.0f, 300.0f, "%.1f"))
            track.setPoint(selected, point);
    } else {
        ImGui::TextDisabled("Click a point; drag moves, Ctrl lifts");
    }

    ImGui::Checkbox("Show points", &t.view.controlPoints);
    ImGui::SameLine();
    ImGui::Checkbox("Adaptive rails", &t.view.adaptiveRails);
    ImGui::Text("Length %.0f, %d rail samples", track.length(), t.railFrames);

    const auto changed = [&] {
        selected = -1;
        t.world.train.place(track, 0.0f);
    };
    if (!m_files.empty()) {
        if (ImGui::BeginCombo("File", m_files[static_cast<size_t>(m_fileIndex)].c_str())) {
            for (int i = 0; i < static_cast<int>(m_files.size()); ++i) {
                if (ImGui::Selectable(m_files[static_cast<size_t>(i)].c_str(), i == m_fileIndex))
                    m_fileIndex = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Load")) {
            const std::string& name = m_files[static_cast<size_t>(m_fileIndex)];
            try {
                track.load(assetPath("tracks/" + name));
                changed();
                m_message = "Loaded " + name;
            } catch (const std::exception& e) {
                m_message = e.what();
            }
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Reset")) {
        track.reset();
        changed();
    }
    ImGui::InputText("Name", m_saveName, sizeof(m_saveName));
    if (ImGui::Button("Save")) {
        // Only a plain file name, so that a typo cannot write outside the tracks folder.
        std::string name = std::filesystem::path(m_saveName).filename().string();
        if (std::filesystem::path(name).extension() != ".txt")
            name += ".txt";
        try {
            track.save(assetPath("tracks/" + name));
            m_message = "Saved " + name;
            refreshFiles();
        } catch (const std::exception& e) {
            m_message = e.what();
        }
    }
    if (!m_message.empty())
        ImGui::TextWrapped("%s", m_message.c_str());
}

void EditorPanel::drawWater(Targets& t)
{
    WaterSettings& w = t.water.settings;
    ImGui::Checkbox("Sine waves", &w.sineWaves);
    ImGui::SliderFloat("Amplitude", &w.sineAmplitude, 0.0f, 2.0f);
    ImGui::Checkbox("Height map", &w.heightMap);
    ImGui::SliderFloat("Strength", &w.heightMapStrength, 0.0f, 2.0f);
    ImGui::Checkbox("Wave equation", &w.waveEquation);
    ImGui::SliderFloat("Damping", &w.rippleDamping, 0.98f, 1.0f, "%.4f");
    ImGui::Checkbox("Scene reflection", &w.sceneReflection);
    ImGui::Checkbox("Scene refraction", &w.sceneRefraction);
    ImGui::Checkbox("Caustics", &w.caustics);
    ImGui::SliderFloat("Refractive index", &w.refractiveIndex, 1.0f, 2.0f);
    ImGui::TextDisabled("Click the sea to drop a stone");
}

void EditorPanel::drawRendering(Targets& t)
{
    PostSettings& p = t.post;
    ImGui::Checkbox("Ink outline", &p.outline);
    ImGui::SliderInt("Line width", &p.outlineWidth, 1, 5);
    ImGui::Checkbox("Anti-aliasing", &p.antialias);
    ImGui::Checkbox("Bloom", &p.bloom);
    ImGui::Checkbox("Shadows", &t.scene.shadows);
    ImGui::Checkbox("Parallax bricks", &t.scene.parallax);
    ImGui::Checkbox("Frustum culling", &t.scene.frustumCulling);
    ImGui::Checkbox("Instancing", &t.view.instancing);
    ImGui::Checkbox("Level of detail", &t.view.levelOfDetail);
    ImGui::SliderInt("Subdivision", &t.view.creatureDetail, 0, 3);
    int style = static_cast<int>(p.dashStyle);
    if (ImGui::Combo("Dash effect", &style, "Speed lines\0Radial blur\0Chromatic warp\0"))
        p.dashStyle = static_cast<DashStyle>(style);
}
