#include "game/SettingsPage.h"

#include "game/HudCanvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace hud;

namespace {

constexpr float kLeft = 64.0f; // all sizes in units of the canvas
constexpr float kControl = 356.0f;
constexpr float kControlWidth = 300.0f;
constexpr float kControlHeight = 34.0f;
constexpr float kRowHeight = 47.0f;
constexpr ImU32 kIdle = IM_COL32(98, 70, 116, 255);
constexpr ImU32 kSwitchedOff = IM_COL32(176, 154, 184, 255);

bool enterPressed()
{
    return ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false);
}

// Draws the rows from top to bottom. The chosen one follows the mouse and listens to the arrow keys.
class Rows {
public:
    Rows(const Canvas& canvas, float top, int& chosen) : c(canvas), m_y(top * canvas.u), m_chosen(chosen) {}

    void gap(float height) { m_y += height * c.u; }

    void note(const char* text)
    {
        c.text((kLeft + 22.0f) * c.u, m_y - 8.0f * c.u, 19.0f * c.u, kPaper, text);
        gap(24.0f);
    }

    // Also true when the player presses the one that is on already.
    bool choice(const char* label, int& value, std::initializer_list<const char*> names, ImU32 color = kGold)
    {
        const int count = static_cast<int>(names.size());
        const int before = value;
        begin(label);
        if (listening()) {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
                value = std::max(value - 1, 0);
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
                value = std::min(value + 1, count - 1);
            if (enterPressed())
                value = (value + 1) % count;
        }
        bool pressed = false;
        const float width = kControlWidth * c.u / static_cast<float>(count);
        int i = 0;
        for (const char* name : names) {
            const float x = kControl * c.u + static_cast<float>(i) * width;
            ImGui::PushID(i);
            if (area(x, width)) {
                value = i;
                pressed = true;
            }
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const bool active = i == value;
            c.slab(x, m_y, width, kControlHeight * c.u, active ? color : hovered ? kViolet : kIdle);
            const float size = (count > 3 ? 17.0f : 21.0f) * c.u;
            c.text(x + 0.5f * width, m_y + 0.5f * (kControlHeight * c.u - size), size, active ? kInk : kPaper, name, Canvas::Align::Center);
            ++i;
        }
        end();
        return pressed || value != before;
    }

    bool toggle(const char* label, bool& value)
    {
        const bool before = value;
        int index = value ? 1 : 0;
        choice(label, index, {"OFF", "ON"}, value ? kGold : kSwitchedOff);
        value = index == 1;
        return value != before;
    }

    bool slider(const char* label, float& value, float lowest, float highest)
    {
        constexpr float kStep = 0.05f;
        const float before = value;
        begin(label);
        if (listening()) {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
                value -= kStep;
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
                value += kStep;
        }
        const float x = kControl * c.u;
        const float width = kControlWidth * c.u;
        area(x, width);
        const bool held = ImGui::IsItemActive();
        const bool hovered = ImGui::IsItemHovered();
        if (held)
            value = lowest + (highest - lowest) * (ImGui::GetIO().MousePos.x - x) / width;
        value = std::clamp(kStep * std::round(value / kStep), lowest, highest);

        const float h = 0.6f * kControlHeight * c.u;
        const float y = m_y + 0.2f * kControlHeight * c.u;
        const float share = (value - lowest) / (highest - lowest);
        c.bar(x, y, width, h, share, kGold, 0);
        const float knob = x + share * width;
        const float w = 14.0f * c.u;
        const float b = 3.0f * c.u;
        c.slab(knob - 0.5f * w - b, m_y - b, w + 2.0f * b, kControlHeight * c.u + 2.0f * b, kInk);
        c.slab(knob - 0.5f * w, m_y, w, kControlHeight * c.u, held || hovered ? kOrange : kPaper);
        char text[16];
        std::snprintf(text, sizeof(text), "%.0f %%", static_cast<double>(100.0f * value));
        c.text((kControl + kControlWidth + 26.0f) * c.u, m_y + 5.0f * c.u, 22.0f * c.u, kPaper, text);
        end();
        return value != before;
    }

private:
    bool listening() const { return m_index == m_chosen; }

