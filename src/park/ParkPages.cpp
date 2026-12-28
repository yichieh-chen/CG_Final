// What the park draws over the picture: the map, the cards and the results.
#include "park/ParkMode.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace park;
using hud::Canvas;

namespace {

void star(const Canvas& c, const ImVec2& p, float radius, bool full, float turn = 0.0f)
{
    ImVec2 points[10];
    for (int i = 0; i < 10; ++i) {
        const float a = turn - 1.5708f + 0.62832f * static_cast<float>(i);
        const float r = i % 2 ? 0.46f * radius : radius;
        points[i] = ImVec2(p.x + r * std::cos(a), p.y + r * std::sin(a));
    }
    c.list->AddConcavePolyFilled(points, 10, full ? hud::kGold : IM_COL32(110, 92, 120, 255));
    c.list->AddPolyline(points, 10, hud::kInk, 3.5f * c.u, ImDrawFlags_Closed);
}

void heart(const Canvas& c, const ImVec2& p, float size, bool full)
{
    ImVec2 points[24];
    for (int i = 0; i < 24; ++i) {
        const float a = 6.28318f * static_cast<float>(i) / 24.0f;
        const float s = std::sin(a);
        points[i] = ImVec2(p.x + size * s * s * s, p.y - size * (0.8125f * std::cos(a) - 0.3125f * std::cos(2.0f * a) - 0.125f * std::cos(3.0f * a) - 0.0625f * std::cos(4.0f * a)));
    }
    c.list->AddConcavePolyFilled(points, 24, full ? hud::kRed : IM_COL32(80, 62, 92, 255));
    c.list->AddPolyline(points, 24, hud::kInk, 3.5f * c.u, ImDrawFlags_Closed);
}

// The jagged balloon of a sound word.
void burst(const Canvas& c, const ImVec2& p, float rx, float ry, ImU32 color, float turn, float alpha)
{
    constexpr int kSpikes = 14;
    ImVec2 outer[2 * kSpikes], inner[2 * kSpikes];
    for (int i = 0; i < 2 * kSpikes; ++i) {
        const float a = turn + 3.14159f * static_cast<float>(i) / kSpikes;
        const float r = (i % 2 ? 0.74f : 1.0f + 0.12f * std::sin(7.0f * static_cast<float>(i)));
        outer[i] = ImVec2(p.x + (r * rx + 5.0f * c.u) * std::cos(a), p.y + (r * ry + 5.0f * c.u) * std::sin(a));
        inner[i] = ImVec2(p.x + r * rx * std::cos(a), p.y + r * ry * std::sin(a));
    }
    c.list->AddConcavePolyFilled(outer, 2 * kSpikes, hud::withAlpha(hud::kInk, alpha));
    c.list->AddConcavePolyFilled(inner, 2 * kSpikes, hud::withAlpha(color, alpha));
}

} // namespace

void ParkMode::drawHud(const GameContext& context, float width, float height)
{
    const Canvas c(m_view, width, height);
    m_aspect = width / height;
    switch (m_phase) {
    case Phase::Opening:
        drawPopups(c);
        m_opening.drawHud(c);
        break;
    case Phase::Map: {
        const int first = c.list->VtxBuffer.Size;
        drawMap(c);
        if (m_unfolds && m_phaseTime < 0.5f)
            c.transform(first, {0.0f, 0.0f}, {0.0f, 0.0f}, 1.0f, m_phaseTime / 0.5f);
        break;
    }
    case Phase::Travel:
        drawTravel(c);
        drawPopups(c);
        break;
    case Phase::Card:
        drawRideStatus(c);
        drawCard(c);
        break;
    case Phase::Ride: {
        const Attraction& ride = *m_rides[static_cast<size_t>(m_ride)];
        drawPopups(c);
        ride.drawHud(c, stageOf(context, m_ride));
        drawRideStatus(c);
        if (ride.hidesPointer() && !m_paused)
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        break;
    }
    case Phase::Restored:
        drawRestored(c);
        break;
    case Phase::Lost:
        drawLost(c);
        break;
    case Phase::HandOver:
        drawHandOver(c);
        break;
    case Phase::Battle:
        m_battle.drawHud(c, m_view, width, height, m_paused);
        drawPopups(c);
        if (fromGun())
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        break;
    case Phase::Finale:
        drawFinale(c);
        break;
    }
    if (m_paused)
        drawPause(c);
}

