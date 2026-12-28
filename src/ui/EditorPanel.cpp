#include "ui/EditorPanel.h"

#include "core/Assets.h"
#include "ui/ComicStyle.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>

namespace {

void tip(const char* text)
{
    ImGui::SetItemTooltip("%s", text);
}

// Ctrl+click turns a slider into a field for a number, which must stay in the range as well: nine steps of
// subdivision would fill the memory.
bool slider(const char* label, float& value, float lowest, float highest, const char* format = "%.2f")
{
    return ImGui::SliderFloat(label, &value, lowest, highest, format, ImGuiSliderFlags_AlwaysClamp);
}

bool slider(const char* label, int& value, int lowest, int highest, const char* format = "%d")
{
    return ImGui::SliderInt(label, &value, lowest, highest, format, ImGuiSliderFlags_AlwaysClamp);
}

} // namespace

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

void EditorPanel::draw(Targets& t, float scale)
{
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2((kWidth - 12.0f) * scale, std::min(ImGui::GetIO().DisplaySize.y - 24.0f, 820.0f * scale)), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Sea Train editor")) {
        int mode = static_cast<int>(t.camera.mode);
        ImGui::RadioButton("World (1)", &mode, static_cast<int>(CameraMode::Orbit));
        ImGui::SameLine();
        ImGui::RadioButton("Top (2)", &mode, static_cast<int>(CameraMode::TopDown));
        ImGui::SameLine();
        ImGui::RadioButton("Train (3)", &mode, static_cast<int>(CameraMode::Ride));
        t.camera.mode = static_cast<CameraMode>(mode);
        if (goldButton("Guided tour"))
            t.startTour = true;
        tip("Shows every technique by itself, in about three minutes. Esc ends it.");

        if (ImGui::CollapsingHeader("Train", ImGuiTreeNodeFlags_DefaultOpen))
            drawTrain(t);
        if (ImGui::CollapsingHeader("Track", ImGuiTreeNodeFlags_DefaultOpen))
            drawTrack(t);
        if (ImGui::CollapsingHeader("Sky and weather"))
            drawWeather(t);
        if (ImGui::CollapsingHeader("Water"))
            drawWater(t);
        if (ImGui::CollapsingHeader("Rendering"))
            drawRendering(t);
        if (ImGui::CollapsingHeader("Sound and controls"))
            drawPlayer(t);
        if (ImGui::CollapsingHeader("Showcase"))
            drawShowcase(t);
        if (ImGui::CollapsingHeader("Performance"))
            drawPerformance(t);

        ImGui::Separator();
        ImGui::Text("%.0f FPS, %d draw calls, %d culled", ImGui::GetIO().Framerate, t.stats.drawCalls, t.stats.culled);
        ImGui::Text("%.2f M triangles, %d particles", static_cast<double>(t.stats.triangles) * 1e-6, t.particleCount);
    }
    ImGui::End();
}

void EditorPanel::drawTrain(Targets& t)
{
    if (goldButton("Decorate the train (C)"))
        t.decorate = true;
    tip("Put stickers on the cars and drag them over their surface with the mouse.");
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
    slider("Speed", train.cruiseSpeed, 0.0f, 60.0f, "%.0f");
    tip("Units per second. With gravity: the speed of the chain that pulls the train uphill.");
    ImGui::Checkbox("Arc length", &train.useArcLength);
    tip("On: even speed. Off: even steps of the curve parameter, so the speed follows the point spacing.\nGravity always uses arc length.");
    ImGui::SameLine();
    ImGui::Checkbox("Gravity", &train.usePhysics);
    int cars = train.carCount();
    if (slider("Cars", cars, 1, 8))
        train.setCarCount(cars);
    ImGui::Checkbox("Headlight", &t.headlight);
    ImGui::Text("Current speed %.1f", train.speed());
}

