#include "game/SeaTrainHud.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

constexpr ImU32 kInk = IM_COL32(28, 16, 36, 255);
constexpr ImU32 kPaper = IM_COL32(255, 244, 222, 255);
constexpr ImU32 kGold = IM_COL32(255, 200, 48, 255);
constexpr ImU32 kOrange = IM_COL32(255, 122, 48, 255);
constexpr ImU32 kRed = IM_COL32(236, 48, 62, 255);
constexpr ImU32 kViolet = IM_COL32(196, 92, 240, 255);
constexpr ImU32 kTeal = IM_COL32(60, 214, 204, 255);
constexpr ImU32 kDark = IM_COL32(46, 26, 58, 235);
constexpr float kSlant = 0.2f; // everything leans like lettering in a comic

ImU32 withAlpha(ImU32 color, float alpha)
{
    const float a = static_cast<float>(color >> IM_COL32_A_SHIFT) * glm::clamp(alpha, 0.0f, 1.0f);
    return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a) << IM_COL32_A_SHIFT);
}

float easeOutBack(float t)
{
    const float u = glm::clamp(t, 0.0f, 1.0f) - 1.0f;
    return 1.0f + 2.7f * u * u * u + 1.7f * u * u;
}

struct ScreenPoint {
    ImVec2 position;
    bool visible = false;   // in front of the camera and inside the picture
    glm::vec2 direction{0.0f}; // from the middle, y down, for arrows
};

const char* actName(SeaTrainRules::Act act)
{
    switch (act) {
    case SeaTrainRules::Act::Treasure: return "TREASURE HUNT";
    case SeaTrainRules::Act::Monsters: return "MONSTER ATTACK";
    case SeaTrainRules::Act::Boss: return "THE SEA DRAGON";
    case SeaTrainRules::Act::Results: break;
    }
    return "";
}

const char* actAdvice(SeaTrainRules::Act act)
{
    switch (act) {
    case SeaTrainRules::Act::Treasure: return "Shoot floating chests. Drive through the ones on the rails!";
    case SeaTrainRules::Act::Monsters: return "Three hits each. Shoot their ink out of the air!";
    case SeaTrainRules::Act::Boss: return "Follow the marker. Drag the glowing point to mend the track!";
    case SeaTrainRules::Act::Results: break;
    }
    return "";
}

} // namespace

// Draw list plus sizes; u is one pixel of a 720 pixel high window.
struct SeaTrainHud::Canvas {
    enum class Align { Left, Center, Right };

    ImDrawList* list;
    float width;
    float height;
    float u;
    glm::mat4 toView;
    glm::mat4 toClip;

    ScreenPoint project(const glm::vec3& world) const
    {
        const glm::vec4 view = toView * glm::vec4(world, 1.0f);
        const glm::vec4 clip = toClip * view;
        ScreenPoint result;
        // Behind the camera the point is off to one side, never up or down.
        result.direction = view.z < 0.0f ? glm::vec2(view.x, -view.y) : glm::vec2(view.x < 0.0f ? -1.0f : 1.0f, 0.0f);
        const float length = glm::length(result.direction);
        result.direction = length > 1e-4f ? result.direction / length : glm::vec2(0.0f, -1.0f);
        if (clip.w <= 0.01f)
            return result;
        const glm::vec2 ndc(clip.x / clip.w, clip.y / clip.w);
        result.position = ImVec2((ndc.x * 0.5f + 0.5f) * width, (0.5f - ndc.y * 0.5f) * height);
        result.visible = std::abs(ndc.x) < 0.95f && std::abs(ndc.y) < 0.93f;
        return result;
    }

    ImVec2 measure(const char* text, float size) const
    {
        return ImGui::GetFont()->CalcTextSizeA(size, 1e6f, 0.0f, text);
    }

