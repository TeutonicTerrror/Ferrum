// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "ui.hpp"
#include "effects.hpp"
#include "draw.hpp"
#include "game.hpp"
#include "hud.hpp"
#include "input.hpp"
#include "world.hpp"
#include <sstream>
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <string>
#include <vector>
namespace ferrum::ui {
namespace {
using namespace draw;
constexpr float menuWidth = 920;
constexpr float menuHeight = 560;
constexpr float railWidth = 176;
constexpr float headHeight = 68;
constexpr float tileHeight = 88;
constexpr float tileGap = 8;
constexpr float controlWidth = 260;
constexpr int columns = 3;
constexpr int all = -1;
struct Scroll {
    float target = 0;
    float shown = 0;
    float content = 0;
};

std::atomic<bool> isOpen = false;
std::atomic<bool> mapOpen = false;
std::atomic<bool> capturing = false;
std::atomic<bool> writing = false;
std::atomic<bool> leaving = false;
bool openHandled = false;
bool editing = false;
bool presetsOpen = false;
int* capture = nullptr;
int category = all;
Module* page = nullptr;
Scroll gridScroll;
Scroll pageScroll;
Scroll panelScroll;
Scroll presetScroll;
int structureDimension = 0;
std::string structureSource;
std::array<char, 64> search{};
std::array<char, 64> presetName{};
std::array<char, 256> draft{};
const Setting* drafted = nullptr;

bool area(const char* id, ImVec2 from, ImVec2 to) {
    ImGui::SetCursorScreenPos(from);
    return ImGui::InvisibleButton(id, {std::max(1.0f, to.x - from.x), std::max(1.0f, to.y - from.y)});
}
float glow(const char* id, float strength) {
    return std::clamp(spring(ImGui::GetID(id), strength), 0.0f, 1.0f);
}
void switchPlate(ImDrawList* list, ImVec2 from, bool on) {
    const float travel = glow("knob", on ? 1.0f : 0.0f);
    const float width = 36 * scale;
    const float height = 20 * scale;
    const float radius = height / 2;
    list->AddRectFilled(from, {from.x + width, from.y + height}, tint(blend(lifted, bright, travel), 1), radius);
    list->AddCircleFilled({from.x + radius + travel * (width - height), from.y + radius}, 7 * scale, tint(blend(quiet, base, travel), 1));
}
bool button(ImDrawList* list, const char* id, const std::string& label, ImVec2 from, ImVec2 to, bool hot = false) {
    const bool pressed = area(id, from, to);
    const float lift = spring(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f);
    const float inset = ImGui::IsItemActive() ? scale : 0;
    const ImVec2 size = measure(medium, 15, label);
    list->AddRectFilled({from.x + inset, from.y + inset}, {to.x - inset, to.y - inset}, tint(hot ? blend(bright, IM_COL32_WHITE, lift) : blend(raised, lifted, lift), 1), 8 * scale);
    write(list, medium, 15, {(from.x + to.x - size.x) / 2, (from.y + to.y - size.y) / 2}, hot ? base : ink, label);
    return pressed;
}
bool field(const char* id, const char* hint, char* buffer, std::size_t capacity, ImVec2 from, float width, bool search = false) {
    const float pad = (34 * scale - 15 * scale) / 2;
    ImGui::PushFont(medium, 15 * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2((search ? 38 : 12) * scale, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8 * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, sunken);
    ImGui::PushStyleColor(ImGuiCol_Text, ink);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, quiet);
    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, IM_COL32(233, 233, 230, 70));
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, ink);
    ImGui::SetCursorScreenPos(from);
    ImGui::SetNextItemWidth(width);
    ImGui::InputTextWithHint(id, hint, buffer, capacity);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    if (search) {
        ImDrawList* list = ImGui::GetWindowDrawList();
        const float x = from.x + 18.5f * scale;
        const float y = from.y + 16 * scale;
        const ImU32 color = tint(quiet, 1);
        list->AddCircle({x, y}, 4.5f * scale, color, 0, 1.5f * scale);
        list->AddLine({x + 3.2f * scale, y + 3.2f * scale}, {x + 7 * scale, y + 7 * scale}, color, 1.5f * scale);
    }
    if (ImGui::IsItemActive()) writing = true;
    return ImGui::IsItemDeactivatedAfterEdit();
}
void beginScroll(Scroll& scroll, ImVec2 from, ImVec2 to) {
    const float reach = std::max(0.0f, scroll.content - (to.y - from.y));
    if (ImGui::IsMouseHoveringRect(from, to, false)) scroll.target -= ImGui::GetIO().MouseWheel * 96 * scale;
    scroll.target = std::clamp(scroll.target, 0.0f, reach);
    scroll.shown += (scroll.target - scroll.shown) * (1 - std::exp(-ImGui::GetIO().DeltaTime * 22));
    ImGui::PushClipRect(from, to, true);
}
void endScroll(ImDrawList* list, Scroll& scroll, ImVec2 from, ImVec2 to, float content) {
    const float view = to.y - from.y;
    ImGui::PopClipRect();
    scroll.content = content;
    if (content <= view + 1) return;
    const float length = std::max(32 * scale, view * view / content);
    const float track = view - length;
    const float top = from.y + track * scroll.shown / (content - view);
    area("scrollbar", {to.x + 4 * scale, top}, {to.x + 18 * scale, top + length});
    if (ImGui::IsItemActive()) scroll.target = std::clamp(scroll.target + ImGui::GetIO().MouseDelta.y * (content - view) / track, 0.0f, content - view);
    if (ImGui::IsItemActive()) scroll.shown = scroll.target;
    list->AddRectFilled({to.x + 8 * scale, top}, {to.x + 12 * scale, top + length}, tint(ImGui::IsItemHovered() || ImGui::IsItemActive() ? quiet : lifted, 1), 2 * scale);
}
void show(Module& entry) {
    page = &entry;
    pageScroll = {};
    drafted = nullptr;
}
void flip(Module& entry) {
    entry.enabled = !entry.enabled;
    saveConfig();
}
void flipFavorite(Module& entry) {
    entry.favorite = !entry.favorite;
    saveConfig();
}
void tuneIcon(ImDrawList* list, ImVec2 center, ImU32 color) {
    const float half = 7 * scale;
    const float line = 1.5f * scale;
    for (int row = 0; row < 2; ++row) {
        const float y = center.y + (row ? 4 : -4) * scale;
        const float knob = center.x + (row ? -3 : 3) * scale;
        list->AddLine({center.x - half, y}, {knob - 2.5f * scale, y}, tint(color, 1), line);
        list->AddLine({knob + 2.5f * scale, y}, {center.x + half, y}, tint(color, 1), line);
        list->AddCircle({knob, y}, 2.5f * scale, tint(color, 1), 0, line);
    }
}
void starIcon(ImDrawList* list, ImVec2 center, float radius, ImU32 color, bool filled) {
    ImVec2 points[10];
    for (int index = 0; index < 10; ++index) {
        const float angle = -IM_PI / 2 + static_cast<float>(index) * IM_PI / 5;
        const float reach = index % 2 == 0 ? radius : radius * 0.45f;
        points[index] = {center.x + std::cos(angle) * reach, center.y + std::sin(angle) * reach};
    }
    if (filled) list->AddConvexPolyFilled(points, 10, color);
    else list->AddPolyline(points, 10, color, ImDrawFlags_Closed, 1.5f * scale);
}
void brandMark(ImDrawList* list, ImVec2 from, float size) {
    const float unit = size / 512.0f;
    const auto point = [&](float x, float y) { return from + ImVec2{x * unit, y * unit}; };
    list->AddRectFilled(from, from + ImVec2{size, size}, tint(base, 1), 112 * unit);
    list->PathLineTo(point(126, 174));
    list->PathBezierCubicCurveTo(point(126, 118), point(162, 86), point(216, 86));
    list->PathBezierCubicCurveTo(point(262, 86), point(292, 98), point(334, 90));
    list->PathBezierCubicCurveTo(point(372, 83), point(404, 104), point(404, 142));
    list->PathBezierCubicCurveTo(point(404, 180), point(374, 200), point(336, 196));
    list->PathBezierCubicCurveTo(point(308, 193), point(286, 190), point(262, 198));
    list->PathBezierCubicCurveTo(point(238, 206), point(236, 232), point(262, 238));
    list->PathBezierCubicCurveTo(point(282, 242), point(296, 236), point(318, 236));
    list->PathBezierCubicCurveTo(point(348, 236), point(366, 254), point(366, 282));
    list->PathBezierCubicCurveTo(point(366, 310), point(344, 328), point(314, 326));
    list->PathBezierCubicCurveTo(point(290, 324), point(270, 320), point(252, 334));
    list->PathBezierCubicCurveTo(point(234, 348), point(238, 366), point(238, 380));
    list->PathBezierCubicCurveTo(point(238, 408), point(214, 428), point(184, 428));
    list->PathBezierCubicCurveTo(point(150, 428), point(126, 406), point(126, 372));
    list->PathBezierCubicCurveTo(point(126, 330), point(138, 310), point(136, 274));
    list->PathBezierCubicCurveTo(point(134, 236), point(126, 214), point(126, 174));
    list->PathFillConcave(tint(IM_COL32(239, 239, 236, 255), 1));
}
bool adjustable(const Module& entry) {
    return entry.bindable || !entry.settings.empty() || entry.surface != Surface::None;
}
void tile(ImDrawList* list, Module& entry, ImVec2 from, ImVec2 to) {
    const ImVec2 corner{to.x - 40 * scale, to.y - 38 * scale};
    const bool settings = adjustable(entry);
    const std::string note = entry.available ? entry.description : "Not supported on this game version";
    ImGui::PushID(entry.key.c_str());
    ImGui::SetNextItemAllowOverlap();
    if (area("tile", from, to) && entry.available) flip(entry);
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem);
    if (settings && hovered && ImGui::IsMouseClicked(1)) show(entry);
    const float lift = glow("lift", hovered ? 1.0f : 0.0f);
    const float active = glow("active", entry.enabled && entry.available ? 1.0f : 0.0f);
    list->AddRectFilled(from, to, tint(blend(blend(sunken, raised, active), lifted, lift * 0.5f), 1), 10 * scale);
    write(list, medium, 16, from + ImVec2{14 * scale, 12 * scale}, blend(quiet, ink, entry.available ? 0.7f + active * 0.3f : 0.0f), entry.name);
    write(list, medium, 14, from + ImVec2{14 * scale, 38 * scale}, quiet, note, to.x - from.x - 92 * scale);
    if (entry.available) switchPlate(list, {to.x - 50 * scale, from.y + 12 * scale}, entry.enabled);
    const ImVec2 star{to.x - 78 * scale, to.y - 38 * scale};
    if (area("favorite", star, star + ImVec2{34 * scale, 30 * scale})) flipFavorite(entry);
    const float heat = glow("star", ImGui::IsItemHovered() ? 1.0f : 0.0f);
    if (heat > 0.01f) list->AddRectFilled(star, star + ImVec2{34 * scale, 30 * scale}, tint(IM_COL32_WHITE, heat * 0.12f), 7 * scale);
    starIcon(list, star + ImVec2{17 * scale, 15 * scale}, 8 * scale, tint(entry.favorite ? bright : blend(quiet, ink, heat), 1), entry.favorite);
    if (settings) {
        if (area("settings", corner, corner + ImVec2{32 * scale, 30 * scale})) show(entry);
        const float gearHeat = glow("gear", ImGui::IsItemHovered() ? 1.0f : 0.0f);
        if (gearHeat > 0.01f) list->AddRectFilled(corner, corner + ImVec2{32 * scale, 30 * scale}, tint(IM_COL32_WHITE, gearHeat * 0.12f), 7 * scale);
        tuneIcon(list, corner + ImVec2{16 * scale, 15 * scale}, blend(quiet, ink, gearHeat));
    }
    ImGui::PopID();
}
bool matches(const Module& entry) {
    const auto same = [](char left, char right) { return std::tolower(static_cast<unsigned char>(left)) == std::tolower(static_cast<unsigned char>(right)); };
    const std::string_view query(search.data());
    if (query.empty()) return category == all || static_cast<int>(entry.category) == category;
    return !std::ranges::search(entry.name, query, same).empty() || !std::ranges::search(entry.description, query, same).empty();
}
void grid(ImDrawList* list, ImVec2 from, ImVec2 to) {
    const ImVec2 top{from.x, from.y + headHeight * scale};
    const ImVec2 bottom{to.x, to.y - 2 * scale};
    const float gap = tileGap * scale;
    const float width = (to.x - from.x - gap * (columns - 1)) / columns;
    const float step = (tileHeight + tileGap) * scale;
    const std::string before = search.data();
    int index = 0;
    field("##search", "Search mods", search.data(), search.size(), {from.x, from.y + 20 * scale}, to.x - from.x, true);
    if (before != search.data()) gridScroll = {};
    beginScroll(gridScroll, top, bottom);
    std::vector<Module*> shown;
    for (Module& entry : modules()) {
        if (matches(entry)) shown.push_back(&entry);
    }
    std::stable_partition(shown.begin(), shown.end(), [](const Module* entry) { return entry->favorite; });
    for (Module* candidate : shown) {
        Module& entry = *candidate;
        const float x = from.x + static_cast<float>(index % columns) * (width + gap);
        const float y = std::floor(top.y + static_cast<float>(index / columns) * step - gridScroll.shown);
        ++index;
        if (y + step > top.y && y < bottom.y) tile(list, entry, {x, y}, {x + width, y + tileHeight * scale});
    }
    if (index == 0) write(list, medium, 15, top + ImVec2{0, 12 * scale}, quiet, std::format("No mods match {}", search.data()));
    endScroll(list, gridScroll, top, bottom, static_cast<float>((index + columns - 1) / columns) * step + 12 * scale);
}
std::string valueText(const Setting& setting) {
    if (setting.unit == "x" && setting.maximum <= 25) return std::format("{:.1f}x", setting.value);
    if (setting.unit == ":00") return std::format("{:02}:{:02}", static_cast<int>(setting.value), static_cast<int>(std::fmod(setting.value, 1.0f) * 60));
    return std::format("{:.0f}{}", setting.value, setting.unit);
}
void slider(ImDrawList* list, Setting& setting, float left, float right, float middle) {
    const std::string text = valueText(setting);
    const float end = right - 76 * scale;
    const float reach = end - left - 16 * scale;
    write(list, medium, 15, {right - measure(medium, 15, text).x, middle - 9 * scale}, ink, text);
    area("slider", {left, middle - 14 * scale}, {end, middle + 14 * scale});
    if (ImGui::IsItemActive()) {
        const float raw = setting.minimum + std::clamp((ImGui::GetIO().MousePos.x - left - 8 * scale) / reach, 0.0f, 1.0f) * (setting.maximum - setting.minimum);
        const float step = setting.unit == "x" || setting.unit == ":00" ? 0.5f : 1.0f;
        setting.value = std::clamp(std::round(raw / step) * step, setting.minimum, setting.maximum);
    }
    if (ImGui::IsItemDeactivated()) saveConfig();
    const float grip = glow("grip", ImGui::IsItemHovered() || ImGui::IsItemActive() ? 1.0f : 0.0f);
    const float filled = spring(ImGui::GetID("fill"), (setting.value - setting.minimum) / (setting.maximum - setting.minimum), 900, 60);
    const float knob = left + 8 * scale + std::clamp(filled, 0.0f, 1.0f) * reach;
    list->AddRectFilled({left, middle - 2 * scale}, {end, middle + 2 * scale}, tint(lifted, 1), 2 * scale);
    list->AddRectFilled({left, middle - 2 * scale}, {knob, middle + 2 * scale}, tint(bright, 1), 2 * scale);
    list->AddCircleFilled({knob, middle}, (7 + grip) * scale, tint(bright, 1));
}
void choices(ImDrawList* list, Setting& setting, float left, float right, float middle) {
    const ImVec2 from{left, middle - 17 * scale};
    if (setting.choices.size() > 3) {
        const int count = static_cast<int>(setting.choices.size());
        const int current = std::clamp(static_cast<int>(std::lround(setting.value)), 0, count - 1);
        const bool previous = button(list, "previous", "<", from, from + ImVec2{34 * scale, 34 * scale});
        const bool next = button(list, "next", ">", {right - 34 * scale, from.y}, {right, from.y + 34 * scale});
        if (previous || next) {
            setting.value = static_cast<float>((current + (next ? 1 : count - 1)) % count);
            saveConfig();
        }
        const auto& name = setting.choices[current];
        const auto size = measure(medium, 15, name);
        write(list, medium, 15, {(left + right - size.x) / 2, middle - size.y / 2}, ink, name);
        return;
    }
    const float step = (right - left) / static_cast<float>(setting.choices.size());
    const float place = spring(ImGui::GetID("choice"), setting.value, 900, 60);
    list->AddRectFilled(from, {right, from.y + 34 * scale}, tint(sunken, 1), 8 * scale);
    list->AddRectFilled({left + place * step + 2 * scale, from.y + 2 * scale}, {left + (place + 1) * step - 2 * scale, from.y + 32 * scale}, tint(lifted, 1), 6 * scale);
    for (std::size_t index = 0; index < setting.choices.size(); ++index) {
        const float x = left + static_cast<float>(index) * step;
        const ImVec2 size = measure(medium, 14, setting.choices[index]);
        const bool chosen = static_cast<std::size_t>(std::lround(setting.value)) == index;
        ImGui::PushID(static_cast<int>(index));
        if (area("pick", {x, from.y}, {x + step, from.y + 34 * scale})) {
            setting.value = static_cast<float>(index);
            saveConfig();
        }
        write(list, medium, 14, {x + (step - size.x) / 2, middle - size.y / 2}, chosen || ImGui::IsItemHovered() ? ink : quiet, setting.choices[index]);
        ImGui::PopID();
    }
}
void colorPicker(ImDrawList* list, Setting& setting, float left, float right, float top) {
    const int packed = static_cast<int>(setting.value);
    const std::string code = std::format("#{:06X}", packed);
    const ImVec2 swatch{right - 28 * scale, top + 14 * scale};
    float parts[3] = {static_cast<float>(packed >> 16 & 0xFF) / 255, static_cast<float>(packed >> 8 & 0xFF) / 255, static_cast<float>(packed & 0xFF) / 255};
    ImGui::PushFont(medium, 15 * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(8 * scale, 8 * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * scale, 3 * scale));
    ImGui::SetCursorScreenPos({left, top + 14 * scale});
    ImGui::SetNextItemWidth(180 * scale);
    if (ImGui::ColorPicker3("##color", parts, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoOptions)) {
        const auto part = [&](int index) { return static_cast<int>(std::lround(std::clamp(parts[index], 0.0f, 1.0f) * 255)); };
        setting.value = static_cast<float>(part(0) << 16 | part(1) << 8 | part(2));
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) saveConfig();
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    list->AddRectFilled(swatch, swatch + ImVec2{28 * scale, 28 * scale}, tint(unpack(setting.value), 1), 7 * scale);
    write(list, medium, 14, {right - measure(medium, 14, code).x, swatch.y + 36 * scale}, quiet, code);
}
void textField(Setting& setting, float left, float right, float middle) {
    if (drafted != &setting && !writing) {
        draft.fill(0);
        std::memcpy(draft.data(), setting.text.data(), std::min(setting.text.size(), draft.size() - 1));
        drafted = &setting;
    }
    if (field("##text", "Empty", draft.data(), draft.size(), {left, middle - 17 * scale}, right - left)) {
        setText(setting, draft.data());
        saveConfig();
    }
}
void keyButton(ImDrawList* list, const char* id, int& bind, ImVec2 from, ImVec2 to) {
    const bool waiting = capture == &bind;
    if (!button(list, id, waiting ? "Press a key" : keyName(bind), from, to, waiting)) return;
    capture = waiting ? nullptr : &bind;
    capturing = capture != nullptr;
    input::takePressed();
}
void updateCapture() {
    if (!capture) return;
    const int key = input::takePressed();
    if (!key) return;
    if (key != VK_ESCAPE) *capture = key;
    else if (capture != &menuKey()) *capture = 0;
    capture = nullptr;
    capturing = false;
    saveConfig();
}
void leave() {
    capture = nullptr;
    capturing = false;
    if (editing) {
        editing = false;
        hud::drop();
    } else if (presetsOpen) {
        presetsOpen = false;
    } else if (page) {
        page = nullptr;
    } else {
        isOpen = false;
    }
}
void settingsPage(ImDrawList* list, Module& entry, ImVec2 from, ImVec2 to) {
    const ImVec2 top{from.x, from.y + 108 * scale};
    const ImVec2 bottom{to.x, to.y - 2 * scale};
    const float left = to.x - controlWidth * scale;
    float y = top.y - pageScroll.shown;
    ImGui::PushID(entry.key.c_str());
    if (button(list, "back", "Back", {from.x, from.y + 20 * scale}, {from.x + 68 * scale, from.y + 54 * scale})) leave();
    write(list, medium, 20, {from.x + 84 * scale, from.y + 25 * scale}, ink, entry.name);
    write(list, medium, 15, {from.x, from.y + 70 * scale}, quiet, entry.available ? entry.description : "Not supported on this game version");
    if (entry.available) {
        if (area("switch", {to.x - 44 * scale, from.y + 20 * scale}, {to.x, from.y + 54 * scale})) flip(entry);
        switchPlate(list, {to.x - 36 * scale, from.y + 27 * scale}, entry.enabled);
    }
    beginScroll(pageScroll, top, bottom);
    const auto row = [&](const std::string& name, const std::string& note, float height) {
        const float middle = y + height * scale / 2;
        list->AddRectFilled({from.x, y}, {to.x, y + 1}, tint(IM_COL32_WHITE, 0.08f));
        write(list, medium, 15, {from.x, note.empty() ? y + 19 * scale : y + 10 * scale}, ink, name);
        if (!note.empty()) write(list, medium, 14, {from.x, y + 30 * scale}, quiet, note);
        y += height * scale;
        return middle;
    };
    if (entry.bindable) {
        const float middle = row(entry.triggers ? "Send key" : entry.holds ? "Key" : "Toggle key", entry.triggers || entry.holds ? "" : "Turns it on and off while you play", 58);
        keyButton(list, "bind", entry.bind, {to.x - 120 * scale, middle - 17 * scale}, {to.x, middle + 17 * scale});
    }
    for (Setting& setting : entry.settings) {
        ImGui::PushID(setting.id.c_str());
        const float start = y;
        const float middle = row(setting.name, setting.description, setting.kind == Kind::Color ? 188.0f : 58.0f);
        if (setting.kind == Kind::Toggle) {
            if (area("toggle", {from.x, start}, {to.x, y})) {
                setting.value = setting.value > 0.5f ? 0.0f : 1.0f;
                saveConfig();
            }
            switchPlate(list, {to.x - 36 * scale, middle - 10 * scale}, setting.value > 0.5f);
        }
        if (setting.kind == Kind::Slider) slider(list, setting, left, to.x, middle);
        if (setting.kind == Kind::Choice) choices(list, setting, left, to.x, middle);
        if (setting.kind == Kind::Color) colorPicker(list, setting, left, to.x, start);
        if (setting.kind == Kind::Text) textField(setting, left, to.x, middle);
        ImGui::PopID();
    }
    if (entry.surface != Surface::None) {
        const float middle = row("Position", "Drag it anywhere on the screen", 58);
        if (button(list, "move", "Move", {to.x - 120 * scale, middle - 17 * scale}, {to.x, middle + 17 * scale})) {
            entry.enabled = true;
            editing = true;
            saveConfig();
        }
    }
    if (entry.id == Id::AutoTotem || entry.id == Id::InstantPortal) {
        row("Hosted worlds", "Activate Ferrum Helpers in Behavior Packs and enable cheats", 58);
        if (entry.id == Id::InstantPortal) row("Temporary Creative mode", "Restores your previous game mode after entering the portal", 58);
        else row("Off-hand swap", "Moves the previous item into the totem’s inventory slot", 58);
    }
    if (entry.id == Id::GiveXP) {
        const bool ready = entry.enabled && game::inWorld() && world::snapshot().server.empty();
        const float center = row("Give XP", ready ? "Requires cheats in your own world" : "Enable Give XP in a world you host", 58);
        if (button(list, "give", "Give", {to.x - 120 * scale, center - 17 * scale}, {to.x, center + 17 * scale}) && ready) effects::giveXP();
    }
    const float middle = row("Defaults", "Puts back the settings above", 58);
    if (button(list, "reset", "Reset", {to.x - 120 * scale, middle - 17 * scale}, {to.x, middle + 17 * scale})) {
        resetModule(entry);
        drafted = nullptr;
    }
    endScroll(list, pageScroll, top, bottom, y + pageScroll.shown - top.y + 12 * scale);
    ImGui::PopID();
}
std::string trimmed(const char* value) {
    std::string text = value;
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.erase(text.begin());
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
    return text;
}
void presetsPage(ImDrawList* list, ImVec2 from, ImVec2 to) {
    const ImVec2 top{from.x, from.y + 160 * scale};
    const ImVec2 bottom{to.x, to.y - 2 * scale};
    if (button(list, "back", "Back", {from.x, from.y + 20 * scale}, {from.x + 68 * scale, from.y + 54 * scale})) leave();
    write(list, medium, 20, {from.x + 84 * scale, from.y + 25 * scale}, ink, "Config presets");
    write(list, medium, 15, {from.x, from.y + 70 * scale}, quiet, "Save your setup, then load it at any time");
    const float entryY = from.y + 104 * scale;
    field("##preset", "Preset name", presetName.data(), presetName.size(), {from.x, entryY}, 300 * scale);
    if (button(list, "savePreset", "Save", {from.x + 312 * scale, entryY}, {from.x + 396 * scale, entryY + 34 * scale}, true)) {
        const std::string name = trimmed(presetName.data());
        if (!name.empty()) savePreset(name);
    }
    write(list, medium, 14, {from.x + 412 * scale, entryY + 10 * scale}, quiet, "The same name overwrites");
    const std::vector<std::string> names = configPresets();
    constexpr float rowHeight = 52;
    constexpr float rowStep = 60;
    const float rowHeightScaled = rowHeight * scale;
    const float rowStepScaled = rowStep * scale;
    beginScroll(presetScroll, top, bottom);
    for (std::size_t index = 0; index < names.size(); ++index) {
        const float y = std::floor(top.y + static_cast<float>(index) * rowStepScaled - presetScroll.shown);
        if (y + rowStepScaled <= top.y || y >= bottom.y) continue;
        const float buttonY = y + (rowHeightScaled - 34 * scale) / 2;
        const float right = to.x - 10 * scale;
        const float loadX = right - 152 * scale;
        ImGui::PushID(static_cast<int>(index));
        list->AddRectFilled({from.x, y}, {to.x, y + rowHeightScaled}, tint(raised, 1), 8 * scale);
        write(list, medium, 16, {from.x + 16 * scale, y + (rowHeightScaled - measure(medium, 16, "Ag").y) / 2}, ink, names[index], loadX - from.x - 28 * scale);
        if (button(list, "load", "Load", {loadX, buttonY}, {loadX + 72 * scale, buttonY + 34 * scale})) {
            if (loadPreset(names[index])) drafted = nullptr;
        }
        if (button(list, "delete", "Delete", {right - 72 * scale, buttonY}, {right, buttonY + 34 * scale})) deletePreset(names[index]);
        ImGui::PopID();
    }
    if (names.empty()) write(list, medium, 15, top + ImVec2{0, 12 * scale}, quiet, "No presets yet");
    endScroll(list, presetScroll, top, bottom, static_cast<float>(names.size()) * rowStepScaled + 12 * scale);
}
struct Location {
    int id = 0;
    const char* name = "";
    bool nether = false;
    bool end = false;
    bool found = false;
    bool failed = false;
    long long x = 0;
    long long z = 0;
    std::string y = "-";
};
struct Lookup {
    unsigned long long token = 0;
    ULONGLONG started = 0;
    ULONGLONG check = 0;
    std::string status = "idle";
    std::string source;
    std::string seed;
    long long requestX = 0;
    long long requestZ = 0;
    std::vector<Location> rows;
};
Lookup lookup;
bool liveReady = false;
long long liveX = 0;
long long liveZ = 0;
std::string liveSource;
std::string liveServer;
constexpr int minorFirst = 14;
constexpr float structureWidth = 720;
constexpr float structureTop = 124;
constexpr float structureRow = 48;
constexpr float structureRowHeight = 44;
constexpr int structureVisible = 8;
constexpr float sliderTop = 58;
constexpr float sliderHeight = 32;
long long floorEighth(long long value) {
    return value / 8 - (value % 8 < 0);
}
int dimensionIndex(const std::string& source) {
    return source == "nether" ? 1 : source == "end" ? 2 : 0;
}
long long viewAxis(long long value, int from, int to) {
    if (from == to) return value;
    const long long overworld = from == 1 ? value * 8 : value;
    return to == 1 ? floorEighth(overworld) : overworld;
}
double locationDistance(const Location& row) {
    const int from = row.end ? 2 : row.nether ? 1 : 0;
    const int live = dimensionIndex(liveSource);
    const long long x = viewAxis(row.x, from, live);
    const long long z = viewAxis(row.z, from, live);
    return std::hypot(static_cast<double>(x - liveX), static_cast<double>(z - liveZ));
}
double panelDistance(const Location& row) {
    const int from = row.end ? 2 : row.nether ? 1 : 0;
    const int live = dimensionIndex(liveSource);
    const long long px = viewAxis(liveX, live, structureDimension);
    const long long pz = viewAxis(liveZ, live, structureDimension);
    const long long x = viewAxis(row.x, from, structureDimension);
    const long long z = viewAxis(row.z, from, structureDimension);
    return std::hypot(static_cast<double>(x - px), static_cast<double>(z - pz));
}
void rebuildRows() {
    lookup.rows.clear();
    if (liveSource == "end") {
        lookup.rows.push_back({13, "End City", false, true});
        return;
    }
    for (const StructureType& info : structureTypes) {
        if (info.id == 13) continue;
        lookup.rows.push_back({info.id, info.name, info.id >= 3 && info.id <= 5, false});
    }
}
void requestLocations() {
    if (!liveReady) return;
    const auto now = GetTickCount64();
    const auto seed = module(Id::Chunkbase).text("seed");
    if (lookup.rows.empty() || lookup.source != liveSource) {
        rebuildRows();
        panelScroll = {};
    }
    lookup.source = liveSource;
    lookup.seed = seed;
    lookup.requestX = liveX;
    lookup.requestZ = liveZ;
    lookup.started = now;
    lookup.check = 0;
    lookup.token = (now << 16) ^ GetCurrentProcessId();
    if (!liveServer.empty() && seed.empty()) {
        lookup.status = "seed";
        return;
    }
    const auto pending = clientFolder() / "map.tmp";
    std::ofstream request(pending, std::ios::trunc);
    request << lookup.token << ' ' << liveSource << ' ' << liveX << ' ' << liveZ << ' ' << (seed.empty() ? "auto" : seed);
    request.close();
    std::error_code error;
    if (request) std::filesystem::rename(pending, clientFolder() / "map.request", error);
    lookup.status = (!request || error) ? "error" : "loading";
}
void pollLocations() {
    const auto now = GetTickCount64();
    if (lookup.status != "loading" || now < lookup.check) return;
    lookup.check = now + 50;
    if (now - lookup.started > 4000) {
        lookup.status = "timeout";
        return;
    }
    std::ifstream input(clientFolder() / "map.results");
    unsigned long long token = 0;
    std::string status;
    if (!(input >> token >> status) || token != lookup.token || status == "loading") return;
    for (Location& row : lookup.rows) {
        row.found = false;
        row.failed = false;
    }
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream record(line);
        int id = 0;
        long long x = 0;
        long long z = 0;
        std::string y;
        if (!(record >> id >> x >> y >> z)) continue;
        auto row = std::ranges::find(lookup.rows, id, &Location::id);
        if (row == lookup.rows.end()) continue;
        row->found = true;
        row->x = x;
        row->y = y;
        row->z = z;
    }
    if (status == "done") for (Location& row : lookup.rows) row.failed = !row.found;
    lookup.status = status;
}
void updateLookup() {
    if (!module(Id::Chunkbase).enabled) return;
    const auto snapshot = world::snapshot();
    if (!snapshot.inside) {
        if (liveReady) {
            liveReady = false;
            lookup.status = "idle";
            lookup.rows.clear();
            lookup.source.clear();
        }
        return;
    }
    const auto feet = world::feet(snapshot.position);
    liveReady = true;
    liveX = feet.x;
    liveZ = feet.z;
    liveSource = snapshot.dimension == "Nether" ? "nether" : snapshot.dimension == "TheEnd" ? "end" : "overworld";
    if (liveSource != structureSource) {
        structureSource = liveSource;
        structureDimension = dimensionIndex(liveSource);
    }
    liveServer = snapshot.server;
    const auto seed = module(Id::Chunkbase).text("seed");
    pollLocations();
    if (lookup.status == "loading") return;
    const long long dx = liveX - lookup.requestX;
    const long long dz = liveZ - lookup.requestZ;
    const bool moved = dx * dx + dz * dz >= 256;
    if (lookup.rows.empty() || lookup.source != liveSource || lookup.seed != seed || moved || lookup.status == "idle") requestLocations();
}
void toggleStructure(int id) {
    Module& entry = module(Id::Chunkbase);
    const std::string key = structureSetting(id);
    for (Setting& setting : entry.settings) {
        if (setting.id == key) {
            setting.value = setting.value > 0.5f ? 0.0f : 1.0f;
            saveConfig();
            return;
        }
    }
}
void structurePanel(ImDrawList* list, ImVec2 screen) {
    constexpr float iconX = 40;
    constexpr float nameX = 56;
    constexpr float distanceX = 300;
    constexpr float xX = 376;
    constexpr float yX = 452;
    constexpr float zX = 528;
    constexpr float dimensionX = 572;
    constexpr float margin = 24;
    const bool minor = module(Id::Chunkbase).flag("minor");
    const bool loading = lookup.status == "loading";
    const bool failed = lookup.status == "seed" || lookup.status == "error" || lookup.status == "timeout";
    std::vector<const Location*> rows;
    if (!failed) {
        for (const Location& row : lookup.rows) {
            if (!minor && row.id >= minorFirst) continue;
            rows.push_back(&row);
        }
    }
    std::ranges::sort(rows, [](const Location* left, const Location* right) {
        if (left->found != right->found) return left->found;
        if (!left->found) return left->id < right->id;
        const double a = panelDistance(*left);
        const double b = panelDistance(*right);
        if (a != b) return a < b;
        return left->id < right->id;
    });
    const int visible = std::max(1, std::min(static_cast<int>(rows.size()), structureVisible));
    const float viewDesign = failed ? 0.0f : static_cast<float>(visible) * structureRow;
    const float height = failed ? 152.0f : structureTop + viewDesign + 16.0f;
    const ImVec2 origin = (screen - ImVec2{structureWidth * scale, height * scale}) * 0.5f;
    const auto at = [&](float x, float y) { return origin + ImVec2{x * scale, y * scale}; };
    const auto centerY = [&](float top, float rowHeight, ImFont* font, float size) {
        return top + (rowHeight - measure(font, size, "Ag").y / scale) / 2;
    };
    const auto textRight = [&](float edge, float y, const std::string& text, float size, ImU32 color) {
        write(list, medium, size, at(edge - measure(medium, size, text).x / scale, y), color, text);
    };
    list->AddRectFilled({0, 0}, screen, tint(IM_COL32_BLACK, 0.45f));
    list->AddRectFilled(origin, at(structureWidth, height), tint(base, 1), 14 * scale);
    write(list, strong, 20, at(margin, centerY(16, 34, strong, 20)), ink, "Nearby structures");
    if (button(list, "refreshMap", "Refresh", at(structureWidth - 200, 16), at(structureWidth - 116, 50))) requestLocations();
    if (button(list, "closeMap", "Close", at(structureWidth - 108, 16), at(structureWidth - margin, 50))) isOpen = false;
    if (failed) {
        const char* status = "Seed required";
        const char* note = "Set a seed override in Structure Finder settings";
        if (lookup.status == "timeout") {
            status = "Search timed out";
            note = "Refresh to try again";
        } else if (lookup.status == "error") {
            status = "Search unavailable";
            note = "Refresh to try again";
        }
        write(list, strong, 16, at(margin, 80), ink, status);
        write(list, medium, 14, at(margin, 108), quiet, note);
        return;
    }
    const float statusX = margin + measure(strong, 20, "Nearby structures").x / scale + 12;
    if (loading) {
        const char* statusText = std::ranges::any_of(rows, [](const Location* row) { return row->found; }) ? "Updating" : "Searching";
        write(list, medium, 14, at(statusX, centerY(16, 34, medium, 14)), quiet, statusText);
    }
    static constexpr std::array<const char*, 3> dimensionNames = {"Overworld", "Nether", "The End"};
    constexpr float sliderWidth = 300;
    const float sliderLeft = structureWidth - margin - sliderWidth;
    const float sliderRight = structureWidth - margin;
    const float sliderTextY = centerY(sliderTop, sliderHeight, medium, 14);
    const float step = sliderWidth / 3;
    const float place = spring(ImGui::GetID("structureView"), static_cast<float>(structureDimension), 900, 60);
    write(list, medium, 14, at(margin, sliderTextY), quiet, "Coordinates");
    list->AddRectFilled(at(sliderLeft, sliderTop), at(sliderRight, sliderTop + sliderHeight), tint(sunken, 1), 8 * scale);
    list->AddRectFilled(at(sliderLeft + place * step + 2, sliderTop + 2), at(sliderLeft + (place + 1) * step - 2, sliderTop + sliderHeight - 2), tint(lifted, 1), 6 * scale);
    for (int index = 0; index < 3; ++index) {
        const float x = sliderLeft + static_cast<float>(index) * step;
        ImGui::PushID(index);
        if (area("dimension", at(x, sliderTop), at(x + step, sliderTop + sliderHeight))) structureDimension = index;
        const ImVec2 size = measure(medium, 14, dimensionNames[static_cast<std::size_t>(index)]);
        write(list, medium, 14, at(x + (step - size.x / scale) / 2, sliderTextY), structureDimension == index || ImGui::IsItemHovered() ? ink : quiet, dimensionNames[static_cast<std::size_t>(index)]);
        ImGui::PopID();
    }
    const float headerY = centerY(94, 20, medium, 14);
    write(list, medium, 14, at(nameX, headerY), quiet, "Structure");
    textRight(distanceX, headerY, "Distance", 14, quiet);
    textRight(xX, headerY, "X", 14, quiet);
    textRight(yX, headerY, "Y", 14, quiet);
    textRight(zX, headerY, "Z", 14, quiet);
    write(list, medium, 14, at(dimensionX, headerY), quiet, "Dimension");
    textRight(structureWidth - margin, headerY, "HUD", 14, quiet);
    const ImVec2 from = at(margin, structureTop);
    const ImVec2 to = at(structureWidth - margin, structureTop + viewDesign);
    beginScroll(panelScroll, from, to);
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const Location& row = *rows[index];
        const float y = structureTop + static_cast<float>(index) * structureRow - panelScroll.shown / scale;
        if (y + structureRow <= structureTop || y >= structureTop + viewDesign) continue;
        const bool nether = row.nether;
        const bool end = row.end;
        const int nativeDimension = end ? 2 : nether ? 1 : 0;
        const bool sameDimension = structureDimension == nativeDimension;
        list->AddRectFilled(at(margin, y), at(structureWidth - margin, y + structureRowHeight), tint(raised, 1), 8 * scale);
        structureIcon(list, row.id, at(iconX, y + structureRowHeight / 2), 20 * scale, structureColor(row.id));
        write(list, medium, 16, at(nameX, centerY(y, structureRowHeight, medium, 16)), ink, row.name);
        write(list, medium, 15, at(dimensionX, centerY(y, structureRowHeight, medium, 15)), quiet, nether ? "Nether" : end ? "The End" : "Overworld");
        const ImVec2 toggleAt = at(structureWidth - margin - 36, y + (structureRowHeight - 20) / 2);
        ImGui::PushID(row.id);
        if (area("hud", toggleAt, toggleAt + ImVec2{36 * scale, 20 * scale})) toggleStructure(row.id);
        switchPlate(list, toggleAt, module(Id::Chunkbase).flag(structureSetting(row.id)));
        ImGui::PopID();
        if (row.found) {
            const float valueY = centerY(y, structureRowHeight, medium, 16);
            const long long shownX = viewAxis(row.x, nativeDimension, structureDimension);
            const long long shownZ = viewAxis(row.z, nativeDimension, structureDimension);
            textRight(distanceX, valueY, std::format("{:.0f} m", panelDistance(row)), 16, ink);
            textRight(xX, valueY, std::to_string(shownX), 16, ink);
            textRight(yX, valueY, sameDimension ? row.y : "-", 16, sameDimension ? ink : quiet);
            textRight(zX, valueY, std::to_string(shownZ), 16, ink);
        } else {
            textRight(zX, centerY(y, structureRowHeight, medium, 15), loading && !row.failed ? "..." : "Unavailable", 15, quiet);
        }
    }
    endScroll(list, panelScroll, from, to, static_cast<float>(rows.size()) * structureRow * scale);
}
void menu(ImDrawList* list, ImVec2 screen) {
    static constexpr std::array<const char*, 6> names = {"All mods", "Performance", "HUD", "Visual", "Gameplay", "Exploits"};
    const float rise = (1 - fade) * 8 * scale;
    const ImVec2 from{std::floor((screen.x - menuWidth * scale) / 2), std::floor((screen.y - menuHeight * scale) / 2 + rise)};
    const ImVec2 to{from.x + menuWidth * scale, from.y + menuHeight * scale};
    const float content = from.x + railWidth * scale;
    const ImVec2 left{content + 20 * scale, from.y};
    const ImVec2 right{to.x - 20 * scale, to.y};
    list->AddRectFilled({0, 0}, screen, tint(IM_COL32_BLACK, 0.45f));
    list->AddRectFilled(from, to, tint(base, 1), 14 * scale);
    list->AddRectFilled(from, {content, to.y}, tint(rail, 1), 14 * scale, ImDrawFlags_RoundCornersLeft);
    const float markSize = 28 * scale;
    const ImVec2 mark{from.x + 24 * scale, from.y + 22 * scale};
    brandMark(list, mark, markSize);
    write(list, strong, 20, {mark.x + markSize + 10 * scale, from.y + 24 * scale}, ink, "Ferrum");
    for (int index = 0; index < static_cast<int>(names.size()); ++index) {
        const ImVec2 row{from.x + 12 * scale, from.y + (headHeight + 38 * static_cast<float>(index)) * scale};
        const ImVec2 end{content - 12 * scale, row.y + 34 * scale};
        const bool current = category == index - 1 && !search[0];
        ImGui::PushID(index);
        if (area("category", row, end)) {
            category = index - 1;
            page = nullptr;
            presetsOpen = false;
            search.fill(0);
            gridScroll = {};
        }
        const float lift = std::clamp(spring(ImGui::GetItemID(), current ? 1.0f : ImGui::IsItemHovered() ? 0.5f : 0.0f), 0.0f, 1.0f);
        ImGui::PopID();
        if (lift > 0.01f) list->AddRectFilled(row, end, tint(raised, lift), 8 * scale);
        write(list, medium, 15, {row.x + 12 * scale, row.y + 8 * scale}, blend(quiet, ink, lift), names[static_cast<std::size_t>(index)]);
    }
    if (button(list, "presets", "Config presets", {from.x + 12 * scale, to.y - 134 * scale}, {content - 12 * scale, to.y - 100 * scale})) {
        presetsOpen = true;
        page = nullptr;
        presetScroll = {};
    }
    if (button(list, "layout", "Edit HUD layout", {from.x + 12 * scale, to.y - 92 * scale}, {content - 12 * scale, to.y - 58 * scale})) {
        editing = true;
        presetsOpen = false;
    }
    write(list, medium, 15, {from.x + 24 * scale, to.y - 38 * scale}, quiet, "Menu");
    keyButton(list, "menukey", menuKey(), {content - 104 * scale, to.y - 46 * scale}, {content - 12 * scale, to.y - 12 * scale});
    if (page) settingsPage(list, *page, left, right);
    else if (presetsOpen) presetsPage(list, left, right);
    else grid(list, left, right);
}
}
std::vector<NearbyStructure> nearbyStructures() {
    std::vector<NearbyStructure> list;
    if (!liveReady) return list;
    const Module& entry = module(Id::Chunkbase);
    if (!entry.flag("hud")) return list;
    const bool minor = entry.flag("minor");
    for (const Location& row : lookup.rows) {
        if (!row.found || (!minor && row.id >= minorFirst) || !entry.flag(structureSetting(row.id))) continue;
        list.push_back({row.id, row.name, locationDistance(row)});
    }
    std::ranges::sort(list, {}, &NearbyStructure::distance);
    if (list.size() > 5) list.resize(5);
    return list;
}
void structures() {
    mapOpen = true;
    isOpen = true;
}
bool showingStructures() {
    return mapOpen && isOpen;
}
void render() {
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 screen = io.DisplaySize;
    const bool wasWriting = writing;
    scale = std::clamp(std::min(screen.x / 1280, screen.y / 720), 0.75f, 3.0f);
    fade = 1;
    if (leaving.exchange(false) && isOpen && !wasWriting) leave();
    if (mapOpen && !game::inWorld()) isOpen = false;
    const bool wanted = isOpen;
    if (wanted != openHandled) {
        openHandled = wanted;
        input::clear();
        editing = false;
        capture = nullptr;
        capturing = false;
        page = nullptr;
        presetsOpen = false;
        drafted = nullptr;
        search.fill(0);
        presetName.fill(0);
        gridScroll = {};
        presetScroll = {};
        hud::drop();
        game::setMenuOpen(wanted);
        if (wanted && mapOpen) {
            panelScroll = {};
            structureSource.clear();
        }
        if (!wanted) mapOpen = false;
    }
    updateCapture();
    io.MouseDrawCursor = wanted;
    ImGui::GetStyle().MouseCursorScale = scale;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(screen);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("Ferrum", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* list = ImGui::GetWindowDrawList();
    writing = false;
    updateLookup();
    if (game::playing() || editing) hud::render(list, screen, editing);
    if (!wanted) hud::renderCounts(list);
    const float shown = std::clamp(spring(ImGui::GetID("menu"), wanted && !editing && !mapOpen ? 1.0f : 0.0f), 0.0f, 1.0f);
    if (wanted && mapOpen) structurePanel(list, screen);
    else if (shown > 0.01f && !mapOpen) {
        fade = shown;
        menu(list, screen);
        fade = 1;
    }
    if (editing && button(list, "done", "Done", {screen.x / 2 - 60 * scale, screen.y - 70 * scale}, {screen.x / 2 + 60 * scale, screen.y - 36 * scale}, true)) leave();
    ImGui::End();
    ImGui::PopStyleVar(2);
}
void toggle() {
    if (!isOpen) mapOpen = false;
    isOpen = !isOpen;
}
void back() {
    leaving = true;
}
bool open() {
    return isOpen;
}
bool typing() {
    return writing && isOpen;
}
bool capturingKey() {
    return capturing;
}
}