void ParkMode::drawPopups(const Canvas& c) const
{
    for (const Popup& p : m_popups) {
        const hud::ScreenPoint at = c.project(p.where);
        if (!at.visible)
            continue;
        const float t = p.age / 1.1f;
        const float alpha = std::min(3.0f * (1.0f - t), 1.0f);
        if (!p.star) {
            c.text(at.position.x, at.position.y - (30.0f + 50.0f * t) * c.u, 28.0f * p.size * c.u, p.color, p.text.c_str(), Canvas::Align::Center, alpha);
            continue;
        }
        const float grow = hud::easeOutBack(std::min(p.age / 0.14f, 1.0f)) * p.size;
        const float size = 58.0f * grow * c.u;
        const ImVec2 extent = c.measure(p.text.c_str(), size);
        const float half = 0.8f * extent.x + 30.0f * c.u; // stays in the picture, below hearts and score
        const ImVec2 middle(half < 0.5f * c.width ? std::clamp(at.position.x, half, c.width - half) : 0.5f * c.width, std::clamp(at.position.y, 150.0f * c.u, c.height - 80.0f * c.u));
        burst(c, middle, 0.72f * extent.x + 26.0f * c.u, 0.85f * size, hud::kPaper, p.turn, alpha);
        c.text(middle.x, middle.y - 0.5f * size, size, p.color, p.text.c_str(), Canvas::Align::Center, alpha);
    }
}

