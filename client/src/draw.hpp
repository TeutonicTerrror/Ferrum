// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
namespace ferrum::draw {
constexpr ImU32 ink = IM_COL32(241, 241, 239, 255);
constexpr ImU32 quiet = IM_COL32(152, 154, 155, 255);
constexpr ImU32 base = IM_COL32(17, 18, 19, 255);
constexpr ImU32 rail = IM_COL32(12, 13, 14, 255);
constexpr ImU32 sunken = IM_COL32(24, 25, 26, 255);
constexpr ImU32 raised = IM_COL32(38, 40, 41, 255);
constexpr ImU32 lifted = IM_COL32(52, 54, 55, 255);
constexpr ImU32 bright = IM_COL32(233, 233, 230, 255);
extern ImFont* medium;
extern ImFont* strong;
extern float scale;
extern float fade;
ImU32 tint(ImU32 color, float alpha);
ImU32 blend(ImU32 from, ImU32 to, float amount);
ImU32 unpack(float packed);
ImU32 structureColor(int id);
void structureIcon(ImDrawList* list, int id, ImVec2 center, float size, ImU32 color);
float spring(ImGuiID id, float target, float stiffness = 520, float damping = 46);
void write(ImDrawList* list, ImFont* font, float size, ImVec2 place, ImU32 color, const std::string& text, float wrap = 0);
ImVec2 measure(ImFont* font, float size, const std::string& text, float wrap = 0);
void prepare();
}