    // Slanted lettering with an ink border; y is the top of the line. Returns the width.
    float text(float x, float y, float size, ImU32 color, const char* string, Align align = Align::Left, float alpha = 1.0f) const
    {
        const ImVec2 extent = measure(string, size);
        if (align == Align::Center)
            x -= 0.5f * extent.x;
        else if (align == Align::Right)
            x -= extent.x;
        ImFont* font = ImGui::GetFont();
        const int first = list->VtxBuffer.Size;
        const float border = std::max(0.075f * size, 1.5f);
        constexpr int kDirections = 12;
        for (int i = 0; i < kDirections; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / kDirections;
            const ImVec2 offset(x + border * std::cos(a), y + border * std::sin(a) + 0.03f * size);
            list->AddText(font, size, offset, withAlpha(kInk, alpha), string);
        }
        // The font has one weight; two copies side by side make it bold.
        const float bold = 0.02f * size;
        list->AddText(font, size, ImVec2(x - bold, y), withAlpha(color, alpha), string);
        list->AddText(font, size, ImVec2(x + bold, y), withAlpha(color, alpha), string);
        const float middle = y + 0.5f * size;
        for (int i = first; i < list->VtxBuffer.Size; ++i)
            list->VtxBuffer[i].pos.x += kSlant * (middle - list->VtxBuffer[i].pos.y);
        return extent.x;
    }

    void slab(float x, float y, float w, float h, ImU32 color) const
    {
        const float lean = 0.5f * kSlant * h;
        list->AddQuadFilled(ImVec2(x + lean, y), ImVec2(x + w + lean, y), ImVec2(x + w - lean, y + h), ImVec2(x - lean, y + h), color);
    }

    // Leaning bar with a thick frame, a highlight and halftone dots in the empty part.
    void bar(float x, float y, float w, float h, float fraction, ImU32 color, int marks) const
    {
        const float b = 3.5f * u;
        slab(x - b, y - b, w + 2.0f * b, h + 2.0f * b, kInk);
        slab(x, y, w, h, kDark);
        const float filled = w * glm::clamp(fraction, 0.0f, 1.0f);
        for (float dx = filled + 5.0f * u; dx < w - 3.0f * u; dx += 8.0f * u) {
            for (int row = 0; row < 2; ++row)
                list->AddCircleFilled(ImVec2(x + dx + (row ? 4.0f * u : 0.0f), y + h * (row ? 0.7f : 0.3f)), 1.6f * u, IM_COL32(255, 255, 255, 36), 8);
        }
        if (filled > 0.5f) {
            slab(x, y, filled, h, color);
            slab(x + 0.32f * kSlant * h, y + 0.14f * h, filled, 0.2f * h, IM_COL32(255, 255, 255, 110));
        }
        for (int i = 1; i < marks; ++i)
            slab(x + w * static_cast<float>(i) / static_cast<float>(marks) - u, y, 2.0f * u, h, withAlpha(kInk, 0.6f));
    }

    // Arrowhead at p that points along the direction.
    void arrow(const ImVec2& p, const glm::vec2& d, float size, ImU32 color) const
    {
        const glm::vec2 n(-d.y, d.x);
        const auto shape = [&](float s, ImU32 c, const glm::vec2& shift) {
            const auto at = [&](float along, float across) {
                const glm::vec2 q = glm::vec2(p.x, p.y) + shift + s * (along * d + across * n);
                return ImVec2(q.x, q.y);
            };
            list->AddTriangleFilled(at(1.0f, 0.0f), at(-0.7f, 0.85f), at(-0.25f, 0.0f), c);
            list->AddTriangleFilled(at(1.0f, 0.0f), at(-0.25f, 0.0f), at(-0.7f, -0.85f), c);
        };
        shape(1.5f * size, kInk, -0.08f * size * d);
        shape(size, color, glm::vec2(0.0f));
    }
};

SeaTrainHud::Action SeaTrainHud::draw(const State& state, float width, float height)
{
    const Canvas canvas{ImGui::GetBackgroundDrawList(), width, height, height / 720.0f, state.view.view, state.view.projection};
    const Canvas& c = canvas;

    if (state.rules.act() == SeaTrainRules::Act::Results)
        return drawResults(c, state);

    if (state.damageFlash > 0.0f) {
        const ImU32 strong = withAlpha(IM_COL32(220, 20, 50, 150), state.damageFlash);
        const ImU32 none = IM_COL32(220, 20, 50, 0);
        const float edge = 0.2f * height;
        c.list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(width, edge), strong, strong, none, none);
        c.list->AddRectFilledMultiColor(ImVec2(0, height - edge), ImVec2(width, height), none, none, strong, strong);
        c.list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(edge, height), strong, none, none, strong);
        c.list->AddRectFilledMultiColor(ImVec2(width - edge, 0), ImVec2(width, height), none, strong, strong, none);
    }
    drawMarkers(c, state);
    drawArrows(c, state);
    drawPopups(c, state);
    drawStatus(c, state);
    drawBanner(c, state);
    if (state.paused)
        return drawPause(c);
    if (!state.rules.ending())
        drawCrosshair(c, state);
    return Action::None;
}