void ParkMode::drawMap(const Canvas& c)
{
    const float u = c.u;
    if (!m_route.points.empty() && !m_chosen.empty()) { // the pen line over the new railway
        const float shown = std::min(m_phaseTime * 2.0f, 1.0f);
        std::vector<ImVec2> line;
        Track track;
        track.setCurveType(CurveType::BSpline);
        track.setPoints(m_route.points);
        const int count = 160;
        for (int i = 0; i <= static_cast<int>(shown * count); ++i) {
            const hud::ScreenPoint p = c.project(track.frameAt(m_route.start + track.length() * static_cast<float>(i % count) / count).position);
            line.push_back(p.position);
        }
        c.list->AddPolyline(line.data(), static_cast<int>(line.size()), hud::kInk, 9.0f * u);
        c.list->AddPolyline(line.data(), static_cast<int>(line.size()), hud::kOrange, 4.5f * u);
        for (int i = 0; i < 9; ++i) { // the way it runs
            const float s = track.length() * std::fmod((static_cast<float>(i) + 0.35f * m_phaseTime) / 9.0f, 1.0f);
            const hud::ScreenPoint a = c.project(track.frameAt(m_route.start + s).position), b = c.project(track.frameAt(m_route.start + s + 4.0f).position);
            const glm::vec2 d(b.position.x - a.position.x, b.position.y - a.position.y);
            if (glm::length(d) > 0.1f)
                c.arrow(a.position, glm::normalize(d), 9.0f * u, hud::kPaper);
        }
    }

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for (int i = 0; i < kStops; ++i) {
        const RideId id = static_cast<RideId>(i);
        const Attraction& ride = *m_rides[static_cast<size_t>(i)];
        const bool open = id != RideId::Dragon || dragonOpen();
        const bool last = id == RideId::Dragon && dragonWaits();
        const hud::ScreenPoint at = c.project(glm::vec3(padOf(id)[3]) + glm::vec3(0.0f, 24.0f, 0.0f));
        const ImVec2 p(at.position.x, at.position.y - 20.0f * u);
        const auto chosen = std::find(m_chosen.begin(), m_chosen.end(), id);
        const bool over = open && std::hypot(mouse.x - p.x, mouse.y - p.y) < 34.0f * u;
        const float radius = (over ? 33.0f : 28.0f + 1.5f * std::sin(3.0f * m_phaseTime + static_cast<float>(i))) * u;
        c.list->AddCircleFilled(ImVec2(p.x + 4.0f * u, p.y + 5.0f * u), radius + 3.0f * u, hud::withAlpha(hud::kInk, 0.6f), 40);
        c.list->AddCircleFilled(p, radius + 4.0f * u, hud::kInk, 40);
        c.list->AddCircleFilled(p, radius, !open ? IM_COL32(96, 84, 108, 255) : ride.color(), 40);
        if (chosen != m_chosen.end()) {
            const char number[2] = {static_cast<char>('1' + (chosen - m_chosen.begin())), 0};
            c.text(p.x, p.y - 23.0f * u, 46.0f * u, hud::kPaper, number, Canvas::Align::Center);
        } else if (!open) {
            c.text(p.x, p.y - 20.0f * u, 40.0f * u, hud::kPaper, "?", Canvas::Align::Center);
        } else if (m_stars[static_cast<size_t>(i)] > 0) {
            for (int k = 0; k < 3; ++k)
                star(c, ImVec2(p.x + 17.0f * static_cast<float>(k - 1) * u, p.y + (k == 1 ? -4.0f : 3.0f) * u), 9.5f * u, k < m_stars[static_cast<size_t>(i)]);
        } else {
            c.text(p.x, p.y - 20.0f * u, 40.0f * u, hud::kPaper, "!", Canvas::Align::Center);
        }
        const float below = id == RideId::Dragon ? p.y - radius - 54.0f * u : p.y + radius + 7.0f * u; // above it: another ride lies close below
        c.text(p.x, below, 21.0f * u, open ? hud::kPaper : IM_COL32(170, 160, 180, 255), !open ? "RESTORE 3 RIDES" : last ? "THE LAST TRAIN" : ride.name(), Canvas::Align::Center);
        if (open)
            c.text(p.x, below + 22.0f * u, 16.0f * u, ride.color(), last ? "finish the fight" : ride.verb(), Canvas::Align::Center);
        if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().WantCaptureMouse)
            m_clicked = id;
    }

    c.text(34.0f * u, 18.0f * u, 58.0f * u, hud::kGold, "THE LOST PARK");
    c.text(38.0f * u, 80.0f * u, 21.0f * u, hud::kPaper, "Click up to three rides.");
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%d / 6 RIDES    %d POINTS", restoredCount(), m_score);
    c.text(c.width - 34.0f * u, 26.0f * u, 27.0f * u, hud::kPaper, buffer, Canvas::Align::Right);
    if (dragonOpen())
        c.text(c.width - 34.0f * u, 60.0f * u, 21.0f * u, hud::kRed, dragonWaits() ? "The dragon is wounded. Finish it!" : "The dragon can be challenged!", Canvas::Align::Right);
    const bool ready = !m_chosen.empty() && !m_route.points.empty();
    if (hud::hudButton(ready ? "ALL ABOARD! (Enter)" : "PICK A RIDE", ImVec2(0.5f * c.width - 190.0f * u, c.height - 84.0f * u), ImVec2(380.0f * u, 60.0f * u), 32.0f * u,
                       ready ? hud::kOrange : IM_COL32(150, 128, 160, 255)) ||
        ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false))
        m_go = ready;
    constexpr const char* kLevels[] = {"EASY", "NORMAL", "HARD"};
    c.text(c.width - 211.0f * u, c.height - 104.0f * u, 18.0f * u, hud::kPaper, "DIFFICULTY", Canvas::Align::Center);
    for (int i = 0; i < 3; ++i) {
        const bool chosen = m_difficulty == static_cast<Difficulty>(i);
        if (hud::hudButton(kLevels[i], ImVec2(c.width - (388.0f - 120.0f * static_cast<float>(i)) * u, c.height - 76.0f * u), ImVec2(112.0f * u, 42.0f * u), 19.0f * u, chosen ? hud::kGold : IM_COL32(150, 128, 160, 255)))
            m_difficulty = static_cast<Difficulty>(i);
    }
    if (hud::hudButton("TITLE (Esc)", ImVec2(34.0f * u, c.height - 76.0f * u), ImVec2(170.0f * u, 46.0f * u), 22.0f * u, hud::kTeal))
        m_wantsTitle = true;
    if (hud::hudButton("STORY", ImVec2(226.0f * u, c.height - 76.0f * u), ImVec2(104.0f * u, 46.0f * u), 22.0f * u, hud::kPink))
        m_film = true;
}

void ParkMode::drawTravel(const Canvas& c) const
{
    const float u = c.u;
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "NEXT: %s", m_rides[static_cast<size_t>(m_route.stops[m_nextStop].ride)]->name());
    c.text(0.5f * c.width, 22.0f * u, 38.0f * u, hud::kPaper, buffer, Canvas::Align::Center);
    std::snprintf(buffer, sizeof(buffer), "INK %d", m_bottlesTaken);
    c.text(34.0f * u, 22.0f * u, 34.0f * u, hud::kGold, buffer);
    std::snprintf(buffer, sizeof(buffer), "%d", m_score);
    c.text(c.width - 34.0f * u, 22.0f * u, 38.0f * u, hud::kPaper, buffer, Canvas::Align::Right);
    if (m_phaseTime < 7.0f)
        c.keyLine(0.5f * c.width - 0.5f * c.keyLineWidth("[A] [D] lean for the ink   [SHIFT] dash", 25.0f * u), c.height - 54.0f * u, 25.0f * u, hud::kPaper, "[A] [D] lean for the ink   [SHIFT] dash", m_phaseTime);
}

