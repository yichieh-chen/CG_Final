#include "game/SeaTrainHud.h"

#include "game/HudCanvas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace hud;

namespace {

const char* actName(SeaTrainRules::Act act)
{
    switch (act) {
    case SeaTrainRules::Act::Treasure: return "TREASURE HUNT";
    case SeaTrainRules::Act::Monsters: return "MONSTER ATTACK";
    case SeaTrainRules::Act::Boss: return "THE SEA DRAGON";
    case SeaTrainRules::Act::Results: break;
    }
    return "";
}

const char* actGoal(SeaTrainRules::Act act)
{
    switch (act) {
    case SeaTrainRules::Act::Treasure: return "SHOOT THE CHESTS!";
    case SeaTrainRules::Act::Monsters: return "SHOOT THEM DOWN!";
    case SeaTrainRules::Act::Boss: return "SHOOT WHILE ITS EYES GLOW!";
    case SeaTrainRules::Act::Results: break;
    }
    return "";
}

ImU32 actColor(SeaTrainRules::Act act)
{
    return act == SeaTrainRules::Act::Treasure ? kOrange : act == SeaTrainRules::Act::Monsters ? kViolet : kRed;
}

// For Canvas::keyLine().
constexpr const char* kControls[] = {
    "[MOUSE] aim and fire", "[W] [S] faster, slower", "[SHIFT] dash", "[SPACE] pause", "[1] [2] [3] views", "[F11] full screen",
};

Picture pictureOf(Bonuses::Kind kind)
{
    return kind == Bonuses::Kind::Repair ? Picture::Repair : kind == Bonuses::Kind::Spread ? Picture::Spread : Picture::Double;
}

// A slab in a thick frame with halftone dots at both ends.
void drawStrip(const Canvas& c, float left, float right, float y, float h, ImU32 color, float frame, int columns)
{
    c.slab(left - frame, y - frame, right - left + 2.0f * frame, h + 2.0f * frame, kInk);
    c.slab(left, y, right - left, h, color);
    constexpr int kRows = 8;
    const float cell = h / static_cast<float>(kRows);
    for (int column = 0; column < columns; ++column) {
        const float size = 0.46f * cell * (1.0f - static_cast<float>(column) / static_cast<float>(columns));
        for (int row = 0; row < kRows; ++row) {
            const float in = (static_cast<float>(column) + (row % 2 ? 1.0f : 0.5f)) * cell;
            const float down = (static_cast<float>(row) + 0.5f) * cell;
            const float lean = kSlant * (0.5f * h - down);
            for (const float x : {left + in, right - in})
                c.list->AddCircleFilled(ImVec2(x + lean, y + down), size, IM_COL32(28, 16, 36, 110), 10);
        }
    }
}

constexpr float kActNameFolds = 1.3f; // seconds after the act has begun

// The name of the act comes in as a strip across the picture and soon folds up into a label in the
// corner. Below the label its goal can be read a little longer.
void drawActName(const Canvas& c, SeaTrainRules::Act act, float time)
{
    constexpr float kComes = 0.3f; // seconds
    constexpr float kFoldTime = 0.35f;
    constexpr float kGoalTime = 7.0f;
    const float u = c.u;
    const float folded = glm::smoothstep(kActNameFolds, kActNameFolds + kFoldTime, time);
    const auto change = [folded](float strip, float label) { return strip + folded * (label - strip); };
    char name[64];
    std::snprintf(name, sizeof(name), "ACT %d  %s", static_cast<int>(act) + 1, actName(act));

    constexpr float kLabelText = 21.0f;
    const float labelWidth = c.measure(name, kLabelText * u).x + 28.0f * u;
    const float labelRight = c.width - 26.0f * u;
    const float slide = (easeOutBack(time / kComes) - 1.0f) * c.width; // from the left, its words from the right
    const float left = change(-40.0f * u, labelRight - labelWidth) + slide;
    const float right = change(c.width + 40.0f * u, labelRight) + slide;
    const float y = change(0.2f * c.height, 18.0f * u);
    const float h = change(118.0f, 36.0f) * u;
    drawStrip(c, left, right, y, h, actColor(act), change(6.0f, 3.5f) * u, static_cast<int>(change(22.0f, 7.0f)));

    // While it folds, the lettering is scaled as a picture: the font does not have to draw every size.
    const float middle = 0.5f * c.width;
    const auto words = [&](const char* text, float stripText, float labelText, float labelMiddle, float stripTop, float labelTop, float alpha) {
        const float size = folded < 1.0f ? stripText : labelText;
        const float scale = folded < 1.0f ? change(1.0f, labelText / stripText) : 1.0f;
        const ImVec2 draft(middle, 0.5f * c.height); // letters outside of the window would be left out
        const int first = c.list->VtxBuffer.Size;
        c.text(draft.x, draft.y, size * u, kPaper, text, Canvas::Align::Center);
        c.transform(first, draft, ImVec2(change(middle, labelMiddle) - slide, y + change(stripTop, labelTop) * u), scale, alpha);
    };
    words(name, 60.0f, kLabelText, labelRight - 0.5f * labelWidth, 9.0f, 7.0f, 1.0f);
    if (time < kGoalTime) {
        constexpr float kGoalText = 20.0f;
        const float half = 0.5f * c.measure(actGoal(act), kGoalText * u).x;
        words(actGoal(act), 32.0f, kGoalText, labelRight - half - 8.0f * u, 75.0f, 46.0f, (kGoalTime - time) / 0.4f);
    }
}

constexpr int kRankParts = 3; // score, accuracy, train
constexpr float kStampAt = 1.5f; // seconds after the results have come up

// One of the parts that the rank is made of: what was reached, and where each rank begins. The mark for the
// wanted rank is golden, and the bar is teal when it has got there.
void drawRankBar(const Canvas& c, const ImVec2& p, float width, const RoundResult& result, const DifficultySettings& settings,
                 const RankMarks& wanted, int part, float grown)
{
    constexpr float kScoreForS = 0.8f; // share of the bar
    constexpr const char* kNames[kRankParts] = {"SCORE", "ACCURACY", "TRAIN"};
    const auto goal = static_cast<float>(settings.goal);
    const float shares[kRankParts] = {kScoreForS * static_cast<float>(result.score) / goal, result.accuracy, result.train};
    const auto markOf = [&](const RankMarks& marks) { return part == 0 ? kScoreForS * marks.score : part == 1 ? marks.accuracy : marks.train; };
    const float u = c.u;
    const float share = grown * shares[part];
    const float y = p.y + 30.0f * u;
    const float h = 20.0f * u;
    c.text(p.x + 4.0f * u, p.y + 3.0f * u, 22.0f * u, kOrange, kNames[part]);
    char value[32];
    if (part == 0)
        std::snprintf(value, sizeof(value), "%d", static_cast<int>(std::lround(grown * static_cast<float>(result.score))));
    else
        std::snprintf(value, sizeof(value), "%.0f %%", static_cast<double>(std::floor(100.0f * share + 0.001f))); // 69.6 is not yet 70
    c.text(p.x + width, p.y - 1.0f * u, 28.0f * u, kPaper, value, Canvas::Align::Right);
    c.bar(p.x, y, width, h, share, share >= markOf(wanted) ? kTeal : kOrange, 0);
    for (const RankMarks& marks : kRanks) {
        const float at = p.x + markOf(marks) * width;
        const bool next = marks.rank == wanted.rank;
        const float over = (next ? 5.0f : 0.0f) * u;
        if (markOf(marks) <= 0.0f)
            continue; // needs nothing
        c.slab(at - 3.5f * u, y - over - 2.0f * u, 7.0f * u, h + 2.0f * over + 4.0f * u, kInk);
        c.slab(at - 1.5f * u, y - over, 3.0f * u, h + 2.0f * over, next ? kGold : kPaper);
        const char letter[2] = {marks.rank, '\0'};
        const float size = (next ? 21.0f : 16.0f) * u;
        c.text(at - 0.12f * h, y + h + 4.0f * u, size, next ? kGold : kPaper, letter, Canvas::Align::Center, next ? 1.0f : 0.7f);
    }
}

// Points to something important that is out of the picture.
struct Arrow {
    enum class Urgency { Mend, Threat, FishAttack, InkComes, WeakSpot, FishLeap, Bonus, Monster, Dragon, Chest };
    Urgency urgency;
    glm::vec3 target;
    float size;
    ImU32 color;
    const char* label = nullptr;
    std::optional<Picture> picture = std::nullopt;
};

// On an ellipse that keeps clear of the callouts and the bar of the boss above, and of the hints below.
ImVec2 arrowPlace(const Canvas& c, float angle)
{
    const float y = std::sin(angle);
    return ImVec2((0.5f + 0.44f * std::cos(angle)) * c.width, (0.5f + (y > 0.0f ? 0.24f : 0.16f) * y) * c.height);
}

// To the nearest chest, as long as none can be seen: ten arrows would be noise.
void addChestArrow(std::vector<Arrow>& arrows, const SeaTrainHud::State& state, const Canvas& c)
{
    const SeaTrainRules::Treasure* nearest = nullptr;
    for (const SeaTrainRules::Treasure& t : state.rules.treasures()) {
        if (t.onRails)
            continue;
        if (c.project(t.position).visible)
            return;
        if (!nearest || glm::distance(t.position, state.view.eye) < glm::distance(nearest->position, state.view.eye))
            nearest = &t;
    }
    if (nearest)
        arrows.push_back({Arrow::Urgency::Chest, nearest->position, 18.0f, kGold});
}

std::vector<Arrow> arrowsWanted(const SeaTrainHud::State& state, const Canvas& c)
{
    using Urgency = Arrow::Urgency;
    const SeaTrainRules& rules = state.rules;
    std::vector<Arrow> arrows;
    if (rules.heart())
        arrows.push_back({Urgency::Threat, *rules.heart(), 24.0f, kOrange, "HEART"});
    else if (state.bossHint)
        arrows.push_back({state.trackBroken ? Urgency::Mend : Urgency::WeakSpot, *state.bossHint, 26.0f, state.trackBroken ? kTeal : kGold, state.trackBroken ? "MEND" : "WEAK SPOT"});
    else if (state.bossFocus)
        arrows.push_back({Urgency::Dragon, *state.bossFocus, 24.0f, kOrange, "DRAGON"});
    for (const SeaTrainRules::Projectile& ink : rules.ink())
        arrows.push_back({Urgency::Threat, ink.motion.position, 16.0f, kRed});
    for (const ballistics::Motion& threat : rules.threats())
        arrows.push_back({Urgency::Threat, threat.position, 16.0f, kRed});
    for (const FishSchool& school : rules.schools()) {
        constexpr float kSoon = 3.0f; // seconds before the first of them leaves the water
        constexpr float kLong = 1.8f; // and until the last one is over the top
        if (!school.coming() || school.leapIn() > kSoon || school.leapIn() < -kLong)
            continue;
        const bool attack = school.attacking();
        arrows.push_back({attack ? Urgency::FishAttack : Urgency::FishLeap, school.stage(), 18.0f, attack ? kRed : kTeal, nullptr, Picture::Fish});
    }
    for (const SeaTrainRules::Monster& monster : rules.monsters()) {
        const bool angry = monster.state == SeaTrainRules::Monster::State::Telegraph;
        if (monster.alive())
            arrows.push_back({angry ? Urgency::InkComes : Urgency::Monster, monster.center(), 20.0f, kViolet, angry ? "!" : nullptr});
    }
    for (const Bonuses::Item& bonus : rules.bonuses().items()) {
        const Picture picture = pictureOf(bonus.kind);
        const bool passed = glm::dot(glm::vec3(rules.gunCar()[2]), bonus.position - glm::vec3(rules.gunCar()[3])) < 0.0f;
        if ((!passed || rules.canPointAt(bonus.center())) && !bonus.blinksOff())
            arrows.push_back({Urgency::Bonus, bonus.center(), 18.0f, colorOf(picture), nullptr, picture});
    }
    if (rules.act() == SeaTrainRules::Act::Treasure)
        addChestArrow(arrows, state, c);
    return arrows;
}

} // namespace

