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
constexpr float kStrip = 124.0f; // solid part of the shade
constexpr float kFringe = 30.0f; // dots above it
constexpr float kTitleSize = 50.0f;
constexpr float kLookSize = 28.0f;
constexpr float kNumberWidth = 112.0f;
constexpr float kNumberGap = 26.0f;
constexpr float kKeysSize = 19.0f;
constexpr float kItemSize = 22.0f;
constexpr float kTagSize = 36.0f;
constexpr float kHeadlineSize = 128.0f;
constexpr float kLabelSize = 24.0f;
constexpr float kCorner = 26.0f; // of the picture to the plates
constexpr float kTop = 20.0f;
constexpr float kGaugeWidth = 316.0f;
constexpr float kGaugeHeight = 98.0f;
constexpr ImU32 kShade = IM_COL32(46, 22, 64, 255);
constexpr ImU32 kFaint = IM_COL32(190, 162, 206, 255);
constexpr const char* kKeys = "SPACE next   LEFT back   P hold   ESC end";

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

float plateWidth(const Canvas& c, float size, const char* text)
{
    return c.measure(text, size).x + 1.4f * size;
}

// A leaning plate with a text in the middle.
void plate(const Canvas& c, float x, float y, float size, ImU32 color, const char* text)
{
    const float width = plateWidth(c, size, text);
    const float height = 1.45f * size;
    const float b = 3.0f * c.u;
    c.slab(x - b, y - b, width + 2.0f * b, height + 2.0f * b, kInk);
    c.slab(x, y, width, height, color);
    c.text(x + 0.5f * width, y + 0.2f * size, size, kPaper, text, Canvas::Align::Center);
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
    const float line = top + 6.0f * u;
    c.slab(left - 3.0f * u, line + 6.0f * u, kNumberWidth * u + 6.0f * u, 44.0f * u, kInk);
    c.slab(left, line + 9.0f * u, kNumberWidth * u, 38.0f * u, kOrange);
    c.text(left + 0.5f * kNumberWidth * u, line + 14.0f * u, 27.0f * u, kPaper, number, Canvas::Align::Center);
    c.text(left + (kNumberWidth + kNumberGap) * u + slide(0.12f), line, kTitleSize * u, kGold, caption.stop->title, Canvas::Align::Left, shown(0.12f));
    c.text(left + slide(0.24f), line + 59.0f * u, kLookSize * u, kPaper, caption.stop->look, Canvas::Align::Left, shown(0.24f));
    if (caption.number == 1 || caption.held)
        c.text(c.width - left, line + 18.0f * u, kKeysSize * u, kFaint, kKeys, Canvas::Align::Right);

    // One piece per stop; the current one fills with its time.
    const float width = c.width - 2.0f * left;
    const float piece = width / static_cast<float>(caption.count);
    for (int i = 0; i < caption.count; ++i) {
        const float x = left + static_cast<float>(i) * piece;
        const float share = i + 1 < caption.number ? 1.0f : i + 1 > caption.number ? 0.0f : glm::clamp(caption.seconds / caption.stop->seconds, 0.0f, 1.0f);
        const float inner = piece - 5.0f * u;
        c.slab(x, c.height - 16.0f * u, inner, 7.0f * u, IM_COL32(110, 78, 130, 255));
        if (share > 0.0f)
            c.slab(x, c.height - 16.0f * u, share * inner, 7.0f * u, kGold);
    }
}

void drawItem(const Canvas& c, const Caption& caption)
{
    const float u = c.u;
    const float size = kItemSize * u;
    const float width = plateWidth(c, size, caption.item);
    const float hidden = (1.0f - easeOutBack((caption.itemAge - 0.3f) / 0.3f)) * (width + 60.0f * u);
    plate(c, c.width - kCorner * u - width + hidden, kTop * u, size, kViolet, caption.item);
}

