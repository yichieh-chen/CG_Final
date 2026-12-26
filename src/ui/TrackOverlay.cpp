#include "ui/TrackOverlay.h"

#include "core/Picking.h"
#include "game/HudCanvas.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace {

const ImU32 kInk = IM_COL32(28, 16, 36, 255);
const ImU32 kCream = IM_COL32(255, 244, 222, 255);
const ImU32 kLeader = IM_COL32(255, 244, 222, 150);
const ImU32 kRed = IM_COL32(222, 38, 44, 255);
const ImU32 kHover = IM_COL32(255, 122, 48, 255);
const ImU32 kYellow = IM_COL32(255, 210, 48, 255);
const ImU32 kUp = IM_COL32(64, 214, 208, 255);
const ImU32 kEven = IM_COL32(40, 224, 244, 255);
const ImU32 kCar = IM_COL32(240, 160, 72, 255);

ImVec2 im(const glm::vec2& p)
{
    return {p.x, p.y};
}

// All sizes are for a window 900 pixels high and grow on larger screens.
float uiScale(float viewportHeight)
{
    return std::max(viewportHeight / 900.0f, 1.0f);
}

void centeredText(ImDrawList& list, const glm::vec2& center, float height, ImU32 color, const char* text)
{
    const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(height, 1000.0f, 0.0f, text);
    list.AddText(ImGui::GetFont(), height, {std::round(center.x - 0.5f * extent.x), std::round(center.y - 0.5f * extent.y)}, color, text);
}

constexpr float kPlateText = 15.0f;

ImVec2 plateText(const char* text, float scale)
{
    return ImGui::GetFont()->CalcTextSizeA(kPlateText * scale, 1000.0f, 0.0f, text);
}

// Text on a dark plate; align = 0 starts at the anchor, 0.5 centres on it, 1 ends there.
void plate(ImDrawList& list, const glm::vec2& anchor, float align, float scale, const char* text, ImU32 color = kCream)
{
    const float height = kPlateText * scale;
    const ImVec2 extent = plateText(text, scale);
    const ImVec2 lo(anchor.x - align * (extent.x + 12.0f * scale), anchor.y - 0.5f * extent.y - 3.0f * scale);
    const ImVec2 hi(lo.x + extent.x + 12.0f * scale, lo.y + extent.y + 6.0f * scale);
    list.AddRectFilled(lo, hi, IM_COL32(28, 16, 36, 215), 4.0f * scale);
    list.AddText(ImGui::GetFont(), height, {lo.x + 6.0f * scale, lo.y + 3.0f * scale}, color, text);
}

bool labelled(const WorldViewSettings& points, int index)
{
    return index == points.selectedPoint || index == points.hoveredPoint;
}

} // namespace

float TrackOverlay::pointRadius(float viewportHeight, bool selected)
{
    return (selected ? 14.0f : 11.0f) * uiScale(viewportHeight);
}

// Higher points lie on top, as seen from above, and the selected one on top of all.
std::vector<int> TrackOverlay::drawingOrder(const Track& track, int selected)
{
    std::vector<int> order(track.points().size());
    std::iota(order.begin(), order.end(), 0);
    const auto rank = [&](int i) { return i == selected ? 1e9f : track.points()[static_cast<size_t>(i)].position.y; };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return rank(a) < rank(b); });
    return order;
}

std::vector<int> TrackOverlay::pointsAt(const glm::vec2& mouse, const Track& track, const PassView& view, const glm::vec2& size, int selected)
{
    std::vector<int> hits;
    for (const int i : drawingOrder(track, selected)) {
        const auto center = toScreen(track.points()[static_cast<size_t>(i)].position, size, view.view, view.projection);
        if (center && glm::distance(*center, mouse) <= pointRadius(size.y, i == selected))
            hits.insert(hits.begin(), i);
    }
    return hits;
}

// Samples the curve about every two units, always including its joints.
void TrackOverlay::updatePath(const Track& track)
{
    if (track.revision() == m_revision && !m_path.empty())
        return;
    m_revision = track.revision();
    m_path.clear();
    const int segments = static_cast<int>(track.points().size());
    for (int i = 0; i < segments; ++i) {
        const float begin = track.arcLengthAt(static_cast<float>(i));
        const float end = i + 1 < segments ? track.arcLengthAt(static_cast<float>(i + 1)) : track.length();
        const int steps = std::clamp(static_cast<int>((end - begin) / 2.0f), 1, 100);
        for (int k = 0; k < steps; ++k) {
            const float u = static_cast<float>(i) + static_cast<float>(k) / static_cast<float>(steps);
            m_path.push_back({track.frameAtParam(u).position, track.arcLengthAt(u)});
        }
    }
    findBridges();
}