void EditorPanel::drawTrack(Targets& t)
{
    Track& track = t.world.track;
    int& selected = t.view.selectedPoint;

    ImGui::BeginDisabled(!t.history.canUndo());
    if (ImGui::Button("Undo"))
        selected = t.history.undo(track);
    tip("Ctrl+Z. Also undoes Load and Reset.");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!t.history.canRedo());
    if (ImGui::Button("Redo"))
        selected = t.history.redo(track);
    tip("Ctrl+Y or Ctrl+Shift+Z");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Frame (F)"))
        t.frameTrack = true;
    tip("Top view: show the whole track. World view: look at the selected point,\nor go back to the first view when none is selected.");

    int type = static_cast<int>(track.curveType());
    if (ImGui::Combo("Curve", &type, "Linear\0Cardinal\0Cubic B-spline\0Interpolating\0"))
        track.setCurveType(static_cast<CurveType>(type));
    tip("Linear: C0. Cardinal: C1, through the points. Cubic B-spline: C2, near the points.\nInterpolating: C2, through the points.");

    const int count = static_cast<int>(track.points().size());
    if (ImGui::Button("Add point (N)"))
        selected = track.insertAfter(selected >= 0 ? selected : count - 1);
    tip("After the selected point, or at the end. Also Insert.");
    ImGui::SameLine();
    ImGui::BeginDisabled(selected < 0 || count <= Track::kMinPoints);
    if (ImGui::Button("Delete point (Del)") && track.removePoint(selected))
        selected = -1;
    ImGui::EndDisabled();

    if (ImGui::Button("Insert loop")) {
        const int top = track.insertLoop(selected >= 0 ? selected : count - 1);
        m_message = top < 0 ? "The track is too steep there for a loop" : "";
        if (top >= 0)
            selected = top;
    }
    tip("A vertical loop between the selected point and the next one, in the direction of travel.");

    int number = selected + 1; // people count from 1, 0 = none
    if (ImGui::InputInt("Point", &number))
        selected = glm::clamp(number, 0, static_cast<int>(track.points().size())) - 1;
    tip("Number of the selected point; 0 = none.");
    ImGui::BeginDisabled(selected < 0);
    const auto roll = [&](const char* label, const glm::vec3& axis, float degrees) {
        if (ImGui::Button(label)) {
            ControlPoint point = track.points()[static_cast<size_t>(selected)];
            point.up = glm::normalize(glm::vec3(glm::rotate(glm::mat4(1.0f), glm::radians(degrees), axis) * glm::vec4(point.up, 0.0f)));
            track.setPoint(selected, point);
        }
        tip("Turns the up direction of the point by 15 degrees about the world's X or Z axis.");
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
        if (ImGui::DragFloat3("Position", &point.position.x, 0.5f, 0.0f, 0.0f, "%.1f")) {
            point.position = Track::clampToEditArea(point.position);
            track.setPoint(selected, point);
        }
    } else {
        ImGui::TextDisabled("Click a point; drag moves, Ctrl lifts");
    }

    if (goldButton(t.sketch.active() ? "Stop drawing (K)" : "Draw a track (K)"))
        t.toggleSketch = true;
    tip("Draw a loop with the mouse in the top view. It becomes a B-spline track.\nEsc or a right click stops it.");
    if (!t.sketch.message().empty())
        ImGui::TextWrapped("%s", t.sketch.message().c_str());

    ImGui::Checkbox("Show points", &t.view.controlPoints);
    ImGui::SameLine();
    ImGui::Checkbox("Adaptive rails", &t.view.adaptiveRails);
    tip("Samples close together in the bends and far apart on the straights. Off: one sample per unit.");
    drawSampling(t);
    drawFiles(t);
}