SeaTrainHud::Action SeaTrainHud::draw(const State& state, Difficulty& difficulty, float width, float height)
{
    const Canvas c(state.view, width, height);
    if (state.title)
        return drawTitle(c, state, difficulty);
    if (state.rules.act() == SeaTrainRules::Act::Results)
        return drawResults(c, state);

    if (state.damageFlash > 0.0f) {
        const ImU32 strong = withAlpha(IM_COL32(220, 20, 50, 150), state.damageFlash);
        const ImU32 none = IM_COL32(220, 20, 50, 0);
        const float edge = 0.2f * height;
        c.list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(width, edge), strong, strong, none, none);
        c.list->AddRectFilledMultiColor(ImVec2(0, height - edge), ImVec2(width, height), none, none, strong, strong);
        c.list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(edge, height), strong, none, none, strong);
        c.list->AddRectFilledMultiColor(ImVec2(width - edge, 0), ImVec2(width, height), none, strong, strong, none);
    }
    drawMarkers(c, state);
    drawArrows(c, state);
    drawPopups(c, state);
    drawStatus(c, state);
    drawBonuses(c, state);
    if (state.paused)
        return state.park ? Action::None : drawPause(c);
    drawBanner(c, state);
    drawCallout(c, state);
    if (!state.rules.ending())
        drawCrosshair(c, state);
    return Action::None;
}