// Tests every piece of the path against every other one, only after a change of the track.
void TrackOverlay::findBridges()
{
    constexpr float kClearance = 2.0f; // with less height between them, one is not above the other
    constexpr float kSinAngle = 0.25f; // the turns of a spiral cross at a smaller angle
    m_bridges.clear();
    const auto flat = [](const glm::vec3& p) { return glm::vec2(p.x, p.z); };
    const auto cross = [](const glm::vec2& a, const glm::vec2& b) { return a.x * b.y - a.y * b.x; };
    const size_t n = m_path.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3& a = m_path[i].position;
        const glm::vec3 along = m_path[(i + 1) % n].position - a;
        for (size_t j = i + 2; j < n; ++j) {
            const glm::vec3& b = m_path[j].position;
            const glm::vec3 other = m_path[(j + 1) % n].position - b;
            const float turned = cross(flat(along), flat(other));
            if (std::abs(turned) <= kSinAngle * glm::length(flat(along)) * glm::length(flat(other)))
                continue;
            const float x = cross(flat(b - a), flat(other)) / turned;
            const float y = cross(flat(b - a), flat(along)) / turned;
            if (x < 0.0f || x >= 1.0f || y < 0.0f || y >= 1.0f)
                continue;
            const float above = a.y + x * along.y - (b.y + y * other.y);
            if (std::abs(above) > kClearance)
                m_bridges.push_back(above > 0.0f ? m_path[i].s + x * glm::length(along) : m_path[j].s + y * glm::length(other));
        }
    }
}

// While samples are compared, the line shows the pieces between them, as the rails do.
void TrackOverlay::drawLine(ImDrawList& list, const Track& track, const PassView& view, const glm::vec2& size, const SampleMarks& marks) const
{
    const float scale = uiScale(size.y);
    const auto screen = [&](const glm::vec3& p) { return im(toScreen(p, size, view.view, view.projection).value_or(glm::vec2(0.0f))); };
    const auto places = [&](const SampleMarks::Rails& rails) {
        std::vector<ImVec2> line;
        for (const Frame& f : rails.samples.frames)
            line.push_back(screen(f.position));
        return line;
    };
    const auto stroke = [&](const std::vector<ImVec2>& line, ImU32 color, float width, ImDrawFlags flags = ImDrawFlags_Closed) {
        list.AddPolyline(line.data(), static_cast<int>(line.size()), color, width * scale, flags);
    };
    const auto dots = [&](const std::vector<ImVec2>& line, ImU32 color) {
        for (const ImVec2& p : line) {
            list.AddCircleFilled(p, 5.0f * scale, kInk);
            list.AddCircleFilled(p, 3.5f * scale, color);
        }
    };
    const std::vector<ImVec2> rails = places(marks.rails());
    const std::vector<ImVec2> even = places(marks.even());
    if (marks.comparing()) {
        stroke(rails, kInk, 9.0f);
        stroke(rails, kCream, 5.5f);
        stroke(even, kEven, 2.5f);
        dots(even, kEven);
    } else {
        std::vector<ImVec2> line;
        for (const PathPoint& p : m_path)
            line.push_back(screen(p.position));
        stroke(line, kInk, 7.0f);
        stroke(line, kCream, 3.5f);
        for (const float s : m_bridges) { // drawn again with a wide border, which cuts the lower line
            const auto stretch = [&](float reach) {
                std::vector<ImVec2> piece;
                for (float x = -reach; x <= reach; x += 1.5f)
                    piece.push_back(screen(track.frameAt(s + x).position));
                return piece;
            };
            stroke(stretch(4.5f), kInk, 12.0f, 0);
            stroke(stretch(6.0f), kCream, 3.5f, 0);
        }
    }
    dots(rails, kYellow);
}