// Where the rails are sampled, and what as many samples at even distances would give.
void EditorPanel::drawSampling(Targets& t)
{
    ImGui::Checkbox("Show rail samples", &t.view.samplePoints);
    ImGui::BeginDisabled(!t.view.samplePoints || !t.view.adaptiveRails);
    ImGui::Checkbox("Compare with even spacing", &t.view.compareSampling);
    tip("The blue rails have as many samples as the real ones, but at even distances: they cut the bends short.");
    ImGui::EndDisabled();
    ImGui::Text("Length %.0f, %d rail samples", t.world.track.length(), t.railSamples);
    if (t.sampleMarks.empty())
        return;
    const ImVec4 yellow(1.0f, 0.82f, 0.19f, 1.0f);
    if (!t.sampleMarks.comparing()) {
        ImGui::TextColored(yellow, "At most %.3f off the curve", static_cast<double>(t.sampleMarks.rails().deviation.distance));
        return;
    }
    const auto deviation = [](const char* name, const SampleMarks::Rails& rails, const ImVec4& color) {
        ImGui::TextColored(color, "%-9s %d samples, at most %.3f off", name, static_cast<int>(rails.samples.frames.size()),
                           static_cast<double>(rails.deviation.distance));
    };
    slider("Samples", t.view.fewerSamples, 1, 10, "1 of %d");
    tip("With all samples the difference is too small to see, so both pairs of rails get only a part of them here.");
    deviation("Adaptive:", t.sampleMarks.rails(), yellow);
    deviation("Even:", t.sampleMarks.even(), {0.16f, 0.88f, 0.96f, 1.0f});
    const float factor = t.sampleMarks.even().deviation.distance / std::max(t.sampleMarks.rails().deviation.distance, 1e-6f);
    ImGui::Text("Adaptive is %.1f times closer to the curve", static_cast<double>(factor));
    if (ImGui::Button("Look at the largest gap"))
        t.lookAtDeviation = true;
}

void EditorPanel::drawFiles(Targets& t)
{
    Track& track = t.world.track;
    const auto changed = [&] {
        t.view.selectedPoint = -1;
        t.world.train.place(track, 0.0f);
        t.frameTrack = true;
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
        m_message.clear();
    }
    tip("The four points of the course template");
    ImGui::InputText("Name", m_saveName, sizeof(m_saveName));
    if (ImGui::Button("Save")) {
        // Only a plain file name, so that a typo cannot write outside the tracks folder.
        std::string name = std::filesystem::path(m_saveName).filename().string();
        if (std::filesystem::path(name).extension() != ".txt")
            name += ".txt";
        m_overwrite.clear();
        std::error_code ignored;
        if (name == ".txt")
            m_message = "Type a name first";
        else if (std::filesystem::exists(assetPath("tracks/" + name), ignored))
            m_overwrite = name;
        else
            save(track, name);
    }
    if (!m_overwrite.empty()) {
        ImGui::TextWrapped("%s already exists. Replace it?", m_overwrite.c_str());
        const bool replace = ImGui::Button("Replace");
        ImGui::SameLine();
        const bool keep = ImGui::Button("Cancel");
        if (replace)
            save(track, m_overwrite);
        if (replace || keep)
            m_overwrite.clear();
    } else if (!m_message.empty()) {
        ImGui::TextWrapped("%s", m_message.c_str());
    }
}

void EditorPanel::save(const Track& track, const std::string& name)
{
    try {
        track.save(assetPath("tracks/" + name));
        m_message = "Saved " + name;
        refreshFiles();
        const auto saved = std::find(m_files.begin(), m_files.end(), name);
        if (saved != m_files.end())
            m_fileIndex = static_cast<int>(saved - m_files.begin());
    } catch (const std::exception& e) {
        m_message = e.what();
    }
}

void EditorPanel::drawWeather(Targets& t)
{
    Weather& w = t.world.weather;
    int mood = static_cast<int>(w.mood());
    ImGui::RadioButton("Sunset", &mood, static_cast<int>(Weather::Mood::Sunset));
    ImGui::SameLine();
    ImGui::RadioButton("Dusk", &mood, static_cast<int>(Weather::Mood::Dusk));
    ImGui::SameLine();
    ImGui::RadioButton("Storm", &mood, static_cast<int>(Weather::Mood::Storm));
    if (mood != static_cast<int>(w.mood()))
        w.goTo(static_cast<Weather::Mood>(mood));
    ImGui::Checkbox("Moving clouds", &w.clouds);
    ImGui::SameLine();
    ImGui::Checkbox("Wind", &w.wind);
    ImGui::Checkbox("Lighthouse beams", &w.beams);
    ImGui::SameLine();
    ImGui::Checkbox("Boats and buoys", &t.view.boats);
    ImGui::Checkbox("Rain", &w.rain);
    ImGui::SameLine();
    if (ImGui::Checkbox("Lightning", &t.settings.lightning))
        t.settingsChanged = true;
    tip("Bright flashes. Without them the clouds of the storm only glow.");
    ImGui::SameLine();
    ImGui::BeginDisabled(w.storm() < 1.0f);
    if (ImGui::Button("Strike now"))
        w.strikeNow();
    ImGui::EndDisabled();
}

