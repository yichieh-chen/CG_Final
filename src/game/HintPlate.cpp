#include "game/HintPlate.h"

#include "game/HudCanvas.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace hud;

namespace {

constexpr float kHeight = 78.0f; // sizes in units of the canvas
constexpr float kTextSize = 30.0f;
constexpr float kPicture = 50.0f;
constexpr float kSpace = 18.0f;
constexpr float kFromBottom = 36.0f;
constexpr float kFromLeft = 352.0f; // room for the bars of the train

struct Look {
    const char* words;
    float picture; // width of what to press
    ImU32 ring;    // the colour of the one that marks the target in the scene; 0 = none
};

const Look& lookOf(Hints::Kind kind)
{
    static constexpr Look kLooks[Hints::kKinds] = {
        {"DRAG THE GLOWING POINT BACK", 75.0f, kTeal}, // Mend
        {"SHOOT THE WEAK SPOT", 75.0f, kGold},
        {"SHOOT THE INK IN THE AIR", 75.0f, kRed},
        {"AIM AND HOLD TO FIRE", 75.0f, 0},
        {"FASTER, SLOWER", 110.0f, 0},
        {"HOLD TO DASH", 96.0f, 0},
    };
    return kLooks[static_cast<size_t>(kind)];
}

// What to press, in motion.
void drawPicture(const Canvas& c, float x, float y, Hints::Kind kind, float age)
{
    const float u = c.u;
    const float h = kPicture * u;
    const bool down = std::fmod(age, 1.2f) > 0.6f;
    if (kind == Hints::Kind::Dash) {
        c.key(x, y, h, "SHIFT", down);
    } else if (kind == Hints::Kind::Speed) {
        const float w = c.key(x, y, h, "W", down);
        c.key(x + w + 10.0f * u, y, h, "S", !down);
    } else {
        const bool drag = kind == Hints::Kind::Mend;
        const float side = 20.0f * u;
        const float w = 0.7f * h;
        c.arrow(ImVec2(x + 0.3f * side, y + 0.5f * h), {-1.0f, 0.0f}, 7.0f * u, kGold);
        c.mouse(x + side + (drag ? 5.0f * u * std::sin(3.0f * age) : 0.0f), y, h, drag || down);
        c.arrow(ImVec2(x + 1.7f * side + w, y + 0.5f * h), {1.0f, 0.0f}, 7.0f * u, kGold);
    }
}

void drawTick(const Canvas& c, const ImVec2& p, float t)
{
    const float r = 24.0f * c.u * easeOutBack(t / 0.25f);
    c.list->AddCircleFilled(p, r + 3.0f * c.u, kInk, 32);
    c.list->AddCircleFilled(p, r, kTeal, 32);
    const ImVec2 line[] = {{p.x - 0.45f * r, p.y}, {p.x - 0.1f * r, p.y + 0.38f * r}, {p.x + 0.5f * r, p.y - 0.38f * r}};
    c.list->AddPolyline(line, 3, kInk, ImDrawFlags_None, 6.0f * c.u);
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
    for (const SeaTrainRules::Treasure& treasure : state.rules.treasures())
        add(treasure.position);
    for (const SeaTrainRules::Monster& monster : state.rules.monsters())
        add(monster.center());
    for (const SeaTrainRules::Projectile& ink : state.rules.ink())
        add(ink.motion.position);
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
    const float u = c.u;
    const Look& look = lookOf(hint.kind);
    const bool done = hint.doneFor > 0.0f;
    const float space = kSpace * u;
    const float picture = look.picture * u;
    const float lettering = c.measure(look.words, kTextSize * u).x;
    const float w = picture + lettering + 3.0f * space + (look.ring ? space + 22.0f * u : 0.0f);
    const float h = kHeight * u;
    const float x = std::max(0.5f * (c.width - w), kFromLeft * u);
    const float y = c.height - (kFromBottom + kHeight) * u;
    const float middle = y + 0.5f * h;
    const float line = 3.0f * u;
    const int first = c.list->VtxBuffer.Size;

    c.slab(x - 5.0f * u, y - 5.0f * u, w + 10.0f * u, h + 10.0f * u, kInk);
    c.slab(x, y, w, h, done ? kTeal : kGold);
    c.slab(x + line, y + line, w - 2.0f * line, h - 2.0f * line, IM_COL32(58, 32, 76, 255));
    if (hint.progress > 0.0f) // along the lower edge, which lies further to the left
        c.slab(x + line - kSlant * (0.5f * h - 2.0f * line), y + h - 3.0f * line, hint.progress * (w - 2.0f * line), 2.0f * line, done ? kTeal : kGold);
    if (done)
        drawTick(c, ImVec2(x + space + 0.5f * picture, middle), hint.doneFor);
    else
        drawPicture(c, x + space, middle - 0.5f * kPicture * u - 2.0f * u, hint.kind, hint.age);
    c.text(x + 2.0f * space + picture, middle - 0.5f * kTextSize * u - 2.0f * u, kTextSize * u, kPaper, look.words);
    if (look.ring) {
        const ImVec2 at(x + w - space - 11.0f * u, middle);
        c.list->AddCircle(at, 14.0f * u, kInk, 28, 7.0f * u);
        c.list->AddCircle(at, 14.0f * u, look.ring, 28, 4.0f * u);
    }

    // Comes up from below and goes back there. Clear of everything that the player looks at.
    float shift = 1.0f - easeOutBack(hint.age / 0.35f);
    if (done)
        shift = std::max(shift, (hint.doneFor - Hints::kTickTime + 0.2f) / 0.2f);
    float nearest = 1e6f;
    for (const ImVec2& p : importantPoints(c, state))
        nearest = std::min(nearest, distanceToBox(p, ImVec2(x, y), ImVec2(w, h)));
    const float alpha = 0.25f + 0.75f * glm::smoothstep(20.0f * u, 70.0f * u, nearest);
    for (int i = first; i < c.list->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = c.list->VtxBuffer[i];
        vertex.pos.y += shift * (kHeight + kFromBottom + 10.0f) * u;
        vertex.col = withAlpha(vertex.col, alpha);
    }
}
