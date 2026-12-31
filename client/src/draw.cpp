// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "draw.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
namespace ferrum::draw {
namespace {
constexpr unsigned char mediumFont[] = {
#embed <Barlow-Medium.ttf>
};
constexpr unsigned char strongFont[] = {
#embed <Barlow-SemiBold.ttf>
};
struct Spring {
    float value = 0;
    float speed = 0;
};
std::unordered_map<ImGuiID, Spring> springs;
}
ImFont* medium = nullptr;
ImFont* strong = nullptr;
float scale = 1;
float fade = 1;
ImU32 tint(ImU32 color, float alpha) {
    ImVec4 value = ImGui::ColorConvertU32ToFloat4(color);
    value.w *= alpha * fade;
    return ImGui::ColorConvertFloat4ToU32(value);
}
ImU32 blend(ImU32 from, ImU32 to, float amount) {
    return ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(from), ImGui::ColorConvertU32ToFloat4(to), std::clamp(amount, 0.0f, 1.0f)));
}
ImU32 unpack(float packed) {
    const int value = static_cast<int>(packed);
    return IM_COL32(value >> 16 & 0xFF, value >> 8 & 0xFF, value & 0xFF, 255);
}
ImU32 structureColor(int id) {
    if (id >= 3 && id <= 5) return IM_COL32(224, 130, 108, 255);
    if (id == 13) return IM_COL32(168, 146, 209, 255);
    return IM_COL32(126, 194, 156, 255);
}
void structureIcon(ImDrawList* list, int id, ImVec2 center, float size, ImU32 color) {
    const float unit = size / 16.0f;
    const ImU32 main = tint(color, 1);
    const ImU32 dark = tint(blend(color, base, 0.7f), 1);
    const ImU32 light = tint(blend(color, ink, 0.55f), 1);
    const ImU32 pale = tint(blend(color, ink, 0.25f), 1);
    const auto point = [&](float x, float y) { return center + ImVec2{(x - 8.0f) * unit, (y - 8.0f) * unit}; };
    const auto box = [&](ImU32 shade, float x1, float y1, float x2, float y2) { list->AddRectFilled(point(x1, y1), point(x2, y2), shade); };
    const auto round = [&](ImU32 shade, float x1, float y1, float x2, float y2, float radius) { list->AddRectFilled(point(x1, y1), point(x2, y2), shade, radius * unit); };
    const auto frame = [&](ImU32 shade, float x1, float y1, float x2, float y2, float thickness, float radius) { list->AddRect(point(x1, y1), point(x2, y2), shade, radius * unit, 0, thickness * unit); };
    const auto line = [&](ImU32 shade, float x1, float y1, float x2, float y2, float thickness) { list->AddLine(point(x1, y1), point(x2, y2), shade, thickness * unit); };
    const auto tri = [&](ImU32 shade, float x1, float y1, float x2, float y2, float x3, float y3) { list->AddTriangleFilled(point(x1, y1), point(x2, y2), point(x3, y3), shade); };
    const auto dot = [&](ImU32 shade, float cx, float cy, float radius) { list->AddCircleFilled(point(cx, cy), radius * unit, shade); };
    const auto ring = [&](ImU32 shade, float cx, float cy, float radius, float thickness) { list->AddCircle(point(cx, cy), radius * unit, shade, 0, thickness * unit); };
    const auto quad = [&](ImU32 shade, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4) { list->AddQuadFilled(point(x1, y1), point(x2, y2), point(x3, y3), point(x4, y4), shade); };
    switch (id) {
    case 1:
        box(main, 11.2f, 2.2f, 12.8f, 6.0f);
        tri(main, 1.5f, 7.0f, 8.0f, 1.5f, 14.5f, 7.0f);
        box(main, 3.5f, 7.0f, 12.5f, 13.5f);
        box(dark, 7.0f, 9.2f, 9.0f, 13.5f);
        box(light, 4.8f, 8.6f, 6.2f, 10.0f);
        break;
    case 2:
        frame(main, 2.0f, 2.5f, 14.0f, 13.5f, 2.0f, 1.5f);
        dot(main, 8.0f, 8.0f, 3.2f);
        dot(dark, 8.0f, 8.0f, 1.5f);
        break;
    case 3:
        box(main, 2.0f, 8.5f, 14.0f, 13.5f);
        box(main, 5.0f, 4.0f, 11.0f, 13.5f);
        box(main, 5.2f, 2.5f, 6.8f, 4.5f);
        box(main, 7.2f, 2.5f, 8.8f, 4.5f);
        box(main, 9.2f, 2.5f, 10.8f, 4.5f);
        box(dark, 7.0f, 10.0f, 9.0f, 13.5f);
        box(dark, 3.0f, 10.5f, 4.4f, 12.0f);
        box(dark, 11.6f, 10.5f, 13.0f, 12.0f);
        break;
    case 4:
        tri(main, 5.4f, 5.2f, 2.6f, 1.5f, 6.4f, 4.0f);
        tri(main, 10.6f, 5.2f, 13.4f, 1.5f, 9.6f, 4.0f);
        round(main, 4.5f, 4.5f, 11.5f, 13.5f, 1.2f);
        box(main, 2.0f, 9.5f, 14.0f, 13.5f);
        box(dark, 7.0f, 10.0f, 9.0f, 13.5f);
        dot(dark, 8.0f, 10.0f, 1.0f);
        box(dark, 6.2f, 6.3f, 9.8f, 7.4f);
        break;
    case 5:
        frame(main, 2.5f, 2.0f, 13.5f, 14.0f, 2.0f, 1.5f);
        tri(light, 8.0f, 4.2f, 5.5f, 9.8f, 10.5f, 9.8f);
        dot(light, 8.0f, 9.6f, 2.2f);
        break;
    case 6:
        tri(main, 1.0f, 13.5f, 8.0f, 2.0f, 15.0f, 13.5f);
        line(pale, 4.2f, 9.2f, 11.8f, 9.2f, 1.2f);
        box(dark, 7.0f, 10.5f, 9.0f, 13.5f);
        break;
    case 7:
        box(main, 5.5f, 3.5f, 10.5f, 6.5f);
        box(main, 3.5f, 6.5f, 12.5f, 9.5f);
        box(main, 1.5f, 9.5f, 14.5f, 13.5f);
        box(dark, 7.0f, 10.2f, 9.0f, 13.5f);
        line(light, 2.8f, 9.8f, 2.8f, 12.2f, 1.0f);
        line(light, 5.2f, 9.8f, 5.2f, 11.2f, 1.0f);
        line(light, 10.8f, 9.8f, 10.8f, 11.2f, 1.0f);
        line(light, 13.2f, 9.8f, 13.2f, 12.2f, 1.0f);
        break;
    case 8:
        dot(main, 8.0f, 7.0f, 1.8f);
        ring(main, 8.0f, 7.0f, 4.3f, 1.4f);
        ring(main, 8.0f, 7.0f, 6.6f, 1.1f);
        line(main, 5.4f, 12.3f, 4.4f, 15.2f, 1.3f);
        line(main, 8.0f, 13.6f, 8.0f, 15.5f, 1.3f);
        line(main, 10.6f, 12.3f, 11.6f, 15.2f, 1.3f);
        break;
    case 9:
        tri(main, 4.5f, 3.2f, 8.0f, 1.2f, 11.5f, 3.2f);
        box(main, 5.0f, 3.2f, 11.0f, 11.0f);
        box(main, 2.0f, 6.0f, 5.0f, 11.0f);
        box(main, 11.0f, 6.0f, 14.0f, 11.0f);
        box(dark, 7.0f, 6.2f, 9.0f, 10.8f);
        line(light, 1.4f, 13.2f, 4.4f, 12.2f, 1.3f);
        line(light, 4.4f, 12.2f, 7.4f, 13.2f, 1.3f);
        line(light, 7.4f, 13.2f, 10.4f, 12.2f, 1.3f);
        line(light, 10.4f, 12.2f, 14.6f, 13.2f, 1.3f);
        break;
    case 10:
        tri(main, 1.0f, 7.5f, 4.2f, 3.0f, 8.5f, 7.5f);
        tri(main, 7.5f, 7.5f, 11.8f, 3.0f, 15.0f, 7.5f);
        box(main, 2.0f, 7.5f, 14.0f, 13.5f);
        box(dark, 7.2f, 9.5f, 8.8f, 13.5f);
        box(dark, 3.5f, 9.0f, 5.2f, 10.8f);
        box(dark, 10.8f, 9.0f, 12.5f, 10.8f);
        break;
    case 11:
        line(main, 11.0f, 1.2f, 11.0f, 4.6f, 1.4f);
        tri(main, 11.0f, 1.2f, 14.2f, 2.2f, 11.0f, 3.4f);
        box(main, 3.3f, 4.3f, 12.7f, 7.3f);
        box(main, 5.0f, 7.3f, 11.0f, 14.0f);
        box(dark, 7.1f, 9.6f, 8.9f, 12.0f);
        break;
    case 12:
        frame(main, 2.5f, 2.5f, 13.5f, 12.5f, 1.8f, 1.2f);
        line(main, 6.0f, 2.8f, 6.0f, 12.2f, 1.4f);
        line(main, 10.0f, 2.8f, 10.0f, 12.2f, 1.4f);
        line(main, 2.8f, 7.5f, 13.2f, 7.5f, 1.4f);
        round(main, 4.5f, 12.5f, 11.5f, 14.2f, 0.6f);
        dot(light, 8.0f, 5.1f, 1.1f);
        break;
    case 13:
        tri(main, 8.0f, 1.0f, 5.8f, 4.5f, 10.2f, 4.5f);
        box(main, 6.5f, 4.5f, 9.5f, 8.5f);
        box(main, 5.5f, 8.5f, 10.5f, 14.0f);
        box(main, 3.0f, 9.5f, 5.5f, 11.5f);
        box(main, 10.5f, 9.5f, 13.0f, 11.5f);
        line(light, 5.5f, 8.5f, 10.5f, 8.5f, 1.2f);
        box(dark, 7.4f, 10.8f, 8.6f, 12.8f);
        break;
    case 14:
        box(main, 3.0f, 2.0f, 5.0f, 14.0f);
        box(main, 3.0f, 2.0f, 9.5f, 4.0f);
        box(main, 5.0f, 12.0f, 11.5f, 14.0f);
        box(main, 11.0f, 9.0f, 13.0f, 14.0f);
        round(light, 10.5f, 4.6f, 13.5f, 7.6f, 0.8f);
        line(dark, 4.0f, 5.2f, 4.0f, 8.2f, 1.0f);
        break;
    case 15:
        line(main, 4.5f, 11.5f, 4.0f, 14.3f, 1.5f);
        line(main, 11.5f, 11.5f, 12.0f, 14.3f, 1.5f);
        round(main, 3.5f, 7.5f, 12.5f, 12.8f, 2.4f);
        round(main, 2.0f, 6.0f, 14.0f, 8.0f, 1.0f);
        dot(light, 5.5f, 4.0f, 1.3f);
        dot(light, 8.0f, 2.8f, 1.1f);
        dot(light, 10.6f, 4.1f, 1.2f);
        break;
    case 16:
        list->PathArcTo(point(8.0f, 13.0f), 7.0f * unit, IM_PI, IM_PI * 2.0f, 24);
        list->PathFillConvex(main);
        line(pale, 1.8f, 11.2f, 6.3f, 11.2f, 1.0f);
        line(pale, 9.7f, 11.2f, 14.2f, 11.2f, 1.0f);
        line(pale, 4.4f, 8.5f, 11.6f, 8.5f, 1.0f);
        box(dark, 6.5f, 9.5f, 9.5f, 13.2f);
        dot(dark, 8.0f, 9.5f, 1.5f);
        break;
    case 17:
        quad(main, 2.0f, 9.5f, 14.0f, 9.5f, 12.0f, 13.5f, 4.0f, 13.5f);
        line(main, 8.0f, 2.0f, 8.0f, 10.0f, 1.6f);
        tri(light, 8.8f, 3.0f, 8.8f, 8.8f, 13.2f, 8.8f);
        line(light, 2.2f, 14.7f, 5.2f, 13.9f, 1.2f);
        line(light, 10.8f, 13.9f, 13.8f, 14.7f, 1.2f);
        break;
    case 18:
        box(main, 3.0f, 5.0f, 5.0f, 12.5f);
        round(main, 2.2f, 4.0f, 5.8f, 5.6f, 0.5f);
        box(main, 11.0f, 8.0f, 13.0f, 12.5f);
        round(main, 10.2f, 7.0f, 13.8f, 8.4f, 0.5f);
        round(main, 6.5f, 10.5f, 9.0f, 12.5f, 0.5f);
        line(light, 1.4f, 14.0f, 4.4f, 13.2f, 1.2f);
        line(light, 4.4f, 13.2f, 7.4f, 14.0f, 1.2f);
        line(light, 7.4f, 14.0f, 10.4f, 13.2f, 1.2f);
        line(light, 10.4f, 13.2f, 14.6f, 14.0f, 1.2f);
        break;
    case 19:
        box(main, 2.0f, 6.0f, 4.5f, 13.0f);
        round(main, 1.5f, 4.8f, 8.5f, 6.4f, 0.6f);
        box(main, 11.5f, 8.0f, 14.0f, 13.0f);
        round(main, 6.0f, 9.0f, 8.2f, 10.6f, 0.4f);
        round(main, 9.2f, 11.5f, 11.0f, 13.0f, 0.4f);
        line(light, 2.4f, 14.4f, 5.0f, 14.4f, 1.2f);
        line(light, 6.4f, 14.4f, 9.0f, 14.4f, 1.2f);
        line(light, 10.4f, 14.4f, 13.0f, 14.4f, 1.2f);
        break;
    default:
        dot(main, 8.0f, 8.0f, 3.0f);
        dot(dark, 8.0f, 8.0f, 1.2f);
        break;
    }
}
float spring(ImGuiID id, float target, float stiffness, float damping) {
    Spring& state = springs.try_emplace(id, Spring{target, 0}).first->second;
    const float step = std::min(ImGui::GetIO().DeltaTime, 0.033f) / 4;
    for (int index = 0; index < 4; ++index) {
        state.speed += ((target - state.value) * stiffness - state.speed * damping) * step;
        state.value += state.speed * step;
    }
    return state.value;
}
void write(ImDrawList* list, ImFont* font, float size, ImVec2 place, ImU32 color, const std::string& text, float wrap) {
    list->AddText(font, size * scale, {std::floor(place.x), std::floor(place.y)}, tint(color, 1), text.c_str(), nullptr, wrap);
}
ImVec2 measure(ImFont* font, float size, const std::string& text, float wrap) {
    return font->CalcTextSizeA(size * scale, 10000, wrap, text.c_str());
}
void prepare() {
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    medium = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(mediumFont), sizeof(mediumFont), 16, &config);
    strong = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(strongFont), sizeof(strongFont), 16, &config);
}
}