// Marks on things that are in the picture but may be small.
void SeaTrainHud::drawMarkers(const Canvas& c, const State& state) const
{
    const float pulse = 0.5f + 0.5f * std::sin(9.0f * state.time);
    for (const SeaTrainRules::Treasure& treasure : state.rules.treasures()) {
        const ScreenPoint p = c.project(treasure.position + glm::vec3(0.0f, 9.0f, 0.0f));
        if (!p.visible)
            continue;
        const float bob = 3.0f * c.u * std::sin(4.0f * state.time + static_cast<float>(treasure.id));
        c.arrow(ImVec2(p.position.x, p.position.y + bob), {0.0f, 1.0f}, 8.0f * c.u, treasure.onRails ? kTeal : kGold);
    }
    for (const Bonuses::Item& bonus : state.rules.bonuses().items()) {
        const ScreenPoint p = c.project(bonus.position + glm::vec3(0.0f, 17.0f, 0.0f));
        if (!p.visible || bonus.blinksOff())
            continue;
        const Picture picture = pictureOf(bonus.kind);
        const float y = p.position.y + 4.0f * c.u * std::sin(5.0f * state.time);
        c.arrow(ImVec2(p.position.x, y), {0.0f, 1.0f}, 9.0f * c.u, colorOf(picture));
        c.badge(ImVec2(p.position.x, y - 27.0f * c.u), 16.0f * c.u, picture);
    }
    for (const SeaTrainRules::Monster& monster : state.rules.monsters()) {
        if (!monster.alive())
            continue;
        const ScreenPoint p = c.project(monster.position + glm::vec3(0.0f, 21.0f, 0.0f));
        if (!p.visible)
            continue;
        if (monster.state == SeaTrainRules::Monster::State::Telegraph) {
            c.text(p.position.x, p.position.y - (38.0f + 6.0f * pulse) * c.u, 44.0f * c.u, kRed, "!", Canvas::Align::Center);
            continue;
        }
        for (int i = 0; i < 3; ++i) {
            const ImVec2 dot(p.position.x + static_cast<float>(i - 1) * 15.0f * c.u, p.position.y);
            c.list->AddCircleFilled(dot, 7.0f * c.u, kInk, 16);
            c.list->AddCircleFilled(dot, 4.6f * c.u, i * state.rules.settings().monsterHealth < 3 * monster.health ? kRed : kDark, 16);
        }
    }
    const auto ringAround = [&](const glm::vec3& position) {
        const ScreenPoint p = c.project(position);
        if (!p.visible)
            return;
        const float radius = (19.0f + 4.0f * pulse) * c.u;
        c.list->AddCircle(p.position, radius, kInk, 28, 6.5f * c.u);
        c.list->AddCircle(p.position, radius, kRed, 28, 3.0f * c.u);
    };
    for (const SeaTrainRules::Projectile& ink : state.rules.ink())
        ringAround(ink.motion.position);
    for (const ballistics::Motion& threat : state.rules.threats())
        ringAround(threat.position);
    if (state.rules.heart()) { // the ring gets shorter with every hit
        const ScreenPoint p = c.project(*state.rules.heart());
        if (p.visible) {
            const float radius = (38.0f + 5.0f * pulse) * c.u;
            c.list->AddCircle(p.position, radius, kInk, 40, 10.0f * c.u);
            c.list->PathArcTo(p.position, radius, -1.5708f, -1.5708f + 6.2832f * state.heartHealth, 40);
            c.list->PathStroke(kOrange, ImDrawFlags_None, 5.0f * c.u);
            c.text(p.position.x, p.position.y - radius - 34.0f * c.u, 24.0f * c.u, kOrange, "HEART", Canvas::Align::Center);
        }
    }
    if (state.bossHint) {
        const ScreenPoint p = c.project(*state.bossHint);
        if (p.visible) {
            const float radius = (30.0f + 6.0f * pulse) * c.u;
            const ImU32 color = state.trackBroken ? kTeal : kGold;
            c.list->AddCircle(p.position, radius, kInk, 36, 8.0f * c.u);
            c.list->AddCircle(p.position, radius, color, 36, 4.0f * c.u);
            c.text(p.position.x, state.trackBroken ? p.position.y + radius + 10.0f * c.u : p.position.y - radius - 34.0f * c.u, 24.0f * c.u, color, state.trackBroken ? "DRAG!" : "WEAK SPOT", Canvas::Align::Center);
        }
    }
}