// The line that a value has taken since the stop began, and the value itself.
void drawGauge(const Canvas& c, float x, float y, const Gauge& gauge, const std::vector<float>& trace, float seconds)
{
    if (trace.empty())
        return;
    const float u = c.u;
    const float height = kGaugeHeight * u;
    const float chart = 176.0f * u; // width of the part with the line
    const float top = y + 34.0f * u;
    const float bottom = y + height - 9.0f * u;
    c.slab(x, y, kGaugeWidth * u, height, kDark);
    std::vector<ImVec2> line;
    constexpr size_t kStride = 4; // steps per point of the line
    const float steps = seconds * 60.0f;
    for (size_t i = 0; i < trace.size(); i += kStride) {
        const float share = glm::clamp(trace[i] / gauge.full, 0.0f, 1.0f);
        line.emplace_back(x + 10.0f * u + chart * static_cast<float>(i) / steps, bottom - share * (bottom - top));
    }
    c.list->AddPolyline(line.data(), static_cast<int>(line.size()), kGold, 0, 4.0f * u);
    char number[32];
    std::snprintf(number, sizeof(number), "%.0f", static_cast<double>(trace.back()));
    c.text(x + 18.0f * u, y + 7.0f * u, 21.0f * u, kPaper, gauge.label);
    c.text(x + (kGaugeWidth - 14.0f) * u, y + 38.0f * u, 50.0f * u, kPaper, number, Canvas::Align::Right);
}

void drawChecks(const Canvas& c, float x, float y, const std::vector<Check>& checks)
{
    const float u = c.u;
    const float step = 33.0f * u;
    const float size = 23.0f * u;
    float width = 0.0f;
    for (const Check& check : checks)
        width = std::max(width, c.measure(check.text.c_str(), size).x);
    const float height = step * static_cast<float>(checks.size()) + 14.0f * u;
    c.slab(x, y, width + 70.0f * u, height, kDark);
    float line = y + 9.0f * u;
    for (const Check& check : checks) {
        // Every line keeps to the lean of the plate.
        const float left = x + 24.0f * u + kSlant * (y + 0.5f * height - line - 0.5f * step);
        c.slab(left - 2.0f * u, line + 3.0f * u, 22.0f * u, 22.0f * u, kInk);
        c.slab(left, line + 5.0f * u, 18.0f * u, 18.0f * u, check.on ? kTeal : IM_COL32(110, 78, 130, 255));
        c.text(left + 30.0f * u, line + 2.0f * u, size, check.on ? kPaper : kFaint, check.text.c_str(), Canvas::Align::Left, check.on ? 1.0f : 0.75f);
        line += step;
    }
}

void drawState(const Canvas& c, const Caption& caption)
{
    const float u = c.u;
    const float left = kCorner * u;
    const float right = c.width - (kCorner + kGaugeWidth) * u;
    float y = kTop * u;
    const float underItem = y + 60.0f * u;
    if (!caption.tag.empty()) {
        const float size = kTagSize * u * (0.6f + 0.4f * easeOutBack(caption.tagAge / 0.22f));
        const char* text = caption.tag.c_str();
        plate(c, caption.gunView ? c.width - left - plateWidth(c, size, text) : left, caption.gunView ? underItem : y, size, colorOf(caption.tone), text);
        y += 74.0f * u;
    }
    const bool checks = !caption.marks.checks.empty();
    if (checks) {
        drawChecks(c, left, y, caption.marks.checks);
        y = underItem;
    }
    for (size_t i = 0; caption.traces && i < caption.traces->size(); ++i) {
        drawGauge(c, checks ? right : left, y, caption.stop->gauges[i], (*caption.traces)[i], caption.stop->seconds);
        y += (kGaugeHeight + 12.0f) * u;
    }
}

// Swings in from the left and stays for a while.
void drawHeadline(const Canvas& c, const Caption& caption)
{
    if (!caption.stop->headline)
        return;
    constexpr float kIn = 0.45f, kOut = 4.6f;
    const float t = caption.seconds - kIn;
    const float leave = glm::clamp((caption.seconds - kOut) / 0.35f, 0.0f, 1.0f);
    if (t <= 0.0f || leave >= 1.0f)
        return;
    const float size = kHeadlineSize * c.u;
    const float hidden = (1.0f - easeOutBack(t / 0.4f)) + leave * leave;
    c.text(0.5f * c.width - hidden * 1.1f * c.width, 0.075f * c.height, size, kGold, caption.stop->headline, Canvas::Align::Center);
}