void EditorPanel::drawWater(Targets& t)
{
    WaterSettings& w = t.water.settings;
    ImGui::Checkbox("Sine waves", &w.sineWaves);
    slider("Amplitude", w.sineAmplitude, 0.0f, 2.0f, "%.3f");
    ImGui::Checkbox("Height map", &w.heightMap);
    slider("Strength", w.heightMapStrength, 0.0f, 2.0f, "%.3f");
    ImGui::Checkbox("Wave equation", &w.waveEquation);
    slider("Persistence", w.rippleDamping, 0.98f, 1.0f, "%.4f");
    tip("How long ripples last: the share of their speed that is kept in each step.");
    ImGui::Checkbox("Scene reflection", &w.sceneReflection);
    ImGui::Checkbox("Scene refraction", &w.sceneRefraction);
    ImGui::Checkbox("Caustics", &w.caustics);
    slider("Refractive index", w.refractiveIndex, 1.0f, 2.0f, "%.3f");
    ImGui::TextDisabled("Click the sea to drop a stone");
}

void EditorPanel::drawRendering(Targets& t)
{
    PostSettings& p = t.post;
    const ArtStyle style = t.settings.style;
    int chosen = static_cast<int>(style);
    if (ImGui::Combo("Style", &chosen, "Comic\0Realistic\0Coloured pencil\0Woodblock print\0")) {
        t.settings.style = static_cast<ArtStyle>(chosen);
        t.settingsChanged = true;
    }
    tip("How the whole picture is drawn, in the editor and in the game.");
    int quality = static_cast<int>(t.settings.quality);
    if (ImGui::Combo("Quality", &quality, "Low\0Medium\0High\0")) {
        t.settings.quality = static_cast<Quality>(quality);
        t.settingsChanged = true;
    }
    tip("Low and Medium save work where it is seen least. The switches below stay as they are.");
    if (ImGui::Checkbox("Dynamic resolution", &t.settings.dynamicResolution))
        t.settingsChanged = true;
    tip("Draws fewer pixels while the graphics card cannot keep up with 60 pictures a second.");
    ImGui::SameLine();
    ImGui::TextDisabled("%d x %d", t.stats.pictureSize.x, t.stats.pictureSize.y);
    ImGui::BeginDisabled(style != ArtStyle::Comic); // the other styles do without
    ImGui::Checkbox("Flat bands", &p.bands);
    ImGui::SameLine();
    ImGui::Checkbox("Halftone dots", &p.dots);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(style != ArtStyle::Comic && style != ArtStyle::Woodblock);
    ImGui::Checkbox("Ink outline", &p.outline);
    slider("Line width", p.outlineWidth, 1, 5);
    ImGui::EndDisabled();
    ImGui::Checkbox("Anti-aliasing", &p.antialias);
    ImGui::Checkbox("Dithering", &p.dither);
    tip("Fine noise that hides the steps in the colours of the sky.");
    ImGui::Checkbox("Bloom", &p.bloom);
    ImGui::Checkbox("Shadows", &t.scene.shadows);
    ImGui::Checkbox("Parallax rock", &t.scene.parallax);
    ImGui::SameLine();
    ImGui::Checkbox("Rock normal map", &t.scene.rockRelief);
    ImGui::BeginDisabled(style == ArtStyle::Pencil || style == ArtStyle::Woodblock); // always speed lines
    int dash = static_cast<int>(p.dashStyle);
    if (ImGui::Combo("Dash effect", &dash, "Speed lines\0Radial blur\0Chromatic warp\0"))
        p.dashStyle = static_cast<DashStyle>(dash);
    ImGui::EndDisabled();
    tip("Hold the left Shift key while the train runs to see it.");
}