void SeaTrainHud::drawArrows(const Canvas& c, const State& state) const
{
    constexpr size_t kMost = 4; // more would be noise
    std::vector<Arrow> arrows = arrowsWanted(state, c);
    arrows.erase(std::remove_if(arrows.begin(), arrows.end(), [&](const Arrow& a) { return c.project(a.target).visible; }), arrows.end());
    std::stable_sort(arrows.begin(), arrows.end(), [](const Arrow& a, const Arrow& b) { return a.urgency < b.urgency; });

    std::vector<std::pair<ImVec2, ImU32>> placed;
    for (const Arrow& arrow : arrows) {
        if (placed.size() == kMost)
            break;
        const glm::vec2 d = c.project(arrow.target).direction;
        const auto taken = [&](const ImVec2& p, bool sameColor) {
            return std::any_of(placed.begin(), placed.end(), [&](const auto& other) {
                return (!sameColor || other.second == arrow.color) && glm::length(glm::vec2(p.x - other.first.x, p.y - other.first.y)) < 82.0f * c.u;
            });
        };
        const float angle = std::atan2(d.y, d.x);
        ImVec2 at = arrowPlace(c, angle);
        if (taken(at, true)) // one arrow is enough for a group
            continue;
        for (float shift = 0.15f; taken(at, false) && shift < 1.6f; shift = shift > 0.0f ? -shift : 0.15f - shift)
            at = arrowPlace(c, angle + shift);
        placed.emplace_back(at, arrow.color);

        const float beat = 1.0f + 0.12f * std::sin(10.0f * state.time);
        c.arrow(at, d, arrow.size * beat * c.u, arrow.color);
        if (arrow.picture) {
            const float back = (arrow.size + 21.0f) * c.u;
            c.badge(ImVec2(at.x - back * d.x, at.y - back * d.y), 20.0f * c.u, *arrow.picture, arrow.color);
        }
        if (arrow.label)
            c.text(at.x, at.y + (d.y > 0.5f ? -58.0f : 28.0f) * c.u, 24.0f * c.u, arrow.color, arrow.label, Canvas::Align::Center);
    }
}

void SeaTrainHud::drawPopups(const Canvas& c, const State& state) const
{
    std::vector<ImVec2> younger; // a number pushes the older ones at its place up
    for (auto it = state.popups.rbegin(); it != state.popups.rend(); ++it) {
        const Popup& popup = *it;
        const ScreenPoint p = c.project(popup.position);
        if (!p.visible)
            continue;
        const float t = popup.age / kPopupLife;
        const bool large = popup.points >= 300;
        const std::string text = "+" + std::to_string(popup.points);
        const float size = (large ? 44.0f : 28.0f) * c.u;
        float top = p.position.y - size - 60.0f * c.u * (1.0f - (1.0f - t) * (1.0f - t));
        for (const ImVec2& other : younger)
            if (std::abs(other.x - p.position.x) < 130.0f * c.u && std::abs(other.y - top) < 40.0f * c.u)
                top = other.y - 40.0f * c.u;
        younger.push_back(ImVec2(p.position.x, top));
        const float alpha = std::min((1.0f - t) * 3.0f, 1.0f);
        const ImU32 color = popup.doubled ? kPink : large ? kGold : kPaper;
        const float width = c.text(p.position.x, top, size, color, text.c_str(), Canvas::Align::Center, alpha);
        if (popup.doubled)
            c.text(p.position.x + 0.5f * width + 5.0f * c.u, top + 0.28f * size, 0.66f * size, kPaper, "x2", Canvas::Align::Left, alpha);
    }
}

