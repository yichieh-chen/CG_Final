#include "game/HintPlate.h"

#include "game/HudCanvas.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace hud;

namespace {

constexpr float kHeight = 92.0f; // sizes in units of the canvas
constexpr float kTextSize = 36.0f;
constexpr float kSpace = 26.0f;
constexpr float kRing = 16.0f; // radius
constexpr float kFromBottom = 30.0f;
constexpr float kFromLeft = 356.0f; // room for the bars of the train
constexpr float kFromRight = 52.0f; // room for the tick, which stands out

ImU32 colorOf(Hints::Ring ring)
{
    switch (ring) {
    case Hints::Ring::Danger: return kRed;
    case Hints::Ring::WeakSpot: return kGold;
    case Hints::Ring::Point: return kTeal;
    case Hints::Ring::Heart: return kOrange;
    case Hints::Ring::None: break;
    }
    return 0;
}

// Lands on the plate like a stamp.
void drawTick(const Canvas& c, const ImVec2& p, float radius, float t)
{
    const float r = radius * (1.0f + 0.9f * std::max(1.0f - t / 0.15f, 0.0f));
    c.list->AddCircleFilled(p, 1.12f * r, kInk, 40);
    c.list->AddCircleFilled(p, r, kTeal, 40);
    const ImVec2 line[] = {{p.x - 0.48f * r, p.y + 0.02f * r}, {p.x - 0.12f * r, p.y + 0.38f * r}, {p.x + 0.52f * r, p.y - 0.4f * r}};
    c.list->AddPolyline(line, 3, kInk, ImDrawFlags_None, 0.24f * r);
}

// What the player looks at, in the picture.
std::vector<ImVec2> importantPoints(const Canvas& c, const SeaTrainHud::State& state)
{
    std::vector<ImVec2> points;
    const auto add = [&](const glm::vec3& world) {
        const ScreenPoint p = c.project(world);
        if (p.visible)
            points.push_back(p.position);
    };
    add(state.view.eye + 100.0f * state.aimDirection);
    for (const SeaTrainRules::Treasure& treasure : state.rules.treasures()) {
        if (!treasure.onRails) // the train collects those by itself
            add(treasure.position);
    }
    for (const Bonuses::Item& bonus : state.rules.bonuses().items())
        add(bonus.center());
    for (const SeaTrainRules::Monster& monster : state.rules.monsters())
        add(monster.center());
    for (const SeaTrainRules::Projectile& ink : state.rules.ink())
        add(ink.motion.position);
    for (const ballistics::Motion& threat : state.rules.threats())
        add(threat.position);
    for (const FishSchool& school : state.rules.schools()) {
        for (const FishSchool::Fish& fish : school.fish())
            add(fish.motion.position);
    }
    if (state.bossHint)
        add(*state.bossHint);
    return points;
}

float distanceToBox(const ImVec2& p, const ImVec2& corner, const ImVec2& size)
{
    const float dx = std::max({corner.x - p.x, p.x - corner.x - size.x, 0.0f});
    const float dy = std::max({corner.y - p.y, p.y - corner.y - size.y, 0.0f});
    return std::sqrt(dx * dx + dy * dy);
}

} // namespace

void drawHint(const Canvas& c, const Hints::Shown& hint, const SeaTrainHud::State& state)
{
    const Hints::Lesson& lesson = Hints::lesson(hint.kind);
    const ImU32 ring = colorOf(lesson.ring);
    const bool done = hint.doneFor > 0.0f;
    float u = c.u;
    const float room = c.width - (kFromLeft + kFromRight) * u;
    const auto widthNow = [&] { return c.keyLineWidth(lesson.words, kTextSize * u) + (2.0f * kSpace + (ring ? kSpace + 2.0f * kRing : 0.0f)) * u; };
    u *= std::min(room / widthNow(), 1.0f); // smaller lettering where a line does not fit
    const float w = widthNow();
    const float h = kHeight * u;
    const float x = std::max(0.5f * (c.width - w), kFromLeft * c.u);
    const float y = c.height - kFromBottom * u - h;
    const float middle = y + 0.5f * h;
    const float line = 3.5f * u;
    const ImU32 frame = done ? kTeal : kGold;
    const int first = c.list->VtxBuffer.Size;

    c.slab(x - 5.0f * u, y - 5.0f * u, w + 10.0f * u, h + 10.0f * u, kInk);
    c.slab(x, y, w, h, frame);
    c.slab(x + line, y + line, w - 2.0f * line, h - 2.0f * line, IM_COL32(58, 32, 76, 255));
    if (hint.progress > 0.0f) // along the lower edge, which lies further to the left
        c.slab(x + line - kSlant * (0.5f * h - 2.0f * line), y + h - 3.0f * line, hint.progress * (w - 2.0f * line), 2.0f * line, frame);
    const float end = x + kSpace * u + c.keyLine(x + kSpace * u, middle - 2.0f * u, kTextSize * u, kPaper, lesson.words, done ? 0.0f : hint.age);
    if (ring) {
        const ImVec2 at(end + (kSpace + kRing) * u, middle);
        c.list->AddCircle(at, kRing * u, kInk, 32, 8.0f * u);
        c.list->AddCircle(at, kRing * u, ring, 32, 4.5f * u);
    }
    if (done)
        drawTick(c, ImVec2(x + w + 14.0f * u, middle), 30.0f * u, hint.doneFor);

    // Comes up from below and goes back there. Lets the player see through it to everything that matters.
    float shift = 1.0f - easeOutBack(hint.age / 0.35f);
    if (done)
        shift = std::max(shift, (hint.doneFor - Hints::kTickTime + 0.2f) / 0.2f);
    float nearest = 1e6f;
    for (const ImVec2& p : importantPoints(c, state))
        nearest = std::min(nearest, distanceToBox(p, ImVec2(x, y), ImVec2(w, h)));
    const float alpha = 0.25f + 0.75f * glm::smoothstep(20.0f * c.u, 70.0f * c.u, nearest);
    c.transform(first, ImVec2(0.0f, 0.0f), ImVec2(0.0f, shift * (kHeight + kFromBottom + 30.0f) * u), 1.0f, alpha);
}