    void begin(const char* label)
    {
        ImGui::PushID(m_index);
        const ImGuiIO& io = ImGui::GetIO();
        const float top = m_y - 0.5f * (kRowHeight - kControlHeight) * c.u;
        const bool over = io.MousePos.x < (kControl + kControlWidth + 110.0f) * c.u && io.MousePos.y >= top && io.MousePos.y < top + kRowHeight * c.u;
        if (over && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) && !ImGui::IsAnyItemActive())
            m_chosen = m_index;
        if (listening())
            c.slab(0.5f * kLeft * c.u, top, (kControl + kControlWidth + 110.0f - 0.5f * kLeft) * c.u, kRowHeight * c.u, IM_COL32(92, 44, 108, 255));
        c.text((kLeft + 14.0f) * c.u, m_y + 4.0f * c.u, 23.0f * c.u, listening() ? kGold : kPaper, label);
    }

    void end()
    {
        ImGui::PopID();
        m_y += kRowHeight * c.u;
        ++m_index;
    }

    // Lets the mouse press a part of the row.
    bool area(float x, float width) const
    {
        ImGui::SetCursorScreenPos(ImVec2(x, m_y));
        return ImGui::InvisibleButton("area", ImVec2(width, kControlHeight * c.u));
    }

    const Canvas& c;
    float m_y;
    int& m_chosen;
    int m_index = 0;
};

} // namespace

SettingsPage::Result SettingsPage::draw(const Canvas& c, Settings& settings)
{
    constexpr int kRows = 10; // and BACK
    const float u = c.u;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        m_row = (m_row + 1) % (kRows + 1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        m_row = (m_row + kRows) % (kRows + 1);

    c.shade(600.0f * u, 860.0f * u);
    c.text((kLeft - 6.0f) * u, 20.0f * u, 80.0f * u, kGold, "SETTINGS");

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2((kControl + kControlWidth + 20.0f) * u, c.height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("##settings", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    Result result;
    Rows rows(c, 118.0f, m_row);
    int quality = static_cast<int>(settings.quality);
    if (rows.choice("QUALITY", quality, {"LOW", "MEDIUM", "HIGH"})) {
        settings.quality = static_cast<Quality>(quality);
        settings.qualityBy = Settings::ChosenBy::Player; // the game stops trying which one is fast enough
        result.changed = true;
    }
    int style = static_cast<int>(settings.style);
    if (rows.choice("STYLE", style, {"COMIC", "REAL", "PENCIL", "PRINT"})) {
        settings.style = static_cast<ArtStyle>(style);
        result.changed = true;
    }
    result.changed |= rows.toggle("DYNAMIC RESOLUTION", settings.dynamicResolution);
    result.changed |= rows.toggle("FULL SCREEN (F11)", settings.fullscreen);
    rows.gap(8.0f);
    result.changed |= rows.slider("VOLUME", settings.masterVolume, 0.0f, 1.0f);
    result.changed |= rows.slider("MUSIC", settings.musicVolume, 0.0f, 1.0f);
    result.effectsChanged = rows.slider("EFFECTS", settings.effectsVolume, 0.0f, 1.0f);
    result.changed |= result.effectsChanged;
    rows.gap(8.0f);
    result.changed |= rows.slider("MOUSE SPEED", settings.mouseSpeed, Settings::kSlowestMouse, Settings::kFastestMouse);
    result.changed |= rows.toggle("LIGHTNING FLASHES", settings.lightning);
    rows.note("Turn them off if flashing light is bad for you.");
    result.changed |= rows.toggle(settings.hints ? "SHOW HINTS" : "SHOW HINTS AGAIN", settings.hints);
    ImGui::End();
    ImGui::PopStyleVar();

    const bool chosen = m_row == kRows;
    result.back = hudButton("BACK (Esc)", ImVec2(kLeft * u, 640.0f * u), ImVec2(240.0f * u, 52.0f * u), 26.0f * u, chosen ? kGold : kTeal);
    result.back |= chosen && enterPressed();
    return result;
}
