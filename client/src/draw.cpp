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