void ParkMode::drawRideStatus(const Canvas& c) const
{
    const float u = c.u;
    for (int i = 0; i < m_mostHearts; ++i)
        heart(c, ImVec2((44.0f + 42.0f * static_cast<float>(i)) * u, 42.0f * u), 17.0f * u, i < m_hearts);
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%d", m_rideScore);
    c.text(c.width - 34.0f * u, 18.0f * u, 40.0f * u, hud::kPaper, buffer, Canvas::Align::Right);
    if (m_row >= 5) {
        std::snprintf(buffer, sizeof(buffer), "%d IN A ROW  x%d", m_row, std::min(1 + m_row / 5, 5));
        c.text(c.width - 34.0f * u, 60.0f * u, 22.0f * u, hud::kGold, buffer, Canvas::Align::Right);
    }
    for (int i = 0; i < 3; ++i) { // the rounds
        const ImVec2 p((44.0f + 26.0f * static_cast<float>(i)) * u, 78.0f * u);
        c.list->AddCircleFilled(p, 9.0f * u, hud::kInk, 20);
        c.list->AddCircleFilled(p, 6.0f * u, i < m_round ? hud::kGold : i == m_round ? hud::kPaper : IM_COL32(90, 74, 104, 255), 20);
    }
}

// Slides in from the left, waits and leaves to the right.
void ParkMode::drawCard(const Canvas& c) const
{
    const float u = c.u;
    const Attraction& ride = *m_rides[static_cast<size_t>(m_ride)];
    const Round round = ride.rounds()[static_cast<size_t>(m_round)];
    const float in = hud::easeOutBack(std::min(m_phaseTime / 0.35f, 1.0f));
    const float out = std::max((m_phaseTime - 2.85f) / 0.35f, 0.0f);
    const float x = (in - 1.0f + out * out) * c.width;
    const float y = 0.33f * c.height, h = 190.0f * u;
    c.slab(x - 60.0f * u, y - 7.0f * u, c.width + 120.0f * u, h + 14.0f * u, hud::kInk);
    c.slab(x - 60.0f * u, y, c.width + 120.0f * u, h, ride.color());
    for (int row = 0; row < 5; ++row) { // dots that fade towards the middle
        for (int k = 0; k < 16; ++k)
            c.list->AddCircleFilled(ImVec2(x + (12.0f + 24.0f * static_cast<float>(k) + (row % 2 ? 12.0f : 0.0f)) * u, y + (20.0f + 38.0f * static_cast<float>(row)) * u),
                                    (9.0f - 0.55f * static_cast<float>(k)) * u, hud::withAlpha(hud::kInk, 0.28f), 14);
    }
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%s   ROUND %d", ride.name(), m_round + 1);
    c.text(x + 0.5f * c.width, y + 14.0f * u, 27.0f * u, hud::kPaper, buffer, Canvas::Align::Center);
    c.text(x + 0.5f * c.width, y + 44.0f * u, 76.0f * u, hud::kPaper, round.name, Canvas::Align::Center);
    const float width = c.keyLineWidth(round.how, 27.0f * u);
    c.keyLine(x + 0.5f * (c.width - width), y + 152.0f * u, 27.0f * u, hud::kPaper, round.how, m_phaseTime);
}

