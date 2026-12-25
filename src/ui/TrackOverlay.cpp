#include "ui/TrackOverlay.h"

#include "core/Picking.h"

#include <imgui.h>

#include <algorithm>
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

// Text on a dark plate; align = 0 starts at the anchor, 0.5 centres on it, 1 ends there.
void plate(ImDrawList& list, const glm::vec2& anchor, float align, float scale, const char* text)
{
    const float height = 15.0f * scale;
    const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(height, 1000.0f, 0.0f, text);
    const ImVec2 lo(anchor.x - align * (extent.x + 12.0f * scale), anchor.y - 0.5f * extent.y - 3.0f * scale);
    const ImVec2 hi(lo.x + extent.x + 12.0f * scale, lo.y + extent.y + 6.0f * scale);
    list.AddRectFilled(lo, hi, IM_COL32(28, 16, 36, 215), 4.0f * scale);
    list.AddText(ImGui::GetFont(), height, {lo.x + 6.0f * scale, lo.y + 3.0f * scale}, kCream, text);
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
}

void TrackOverlay::drawLine(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size) const
{
    const Track& track = world.track;
    const float length = track.length();
    if (!(length > 1.0f))
        return;
    const float scale = uiScale(size.y);
    const auto screen = [&](const glm::vec3& p) { return toScreen(p, size, view.view, view.projection).value_or(glm::vec2(0.0f)); };

    // The line starts in front of the train and ends behind it, so that it does not cover the cars.
    const float trainLength = static_cast<float>(world.train.carCount()) * (Train::kCarLength + Train::kCarGap) + 4.0f;
    const float covered = std::min(trainLength, 0.5f * length);
    const float front = world.train.position() + 2.5f;
    const auto ahead = [&](float s) { return std::fmod(s - front + 2.0f * length, length); };
    const float end = length - covered;

    std::vector<ImVec2> line;
    line.push_back(im(screen(track.frameAt(front).position)));
    size_t first = 0;
    for (size_t i = 1; i < m_path.size(); ++i) {
        if (ahead(m_path[i].s) < ahead(m_path[first].s))
            first = i;
    }
    for (size_t k = 0; k < m_path.size(); ++k) {
        const PathPoint& p = m_path[(first + k) % m_path.size()];
        if (ahead(p.s) < end)
            line.push_back(im(screen(p.position)));
    }
    line.push_back(im(screen(track.frameAt(front + end).position)));
    list.AddPolyline(line.data(), static_cast<int>(line.size()), kInk, 7.0f * scale);
    list.AddPolyline(line.data(), static_cast<int>(line.size()), kCream, 3.5f * scale);

    // Arrows at a constant distance on screen.
    const float pixel = unitsPerPixel(m_path.front().position, view.view, view.projection, size.y);
    const int count = std::clamp(static_cast<int>(end / (80.0f * scale * pixel)), 1, 200);
    for (int i = 0; i < count; ++i) {
        const Frame f = track.frameAt(front + end * (static_cast<float>(i) + 0.5f) / static_cast<float>(count));
        const glm::vec2 at = screen(f.position);
        const glm::vec2 along = screen(f.position + f.tangent) - screen(f.position);
        if (glm::length(along) * pixel < 0.3f) // nearly vertical track has no direction from above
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

void TrackOverlay::drawPoints(ImDrawList& list, const World& world, const PassView& view, const glm::vec2& size,
                              const WorldViewSettings& points) const
{
    const Track& track = world.track;
    const float scale = uiScale(size.y);
    const auto screen = [&](const glm::vec3& p) { return toScreen(p, size, view.view, view.projection).value_or(glm::vec2(0.0f)); };
    const int count = static_cast<int>(track.points().size());

    // From each point to the piece of track that it pulls on.
    for (int i = 0; i < count; ++i)
        list.AddLine(im(screen(track.points()[static_cast<size_t>(i)].position)), im(screen(track.frameAtParam(static_cast<float>(i)).position)), kLeader, 1.5f * scale);

    for (const int i : drawingOrder(track, points.selectedPoint)) {
        const ControlPoint& point = track.points()[static_cast<size_t>(i)];
        const bool selected = i == points.selectedPoint;
        const glm::vec2 center = screen(point.position);
        const float radius = pointRadius(size.y, selected);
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
        const float height = (i + 1 < 100 ? 14.0f : 11.0f) * scale;
        centeredText(list, center, height, selected ? kInk : kCream, number);
    }
}

void TrackOverlay::drawTop(const World& world, const PassView& view, const glm::vec2& size, const WorldViewSettings& points)
{
    updatePath(world.track);
    ImDrawList& list = *ImGui::GetBackgroundDrawList();
    drawLine(list, world, view, size);
    if (points.controlPoints) {
        drawPoints(list, world, view, size, points);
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
    if (const auto at = toScreen(position, size, view.view, view.projection))
        plate(*ImGui::GetBackgroundDrawList(), *at, 0.5f, uiScale(size.y), text);
}
