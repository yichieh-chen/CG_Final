#include "ui/ComicStyle.h"

#include <imgui.h>

namespace {

ImVec4 rgb(unsigned int hex, float alpha = 1.0f)
{
    const auto channel = [hex](int shift) { return static_cast<float>((hex >> shift) & 255u) / 255.0f; };
    return ImVec4(channel(16), channel(8), channel(0), alpha);
}

} // namespace

void useComicStyle()
{
    const ImVec4 ink = rgb(0x1C1024), paper = rgb(0xFFF4DE), gold = rgb(0xFFC830), orange = rgb(0xFF7A30);
    const ImVec4 field = rgb(0x432552), slab = rgb(0x6B3580), slabLit = rgb(0x8C48A4);

    ImGui::StyleColorsDark(); // for all that is not named here
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowBorderSize = 3.0f;
    style.FrameBorderSize = 1.0f;
    style.PopupBorderSize = 2.0f;
    style.GrabMinSize = 14.0f;
    style.ScrollbarRounding = 0.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = paper;
    colors[ImGuiCol_TextDisabled] = rgb(0xBFA3C8);
    colors[ImGuiCol_WindowBg] = rgb(0x2C1838, 0.94f);
    colors[ImGuiCol_PopupBg] = rgb(0x2C1838, 0.98f);
    colors[ImGuiCol_Border] = ink;
    colors[ImGuiCol_Separator] = slab;
    colors[ImGuiCol_TitleBg] = colors[ImGuiCol_TitleBgActive] = colors[ImGuiCol_TitleBgCollapsed] = rgb(0xC8501F);
    colors[ImGuiCol_Header] = slab;
    colors[ImGuiCol_HeaderHovered] = slabLit;
    colors[ImGuiCol_HeaderActive] = orange;
    colors[ImGuiCol_Button] = slab;
    colors[ImGuiCol_ButtonHovered] = slabLit;
    colors[ImGuiCol_ButtonActive] = orange;
    colors[ImGuiCol_FrameBg] = field;
    colors[ImGuiCol_FrameBgHovered] = slab;
    colors[ImGuiCol_FrameBgActive] = slabLit;
    colors[ImGuiCol_CheckMark] = gold;
    colors[ImGuiCol_CheckboxSelectedBg] = slab;
    colors[ImGuiCol_SliderGrab] = rgb(0xC8501F); // dark enough for the number on it
    colors[ImGuiCol_SliderGrabActive] = orange;
    colors[ImGuiCol_ScrollbarBg] = rgb(0x1C1024, 0.5f);
    colors[ImGuiCol_ScrollbarGrab] = slab;
    colors[ImGuiCol_ScrollbarGrabHovered] = slabLit;
    colors[ImGuiCol_ScrollbarGrabActive] = orange;
    colors[ImGuiCol_ResizeGrip] = slab;
    colors[ImGuiCol_ResizeGripHovered] = slabLit;
    colors[ImGuiCol_ResizeGripActive] = orange;
    colors[ImGuiCol_TextSelectedBg] = rgb(0xFF7A30, 0.5f);
    colors[ImGuiCol_PlotLines] = colors[ImGuiCol_PlotHistogram] = gold;
}

bool goldButton(const char* label)
{
    ImGui::PushStyleColor(ImGuiCol_Text, rgb(0x1C1024));
    ImGui::PushStyleColor(ImGuiCol_Button, rgb(0xFFC830));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgb(0xFFF4DE));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgb(0xFF7A30));
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(4);
    return pressed;
}