void ParkMode::drawRestored(const Canvas& c)
{
    const float u = c.u;
    const Attraction& ride = *m_rides[static_cast<size_t>(m_ride)];
    const float in = hud::easeOutBack(std::min(std::max(m_phaseTime - 0.6f, 0.0f) / 0.35f, 1.0f));
    if (m_phaseTime < 0.6f)
        return;
    c.text(46.0f * u, 40.0f * u, 70.0f * in * u, hud::kGold, "BACK IN COLOUR!");
    c.text(50.0f * u, 118.0f * u, 32.0f * u, hud::kPaper, ride.name());
    const int stars = m_stars[static_cast<size_t>(m_ride)];
    for (int i = 0; i < 3; ++i) {
        const float t = std::min(std::max(m_phaseTime - 1.0f - 0.35f * static_cast<float>(i), 0.0f) / 0.3f, 1.0f);
        if (t > 0.0f)
            star(c, ImVec2((98.0f + 104.0f * static_cast<float>(i)) * u, (218.0f + (i == 1 ? -10.0f : 0.0f)) * u), 46.0f * hud::easeOutBack(t) * u, i < stars, 1.2f * (1.0f - t));
    }
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "+%d", m_rideScore);
    c.text(50.0f * u, 276.0f * u, 44.0f * u, hud::kPaper, buffer);
    if (m_phaseTime < 1.6f)
        return;
    const bool last = m_single || m_nextStop + 1 >= m_route.stops.size();
    if (hud::hudButton(last ? "TO THE MAP (Space)" : "ON WE GO! (Space)", ImVec2(46.0f * u, c.height - 92.0f * u), ImVec2(360.0f * u, 58.0f * u), 29.0f * u, hud::kOrange))
        m_onwards = true;
    if (hud::hudButton("AGAIN (R)", ImVec2(440.0f * u, c.height - 86.0f * u), ImVec2(150.0f * u, 46.0f * u), 22.0f * u, hud::kTeal) || ImGui::IsKeyPressed(ImGuiKey_R, false))
        m_again = true;
}

const char* ParkMode::advice() const
{
    if (m_phase == Phase::Opening)
        return "[SPACE] skip the film";
    if (m_inBattle) {
        constexpr const char* kAdvice[] = {"[MOUSE] shoot into the open mouth: 5 times the damage", "[SPACE] call a ride as soon as its bar is full", "[SHIFT] dash out from under the ink bombs",
                                           "[DRAG] pull the glowing point back before the train comes"};
        return kAdvice[static_cast<size_t>(std::max(losses(), 0)) % 4];
    }
    if (m_phase == Phase::Travel)
        return "[A] [D] lean for the ink   [SHIFT] dash";
    return m_rides[static_cast<size_t>(m_ride)]->rounds()[static_cast<size_t>(std::min(m_round, 2))].how;
}

// The dragon has fled from its ride: what comes now.
void ParkMode::drawHandOver(const Canvas& c) const
{
    const float u = c.u, t = m_phaseTime;
    const float in = hud::easeOutBack(std::min(t / 0.4f, 1.0f));
    const float x = (in - 1.0f) * c.width, y = 0.2f * c.height, h = 236.0f * u;
    c.slab(x - 70.0f * u, y - 8.0f * u, c.width + 140.0f * u, h + 16.0f * u, hud::kInk);
    c.slab(x - 70.0f * u, y, c.width + 140.0f * u, h, hud::kRed);
    for (int row = 0; row < 6; ++row) {
        for (int k = 0; k < 18; ++k)
            c.list->AddCircleFilled(ImVec2(x + c.width - (12.0f + 24.0f * static_cast<float>(k) + (row % 2 ? 12.0f : 0.0f)) * u, y + (20.0f + 39.0f * static_cast<float>(row)) * u), (9.0f - 0.5f * static_cast<float>(k)) * u,
                                    hud::withAlpha(hud::kInk, 0.28f), 14);
    }
    c.text(x + 0.5f * c.width, y + 14.0f * u, 27.0f * u, hud::kPaper, "The dragon is wounded and wants to tear up the railway!", Canvas::Align::Center);
    if (t > 0.5f)
        c.text(0.5f * c.width, y + 48.0f * u, 104.0f * hud::easeOutBack(std::min((t - 0.5f) / 0.3f, 1.0f)) * u, hud::kGold, "THE LAST TRAIN", Canvas::Align::Center);
    const char* how = "[MOUSE] shoot its open mouth   [SHIFT] dash   [SPACE] call a ride";
    c.keyLine(x + 0.5f * (c.width - c.keyLineWidth(how, 27.0f * u)), y + 194.0f * u, 27.0f * u, hud::kPaper, how, t);
}

