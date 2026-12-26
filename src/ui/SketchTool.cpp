#include "ui/SketchTool.h"

#include "core/Models.h"
#include "game/HudCanvas.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>

using namespace hud;

namespace {

constexpr float kFlow = 0.55f; // seconds until the ink lies where the track is
constexpr float kPop = 0.35f;  // then until all control points are there
constexpr float kFade = 0.7f;  // of a line that was refused
constexpr float kMostInk = 4000.0f; // units; then the pen is empty, which is as good as lifting it
constexpr float kLeastLoop = 90.0f; // shorter lines are not closed yet

constexpr ImU32 kSheen = IM_COL32(112, 74, 140, 255);

float smooth(float x)
{
    return glm::smoothstep(0.0f, 1.0f, x);
}

// The islands without any track, and their lighthouses.
sketch::Map mapOf(const World& world)
{
    struct Land {
        glm::vec2 middle{0.0f};
        float base = 0.0f;
        models::Island island;
    };
    const auto lands = std::make_shared<std::vector<Land>>();
    sketch::Map map;
    for (const IslandSite& site : world.sites) {
        const glm::vec2 middle(site.position.x, site.position.z);
        lands->push_back({middle, site.position.y, models::island(site.params)});
        lands->back().island.mesh = MeshData();
        if (site.lighthouseHeight > 0.0f)
            map.towers.push_back({middle, 9.0f + 0.2f * site.lighthouseHeight});
    }
    map.height = [lands](const glm::vec2& p) {
        constexpr float kSeaFloor = -18.0f;
        float highest = kSeaFloor;
        for (const Land& land : *lands) {
            const glm::vec2 d = p - land.middle;
            if (glm::length(d) < land.island.reach)
                highest = std::max(highest, land.base + land.island.height(d.x, d.y));
        }
        return highest;
    };
    return map;
}

ImVec2 onScreen(const Canvas& c, const glm::vec2& place)
{
    return c.project({place.x, 0.0f, place.y}).position;
}

// A point on the way of the brush, in pixels.
struct Spot {
    ImVec2 at;
    float radius = 0.0f;
    glm::vec2 side{0.0f}; // unit vector across the line
    float way = 0.0f;     // from its beginning
};

// Goes along a line in steps so short that round spots close up to a stroke.
void alongLine(const std::vector<ImVec2>& line, const std::vector<float>& radii, bool closed, const std::function<void(const Spot&)>& visit)
{
    const size_t n = line.size();
    float way = 0.0f, next = 0.0f;
    for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
        const size_t j = (i + 1) % n;
        const glm::vec2 a(line[i].x, line[i].y), b(line[j].x, line[j].y);
        const float length = glm::distance(a, b);
        if (length < 1e-3f)
            continue;
        const glm::vec2 along = (b - a) / length;
        while (next <= way + length) {
            const float t = (next - way) / length;
            const glm::vec2 p = glm::mix(a, b, t);
            const float radius = glm::mix(radii[i], radii[j], t);
            visit({ImVec2(p.x, p.y), radius, {-along.y, along.x}, next});
            next += std::max(0.4f * radius, 1.0f);
        }
        way += length;
    }
}

// How ink looks: a light edge that sets it off from the sea, the ink itself, and a sheen where the hairs of the brush part.
struct Look {
    ImU32 edge = kPaper;
    ImU32 ink = kInk;
    float edgeWidth = 0.0f; // pixels
    float core = 0.0f;      // 0..1: a light line comes out in the middle, as in the plan of the track
    float drops = 0.0f;     // 0..1
};

void brush(const Canvas& c, const std::vector<ImVec2>& line, const std::vector<float>& radii, bool closed, const Look& look)
{
    const auto dot = [&](const ImVec2& p, float r, ImU32 color) { c.list->AddCircleFilled(p, r, color, r > 7.0f ? 16 : 12); };
    // Drops beside the line, always at the same places.
    const auto drops = [&](float grow, ImU32 color) {
        constexpr float kEvery = 46.0f;
        int number = 0;
        alongLine(line, radii, closed, [&](const Spot& s) {
            if (s.way < kEvery * c.u * static_cast<float>(number + 1))
                return;
            ++number;
            const float random = std::fmod(0.618034f * static_cast<float>(number), 1.0f);
            const float other = std::fmod(0.754878f * static_cast<float>(number), 1.0f);
            if (random > 0.62f)
                return;
            const float away = (random > 0.31f ? 1.0f : -1.0f) * (s.radius + (5.0f + 9.0f * other) * c.u);
            dot(ImVec2(s.at.x + away * s.side.x, s.at.y + away * s.side.y), look.drops * (1.3f + 2.2f * (1.0f - other)) * c.u + grow, color);
        });
    };
    if (look.edgeWidth > 0.3f) {
        alongLine(line, radii, closed, [&](const Spot& s) { dot(s.at, s.radius + look.edgeWidth, look.edge); });
        if (look.drops > 0.0f)
            drops(0.5f * look.edgeWidth, look.edge);
    }
    alongLine(line, radii, closed, [&](const Spot& s) { dot(s.at, s.radius, look.ink); });
    if (look.drops > 0.0f)
        drops(0.0f, look.ink);
    if (look.core > 0.0f) {
        alongLine(line, radii, closed, [&](const Spot& s) { dot(s.at, 0.5f * look.core * s.radius, kPaper); });
    } else {
        alongLine(line, radii, closed, [&](const Spot& s) {
            const float hair = std::sin(0.021f * s.way / c.u) + 0.6f * std::sin(0.053f * s.way / c.u);
            if (hair > 0.15f)
                dot(ImVec2(s.at.x + 0.42f * s.radius * s.side.x, s.at.y + 0.42f * s.radius * s.side.y), std::min(0.16f * s.radius * hair, 1.2f * c.u), kSheen);
        });
    }
}