// Marks on things that are in the picture but may be small.
void SeaTrainHud::drawMarkers(const Canvas& c, const State& state) const
{
    const float pulse = 0.5f + 0.5f * std::sin(9.0f * state.time);
    for (const SeaTrainRules::Treasure& treasure : state.rules.treasures()) {
        const ScreenPoint p = c.project(treasure.position + glm::vec3(0.0f, 9.0f, 0.0f));
        if (!p.visible)
            continue;
        const float bob = 3.0f * c.u * std::sin(4.0f * state.time + static_cast<float>(treasure.id));
        c.arrow(ImVec2(p.position.x, p.position.y + bob), {0.0f, 1.0f}, 8.0f * c.u, treasure.onRails ? kTeal : kGold);
    }
    for (const SeaTrainRules::Monster& monster : state.rules.monsters()) {
        if (!monster.alive())
            continue;
        const ScreenPoint p = c.project(monster.position + glm::vec3(0.0f, 21.0f, 0.0f));
        if (!p.visible)
            continue;
        if (monster.state == SeaTrainRules::Monster::State::Telegraph) {
            c.text(p.position.x, p.position.y - (38.0f + 6.0f * pulse) * c.u, 44.0f * c.u, kRed, "!", Canvas::Align::Center);
            continue;
        }
        for (int i = 0; i < 3; ++i) {
            const ImVec2 dot(p.position.x + static_cast<float>(i - 1) * 15.0f * c.u, p.position.y);
            c.list->AddCircleFilled(dot, 7.0f * c.u, kInk, 16);
            c.list->AddCircleFilled(dot, 4.6f * c.u, 4 * i < monster.health ? kRed : kDark, 16);
        }
    }
    for (const SeaTrainRules::Projectile& ink : state.rules.ink()) {
        const ScreenPoint p = c.project(ink.motion.position);
        if (!p.visible)
            continue;
        const float radius = (19.0f + 4.0f * pulse) * c.u;
        c.list->AddCircle(p.position, radius, kInk, 28, 6.5f * c.u);
        c.list->AddCircle(p.position, radius, kRed, 28, 3.0f * c.u);
    }
    if (state.bossHint) {
        const ScreenPoint p = c.project(*state.bossHint);
        if (p.visible) {
            const float radius = (30.0f + 6.0f * pulse) * c.u;
            const ImU32 color = state.trackBroken ? kTeal : kGold;
            c.list->AddCircle(p.position, radius, kInk, 36, 8.0f * c.u);
            c.list->AddCircle(p.position, radius, color, 36, 4.0f * c.u);
            c.text(p.position.x, state.trackBroken ? p.position.y + radius + 10.0f * c.u : p.position.y - radius - 34.0f * c.u, 24.0f * c.u, color, state.trackBroken ? "DRAG!" : "WEAK SPOT", Canvas::Align::Center);
        }
    }
}

