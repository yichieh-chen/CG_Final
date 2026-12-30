#include "game/HudCanvas.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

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

void Canvas::fish(const ImVec2& p, float size, ImU32 color) const
{
    const auto shape = [&](float grow, ImU32 fill) {
        const auto at = [&](float x, float y) { return ImVec2(p.x + size * x, p.y + size * y); };
        list->AddEllipseFilled(p, ImVec2(size * 0.95f + grow, size * 0.36f + grow), fill, 0.0f, 20);
        list->AddTriangleFilled(at(-0.55f, 0.0f), at(-1.35f, -0.6f), at(-1.35f, 0.6f), fill);
        list->AddTriangle(at(-0.55f, 0.0f), at(-1.35f, -0.6f), at(-1.35f, 0.6f), fill, 2.0f * grow);
        list->AddTriangleFilled(at(0.25f, -0.15f), at(-0.85f, -1.05f), at(-0.35f, -0.1f), fill);
        list->AddTriangle(at(0.25f, -0.15f), at(-0.85f, -1.05f), at(-0.35f, -0.1f), fill, 2.0f * grow);
    };
    shape(3.0f * u, kPaper);
    shape(0.5f * u, color);
}

ImU32 colorOf(Picture picture)
{
    switch (picture) {
    case Picture::Fish: return kTeal;
    case Picture::Repair: return kGreen;
    case Picture::Spread: return kBlue;
    case Picture::Double: break;
    }
    return kPink;
}

void Canvas::badge(const ImVec2& p, float radius, Picture picture, ImU32 color) const
{
    const float r = radius;
    list->AddCircleFilled(p, r + std::max(0.14f * r, 2.0f * u), kInk, 36);
    list->AddCircleFilled(p, r, color ? color : colorOf(picture), 36);
    switch (picture) {
    case Picture::Fish:
        fish(ImVec2(p.x + 0.12f * r, p.y + 0.08f * r), 0.56f * r, kDark);
        break;
    case Picture::Repair: {
        const auto bar = [&](float x, float y, ImU32 fill) { list->AddRectFilled(ImVec2(p.x - x * r, p.y - y * r), ImVec2(p.x + x * r, p.y + y * r), fill); };
        for (const float edge : {0.09f, 0.0f}) {
            bar(0.62f + edge, 0.22f + edge, edge > 0.0f ? kInk : kPaper);
            bar(0.22f + edge, 0.62f + edge, edge > 0.0f ? kInk : kPaper);
        }
        break;
    }
    case Picture::Spread:
        for (const float turn : {-0.62f, 0.62f, 0.0f}) {
            const glm::vec2 d(std::sin(turn), -std::cos(turn));
            const glm::vec2 n(-d.y, d.x);
            const auto at = [&](float along, float across) {
                const glm::vec2 q = glm::vec2(p.x, p.y + 0.72f * r) + r * (along * d + across * n);
                return ImVec2(q.x, q.y);
            };
            const auto bullet = [&](float edge, ImU32 fill) {
                const float w = 0.17f + edge;
                const ImVec2 outline[] = {at(0.3f - edge, -w), at(0.98f, -w), at(1.24f, -0.6f * w), at(1.42f + 1.4f * edge, 0.0f), at(1.24f, 0.6f * w), at(0.98f, w), at(0.3f - edge, w)};
                list->AddConvexPolyFilled(outline, static_cast<int>(std::size(outline)), fill);
            };
            bullet(0.08f, kInk);
            bullet(0.0f, kPaper);
        }
        break;
    case Picture::Double:
        text(p.x, p.y - 0.64f * r, 1.24f * r, kPaper, "x2", Align::Center);
        break;
    }
}

void Canvas::timeRing(const ImVec2& p, float radius, float share, ImU32 color) const
{
    constexpr float kTop = -1.5707963f;
    constexpr float kTurn = 6.2831853f;
    const float width = 6.0f * u;
    list->AddCircle(p, radius, kInk, 40, width + 5.0f * u);
    list->AddCircle(p, radius, kDark, 40, width);
    if (share <= 0.01f)
        return;
    list->PathArcTo(p, radius, kTop + (1.0f - std::min(share, 1.0f)) * kTurn, kTop + kTurn, 40);
    list->PathStroke(color, ImDrawFlags_None, width);
}