void ParkMode::drawLost(const Canvas& c)
{
    const float u = c.u;
    c.list->AddRectFilled(ImVec2(0, 0), ImVec2(c.width, c.height), IM_COL32(28, 12, 40, 120));
    c.text(0.5f * c.width, 0.26f * c.height, 96.0f * hud::easeOutBack(std::min(m_phaseTime / 0.3f, 1.0f)) * u, hud::kRed, !m_inBattle ? "OUT OF INK!" : m_battle.escaped() ? "IT GOT AWAY!" : "TRAIN LOST!", Canvas::Align::Center);
    c.text(0.5f * c.width, 0.26f * c.height + 104.0f * u, 27.0f * u, hud::kPaper, m_inBattle ? "The dragon is still out there, and it is hurt." : "The ride stays grey. One more try?", Canvas::Align::Center);
    c.keyLine(0.5f * (c.width - c.keyLineWidth(advice(), 26.0f * u)), 0.26f * c.height + 168.0f * u, 26.0f * u, hud::kGold, advice(), m_phaseTime);
    if (losses() >= 2)
        c.text(0.5f * c.width, 0.26f * c.height + 194.0f * u, 24.0f * u, hud::kPink, m_inBattle ? "The next train has thicker plates: a third more health." : "The next try comes with one extra heart.", Canvas::Align::Center);
    if (hud::hudButton("TRY AGAIN (Space)", ImVec2(0.5f * c.width - 180.0f * u, 0.58f * c.height), ImVec2(360.0f * u, 60.0f * u), 30.0f * u, hud::kOrange))
        m_again = true;
    if (hud::hudButton("LEAVE IT", ImVec2(0.5f * c.width - 110.0f * u, 0.58f * c.height + 78.0f * u), ImVec2(220.0f * u, 46.0f * u), 22.0f * u, hud::kTeal))
        m_onwards = true;
    if (m_difficulty == Difficulty::Easy)
        return;
    const bool hard = m_difficulty == Difficulty::Hard;
    if (hud::hudButton(hard ? "TRY ON NORMAL (E)" : "TRY ON EASY (E)", ImVec2(0.5f * c.width - 150.0f * u, 0.58f * c.height + 142.0f * u), ImVec2(300.0f * u, 46.0f * u), 22.0f * u, hud::kPink)
        || ImGui::IsKeyPressed(ImGuiKey_E, false)) {
        m_difficulty = hard ? Difficulty::Normal : Difficulty::Easy;
        m_again = true;
    }
}

void ParkMode::drawFinale(const Canvas& c)
{
    const float u = c.u;
    int stars = 0;
    for (const int s : m_stars)
        stars += s;
    c.text(0.5f * c.width, 40.0f * u, 92.0f * hud::easeOutBack(std::min(m_phaseTime / 0.5f, 1.0f)) * u, hud::kGold, "THE PARK IS OPEN!", Canvas::Align::Center);
    if (m_phaseTime < 1.5f)
        return;
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%d OF 21 STARS     %d POINTS", stars, m_score);
    c.text(0.5f * c.width, 144.0f * u, 36.0f * u, hud::kPaper, buffer, Canvas::Align::Center);
    c.text(0.5f * c.width, 188.0f * u, 26.0f * u, hud::kPink, stars >= 20 ? "LEGEND OF THE SEA" : stars >= 15 ? "MASTER OF THE PARK" : stars >= 9 ? "HERO OF THE RAILS" : "BRAVE CONDUCTOR", Canvas::Align::Center);
    if (hud::hudButton("TO THE MAP (Space)", ImVec2(0.5f * c.width - 180.0f * u, c.height - 92.0f * u), ImVec2(360.0f * u, 58.0f * u), 29.0f * u, hud::kOrange))
        m_onwards = true;
}

void ParkMode::drawPause(const Canvas& c)
{
    const float u = c.u;
    c.list->AddRectFilled(ImVec2(0, 0), ImVec2(c.width, c.height), IM_COL32(28, 12, 40, 150));
    c.text(0.5f * c.width, 0.2f * c.height, 96.0f * u, hud::kPaper, "PAUSED", Canvas::Align::Center);
    c.keyLine(0.5f * (c.width - c.keyLineWidth(advice(), 26.0f * u)), 0.2f * c.height + 138.0f * u, 26.0f * u, hud::kPaper, advice(), m_phaseTime);
    const auto button = [&](const char* label, float y, ImU32 color) {
        return hud::hudButton(label, ImVec2(0.5f * c.width - 150.0f * u, 0.5f * c.height + y * u), ImVec2(300.0f * u, 56.0f * u), 25.0f * u, color);
    };
    if (button("RESUME (Esc)", 0.0f, hud::kGold))
        m_paused = false;
    if (button("TO THE MAP", 72.0f, hud::kOrange))
        m_toMap = true;
    if (button("TITLE", 144.0f, hud::kTeal))
        m_wantsTitle = true;
}