void SeaTrainHud::drawArrows(const Canvas& c, const State& state) const
{
    const auto point = [&](const glm::vec3& world, float size, ImU32 color, const char* label) {
        const ScreenPoint p = c.project(world);
        if (p.visible)
            return;
        // On an ellipse that keeps clear of the bars in the corners.
        const ImVec2 at(0.5f * c.width + 0.44f * c.width * p.direction.x, 0.5f * c.height + 0.36f * c.height * p.direction.y);
        const float beat = 1.0f + 0.12f * std::sin(10.0f * state.time);
        c.arrow(at, p.direction, size * beat * c.u, color);
        if (label)
            c.text(at.x - 34.0f * c.u * p.direction.x, at.y - 34.0f * c.u * p.direction.y - 13.0f * c.u, 26.0f * c.u, color, label, Canvas::Align::Center);
    };
    const SeaTrainRules& rules = state.rules;
    if (rules.act() == SeaTrainRules::Act::Treasure) {
        // One arrow, to the nearest chest, is guidance; ten would be noise.
        const SeaTrainRules::Treasure* nearest = nullptr;
        for (const SeaTrainRules::Treasure& t : rules.treasures()) {
            if (t.onRails)
                continue;
            if (c.project(t.position).visible)
                return;
            if (!nearest || glm::distance(t.position, state.view.eye) < glm::distance(nearest->position, state.view.eye))
                nearest = &t;
        }
        if (nearest)
            point(nearest->position, 18.0f, kGold, nullptr);
    }
    for (const SeaTrainRules::Monster& monster : rules.monsters()) {
        if (monster.alive())
            point(monster.center(), 20.0f, kViolet, monster.state == SeaTrainRules::Monster::State::Telegraph ? "!" : nullptr);
    }
    for (const SeaTrainRules::Projectile& ink : rules.ink())
        point(ink.motion.position, 16.0f, kRed, nullptr);
    if (state.bossHint)
        point(*state.bossHint, 26.0f, state.trackBroken ? kTeal : kGold, state.trackBroken ? "MEND" : nullptr);
}

void SeaTrainHud::drawPopups(const Canvas& c, const State& state) const
{
    for (const Popup& popup : state.popups) {
        const ScreenPoint p = c.project(popup.position);
        if (!p.visible)
            continue;
        const float t = popup.age / kPopupLife;
        const bool large = popup.points >= 300;
        const std::string text = "+" + std::to_string(popup.points);
        const float size = (large ? 44.0f : 28.0f) * c.u;
        const float rise = 60.0f * c.u * (1.0f - (1.0f - t) * (1.0f - t));
        c.text(p.position.x, p.position.y - rise - size, size, large ? kGold : kPaper, text.c_str(), Canvas::Align::Center,
               std::min((1.0f - t) * 3.0f, 1.0f));
    }
}

void SeaTrainHud::drawStatus(const Canvas& c, const State& state) const
{
    const SeaTrainRules& rules = state.rules;
    const float u = c.u;
    char buffer[64];

    // Score and combo, top left.
    c.text(30.0f * u, 18.0f * u, 20.0f * u, kOrange, "SCORE");
    std::snprintf(buffer, sizeof(buffer), "%06d", rules.score());
    c.text(28.0f * u, 38.0f * u, 46.0f * u, kPaper, buffer);
    if (rules.combo() > 1) {
        std::snprintf(buffer, sizeof(buffer), "x%d", rules.multiplier());
        const float w = c.text(30.0f * u, 94.0f * u, 40.0f * u, kGold, buffer);
        std::snprintf(buffer, sizeof(buffer), "%d COMBO", rules.combo());
        c.text(44.0f * u + w, 98.0f * u, 21.0f * u, kPaper, buffer);
        c.bar(46.0f * u + w, 124.0f * u, 104.0f * u, 7.0f * u, rules.comboTime(), kGold, 0);
    }

    // Train, bottom left.
    const float left = 34.0f * u;
    const float bottom = c.height - 34.0f * u;
    const bool low = rules.health() < 0.3f && std::sin(12.0f * state.time) > 0.0f;
    c.text(left, bottom - 92.0f * u, 22.0f * u, kPaper, "TRAIN");
    c.bar(left, bottom - 66.0f * u, 290.0f * u, 24.0f * u, rules.health(), low ? kPaper : rules.health() < 0.3f ? kRed : kOrange, 10);
    c.text(left - 6.0f * u, bottom - 27.0f * u, 18.0f * u, rules.dashing() ? kTeal : kPaper, "DASH");
    c.bar(left + 52.0f * u, bottom - 23.0f * u, 200.0f * u, 12.0f * u, rules.energy(), kTeal, 0);

    // Objective, top middle.
    const float middle = 0.5f * c.width;
    if (state.bossHealth) {
        c.text(middle, 14.0f * u, 26.0f * u, kPaper, "SEA DRAGON", Canvas::Align::Center);
        c.bar(middle - 230.0f * u, 46.0f * u, 460.0f * u, 20.0f * u, *state.bossHealth, kRed, 5);
        if (state.trackBroken)
            c.text(middle, 78.0f * u, 28.0f * u, std::sin(10.0f * state.time) > 0.0f ? kTeal : kPaper, "TRACK BROKEN! DRAG THE GLOWING POINT", Canvas::Align::Center);
    } else if (rules.act() == SeaTrainRules::Act::Treasure || rules.act() == SeaTrainRules::Act::Monsters) {
        if (rules.act() == SeaTrainRules::Act::Treasure)
            std::snprintf(buffer, sizeof(buffer), "CHESTS LEFT  %d", rules.seaTreasuresLeft());
        else
            std::snprintf(buffer, sizeof(buffer), "MONSTERS BEATEN  %d", rules.monstersBeaten());
        c.text(middle, 18.0f * u, 28.0f * u, kPaper, buffer, Canvas::Align::Center);
    }

    if (rules.roundTime() < 14.0f) {
        const float alpha = std::min(14.0f - rules.roundTime(), 1.0f);
        const float x = c.width - 30.0f * u;
        const char* lines[] = {"MOUSE  aim, hold to fire", "W / S  faster, slower", "SHIFT  dash", "SPACE  pause", "1 2 3  views"};
        float y = c.height - 28.0f * u - 24.0f * u * static_cast<float>(std::size(lines));
        for (const char* line : lines) {
            c.text(x, y, 19.0f * u, kPaper, line, Canvas::Align::Right, alpha);
            y += 24.0f * u;
        }
    }
}