void SeaTrainHud::drawStatus(const Canvas& c, const State& state) const
{
    const SeaTrainRules& rules = state.rules;
    const float u = c.u;
    char buffer[64];

    // Score and combo, top left.
    c.text(30.0f * u, 18.0f * u, 20.0f * u, rules.doubleScore() ? kPink : kOrange, rules.doubleScore() ? "SCORE COUNTS TWICE" : "SCORE");
    std::snprintf(buffer, sizeof(buffer), "%06d", rules.score());
    c.text(28.0f * u, 38.0f * u, 46.0f * u, rules.doubleScore() ? kPink : kPaper, buffer);
    if (rules.combo() > 1) {
        std::snprintf(buffer, sizeof(buffer), "x%d", rules.multiplier());
        const float w = c.text(30.0f * u, 94.0f * u, 40.0f * u, kGold, buffer);
        std::snprintf(buffer, sizeof(buffer), "%d COMBO", rules.combo());
        c.text(44.0f * u + w, 98.0f * u, 21.0f * u, kPaper, buffer);
        c.bar(46.0f * u + w, 124.0f * u, 104.0f * u, 7.0f * u, rules.comboTime(), kGold, 0);
    }

    // Train, bottom left.
    const float left = 34.0f * u;
    const float bottom = c.height - 34.0f * u;
    const bool low = rules.health() < 0.3f && std::sin(12.0f * state.time) > 0.0f;
    c.text(left, bottom - 92.0f * u, 22.0f * u, kPaper, "TRAIN");
    c.bar(left, bottom - 66.0f * u, 290.0f * u, 24.0f * u, rules.health(), low ? kPaper : rules.health() < 0.3f ? kRed : kOrange, 10);
    c.text(left - 6.0f * u, bottom - 27.0f * u, 18.0f * u, rules.dashing() ? kTeal : kPaper, "DASH");
    c.bar(left + 52.0f * u, bottom - 23.0f * u, 200.0f * u, 12.0f * u, rules.energy(), kTeal, 0);

    // Objective, top middle.
    const float middle = 0.5f * c.width;
    if (state.bossHealth) {
        c.text(middle, 14.0f * u, 26.0f * u, kPaper, "SEA DRAGON", Canvas::Align::Center);
        c.bar(middle - 230.0f * u, 46.0f * u, 460.0f * u, 20.0f * u, *state.bossHealth, kRed, 5);
        if (state.trackBroken)
            c.text(middle, 78.0f * u, 28.0f * u, std::sin(10.0f * state.time) > 0.0f ? kTeal : kPaper, "TRACK BROKEN! DRAG THE GLOWING POINT", Canvas::Align::Center);
        else if (rules.heart())
            c.text(middle, 78.0f * u, 28.0f * u, std::sin(10.0f * state.time) > 0.0f ? kOrange : kPaper, "WHIRLPOOL! SHOOT ITS HEART OR DASH", Canvas::Align::Center);
        else if (!rules.threats().empty())
            c.text(middle, 78.0f * u, 28.0f * u, std::sin(10.0f * state.time) > 0.0f ? kRed : kPaper, "INK BOMBS! SHOOT THEM, BRAKE OR DASH", Canvas::Align::Center);
    } else if (rules.act() == SeaTrainRules::Act::Treasure || rules.act() == SeaTrainRules::Act::Monsters) {
        if (rules.act() == SeaTrainRules::Act::Treasure)
            std::snprintf(buffer, sizeof(buffer), "CHESTS LEFT  %d", rules.seaTreasuresLeft());
        else
            std::snprintf(buffer, sizeof(buffer), "MONSTERS BEATEN  %d", rules.monstersBeaten());
        c.text(middle, 18.0f * u, 28.0f * u, kPaper, buffer, Canvas::Align::Center);
    }
    drawSchools(c, rules);
}

// Over the bars of the train: what the gun or the score has at the moment, and for how long.
void SeaTrainHud::drawBonuses(const Canvas& c, const State& state) const
{
    constexpr float kRadius = 25.0f;
    const float u = c.u;
    const auto slot = [&](int index) { return ImVec2((66.0f + 78.0f * static_cast<float>(index)) * u, c.height - 170.0f * u); };
    const Catch* caught = state.caught && state.caught->age < kCatchFlight ? state.caught : nullptr;
    int used = 0;
    ImVec2 goal(180.0f * u, c.height - 88.0f * u); // the health
    for (const Bonuses::Kind kind : {Bonuses::Kind::Spread, Bonuses::Kind::Double}) {
        const float left = state.rules.bonuses().left(kind);
        if (left <= 0.0f)
            continue;
        const ImVec2 p = slot(used++);
        if (caught && caught->kind == kind) {
            goal = p;
            continue;
        }
        const Picture picture = pictureOf(kind);
        const float hurry = left < 2.0f ? 0.08f * std::sin(18.0f * state.time) : 0.0f;
        c.badge(p, kRadius * (1.0f + hurry) * u, picture);
        c.timeRing(p, (kRadius + 8.0f) * u, left / Bonuses::duration(kind), colorOf(picture));
    }
    if (!caught)
        return;
    const float t = caught->age / kCatchFlight;
    const float way = t * t * (3.0f - 2.0f * t);
    const ScreenPoint from = c.project(caught->position);
    const ImVec2 start = from.visible ? from.position : ImVec2(0.5f * c.width, 0.5f * c.height);
    const ImVec2 at(glm::mix(start.x, goal.x, way), glm::mix(start.y, goal.y, way) - 90.0f * u * std::sin(3.14159f * way));
    c.badge(at, kRadius * (1.7f - 0.7f * way) * u, pictureOf(caught->kind));
}

void SeaTrainHud::drawBanner(const Canvas& c, const State& state) const
{
    const SeaTrainRules& rules = state.rules;
    const bool won = rules.outcome() == SeaTrainRules::Outcome::Won;
    if (state.park && (won || !rules.ending()))
        return;
    if (!rules.ending()) {
        drawActName(c, rules.act(), rules.actTime());
        return;
    }
    const bool lost = rules.outcome() == SeaTrainRules::Outcome::Lost;
    const float u = c.u;
    const float slide = (easeOutBack(state.endingTime / 0.3f) - 1.0f) * c.width;
    const float y = 0.26f * c.height;
    drawStrip(c, -40.0f * u + slide, c.width + 40.0f * u + slide, y, 136.0f * u, won ? kGold : lost ? kRed : kOrange, 6.0f * u, 22);
    c.text(0.5f * c.width - slide, y + 14.0f * u, 104.0f * u, kPaper, won ? "VICTORY!" : lost ? "TRAIN LOST!" : "IT GOT AWAY!", Canvas::Align::Center);
}