namespace {

constexpr float kKeyHeight = 1.7f; // times the size of the lettering beside it

struct Part {
    std::string text;
    bool picture;
};

// "[W] FASTER" is a picture and a word.
std::vector<Part> partsOf(const std::string& line)
{
    std::vector<Part> parts;
    size_t at = 0;
    while (at < line.size()) {
        const size_t bracket = line[at] == '[' ? 1 : 0;
        const size_t end = std::min(line.find(bracket ? ']' : '[', at), line.size());
        parts.push_back({line.substr(at + bracket, end - at - bracket), bracket == 1});
        at = end + bracket;
    }
    return parts;
}

bool showsMouse(const std::string& name)
{
    return name == "MOUSE" || name == "DRAG";
}

float pictureWidth(const Canvas& c, const std::string& name, float h)
{
    return showsMouse(name) ? 1.4f * h : std::max(c.measure(name.c_str(), 0.55f * h).x + 0.45f * h, h);
}

void drawKey(const Canvas& c, float x, float y, float h, const char* label, bool down)
{
    const float w = pictureWidth(c, label, h);
    const float size = 0.55f * h;
    const float b = std::max(0.05f * h, 1.5f);
    const float face = 0.82f * h;
    const float top = y + (down ? 0.12f * h : 0.0f);
    c.slab(x - b, y - b, w + 2.0f * b, h + 2.0f * b, kInk);
    c.slab(x, y + h - face, w, face, IM_COL32(150, 128, 160, 255));
    c.slab(x + 0.5f * kSlant * (h - face), top, w, face, down ? kGold : kPaper);
    c.text(x + 0.5f * w, top + 0.5f * (face - size), size, kInk, label, Canvas::Align::Center);
}

// With small arrows on both sides, because it is there to be moved.
void drawMouse(const Canvas& c, float x, float y, float h, float shift, bool down)
{
    const float b = std::max(0.05f * h, 1.5f);
    const float w = 0.68f * h;
    const ImVec2 lo(x + 0.36f * h + shift, y);
    const ImVec2 hi(lo.x + w, y + h);
    const float middle = 0.5f * (lo.x + hi.x);
    const float buttons = y + 0.46f * h; // their lower edge
    const float round = 0.33f * h;
    c.arrow(ImVec2(x + 0.12f * h, y + 0.5f * h), {-1.0f, 0.0f}, 0.13f * h, kGold);
    c.arrow(ImVec2(x + 1.28f * h, y + 0.5f * h), {1.0f, 0.0f}, 0.13f * h, kGold);
    c.list->AddRectFilled(ImVec2(lo.x - b, lo.y - b), ImVec2(hi.x + b, hi.y + b), kInk, round + b);
    c.list->AddRectFilled(lo, hi, kPaper, round);
    c.list->AddRectFilled(lo, ImVec2(middle, buttons), down ? kOrange : IM_COL32(255, 206, 166, 255), round, ImDrawFlags_RoundCornersTopLeft);
    c.list->AddRectFilled(ImVec2(lo.x, buttons), ImVec2(hi.x, buttons + 0.9f * b), kInk);
    c.list->AddRectFilled(ImVec2(middle - 0.45f * b, lo.y), ImVec2(middle + 0.45f * b, buttons), kInk);
    c.list->AddRectFilled(ImVec2(middle - 1.4f * b, lo.y + 0.12f * h), ImVec2(middle + 1.4f * b, lo.y + 0.34f * h), kInk, 1.4f * b); // the wheel
}

} // namespace

float Canvas::keyLineWidth(const char* line, float size) const
{
    float sum = 0.0f;
    for (const Part& part : partsOf(line))
        sum += part.picture ? pictureWidth(*this, part.text, kKeyHeight * size) : measure(part.text.c_str(), size).x;
    return sum;
}

float Canvas::keyLine(float x, float y, float size, ImU32 color, const char* line, float time) const
{
    constexpr float kPeriod = 1.2f; // seconds; several keys take turns
    const float start = x;
    const float h = kKeyHeight * size;
    float turn = 0.0f;
    for (const Part& part : partsOf(line)) {
        if (!part.picture) {
            x += text(x, y - 0.5f * size, size, color, part.text.c_str());
            continue;
        }
        const bool moving = time > 0.0f;
        const bool pressed = moving && std::fmod(time / kPeriod + turn, 1.0f) >= 0.5f;
        turn += 0.5f;
        if (part.text == "DRAG")
            drawMouse(*this, x, y - 0.5f * h, h, moving ? 0.1f * h * std::sin(3.0f * time) : 0.0f, true);
        else if (part.text == "MOUSE")
            drawMouse(*this, x, y - 0.5f * h, h, 0.0f, pressed || !moving);
        else
            drawKey(*this, x, y - 0.5f * h, h, part.text.c_str(), pressed);
        x += pictureWidth(*this, part.text, h);
    }
    return x - start;
}

void Canvas::transform(int firstVertex, const ImVec2& from, const ImVec2& to, float scale, float alpha) const
{
    for (int i = firstVertex; i < list->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = list->VtxBuffer[i];
        vertex.pos = ImVec2(to.x + scale * (vertex.pos.x - from.x), to.y + scale * (vertex.pos.y - from.y));
        vertex.col = withAlpha(vertex.col, alpha);
    }
}

bool hudButton(const char* label, const ImVec2& position, const ImVec2& size, float textSize, ImU32 color, float* heldFor)
{
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin(label, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
    const bool pressed = ImGui::InvisibleButton(label, size);
    const bool held = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    if (heldFor)
        *heldFor = held && hovered ? ImGui::GetIO().MouseDownDuration[0] : 0.0f;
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

void difficultyButtons(Difficulty& difficulty, const ImVec2& position, const ImVec2& size, float gap, float textSize)
{
    constexpr float kHold = 0.8f; // seconds
    const ImGuiIO& io = ImGui::GetIO();
    const Canvas c({}, io.DisplaySize.x, io.DisplaySize.y);
    const bool hell = difficulty == Difficulty::Hell;
    for (int i = 0; i < 3; ++i) {
        const bool last = i == 2;
        const Difficulty own = last && hell ? Difficulty::Hell : static_cast<Difficulty>(i);
        const ImVec2 p(position.x + static_cast<float>(i) * (size.x + gap), position.y);
        const ImU32 color = own != difficulty ? IM_COL32(150, 128, 160, 255) : hell ? kRed : kGold;
        float heldFor = 0.0f;
        if (hudButton(settingsOf(own).name, p, size, textSize, color, &heldFor))
            difficulty = static_cast<Difficulty>(i);
        if (!last || hell || heldFor < 0.15f) // a click shows no bar
            continue;
        const float share = std::min(heldFor / kHold, 1.0f);
        c.bar(p.x + 5.0f * c.u, p.y + size.y - 6.0f * c.u, size.x - 10.0f * c.u, 5.0f * c.u, share, kRed, 0);
        if (share >= 1.0f)
            difficulty = Difficulty::Hell;
    }
}

} // namespace hud