void SeaTrainHud::drawBanner(const Canvas& c, const State& state) const
{
    const SeaTrainRules& rules = state.rules;
    const float u = c.u;
    const float middle = 0.5f * c.width;
    if (rules.ending()) {
        const bool lost = rules.outcome() == SeaTrainRules::Outcome::Lost;
        const char* word = lost ? "TRAIN LOST!" : rules.outcome() == SeaTrainRules::Outcome::Won ? "VICTORY!" : "IT GOT AWAY!";
        c.text(middle, 0.3f * c.height, 96.0f * u, lost ? kRed : kGold, word, Canvas::Align::Center);
        return;
    }
    constexpr float kShown = 3.2f;
    const float t = rules.actTime();
    if (t > kShown)
        return;
    const float slide = easeOutBack(t / 0.35f);
    const float alpha = std::min((kShown - t) / 0.4f, 1.0f);
    const float h = 104.0f * u;
    const float y = 0.2f * c.height;
    const float offset = (1.0f - slide) * c.width;
    c.slab(-offset - 40.0f * u, y - 6.0f * u, c.width + 80.0f * u, h + 12.0f * u, withAlpha(kInk, alpha));
    c.slab(-offset - 40.0f * u, y, c.width + 80.0f * u, h, withAlpha(rules.act() == SeaTrainRules::Act::Treasure ? kOrange : rules.act() == SeaTrainRules::Act::Monsters ? kViolet : kRed, 0.92f * alpha));
    // Halftone at both ends of the strip.
    for (int column = 0; column < 22; ++column) {
        const float fade = 1.0f - static_cast<float>(column) / 22.0f;
        for (int row = 0; row < 8; ++row) {
            const float dx = (static_cast<float>(column) + (row % 2 ? 0.5f : 0.0f)) * 13.0f * u;
            const float dy = y + (static_cast<float>(row) + 0.5f) * h / 8.0f;
            for (const float x : {dx, c.width - dx})
                c.list->AddCircleFilled(ImVec2(x - offset, dy), 6.0f * u * fade, withAlpha(IM_COL32(28, 16, 36, 110), alpha), 10);
        }
    }
    char title[64];
    std::snprintf(title, sizeof(title), "ACT %d   %s", static_cast<int>(rules.act()) + 1, actName(rules.act()));
    c.text(middle + offset, y + 10.0f * u, 54.0f * u, kPaper, title, Canvas::Align::Center, alpha);
    c.text(middle + offset, y + 69.0f * u, 24.0f * u, kPaper, actAdvice(rules.act()), Canvas::Align::Center, alpha);
}