// Six small fish for each school that has come; those that have been shot are dark.
void SeaTrainHud::drawSchools(const Canvas& c, const SeaTrainRules& rules) const
{
    constexpr float kFirst = -0.5f * static_cast<float>(FishSchool::kFish - 1);
    float y = 72.0f * c.u;
    for (const FishSchool& school : rules.schools()) {
        if (!school.coming())
            continue;
        for (int i = 0; i < FishSchool::kFish; ++i)
            c.fish(ImVec2(0.5f * c.width + (kFirst + static_cast<float>(i)) * 40.0f * c.u, y), 13.0f * c.u, i < school.shot() ? kDark : kTeal);
        y += 34.0f * c.u;
    }
}

void SeaTrainHud::drawCallout(const Canvas& c, const State& state) const
{
    if (!state.callout || state.callout->age >= kCalloutLife || state.rules.ending() || state.rules.actTime() < kActNameFolds)
        return;
    const Callout& callout = *state.callout;
    const float middle = 0.5f * c.width;
    const float top = 0.17f * c.height;
    const float alpha = std::min((kCalloutLife - callout.age) / 0.4f, 1.0f);
    const float grown = easeOutBack(callout.age / 0.3f);
    if (callout.aside) {
        const float x = 32.0f * c.u;
        const float line = 178.0f * c.u;
        const float size = 38.0f * grown * c.u;
        c.text(x, line - 0.5f * size, std::max(size, 1.0f), callout.reward ? kGold : kOrange, callout.text.c_str(), Canvas::Align::Left, alpha);
        c.text(x, line + 21.0f * c.u, 20.0f * c.u, kPaper, callout.detail.c_str(), Canvas::Align::Left, alpha);
        return;
    }
    const float size = 62.0f * grown * c.u;
    c.text(middle, top + 31.0f * c.u - 0.5f * size, std::max(size, 1.0f), callout.reward ? kGold : kOrange, callout.text.c_str(), Canvas::Align::Center, alpha);
    c.text(middle, top + 68.0f * c.u, 24.0f * c.u, kPaper, callout.detail.c_str(), Canvas::Align::Center, alpha);
}

void SeaTrainHud::drawCrosshair(const Canvas& c, const State& state) const
{
    const ScreenPoint aim = c.project(state.view.eye + 100.0f * state.aimDirection);
    const ImVec2 p = aim.position;
    const float u = c.u;
    const bool locked = state.rules.targetLocked();
    const ImU32 color = locked ? kRed : kPaper;
    const float gap = (locked ? 9.0f : 13.0f) * u;
    const float length = 13.0f * u;
    for (const glm::vec2& d : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)}) {
        const auto at = [&](float r) { return ImVec2(p.x + d.x * r, p.y + d.y * r); };
        c.list->AddLine(at(gap - 2.0f * u), at(gap + length + 2.0f * u), kInk, 8.0f * u);
        c.list->AddLine(at(gap), at(gap + length), color, 4.0f * u);
    }
    c.list->AddCircleFilled(p, 4.5f * u, kInk, 16);
    c.list->AddCircleFilled(p, 2.6f * u, color, 16);

    // How wide the fan is.
    if (state.rules.spreadShot()) {
        const glm::vec3 side = glm::normalize(glm::cross(state.aimDirection, glm::vec3(0.0f, 1.0f, 0.0f)));
        for (const float turn : {-SeaTrainRules::kFan, SeaTrainRules::kFan}) {
            const ImVec2 q = c.project(state.view.eye + 100.0f * (state.aimDirection + turn * side)).position;
            c.list->AddCircleFilled(q, 7.5f * u, kInk, 20);
            c.list->AddCircleFilled(q, 5.0f * u, locked ? kRed : kBlue, 20);
        }
    }

    // The barrel turns more slowly than the mouse; the ring closes in when it has caught up.
    if (!state.rules.onTarget())
        c.list->AddCircle(p, 36.0f * u, withAlpha(kPaper, 0.6f), 40, 2.5f * u);
    if (state.rules.tooLow() && locked) // or the bullets would seem to miss for no reason
        c.text(p.x, p.y + 42.0f * u, 19.0f * u, kPaper, "TOO LOW FOR THE GUN", Canvas::Align::Center);

    if (state.hitMarker > 0.0f) {
        const float r = (20.0f + 16.0f * (1.0f - state.hitMarker)) * u;
        for (const glm::vec2& d : {glm::vec2(1, 1), glm::vec2(-1, 1), glm::vec2(1, -1), glm::vec2(-1, -1)}) {
            const ImVec2 a(p.x + d.x * r, p.y + d.y * r);
            const ImVec2 b(p.x + d.x * (r + 13.0f * u), p.y + d.y * (r + 13.0f * u));
            c.list->AddLine(a, b, withAlpha(kInk, state.hitMarker), 8.0f * u);
            c.list->AddLine(a, b, withAlpha(kGold, state.hitMarker), 4.5f * u);
        }
    }
}

