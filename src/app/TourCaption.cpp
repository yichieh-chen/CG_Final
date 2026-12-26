#include "app/TourCaption.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

using namespace hud;

namespace tour {

namespace {

// Sizes in units of the canvas
constexpr float kMargin = 44.0f;
constexpr float kStrip = 118.0f; // solid part of the shade
constexpr float kFringe = 34.0f; // dots above it
constexpr float kTitleSize = 46.0f;
constexpr float kLookSize = 23.0f;
constexpr float kSmallSize = 19.0f;
constexpr float kTagSize = 34.0f;
constexpr float kNumberWidth = 104.0f;
constexpr float kGaugeWidth = 300.0f;
constexpr ImU32 kShade = IM_COL32(46, 22, 64, 255);

constexpr float kOpening = 0.35f; // seconds until the picture is free of dots
constexpr float kClosing = 0.25f;

Canvas makeCanvas(const PassView& view, float width, float height)
{
    return {ImGui::GetBackgroundDrawList(), width, height, std::min(height / 720.0f, width / 1100.0f), view.view, view.projection};
}

// Rows of dots like in a printed picture; size(x, y) is 0..1 of what closes the gaps.
template <class Size> void halftone(const Canvas& c, float top, float bottom, float cell, const Size& size)
{
    const float full = 0.72f * cell;
    int row = 0;
    for (float y = top; y < bottom + cell; y += 0.5f * cell, ++row) {
        for (float x = row % 2 ? 0.5f * cell : 0.0f; x < c.width + cell; x += cell) {
            const float r = full * size(x, y);
            if (r > 0.6f)
                c.list->AddCircleFilled(ImVec2(x, y), r, kShade, 12);
        }
    }
}

// Dots grow over the whole picture at the end of a stop and shrink at the beginning of the next one,
// from the left to the right.
void drawCurtain(const Canvas& c, float seconds, float length)
{
    const float open = seconds / kOpening;
    const float close = (seconds - (length - kClosing)) / kClosing;
    if (open >= 1.0f && close <= 0.0f)
        return;
    constexpr float kSpread = 0.6f; // of the time that the wave needs to cross the picture
    halftone(c, 0.0f, c.height, 44.0f * c.u, [&](float x, float) {
        const float lag = kSpread * x / c.width;
        const float shrinking = 1.0f - glm::clamp((open - lag) / (1.0f - kSpread), 0.0f, 1.0f);
        const float growing = glm::clamp((close - lag) / (1.0f - kSpread), 0.0f, 1.0f);
        return 1.02f * std::max(shrinking, growing);
    });
}

ImU32 colorOf(Tone tone)
{
    return tone == Tone::Off ? kRed : tone == Tone::On ? kTeal : kGold;
}

// A leaning plate with a text in the middle. Returns its width.
float plate(const Canvas& c, float x, float y, float size, ImU32 color, const char* text)
{
    const float width = c.measure(text, size).x + 1.4f * size;
    const float height = 1.45f * size;
    const float b = 3.0f * c.u;
    c.slab(x - b, y - b, width + 2.0f * b, height + 2.0f * b, kInk);
    c.slab(x, y, width, height, color);
    c.text(x + 0.5f * width, y + 0.2f * size, size, kPaper, text, Canvas::Align::Center);
    return width;
}

void drawStrip(const Canvas& c, const Caption& caption)
{
    const float u = c.u;
    const float top = c.height - kStrip * u;
    halftone(c, top - kFringe * u, top + 14.0f * u, 15.0f * u, [&](float, float y) { return glm::clamp((y - top + kFringe * u) / (kFringe * u), 0.0f, 1.0f); });
    c.list->AddRectFilled(ImVec2(0.0f, top + 6.0f * u), ImVec2(c.width, c.height), kShade);

    // The words come in from the left, one after the other.
    const auto slide = [&](float delay) { return 90.0f * u * (easeOutBack((caption.seconds - delay) / 0.3f) - 1.0f); };
    const auto shown = [&](float delay) { return glm::clamp((caption.seconds - delay) / 0.12f, 0.0f, 1.0f); };
    char number[32];
    std::snprintf(number, sizeof(number), "%d / %d", caption.number, caption.count);
    const float left = kMargin * u;
    const float line = top + 12.0f * u;
    c.slab(left - 3.0f * u, line + 4.0f * u, kNumberWidth * u + 6.0f * u, 42.0f * u, kInk);
    c.slab(left, line + 7.0f * u, kNumberWidth * u, 36.0f * u, kOrange);
    c.text(left + 0.5f * kNumberWidth * u, line + 12.0f * u, 25.0f * u, kPaper, number, Canvas::Align::Center);
    c.text(left + (kNumberWidth + 24.0f) * u + slide(0.12f), line, kTitleSize * u, kGold, caption.stop->title, Canvas::Align::Left, shown(0.12f));
    c.text(left + slide(0.24f), line + 56.0f * u, kLookSize * u, kPaper, caption.stop->look, Canvas::Align::Left, shown(0.24f));

    // One piece per stop; the current one fills with its time.
    const float width = c.width - 2.0f * left;
    const float piece = width / static_cast<float>(caption.count);
    for (int i = 0; i < caption.count; ++i) {
        const float x = left + static_cast<float>(i) * piece;
        const float share = i + 1 < caption.number ? 1.0f : i + 1 > caption.number ? 0.0f : glm::clamp(caption.seconds / caption.stop->seconds, 0.0f, 1.0f);
        const float inner = piece - 5.0f * u;
        c.slab(x, c.height - 17.0f * u, inner, 7.0f * u, IM_COL32(110, 78, 130, 255));
        if (share > 0.0f)
            c.slab(x, c.height - 17.0f * u, share * inner, 7.0f * u, kGold);
    }
}

void drawItem(const Canvas& c, const Caption& caption)
{
    const float u = c.u;
    const float size = kSmallSize * u;
    const float width = c.measure(caption.stop->item, size).x + 1.4f * size;
    const float hidden = (1.0f - easeOutBack((caption.seconds - 0.3f) / 0.3f)) * (width + 60.0f * u);
    plate(c, c.width - 26.0f * u - width + hidden, 20.0f * u, size, kViolet, caption.stop->item);
}

// The line that a value has taken since the stop began, and the value itself.
void drawGauge(const Canvas& c, float x, float y, const Gauge& gauge, const std::vector<float>& trace, float seconds)
{
    if (trace.empty())
        return;
    const float u = c.u;
    const float height = 92.0f * u;
    const float chart = 180.0f * u; // width of the part with the line
    const float top = y + 32.0f * u;
    c.slab(x, y, kGaugeWidth * u, height, kDark);
    std::vector<ImVec2> line;
    constexpr size_t kStride = 4; // steps per point of the line
    const float steps = seconds * 60.0f;
    for (size_t i = 0; i < trace.size(); i += kStride) {
        const float share = glm::clamp(trace[i] / gauge.full, 0.0f, 1.0f);
        line.emplace_back(x + 8.0f * u + chart * static_cast<float>(i) / steps, y + height - 8.0f * u - share * (y + height - 8.0f * u - top));
    }
    c.list->AddPolyline(line.data(), static_cast<int>(line.size()), kGold, 0, 3.5f * u);
    char number[32];
    std::snprintf(number, sizeof(number), "%.0f", static_cast<double>(trace.back()));
    c.text(x + 16.0f * u, y + 7.0f * u, kSmallSize * u, kPaper, gauge.label);
    c.text(x + (kGaugeWidth - 14.0f) * u, y + 37.0f * u, 44.0f * u, kPaper, number, Canvas::Align::Right);
}

void drawState(const Canvas& c, const Caption& caption)
{
    const float u = c.u;
    float y = 20.0f * u;
    if (!caption.tag.empty()) {
        const float size = kTagSize * u * (0.6f + 0.4f * easeOutBack(caption.tagAge / 0.22f));
        plate(c, 26.0f * u, y, size, colorOf(caption.tone), caption.tag.c_str());
        y += 72.0f * u;
    }
    for (size_t i = 0; caption.traces && i < caption.traces->size(); ++i) {
        drawGauge(c, 26.0f * u, y, caption.stop->gauges[i], (*caption.traces)[i], caption.stop->seconds);
        y += 104.0f * u;
    }
}

void drawLabel(const Canvas& c, const Label& label)
{
    const ScreenPoint p = c.project(label.at);
    if (!p.visible)
        return;
    const float size = 20.0f * c.u;
    const float width = c.measure(label.text.c_str(), size).x + 1.2f * size;
    c.slab(p.position.x - 0.5f * width, p.position.y - 1.4f * size, width, 1.4f * size, kDark);
    c.text(p.position.x, p.position.y - 1.2f * size, size, kPaper, label.text.c_str(), Canvas::Align::Center);
}

// The pointer of a mouse, as large as in a comic. A ring around its tip: the button is down.
void drawHand(const Canvas& c, const Hand& hand)
{
    const ScreenPoint p = c.project(hand.at);
    const float s = 2.4f * c.u;
    constexpr float kShape[][2] = {{0.0f, 0.0f}, {0.0f, 16.5f}, {3.9f, 12.8f}, {6.6f, 19.0f}, {9.4f, 17.8f}, {6.8f, 11.8f}, {12.2f, 11.6f}};
    ImVec2 corners[std::size(kShape)];
    for (size_t i = 0; i < std::size(kShape); ++i)
        corners[i] = ImVec2(p.position.x + s * kShape[i][0], p.position.y + s * kShape[i][1]);
    const int count = static_cast<int>(std::size(kShape));
    if (hand.down)
        c.list->AddCircle(p.position, 17.0f * c.u, kGold, 32, 5.0f * c.u);
    c.list->AddPolyline(corners, count, kInk, ImDrawFlags_Closed, 7.0f * c.u);
    c.list->AddConcavePolyFilled(corners, count, hand.down ? kGold : kPaper);
}

} // namespace

float captionHeight(float width, float height)
{
    return (kStrip + kFringe) * makeCanvas({}, width, height).u;
}

void drawCaption(const Caption& caption, float width, float height)
{
    const Canvas c = makeCanvas(caption.view, width, height);
    for (const Label& label : caption.labels)
        drawLabel(c, label);
    if (caption.hand)
        drawHand(c, *caption.hand);
    drawCurtain(c, caption.seconds, caption.stop->seconds);
    drawState(c, caption);
    drawItem(c, caption);
    drawStrip(c, caption);
}

bool fits(const Stop& stop, float width, float height)
{
    const Canvas c = makeCanvas({}, width, height);
    const float room = c.width - 2.0f * kMargin * c.u;
    const float gap = 40.0f * c.u;
    bool good = c.measure(stop.title, kTitleSize * c.u).x < room - (kNumberWidth + 24.0f) * c.u && c.measure(stop.look, kLookSize * c.u).x < room;
    for (const Cue& cue : stop.cues) // the state stands at the left, the item at the right
        good = good && c.measure(cue.tag.c_str(), kTagSize * c.u).x + c.measure(stop.item, kSmallSize * c.u).x + 4.0f * gap < c.width;
    return good;
}

} // namespace tour