// The rest of what the settings page of the game offers.
void EditorPanel::drawPlayer(Targets& t)
{
    Settings& s = t.settings;
    t.settingsChanged |= slider("Volume", s.masterVolume, 0.0f, 1.0f);
    t.settingsChanged |= slider("Music", s.musicVolume, 0.0f, 1.0f);
    t.settingsChanged |= slider("Effects", s.effectsVolume, 0.0f, 1.0f);
    t.settingsChanged |= slider("Mouse speed", s.mouseSpeed, Settings::kSlowestMouse, Settings::kFastestMouse);
    tip("Of the crosshair in the game; 1 is the speed of the pointer on the desktop.");
    t.settingsChanged |= ImGui::Checkbox("Full screen (F11)", &s.fullscreen);
    ImGui::SameLine();
    t.settingsChanged |= ImGui::Checkbox("Hints", &s.hints);
    tip("Explain the game while it is played. They stop after the first round.");
}

void EditorPanel::drawShowcase(Targets& t)
{
    ShowcaseSettings& s = t.showcase.settings;
    if (ImGui::Checkbox("Show a creature of the game", &s.visible) && s.visible)
        t.lookAtShowcase = true;
    ImGui::BeginDisabled(!s.visible);
    if (ImGui::Combo("Creature", &s.creature, "Sea monster\0Boss head\0Flying fish\0Bonuses\0"))
        t.lookAtShowcase = true;
    const bool subdivided = s.creature < 2;
    ImGui::BeginDisabled(!subdivided);
    if (ImGui::Checkbox("Compare levels 0 to 3", &s.compareLevels))
        t.lookAtShowcase = true;
    ImGui::EndDisabled();
    ImGui::Checkbox("Wireframe", &s.wireframe);
    ImGui::EndDisabled();
    slider("Subdivision", t.view.creatureDetail, 0, Showcase::kLevels - 1);
    tip("Steps of Loop subdivision, here and in the game.");
    ImGui::BeginDisabled(!s.visible);
    slider("Dissolve", s.dissolve, 0.0f, 1.0f);
    if (ImGui::Button("Shatter"))
        t.showcase.shatter();
    tip("What happens to a defeated creature");
    ImGui::SameLine();
    if (ImGui::Button("Look at it"))
        t.lookAtShowcase = true;
    ImGui::EndDisabled();
    if (ImGui::Button("Spit ink bombs"))
        t.showBombs = true;
    tip("The sea dragon's attack from its second phase on. The red rings show where the bombs will land.");
    ImGui::SameLine();
    if (ImGui::Button("Open a whirlpool"))
        t.showWhirlpool = true;
    tip("Its attack from the third phase on. In the game it holds the train until the heart bursts or a dash tears it loose.");
}

void EditorPanel::drawPerformance(Targets& t)
{
    const std::vector<PerformanceTrick> tricks = performanceTricks(t.scene, t.water.settings, t.view);
    const auto setAll = [&](bool on) {
        for (const PerformanceTrick& trick : tricks)
            *trick.on = on;
    };
    if (ImGui::Button("All on"))
        setAll(true);
    ImGui::SameLine();
    if (ImGui::Button("All off"))
        setAll(false);
    ImGui::PushID("tricks"); // one of them has a second switch in the track section
    for (const PerformanceTrick& trick : tricks) {
        ImGui::Checkbox(trick.name, trick.on);
        tip(trick.tip);
    }
    ImGui::PopID();

    const PassTimes& times = t.gpuTimer.smoothed();
    const double total = totalTime(times);
    ImGui::Text("Frame %.1f ms, CPU %.2f ms", 1000.0 / static_cast<double>(std::max(ImGui::GetIO().Framerate, 0.1f)), t.cpuMilliseconds);
    tip("Frame: from one picture to the next, limited by the display.\nCPU: the time to simulate and to hand the work to the GPU.");
    if (!t.gpuTimer.available()) {
        ImGui::TextDisabled("This GPU has no timer");
        return;
    }
    ImGui::Text("GPU %.2f ms", total);
    for (size_t i = 0; i < times.size(); ++i) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.2f ms", times[i]);
        ImGui::ProgressBar(total > 0.0 ? static_cast<float>(times[i] / total) : 0.0f, ImVec2(110.0f, 0.0f), text);
        ImGui::SameLine();
        ImGui::TextUnformatted(framePassName(static_cast<FramePass>(i)));
    }
}