void drawLabel(const Canvas& c, const Label& label)
{
    const ScreenPoint p = c.project(label.at);
    if (!p.visible)
        return;
    const float size = kLabelSize * c.u;
    const float width = c.measure(label.text.c_str(), size).x + 1.1f * size;
    c.slab(p.position.x - 0.5f * width, p.position.y - 1.4f * size, width, 1.4f * size, kDark);
    c.text(p.position.x, p.position.y - 1.2f * size, size, kPaper, label.text.c_str(), Canvas::Align::Center);
}

// The bones of an arm, and a target where its hand has to go.
void drawChain(const Canvas& c, const Chain& chain)
{
    const float u = c.u;
    std::vector<ImVec2> joints;
    for (const glm::vec3& joint : chain.joints)
        joints.push_back(c.project(joint).position);
    const int count = static_cast<int>(joints.size());
    c.list->AddPolyline(joints.data(), count, kInk, 0, 9.0f * u);
    c.list->AddPolyline(joints.data(), count, kPaper, 0, 4.0f * u);
    for (const ImVec2& joint : joints) {
        c.list->AddCircleFilled(joint, 8.0f * u, kInk, 16);
        c.list->AddCircleFilled(joint, 5.0f * u, kGold, 16);
    }
    const ImVec2 goal = c.project(chain.goal).position;
    c.list->AddCircle(goal, 19.0f * u, kInk, 32, 10.0f * u);
    c.list->AddCircle(goal, 19.0f * u, kRed, 32, 5.0f * u);
    c.list->AddCircleFilled(goal, 7.0f * u, kInk, 16);
    c.list->AddCircleFilled(goal, 4.5f * u, kRed, 16);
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
    if (hand.down) {
        c.list->AddCircle(p.position, 17.0f * c.u, kInk, 32, 9.0f * c.u);
        c.list->AddCircle(p.position, 17.0f * c.u, kGold, 32, 5.0f * c.u);
    }
    c.list->AddPolyline(corners, count, kInk, ImDrawFlags_Closed, 7.0f * c.u);
    c.list->AddConcavePolyFilled(corners, count, hand.down ? kGold : kPaper);
}

void drawHeld(const Canvas& c)
{
    const float size = kTagSize * c.u;
    const float middle = 0.5f * c.width;
    const float top = c.height - (kStrip + kFringe + 104.0f) * c.u;
    plate(c, middle - 0.5f * plateWidth(c, size, "HOLD"), top, size, kTeal, "HOLD");
    c.text(middle, top + 62.0f * c.u, kLabelSize * c.u, kPaper, "Look around with the mouse. P goes on.", Canvas::Align::Center);
}

} // namespace

float captionHeight(float width, float height)
{
    return (kStrip + kFringe) * makeCanvas({}, width, height).u;
}

void drawCaption(const Caption& caption, float width, float height)
{
    const Canvas c = makeCanvas(caption.view, width, height);
    for (const Chain& chain : caption.marks.chains)
        drawChain(c, chain);
    for (const Label& label : caption.marks.labels)
        drawLabel(c, label);
    if (caption.marks.hand)
        drawHand(c, *caption.marks.hand);
    drawHeadline(c, caption);
    if (caption.held)
        drawHeld(c);
    else
        drawCurtain(c, caption.seconds, caption.stop->seconds);
    drawState(c, caption);
    drawItem(c, caption);
    drawStrip(c, caption);
}

bool fits(const Stop& stop, float width, float height)
{
    const Canvas c = makeCanvas({}, width, height);
    const float room = c.width - 2.0f * kMargin * c.u;
    const auto wide = [&](const char* text, float size) { return c.measure(text, size * c.u).x; };
    if (wide(stop.title, kTitleSize) > room - (kNumberWidth + kNumberGap) * c.u || wide(stop.look, kLookSize) > room)
        return false;
    if (stop.headline && wide(stop.headline, kHeadlineSize) > room)
        return false;
    // The state stands at the left, the item of the grading sheet at the right.
    const char* item = stop.item;
    for (const Cue& cue : stop.cues) {
        if (cue.item)
            item = cue.item;
        if (plateWidth(c, kTagSize * c.u, cue.tag.c_str()) + plateWidth(c, kItemSize * c.u, item) + 3.0f * kCorner * c.u > c.width)
            return false;
    }
    return true;
}

} // namespace tour