SeaTrainHud::Action SeaTrainHud::drawTitle(const Canvas& c, const State& state, Difficulty& difficulty) const
{
    const float u = c.u;
    const float left = 64.0f * u;
    c.shade(400.0f * u, 690.0f * u);

    const float bob = 3.0f * u * std::sin(1.8f * state.time);
    c.text(left - 6.0f * u, 34.0f * u + bob, 132.0f * u, kGold, "SEA TRAIN");
    c.text(left + 4.0f * u, 172.0f * u, 25.0f * u, kPaper, "Chests, monsters and one angry sea dragon");

    // Difficulty: three buttons, each with its best score. The keys do not reach Hell, but they leave it.
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        difficulty = static_cast<Difficulty>(std::max(static_cast<int>(difficulty) - 1, 0));
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && difficulty < Difficulty::Hard)
        difficulty = static_cast<Difficulty>(static_cast<int>(difficulty) + 1);
    const ImVec2 size(152.0f * u, 50.0f * u);
    const float top = 232.0f * u, gap = 14.0f * u;
    char buffer[96];
    difficultyButtons(difficulty, ImVec2(left, top), size, gap, 25.0f * u);
    for (int i = 0; i < 3; ++i) {
        const Difficulty own = i == 2 && difficulty == Difficulty::Hell ? Difficulty::Hell : static_cast<Difficulty>(i);
        const int best = state.best ? state.best->of(own) : 0;
        const std::string label = best > 0 ? "BEST " + std::to_string(best) : own == Difficulty::Hard && own == difficulty ? "HOLD FOR HELL" : "NO SCORE YET";
        c.text(left + static_cast<float>(i) * (size.x + gap) + 0.5f * size.x, top + size.y + 7.0f * u, 19.0f * u, own == difficulty ? kGold : kPaper, label.c_str(), Canvas::Align::Center);
    }
    const DifficultySettings& settings = settingsOf(difficulty);
    std::snprintf(buffer, sizeof(buffer), "%d bullets per monster, ink %.0f %%, armour %.0f %%", settings.monsterHealth,
                  static_cast<double>(100.0f * settings.inkSpeed), static_cast<double>(100.0f * settings.trainHealth));
    c.text(left + 2.0f * u, top + 87.0f * u, 19.0f * u, kPaper, buffer);

    // Every button is drawn, whichever is pressed.
    Action action = Action::None;
    if (hudButton("START (Enter)", ImVec2(left, 356.0f * u), ImVec2(484.0f * u, 66.0f * u), 34.0f * u, kOrange) ||
        ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false))
        action = Action::Start;
    // Two columns of smaller buttons. With an odd number the first one takes a whole row.
    struct Entry {
        const char* label;
        Action action;
    };
    constexpr Entry kEntries[] = {{"THE LOST PARK (P)", Action::Park}, {"TOUR (T)", Action::Tour}, {"EDIT TRACK (Tab)", Action::Leave}, {"SETTINGS", Action::Settings}, {"QUIT", Action::Quit}};
    float y = 436.0f * u;
    const float half = 235.0f * u;
    bool second = false;
    for (size_t i = 0; i < std::size(kEntries); ++i) {
        const bool whole = i == 0 && std::size(kEntries) % 2 == 1;
        if (hudButton(kEntries[i].label, ImVec2(second ? left + half + 14.0f * u : left, y), ImVec2(whole ? 2.0f * half + 14.0f * u : half, 42.0f * u), (whole ? 27.0f : 23.0f) * u, whole ? kPink : kTeal))
            action = kEntries[i].action;
        if (whole || second)
            y += 50.0f * u;
        second = !whole && !second;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_T, false))
        action = Action::Tour;
    if (ImGui::IsKeyPressed(ImGuiKey_P, false))
        action = Action::Park;

    for (size_t i = 0; i < std::size(kControls); ++i)
        c.keyLine(left + (i % 2 ? half + 14.0f * u : 0.0f), y + (18.0f + 36.0f * static_cast<float>(i / 2)) * u, 18.0f * u, kPaper, kControls[i]);
    c.text(c.width - 18.0f * u, c.height - 32.0f * u, 18.0f * u, kPaper, state.titleNote.c_str(), Canvas::Align::Right);
    return action;
}