void SeaTrainHud::drawCrosshair(const Canvas& c, const State& state) const
{
    const ScreenPoint aim = c.project(state.view.eye + 100.0f * state.aimDirection);
    const ImVec2 p = aim.position;
    const float u = c.u;
    const bool locked = state.rules.targetLocked();
    const ImU32 color = locked ? kRed : kPaper;
    const float gap = (locked ? 9.0f : 13.0f) * u;
    const float length = 13.0f * u;
    for (const glm::vec2& d : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)}) {
        const auto at = [&](float r) { return ImVec2(p.x + d.x * r, p.y + d.y * r); };
        c.list->AddLine(at(gap - 2.0f * u), at(gap + length + 2.0f * u), kInk, 8.0f * u);
        c.list->AddLine(at(gap), at(gap + length), color, 4.0f * u);
    }
    c.list->AddCircleFilled(p, 4.5f * u, kInk, 16);
    c.list->AddCircleFilled(p, 2.6f * u, color, 16);

    // The barrel turns more slowly than the mouse; the ring closes in when it has caught up.
    if (!state.rules.onTarget())
        c.list->AddCircle(p, 36.0f * u, withAlpha(kPaper, 0.6f), 40, 2.5f * u);

    if (state.hitMarker > 0.0f) {
        const float r = (20.0f + 16.0f * (1.0f - state.hitMarker)) * u;
        for (const glm::vec2& d : {glm::vec2(1, 1), glm::vec2(-1, 1), glm::vec2(1, -1), glm::vec2(-1, -1)}) {
            const ImVec2 a(p.x + d.x * r, p.y + d.y * r);
            const ImVec2 b(p.x + d.x * (r + 13.0f * u), p.y + d.y * (r + 13.0f * u));
            c.list->AddLine(a, b, withAlpha(kInk, state.hitMarker), 8.0f * u);
            c.list->AddLine(a, b, withAlpha(kGold, state.hitMarker), 4.5f * u);
        }
    }
}

namespace {

// Invisible window that holds the buttons of a screen; the lettering is drawn on the canvas.
bool hudButton(const char* label, const ImVec2& position, const ImVec2& size, float textSize, ImU32 color)
{
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.055f * size.y);
    ImGui::PushStyleColor(ImGuiCol_Border, kInk);
    ImGui::PushStyleColor(ImGuiCol_Text, kInk);
    ImGui::PushStyleColor(ImGuiCol_Button, color);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kPaper);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kGold);
    ImGui::PushFont(nullptr, textSize);
    ImGui::Begin(label, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
    const bool pressed = ImGui::Button(label, size);
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
    return pressed;
}

} // namespace