// A dashed line that walks towards the beginning.
void dashes(const Canvas& c, const std::vector<ImVec2>& line, float time)
{
    constexpr float kDash = 16.0f, kGap = 13.0f, kSpeed = 34.0f;
    const std::vector<float> radii(line.size(), 2.7f * c.u);
    for (const bool edge : {true, false}) {
        alongLine(line, radii, false, [&](const Spot& s) {
            const float at = std::fmod(s.way / c.u - kSpeed * time, kDash + kGap);
            if ((at < 0.0f ? at + kDash + kGap : at) < kDash)
                c.list->AddCircleFilled(s.at, edge ? s.radius + 2.2f * c.u : s.radius, edge ? kPaper : kInk, 10);
        });
    }
}

// Paper over the map, with the dots of a printed picture around it.
void veil(const Canvas& c, float amount)
{
    if (amount <= 0.0f)
        return;
    c.list->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(c.width, c.height), withAlpha(kPaper, 0.42f * amount));
    const float cell = 17.0f * c.u;
    const float rim = 84.0f * c.u;
    int row = 0;
    for (float y = 0.0f; y < c.height + cell; y += 0.5f * cell, ++row) {
        for (float x = row % 2 ? 0.5f * cell : 0.0f; x < c.width + cell; x += cell) {
            const float inside = std::min(std::min(x, c.width - x), std::min(y, c.height - y));
            const float size = 0.62f * cell * (1.0f - std::max(inside, 0.0f) / rim);
            if (size * amount > 0.7f)
                c.list->AddCircleFilled(ImVec2(x, y), size * amount, withAlpha(kPaper, 0.9f), 12);
        }
    }
}

// A line of words on a plate at the lower edge, beside what is covered.
void plate(const Canvas& c, float covered, ImU32 frame, const char* words, float time)
{
    const float pad = 24.0f * c.u, line = 3.5f * c.u;
    const float room = c.width - covered - 2.0f * pad - 32.0f * c.u;
    const float usual = 30.0f * c.u;
    const float size = usual * std::min(room / c.keyLineWidth(words, usual), 1.0f);
    const float w = c.keyLineWidth(words, size) + 2.0f * pad, h = 2.3f * size;
    const float x = 0.5f * (covered + c.width - w), y = c.height - 30.0f * c.u - h;
    c.slab(x - 5.0f * c.u, y - 5.0f * c.u, w + 10.0f * c.u, h + 10.0f * c.u, kInk);
    c.slab(x, y, w, h, frame);
    c.slab(x + line, y + line, w - 2.0f * line, h - 2.0f * line, IM_COL32(58, 32, 76, 255));
    c.keyLine(x + pad, y + 0.5f * h - 2.0f * c.u, size, kPaper, words, time);
}

std::string capitals(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char letter) { return static_cast<char>(std::toupper(letter)); });
    return text;
}

} // namespace

void SketchTool::start(const World& world)
{
    if (!m_map)
        m_map = mapOf(world);
    cancel();
    m_phase = Phase::Waiting;
    m_now = m_since = world.time;
}

void SketchTool::cancel()
{
    stop();
    m_message.clear();
}

void SketchTool::stop()
{
    m_phase = Phase::Off;
    m_finished = false;
    m_ink.clear();
    m_refused.clear();
    m_goal.clear();
    m_closing = {};
}

bool SketchTool::update(World& world, const Ray& ray, bool down)
{
    m_now = world.time;
    if (flowing()) {
        if (age() >= kFlow + kPop) {
            stop();
            m_finished = true;
        }
        return false;
    }
    if (const auto t = intersectPlane(ray, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f))) {
        const glm::vec3 p = ray.at(*t);
        m_pen = glm::clamp(glm::vec2(p.x, p.z), glm::vec2(-sketch::kReach), glm::vec2(sketch::kReach));
    }
    if (!down)
        return m_phase == Phase::Drawing && finish(world);
    if (m_phase == Phase::Waiting) {
        m_phase = Phase::Drawing;
        m_since = m_inkTime = m_now;
        m_length = 0.0f;
        m_message.clear();
        m_ink.assign(1, {m_pen, 1.0f});
    }
    addPoint(m_now);
    return m_length > kMostInk && finish(world);
}