SeaTrainHud::Action SeaTrainHud::drawResults(const Canvas& c, const State& state) const
{
    const SeaTrainRules& rules = state.rules;
    const float u = c.u;
    const float middle = 0.5f * c.width;
    c.list->AddRectFilled(ImVec2(0, 0), ImVec2(c.width, c.height), IM_COL32(28, 12, 40, 120));

    const float w = 830.0f * u;
    const float h = 520.0f * u;
    const float x = middle - 0.5f * w;
    const float y = 0.5f * (c.height - h) + 14.0f * u;
    c.slab(x + 12.0f * u, y + 14.0f * u, w, h, IM_COL32(28, 16, 36, 190));
    c.slab(x - 6.0f * u, y - 6.0f * u, w + 12.0f * u, h + 12.0f * u, kInk);
    c.slab(x, y, w, h, IM_COL32(92, 44, 108, 255));
    for (int row = 0; row < 12; ++row) {
        const float size = 7.0f * u * (1.0f - static_cast<float>(row) / 12.0f);
        for (int column = 0; column < 55; ++column) {
            const float dy = h - (static_cast<float>(row) + 0.7f) * 13.0f * u;
            const float dx = (static_cast<float>(column) + (row % 2 ? 0.75f : 0.25f)) * w / 55.0f;
            c.list->AddCircleFilled(ImVec2(x + dx + kSlant * (0.5f * h - dy), y + dy), size, IM_COL32(28, 16, 36, 90), 10);
        }
    }

    const bool won = rules.outcome() == SeaTrainRules::Outcome::Won;
    const char* title = won ? "VICTORY!" : rules.outcome() == SeaTrainRules::Outcome::Lost ? "TRAIN LOST" : "IT GOT AWAY";
    c.text(middle, y - 48.0f * u, 84.0f * u, won ? kGold : kOrange, title, Canvas::Align::Center);

    // What counts for the rank, one bar after the other.
    const RoundResult result = rules.result();
    const float t = rules.actTime();
    const char rank = rules.rank();
    const float left = x + 64.0f * u;
    const auto lean = [&](float at) { return -kSlant * (at - y - 0.5f * h); }; // of the panel
    char buffer[128];
    for (int part = 0; part < kRankParts; ++part) {
        const float at = y + (54.0f + 76.0f * static_cast<float>(part)) * u;
        const float grown = glm::smoothstep(0.0f, 0.8f, t - 0.25f * static_cast<float>(part));
        drawRankBar(c, ImVec2(left + lean(at), at), 484.0f * u, result, rules.settings(), rankAfter(rank), part, grown);
    }

    // The rank lands like a stamp, and the line below it says how to get a better one.
    if (t > kStampAt) {
        const float drop = 1.0f + 1.2f * std::max(1.0f - (t - kStampAt) / 0.18f, 0.0f);
        const char letter[2] = {rank, '\0'};
        const ImVec2 center(x + 702.0f * u, y + 164.0f * u);
        c.list->AddCircleFilled(center, 98.0f * u * drop, kInk, 48);
        c.list->AddCircleFilled(center, 90.0f * u * drop, kRed, 48);
        c.list->AddCircle(center, 80.0f * u * drop, kPaper, 48, 3.0f * u);
        c.text(center.x, center.y - 74.0f * u * drop, 136.0f * u * drop, kGold, letter, Canvas::Align::Center);
        const float line = y + 290.0f * u;
        c.text(left + lean(line), line, 27.0f * u, kGold, wayToNextRank(result, rules.settings()).c_str(), Canvas::Align::Left, (t - kStampAt - 0.2f) * 4.0f);
    }

    // The rest in small print.
    const float facts = glm::clamp((t - 0.8f) * 4.0f, 0.0f, 1.0f);
    const float first = y + 344.0f * u;
    std::snprintf(buffer, sizeof(buffer), "TREASURE %d     MONSTERS %d / %d     FISH %d / %d     BONUSES %d / %d", rules.treasuresTaken(), rules.monstersBeaten(),
                  SeaTrainRules::kMonsters, rules.fishShot(), SeaTrainRules::kFish, rules.bonusesTaken(), rules.bonusesSeen());
    c.text(left + lean(first), first, 21.0f * u, kPaper, buffer, Canvas::Align::Left, facts);
    const int best = state.best ? state.best->of(rules.difficulty()) : 0;
    const float second = first + 32.0f * u;
    if (state.newBest)
        std::snprintf(buffer, sizeof(buffer), "NEW BEST ON %s!", rules.settings().name);
    else if (best > 0)
        std::snprintf(buffer, sizeof(buffer), "BEST ON %s  %d", rules.settings().name, best);
    else
        std::snprintf(buffer, sizeof(buffer), "NO SCORE ON %s YET", rules.settings().name);
    c.text(left + lean(second), second, 21.0f * u, state.newBest ? kGold : kPaper, buffer, Canvas::Align::Left, facts);

    const ImVec2 size(226.0f * u, 56.0f * u);
    const float by = y + h - 82.0f * u;
    const float step = size.x + 18.0f * u;
    const float bx = middle - 0.5f * size.x - step + lean(by + 0.5f * size.y);
    Action action = Action::None;
    if (hudButton("PLAY AGAIN (R)", ImVec2(bx, by), size, 22.0f * u, kGold) || ImGui::IsKeyPressed(ImGuiKey_R, false))
        action = Action::Restart;
    if (hudButton("TITLE (Esc)", ImVec2(bx + step, by), size, 22.0f * u, kTeal))
        action = Action::Title;
    if (hudButton("EDIT TRACK (Tab)", ImVec2(bx + 2.0f * step, by), size, 22.0f * u, kTeal))
        action = Action::Leave;
    return action;
}

SeaTrainHud::Action SeaTrainHud::drawPause(const Canvas& c) const
{
    const float u = c.u;
    const float middle = 0.5f * c.width;
    c.list->AddRectFilled(ImVec2(0, 0), ImVec2(c.width, c.height), IM_COL32(28, 12, 40, 140));
    c.text(middle, 0.2f * c.height, 96.0f * u, kPaper, "PAUSED", Canvas::Align::Center);
    const ImVec2 size(270.0f * u, 56.0f * u);
    float y = 0.42f * c.height;
    const auto button = [&](const char* label, ImU32 color) {
        const ImVec2 position(middle - 0.5f * size.x, y);
        y += 68.0f * u;
        return hudButton(label, position, size, 24.0f * u, color);
    };
    // Every button is drawn, whichever is pressed.
    Action action = Action::None;
    if (button("RESUME (Space)", kGold))
        action = Action::Resume;
    if (button("RESTART (R)", kTeal) || ImGui::IsKeyPressed(ImGuiKey_R, false))
        action = Action::Restart;
    if (button("SETTINGS", kTeal))
        action = Action::Settings;
    if (button("TITLE", kTeal))
        action = Action::Title;
    if (button("EDIT TRACK (Tab)", kTeal))
        action = Action::Leave;

    // Beside the buttons what the keys do.
    for (size_t i = 0; i < std::size(kControls); ++i)
        c.keyLine(middle + 0.5f * size.x + 60.0f * u, 0.42f * c.height + (28.0f + 58.0f * static_cast<float>(i)) * u, 22.0f * u, kPaper, kControls[i]);
    return action;
}
