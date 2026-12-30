#pragma once

#include "game/Difficulty.h"
#include "render/RenderTypes.h"

#include <glm/glm.hpp>
#include <imgui.h>

// The look of everything that is drawn over the picture: lettering, bars and buttons as in a comic.
namespace hud {

constexpr ImU32 kInk = IM_COL32(28, 16, 36, 255);
constexpr ImU32 kPaper = IM_COL32(255, 244, 222, 255);
constexpr ImU32 kGold = IM_COL32(255, 200, 48, 255);
constexpr ImU32 kOrange = IM_COL32(255, 122, 48, 255);
constexpr ImU32 kRed = IM_COL32(236, 48, 62, 255);
constexpr ImU32 kViolet = IM_COL32(196, 92, 240, 255);
constexpr ImU32 kTeal = IM_COL32(60, 214, 204, 255);
constexpr ImU32 kGreen = IM_COL32(58, 214, 88, 255);
constexpr ImU32 kBlue = IM_COL32(74, 146, 255, 255);
constexpr ImU32 kPink = IM_COL32(255, 92, 168, 255);
constexpr ImU32 kDark = IM_COL32(46, 26, 58, 235);
constexpr float kSlant = 0.2f; // everything leans like lettering in a comic

ImU32 withAlpha(ImU32 color, float alpha);
float easeOutBack(float t); // 0..1, a little too far and back

struct ScreenPoint {
    ImVec2 position;
    bool visible = false;   // in front of the camera and inside the picture
    glm::vec2 direction{0.0f}; // from the middle, y down, for arrows
};

enum class Picture { Fish, Repair, Spread, Double };
ImU32 colorOf(Picture picture);

// Draw list plus sizes; u is one pixel of a 720 pixel high window.
struct Canvas {
    enum class Align { Left, Center, Right };

    ImDrawList* list;
    float width;
    float height;
    float u;
    glm::mat4 toView;
    glm::mat4 toClip;

    Canvas(const PassView& view, float windowWidth, float windowHeight); // for one frame, behind all windows

    ScreenPoint project(const glm::vec3& world) const;
    ImVec2 measure(const char* text, float size) const;
    // Slanted bold lettering; y is the top of the line. All colours but the ink get an ink border. Returns the width.
    float text(float x, float y, float size, ImU32 color, const char* string, Align align = Align::Left, float alpha = 1.0f) const;
    void slab(float x, float y, float w, float h, ImU32 color) const;
    // Shade behind the lettering at the left edge, then dots that shrink towards the scene.
    void shade(float solid, float end) const;
    // Leaning bar with a thick frame, a highlight and halftone dots in the empty part.
    void bar(float x, float y, float w, float h, float fraction, ImU32 color, int marks) const;
    // Arrowhead at p that points along the direction.
    void arrow(const ImVec2& p, const glm::vec2& d, float size, ImU32 color) const;
    // A flying fish from the side; size is half its length.
    void fish(const ImVec2& p, float size, ImU32 color) const;
    // A round plate with a picture, in its colour unless another one is given.
    void badge(const ImVec2& p, float radius, Picture picture, ImU32 color = 0) const;
    // What is left of something, 0..1: a ring that opens clockwise from the top.
    void timeRing(const ImVec2& p, float radius, float share, ImU32 color) const;
    // Lettering with pictures: [SHIFT] is that key, [MOUSE] the mouse and its left button, [DRAG] the mouse moved
    // with the button down. With a time they show how to press them. y is the middle of the line. Returns the width.
    float keyLine(float x, float y, float size, ImU32 color, const char* line, float time = 0.0f) const;
    float keyLineWidth(const char* line, float size) const;
    // Changes what has been drawn since the list had so many vertices, for things that slide, shrink or fade.
    void transform(int firstVertex, const ImVec2& from, const ImVec2& to, float scale, float alpha) const;
};

// A leaning button of a page. Each one lies in an invisible window of its own.
bool hudButton(const char* label, const ImVec2& position, const ImVec2& size, float textSize, ImU32 color, float* heldFor = nullptr); // seconds
// Easy, Normal, Hard. Holding the last one turns it into Hell, a click on it turns it back.
void difficultyButtons(Difficulty& difficulty, const ImVec2& position, const ImVec2& size, float gap, float textSize);

} // namespace hud