SeaTrainHud::Action SeaTrainHud::drawResults(const Canvas& c, const State& state) const
{
    const SeaTrainRules& rules = state.rules;
    const float u = c.u;
    const float middle = 0.5f * c.width;
    c.list->AddRectFilled(ImVec2(0, 0), ImVec2(c.width, c.height), IM_COL32(28, 12, 40, 120));

    const float w = 720.0f * u;
    const float h = 470.0f * u;
    const float x = middle - 0.5f * w;
    const float y = 0.5f * (c.height - h);
    c.slab(x + 12.0f * u, y + 14.0f * u, w, h, IM_COL32(28, 16, 36, 190));
    c.slab(x - 6.0f * u, y - 6.0f * u, w + 12.0f * u, h + 12.0f * u, kInk);
    c.slab(x, y, w, h, IM_COL32(92, 44, 108, 255));
    for (int row = 0; row < 12; ++row) {
        const float size = 7.0f * u * (1.0f - static_cast<float>(row) / 12.0f);
        for (int column = 0; column < 48; ++column) {
            const float dy = h - (static_cast<float>(row) + 0.7f) * 13.0f * u;
            const float dx = (static_cast<float>(column) + (row % 2 ? 0.75f : 0.25f)) * w / 48.0f;
            c.list->AddCircleFilled(ImVec2(x + dx + kSlant * (0.5f * h - dy), y + dy), size, IM_COL32(28, 16, 36, 90), 10);
        }
    }

    const bool won = rules.outcome() == SeaTrainRules::Outcome::Won;
    const char* title = won ? "VICTORY!" : rules.outcome() == SeaTrainRules::Outcome::Lost ? "TRAIN LOST" : "IT GOT AWAY";
    c.text(middle, y - 34.0f * u, 84.0f * u, won ? kGold : kOrange, title, Canvas::Align::Center);

    // Numbers count up, one line after the other.
    const float t = rules.actTime();
    const float left = x + 74.0f * u;
    const float right = x + 420.0f * u;
    const auto line = [&](int index, const char* label, const char* value) {
        const float dy = y + (84.0f + 50.0f * static_cast<float>(index)) * u;
        const float shift = -kSlant * (dy - y - 0.5f * h);
        const float alpha = glm::clamp((t - 0.2f * static_cast<float>(index)) * 4.0f, 0.0f, 1.0f);
        c.text(left + shift, dy, 26.0f * u, kOrange, label, Canvas::Align::Left, alpha);
        c.text(right + shift, dy - 4.0f * u, 33.0f * u, kPaper, value, Canvas::Align::Right, alpha);
    };
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(static_cast<float>(rules.score()) * glm::clamp(t / 1.2f, 0.0f, 1.0f)));
    line(0, "SCORE", buffer);
    std::snprintf(buffer, sizeof(buffer), "%.0f %%", static_cast<double>(100.0f * rules.accuracy()));
    line(1, "ACCURACY", buffer);
    std::snprintf(buffer, sizeof(buffer), "%d", rules.treasuresTaken());
    line(2, "TREASURE", buffer);
    std::snprintf(buffer, sizeof(buffer), "%d / %d", rules.monstersBeaten(), SeaTrainRules::kMonsters);
    line(3, "MONSTERS", buffer);
    std::snprintf(buffer, sizeof(buffer), "%d", state.bestScore);
    line(4, state.newBest ? "NEW BEST!" : "BEST", buffer);

    // The rank lands like a stamp.
    if (t > 1.2f) {
        const float drop = 1.0f + 1.2f * std::max(1.0f - (t - 1.2f) / 0.18f, 0.0f);
        const char letter[2] = {rules.rank(), '\0'};
        const ImVec2 center(x + 570.0f * u, y + 190.0f * u);
        c.list->AddCircleFilled(center, 98.0f * u * drop, kInk, 48);
        c.list->AddCircleFilled(center, 90.0f * u * drop, kRed, 48);
        c.list->AddCircle(center, 80.0f * u * drop, kPaper, 48, 3.0f * u);
        c.text(center.x, center.y - 74.0f * u * drop, 136.0f * u * drop, kGold, letter, Canvas::Align::Center);
        c.text(center.x - 10.0f * u, center.y + 104.0f * u, 28.0f * u, kPaper, "RANK", Canvas::Align::Center);
    }

    const ImVec2 size(250.0f * u, 58.0f * u);
    const float by = y + h - 92.0f * u;
    Action action = Action::None;
    if (hudButton("PLAY AGAIN (R)", ImVec2(middle - size.x - 14.0f * u, by), size, 24.0f * u, kGold) || ImGui::IsKeyPressed(ImGuiKey_R, false))
        action = Action::Restart;
    if (hudButton("EDIT TRACK (Esc)", ImVec2(middle + 14.0f * u, by), size, 24.0f * u, kTeal))
        action = Action::Leave;
    return action;
}

SeaTrainHud::Action SeaTrainHud::drawPause(const Canvas& c) const
{
    const float u = c.u;
    const float middle = 0.5f * c.width;
    c.list->AddRectFilled(ImVec2(0, 0), ImVec2(c.width, c.height), IM_COL32(28, 12, 40, 140));
    c.text(middle, 0.3f * c.height, 96.0f * u, kPaper, "PAUSED", Canvas::Align::Center);
    const ImVec2 size(230.0f * u, 56.0f * u);
    const float y = 0.52f * c.height;
    if (hudButton("RESUME (Space)", ImVec2(middle - 0.5f * size.x, y), size, 26.0f * u, kGold))
        return Action::Resume;
    if (hudButton("RESTART", ImVec2(middle - 0.5f * size.x, y + 70.0f * u), size, 26.0f * u, kTeal))
        return Action::Restart;
    return Action::None;
}