// At a constant distance on screen, from the front of the train round to its end. Bridges stay free.
void TrackOverlay::drawArrows(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size) const
{
    const Track& track = world.track;
    const float length = track.length();
    if (!(length > 1.0f))
        return;
    const float scale = uiScale(size.y);
    const auto screen = [&](const glm::vec3& p) { return toScreen(p, size, view.view, view.projection).value_or(glm::vec2(0.0f)); };
    const float trainLength = static_cast<float>(world.train.carCount()) * (Train::kCarLength + Train::kCarGap) + 4.0f;
    const float front = world.train.position() + 2.5f;
    const float free = length - std::min(trainLength, 0.5f * length);
    const float pixel = unitsPerPixel(m_path.front().position, view.view, view.projection, size.y);
    const auto onBridge = [&](const glm::vec2& at) {
        return std::any_of(m_bridges.begin(), m_bridges.end(), [&](float s) { return glm::distance(at, screen(track.frameAt(s).position)) < 18.0f * scale; });
    };
    const int count = std::clamp(static_cast<int>(free / (80.0f * scale * pixel)), 1, 200);
    for (int i = 0; i < count; ++i) {
        const Frame f = track.frameAt(front + free * (static_cast<float>(i) + 0.5f) / static_cast<float>(count));
        const glm::vec2 at = screen(f.position);
        const glm::vec2 along = screen(f.position + f.tangent) - screen(f.position);
        if (glm::length(along) * pixel < 0.3f || onBridge(at)) // nearly vertical track has no direction from above
            continue;
        const glm::vec2 forward = glm::normalize(along);
        const glm::vec2 side(-forward.y, forward.x);
        const auto arrow = [&](float r, ImU32 color) {
            list.AddTriangleFilled(im(at + 1.2f * r * forward), im(at - 0.8f * r * forward + r * side), im(at - 0.8f * r * forward - r * side), color);
        };
        arrow(10.5f * scale, kInk);
        arrow(6.5f * scale, kHover);
    }
}

// Every car is a plate over its place, so that the train shows in tunnels, too. The locomotive is
// pointed in front.
void TrackOverlay::drawTrain(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size) const
{
    const float scale = uiScale(size.y);
    const auto screen = [&](const glm::vec3& p) { return toScreen(p, size, view.view, view.projection).value_or(glm::vec2(0.0f)); };
    const int cars = world.train.carCount();
    for (int car = cars - 1; car >= 0; --car) {
        const glm::mat4 body = world.train.carPose(world.track, car).body;
        const glm::vec2 center = screen(glm::vec3(body[3]));
        const glm::vec2 half = screen(glm::vec3(body[3]) + 0.5f * Train::kCarLength * glm::vec3(body[2])) - center;
        const float pixel = unitsPerPixel(glm::vec3(body[3]), view.view, view.projection, size.y);
        const float width = std::max(3.1f / pixel, 6.0f * scale);
        const float length = std::max(glm::length(half), width); // seen from its end where the track is steep
        const glm::vec2 forward = glm::length(half) > 1e-3f ? glm::normalize(half) : glm::vec2(0.0f, -1.0f);
        const glm::vec2 side(-forward.y, forward.x);
        const auto at = [&](float along, float across) { return im(center + along * length * forward + across * width * side); };
        const bool engine = car == 0;
        const bool caboose = car == cars - 1 && !engine;
        const std::array<ImVec2, 5> shape{{at(-1.0f, -1.0f), at(-1.0f, 1.0f), at(engine ? 0.55f : 1.0f, 1.0f), at(engine ? 1.35f : 1.0f, 0.0f), at(engine ? 0.55f : 1.0f, -1.0f)}};
        list.AddConvexPolyFilled(shape.data(), static_cast<int>(shape.size()), engine || caboose ? kRed : car % 2 ? kCar : kCream);
        list.AddPolyline(shape.data(), static_cast<int>(shape.size()), kInk, 3.0f * scale, ImDrawFlags_Closed);
        if (engine || caboose) { // the funnel and the gun
            list.AddCircleFilled(at(engine ? 0.5f : 0.0f, 0.0f), 0.55f * width, kInk);
            list.AddCircleFilled(at(engine ? 0.5f : 0.0f, 0.0f), 0.55f * width - 2.0f * scale, kYellow);
        }
    }
}

void TrackOverlay::drawPoints(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size,
                              const WorldViewSettings& points, float shown) const
{
    const Track& track = world.track;
    const float scale = uiScale(size.y);
    const auto screen = [&](const glm::vec3& p) { return toScreen(p, size, view.view, view.projection).value_or(glm::vec2(0.0f)); };
    const int count = static_cast<int>(track.points().size());

    // One after the other, each a little too large at first.
    const auto grown = [&](int i) {
        constexpr float kEach = 0.45f; // of the time for all
        return hud::easeOutBack((shown - (1.0f - kEach) * static_cast<float>(i) / static_cast<float>(count)) / kEach);
    };

    // From each point to the piece of track that it pulls on.
    for (int i = 0; i < count && shown >= 1.0f; ++i)
        list.AddLine(im(screen(track.points()[static_cast<size_t>(i)].position)), im(screen(track.frameAtParam(static_cast<float>(i)).position)), kLeader, 1.5f * scale);

    for (const int i : drawingOrder(track, points.selectedPoint)) {
        const ControlPoint& point = track.points()[static_cast<size_t>(i)];
        const bool selected = i == points.selectedPoint;
        const glm::vec2 center = screen(point.position);
        const float radius = pointRadius(size.y, selected) * grown(i);
        if (radius < 2.5f * scale)
            continue;
        const glm::vec2 tilt(point.up.x, point.up.z); // screen x and y in the top view
        if (glm::length(tilt) > 0.1f) {
            const glm::vec2 tip = center + (radius + 16.0f * scale) * tilt;
            list.AddLine(im(center), im(tip), kInk, 6.0f * scale);
            list.AddLine(im(center), im(tip), kUp, 3.0f * scale);
        }
        list.AddCircleFilled(im(center), radius, selected ? kCream : kInk);
        list.AddCircleFilled(im(center), radius - 2.0f * scale, selected ? kInk : i == points.hoveredPoint ? kHover : kRed);
        if (selected)
            list.AddCircleFilled(im(center), radius - 3.5f * scale, kYellow);
        char number[16];
        std::snprintf(number, sizeof(number), "%d", i + 1);
        const float height = (i + 1 < 100 ? 14.0f : 11.0f) * scale * std::max(grown(i), 0.1f);
        centeredText(list, center, height, selected ? kInk : kCream, number);
    }
}

