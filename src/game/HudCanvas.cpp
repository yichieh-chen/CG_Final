#include "game/HudCanvas.h"

#include <algorithm>
#include <cmath>

namespace hud {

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

Canvas::Canvas(const PassView& view, float windowWidth, float windowHeight)
    : list(ImGui::GetBackgroundDrawList()), width(windowWidth), height(windowHeight),
      u(std::min(windowHeight / 720.0f, windowWidth / 1100.0f)), // the lines are up to 1100 wide
      toView(view.view), toClip(view.projection)
{
}

ScreenPoint Canvas::project(const glm::vec3& world) const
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

ImVec2 Canvas::measure(const char* text, float size) const
{
    return ImGui::GetFont()->CalcTextSizeA(size, 1e6f, 0.0f, text);
}

float Canvas::text(float x, float y, float size, ImU32 color, const char* string, Align align, float alpha) const
{
    const ImVec2 extent = measure(string, size);
    if (align == Align::Center)
        x -= 0.5f * extent.x;
    else if (align == Align::Right)
        x -= extent.x;
    ImFont* font = ImGui::GetFont();
    const int first = list->VtxBuffer.Size;
    const float border = std::max(std::min(0.075f * size, 5.0f * u), 1.5f);
    constexpr int kDirections = 12;
    for (int i = 0; i < kDirections && color != kInk; ++i) {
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

void Canvas::slab(float x, float y, float w, float h, ImU32 color) const
{
    const float lean = 0.5f * kSlant * h;
    list->AddQuadFilled(ImVec2(x + lean, y), ImVec2(x + w + lean, y), ImVec2(x + w - lean, y + h), ImVec2(x - lean, y + h), color);
}

void Canvas::shade(float solid, float end) const
{
    constexpr ImU32 kShade = IM_COL32(46, 22, 64, 255);
    list->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(solid, height), kShade);
    const float cell = 15.0f * u;
    for (int row = 0; static_cast<float>(row) * 0.5f * cell < height + cell; ++row) {
        for (float x = solid + (row % 2 ? 0.5f * cell : 0.0f); x < end; x += cell) {
            const float size = 0.6f * cell * std::sqrt((end - x) / (end - solid));
            list->AddCircleFilled(ImVec2(x, static_cast<float>(row) * 0.5f * cell), size, kShade, 12);
        }
    }
}

void Canvas::bar(float x, float y, float w, float h, float fraction, ImU32 color, int marks) const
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

void Canvas::arrow(const ImVec2& p, const glm::vec2& d, float size, ImU32 color) const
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

float Canvas::key(float x, float y, float h, const char* label, bool down) const
{
    const float size = 0.5f * h;
    const float w = std::max(measure(label, size).x + 0.5f * h, h);
    const float b = 3.0f * u;
    const float face = 0.8f * h;
    const float top = y + (down ? 0.13f * h : 0.0f);
    slab(x - b, y - b, w + 2.0f * b, h + 2.0f * b, kInk);
    slab(x, y + h - face, w, face, IM_COL32(150, 128, 160, 255));
    slab(x + 0.5f * kSlant * (h - face), top, w, face, down ? kGold : kPaper);
    text(x + 0.5f * w, top + 0.5f * (face - size), size, kInk, label, Align::Center);
    return w;
}

void Canvas::mouse(float x, float y, float h, bool down) const
{
    const float b = 3.0f * u;
    const ImVec2 lo(x, y);
    const ImVec2 hi(x + 0.7f * h, y + h);
    const float middle = 0.5f * (lo.x + hi.x);
    const float buttons = y + 0.45f * h; // their lower edge
    const float round = 0.34f * h;
    list->AddRectFilled(ImVec2(lo.x - b, lo.y - b), ImVec2(hi.x + b, hi.y + b), kInk, round + b);
    list->AddRectFilled(lo, hi, kPaper, round);
    list->AddRectFilled(lo, ImVec2(middle, buttons), down ? kOrange : IM_COL32(255, 196, 150, 255), round, ImDrawFlags_RoundCornersTopLeft);
    list->AddRectFilled(ImVec2(lo.x, buttons), ImVec2(hi.x, buttons + 0.8f * b), kInk);
    list->AddRectFilled(ImVec2(middle - 0.4f * b, lo.y), ImVec2(middle + 0.4f * b, buttons), kInk);
    list->AddRectFilled(ImVec2(middle - 1.3f * b, lo.y + 0.12f * h), ImVec2(middle + 1.3f * b, lo.y + 0.34f * h), kInk, 1.3f * b);
}

bool hudButton(const char* label, const ImVec2& position, const ImVec2& size, float textSize, ImU32 color)
{
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin(label, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
    const bool pressed = ImGui::InvisibleButton(label, size);
    const bool held = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    ImGui::End();
    ImGui::PopStyleVar();

    const ImVec2 window = ImGui::GetIO().DisplaySize;
    const Canvas c({}, window.x, window.y);
    const float b = 3.0f * c.u;
    const float down = held ? 4.0f * c.u : 0.0f; // onto its shadow
    const float x = position.x + down;
    const float y = position.y + down;
    c.slab(position.x + 6.0f * c.u - b, position.y + 7.0f * c.u - b, size.x + 2.0f * b, size.y + 2.0f * b, withAlpha(kInk, 0.75f));
    c.slab(x - b, y - b, size.x + 2.0f * b, size.y + 2.0f * b, kInk);
    c.slab(x, y, size.x, size.y, hovered ? kPaper : color);
    c.slab(x + 0.37f * kSlant * size.y, y + 0.09f * size.y, size.x, 0.1f * size.y, IM_COL32(255, 255, 255, 90));
    c.text(x + 0.5f * size.x, y + 0.5f * (size.y - textSize), textSize, kInk, label, Canvas::Align::Center);
    return pressed;
}

} // namespace hud