void SketchTool::addPoint(float time)
{
    constexpr float kStep = 1.0f; // units, about two pixels
    const float step = glm::distance(m_pen, m_ink.back().place);
    if (step < kStep)
        return;
    const float speed = step / std::max(time - m_inkTime, 1.0f / 240.0f);
    const float width = glm::mix(1.25f, 0.75f, glm::smoothstep(60.0f, 420.0f, speed));
    m_ink.push_back({m_pen, glm::mix(m_ink.back().width, width, 0.25f)});
    m_inkTime = time;
    m_length += step;
    previewClosing();
}

void SketchTool::previewClosing()
{
    m_closing = {};
    if (m_length < kLeastLoop)
        return;
    sketch::Line line;
    for (const InkPoint& p : m_ink)
        line.push_back(p.place);
    m_closing = sketch::closed(sketch::cleaned(line));
}

// The pen has been lifted.
bool SketchTool::finish(World& world)
{
    sketch::Line line;
    for (const InkPoint& p : m_ink)
        line.push_back(p.place);
    const sketch::Result result = sketch::trackAlong(line, *m_map);
    m_message = result.message;
    m_since = m_messageAt = m_now;
    if (result.points.empty()) {
        m_refused = std::move(m_ink);
        m_refusedAt = m_now;
        m_ink.clear();
        m_closing = {};
        m_phase = Phase::Waiting;
        return false;
    }
    Track& track = world.track;
    track.setCurveType(CurveType::BSpline);
    track.setPoints(result.points);
    prepareFlow(track);
    m_phase = Phase::Flowing;

    // The train goes on where the pen was.
    float place = 0.0f, nearest = std::numeric_limits<float>::max();
    for (float s = 0.0f; s < track.length(); s += 2.0f) {
        const glm::vec3 p = track.frameAt(s).position;
        const float distance = glm::distance(glm::vec2(p.x, p.z), m_pen);
        if (distance < nearest) {
            nearest = distance;
            place = s;
        }
    }
    world.train.relabel(track, place);
    world.train.running = true;
    return true;
}

// Every point of the closed ink gets a place on the track: both go round at even distances, from the
// beginnings and in the directions that match best.
void SketchTool::prepareFlow(const Track& track)
{
    constexpr size_t kPoints = 220;
    sketch::Line loop = m_closing.drawn;
    loop.insert(loop.end(), m_closing.added.begin(), m_closing.added.end());
    if (loop.empty())
        for (const InkPoint& p : m_ink)
            loop.push_back(p.place);
    Ink ink;
    const float step = sketch::lengthOf(loop, true) / static_cast<float>(kPoints);
    float way = 0.0f;
    size_t from = 0; // of the drawn line, for its width
    for (size_t i = 0; i < loop.size(); ++i) {
        const glm::vec2& a = loop[i];
        const glm::vec2& b = loop[(i + 1) % loop.size()];
        const float piece = glm::distance(a, b);
        for (float next = step * static_cast<float>(ink.size()); next < way + piece && ink.size() < kPoints; next = step * static_cast<float>(ink.size())) {
            const glm::vec2 p = glm::mix(a, b, (next - way) / piece);
            while (from + 1 < m_ink.size() && glm::distance(m_ink[from + 1].place, p) <= glm::distance(m_ink[from].place, p))
                ++from;
            ink.push_back({p, m_ink[from].width});
        }
        way += piece;
    }
    m_ink = std::move(ink);

    const size_t n = m_ink.size();
    std::vector<glm::vec2> goals;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 p = track.frameAt(track.length() * static_cast<float>(i) / static_cast<float>(n)).position;
        goals.push_back({p.x, p.z});
    }
    float least = std::numeric_limits<float>::max();
    for (const bool back : {false, true}) {
        for (size_t first = 0; first < n; ++first) {
            const auto goal = [&](size_t i) { return goals[(back ? first + n - i : first + i) % n]; };
            float sum = 0.0f;
            for (size_t i = 0; i < n; i += 4)
                sum += glm::distance(m_ink[i].place, goal(i));
            if (sum >= least)
                continue;
            least = sum;
            m_goal.clear();
            for (size_t i = 0; i < n; ++i)
                m_goal.push_back(goal(i));
        }
    }
}

bool SketchTool::hidesTrack() const
{
    return active() && (m_phase != Phase::Flowing || age() < kFlow);
}