void TrackOverlay::drawTop(const World& world, const PassView& view, const glm::vec2& size, const WorldViewSettings& points, const SampleMarks& marks, float shown)
{
    updatePath(world.track);
    ImDrawList& list = *ImGui::GetBackgroundDrawList();
    drawLine(list, world.track, view, size, marks);
    if (!marks.comparing())
        drawArrows(list, world, view, size);
    drawTrain(list, world, view, size);
    if (points.controlPoints) {
        drawPoints(list, world, view, size, points, shown);
        drawLabels(world, view, size, points);
    }
}

void TrackOverlay::drawLabels(const World& world, const PassView& view, const glm::vec2& size, const WorldViewSettings& points) const
{
    const float scale = uiScale(size.y);
    const bool top = view.projection[3][3] == 1.0f;
    for (int i = 0; i < static_cast<int>(world.track.points().size()); ++i) {
        if (!labelled(points, i))
            continue;
        const glm::vec3& position = world.track.points()[static_cast<size_t>(i)].position;
        const auto center = toScreen(position, size, view.view, view.projection);
        if (!center)
            continue;
        const float radius = top ? pointRadius(size.y, i == points.selectedPoint)
                                 : controlPointRadius(points, i, position) / unitsPerPixel(position, view.view, view.projection, size.y);
        char text[64];
        std::snprintf(text, sizeof(text), "Point %d  height %.1f", i + 1, static_cast<double>(position.y));
        const bool left = center->x > size.x - 200.0f * scale; // no room on the right
        const glm::vec2 gap((radius + 5.0f * scale) * (left ? -1.0f : 1.0f), 0.0f);
        plate(*ImGui::GetBackgroundDrawList(), *center + gap, left ? 1.0f : 0.0f, scale, text);
    }
}

void TrackOverlay::drawTag(const char* text, const glm::vec3& position, const PassView& view, const glm::vec2& size)
{
    const auto at = toScreen(position, size, view.view, view.projection);
    if (!at || at->x < 0.0f || at->x > size.x)
        return;
    // At the edge of the picture its words stay whole. They are larger than those of a point, to be read in a video as well.
    const float scale = 1.6f * uiScale(size.y);
    const float half = 0.5f * plateText(text, scale).x + 10.0f * scale;
    const float x = std::max(std::min(at->x, size.x - half), half);
    plate(*ImGui::GetBackgroundDrawList(), {x, at->y}, 0.5f, scale, text);
}

void TrackOverlay::drawDeviations(const Track& track, const PassView& view, const glm::vec2& size, const SampleMarks& marks)
{
    if (!marks.comparing())
        return;
    const float scale = uiScale(size.y);
    ImDrawList& list = *ImGui::GetBackgroundDrawList();
    const auto tag = [&](const char* name, const SampleMarks::Rails& rails, float offset, ImU32 color) {
        const auto at = toScreen(track.frameAt(rails.deviation.place).position, size, view.view, view.projection);
        if (!at)
            return;
        const glm::vec2 anchor = *at + glm::vec2(0.0f, offset * scale);
        list.AddLine(im(*at), im(anchor), kInk, 5.0f * scale);
        list.AddLine(im(*at), im(anchor), color, 2.0f * scale);
        char text[48];
        std::snprintf(text, sizeof(text), "%s: %.2f off", name, static_cast<double>(rails.deviation.distance));
        plate(list, anchor, 0.5f, scale, text, color);
    };
    tag("Adaptive", marks.rails(), 60.0f, kYellow);
    tag("Even", marks.even(), -60.0f, kEven);
}