float SketchTool::pointsShown() const
{
    return flowing() ? glm::clamp((age() - kFlow) / kPop, 0.0f, 1.0f) : 1.0f;
}

void SketchTool::draw(const PassView& view, const glm::vec2& size, float covered, bool words) const
{
    const Canvas c(view, size.x, size.y);
    veil(c, flowing() ? 1.0f - smooth(age() / kFlow) : m_phase == Phase::Waiting ? smooth(age() / 0.25f) : 1.0f);

    const float thick = 5.6f * c.u; // radius
    const auto drawInk = [&](const Ink& ink, const Look& look) {
        std::vector<ImVec2> line;
        std::vector<float> radii;
        for (const InkPoint& p : ink) {
            line.push_back(onScreen(c, p.place));
            radii.push_back(thick * p.width);
        }
        brush(c, line, radii, false, look);
    };
    const float gone = (m_now - m_refusedAt) / kFade;
    if (!m_refused.empty() && gone < 1.0f)
        drawInk(m_refused, {withAlpha(kPaper, 0.2f * (1.0f - gone)), withAlpha(kRed, 0.3f * (1.0f - gone)), 0.0f, 0.0f, 0.0f});

    if (m_phase == Phase::Drawing) {
        const ImVec2 start = onScreen(c, m_ink.front().place);
        const float around = glm::distance(glm::vec2(start.x, start.y), glm::vec2(c.project({m_ink.front().place.x + sketch::kSnap, 0.0f, m_ink.front().place.y}).position.x, start.y));
        const bool near = m_length > 3.0f * sketch::kSnap && glm::distance(m_pen, m_ink.front().place) < sketch::kSnap;
        const float ring = around * (near ? 1.08f + 0.05f * std::sin(12.0f * m_now) : 1.0f);
        c.list->AddCircleFilled(start, ring, withAlpha(near ? kGold : kPaper, near ? 0.75f : 0.35f), 40);
        c.list->AddCircle(start, ring, kInk, 40, 7.5f * c.u);
        c.list->AddCircle(start, ring, kGold, 40, 4.0f * c.u);
        if (m_closing.added.size() > 1 && !near) {
            std::vector<ImVec2> way;
            for (const glm::vec2& p : m_closing.added)
                way.push_back(onScreen(c, p));
            dashes(c, way, m_now);
        }
        drawInk(m_ink, {kPaper, kInk, 2.6f * c.u, 0.0f, 1.0f});
        const ImVec2 pen = onScreen(c, m_pen);
        c.list->AddCircleFilled(pen, 1.45f * thick, kInk, 24);
        c.list->AddCircleFilled(pen, 0.75f * thick, near ? kGold : kOrange, 20);
        if (near && words) {
            constexpr const char* kLetGo = "LET GO!";
            const float letters = 30.0f * c.u, half = 0.5f * c.measure(kLetGo, letters).x + 12.0f * c.u;
            const float above = start.y - ring - 1.5f * letters;
            c.text(glm::clamp(start.x, covered + half, size.x - half), above > 0.0f ? above : start.y + ring + 0.3f * letters, letters, kGold, kLetGo, Canvas::Align::Center);
        }
    }
    if (flowing() && age() < kFlow) {
        // The first points leave first. The brush gets thinner until it is the line of the plan.
        const float t = age() / kFlow;
        const float lean = std::max(size.y / 900.0f, 1.0f);
        std::vector<ImVec2> line;
        std::vector<float> radii;
        for (size_t i = 0; i < m_ink.size(); ++i) {
            constexpr float kLag = 0.35f;
            const float late = kLag * static_cast<float>(i) / static_cast<float>(m_ink.size());
            const float x = easeOutBack((t - late) / (1.0f - kLag));
            line.push_back(onScreen(c, glm::mix(m_ink[i].place, m_goal[i], x)));
            radii.push_back(glm::mix(thick * m_ink[i].width, 3.5f * lean, smooth(t)));
        }
        brush(c, line, radii, true, {kPaper, kInk, 2.6f * c.u * (1.0f - smooth(1.4f * t)), smooth(1.6f * t - 0.6f), std::max(1.0f - 3.0f * t, 0.0f)});
    }
    if (words && !flowing() && !showsMessage(m_now))
        plate(c, covered, kGold, "[DRAG] DRAW A LOOP   [ESC] CANCEL", m_phase == Phase::Waiting ? age() : 0.0f);
}

bool SketchTool::showsMessage(float time) const
{
    constexpr float kLong = 5.0f;
    return !m_message.empty() && time >= m_messageAt && time < m_messageAt + kLong;
}

void SketchTool::drawMessage(const PassView& view, const glm::vec2& size, float covered, float time) const
{
    if (showsMessage(time))
        plate(Canvas(view, size.x, size.y), covered, kOrange, capitals(m_message).c_str(), 0.0f);
}
