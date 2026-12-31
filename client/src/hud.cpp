// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "hud.hpp"
#include "draw.hpp"
#include "effects.hpp"
#include "game.hpp"
#include "input.hpp"
#include "modules.hpp"
#include "shulker.hpp"
#include "ui.hpp"
#include "world.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <format>
#include <mutex>
namespace ferrum::hud {
namespace {
using namespace draw;
constexpr ImU32 soft = IM_COL32(190, 192, 192, 255);
constexpr float gridSnap = 0.008f;
constexpr float iconSize = 24;
constexpr float iconStep = 27;
constexpr std::array<const char*, 5> counters = {"potion", "arrow", "totem", "experience", "crystal"};

std::vector<float> times;
std::size_t timeCursor = 0;
float averageFrames = 0;
float lowFrames = 0;
float shownTime = 0;
float refresh = 0;
Module* dragged = nullptr;
ImVec2 dragOffset;
bool plated = true;
std::mutex iconGuard;
std::vector<Icon> shownIcons;
std::vector<Icon> nextIcons;
world::Snapshot now;

void label(ImDrawList* list, float size, ImVec2 place, ImU32 color, const std::string& text) {
    if (!plated) write(list, medium, size, {place.x + scale, place.y + scale}, IM_COL32(0, 0, 0, 170), text);
    write(list, medium, size, place, color, text);
}
void plate(ImDrawList* list, ImVec2 from, ImVec2 size, float heat = 0) {
    if (plated || heat > 0) list->AddRectFilled(from, from + size, tint(blend(IM_COL32(17, 18, 19, 200), IM_COL32(233, 233, 230, 240), heat), plated ? 1.0f : heat), 8 * scale);
}
ImVec2 figure(ImDrawList* list, ImVec2 from, const std::string& value, const std::string& unit, const std::string& extra = {}) {
    const ImVec2 number = measure(medium, 20, value);
    const ImVec2 name = measure(medium, 14, unit);
    const float more = extra.empty() ? 0 : measure(medium, 14, extra).x + 12 * scale;
    const float gap = unit.empty() ? 0 : 5 * scale;
    const ImVec2 size{number.x + name.x + gap + more + 24 * scale, 32 * scale};
    plate(list, from, size);
    label(list, 20, {from.x + 12 * scale, from.y + (size.y - number.y) / 2}, ink, value);
    label(list, 14, {from.x + 12 * scale + number.x + gap, from.y + (size.y - name.y) / 2 + scale}, soft, unit);
    if (!extra.empty()) label(list, 14, {from.x + size.x - more, from.y + (size.y - name.y) / 2 + scale}, soft, extra);
    return size;
}
ImVec2 structureFigure(ImDrawList* list, ImVec2 from, const ui::NearbyStructure& row) {
    const std::string distance = std::format("{:.0f} m", row.distance);
    const ImVec2 name = measure(medium, 20, row.name);
    const ImVec2 unit = measure(medium, 14, distance);
    const float icon = 18 * scale;
    const float gap = 7 * scale;
    const float spacing = 5 * scale;
    const ImVec2 size{12 * scale + icon + gap + name.x + spacing + unit.x + 12 * scale, 32 * scale};
    plate(list, from, size);
    structureIcon(list, row.id, {from.x + 12 * scale + icon / 2, from.y + size.y / 2}, icon, structureColor(row.id));
    label(list, 20, {from.x + 12 * scale + icon + gap, from.y + (size.y - name.y) / 2}, ink, row.name);
    label(list, 14, {from.x + 12 * scale + icon + gap + name.x + spacing, from.y + (size.y - unit.y) / 2 + scale}, soft, distance);
    return size;
}
void keycap(ImDrawList* list, ImVec2 from, ImVec2 size, const std::string& name, bool down, const std::string& extra = {}) {
    ImGui::PushID("keys");
    const float heat = std::clamp(spring(ImGui::GetID(name.c_str()), down ? 1.0f : 0.0f, 900, 50), 0.0f, 1.0f);
    ImGui::PopID();
    const ImVec2 text = measure(medium, 16, name);
    plate(list, from, size, heat);
    if (extra.empty()) {
        label(list, 16, {from.x + (size.x - text.x) / 2, from.y + (size.y - text.y) / 2}, blend(ink, base, heat), name);
        return;
    }
    const ImVec2 below = measure(medium, 12, extra);
    const float top = from.y + (size.y - text.y - below.y + 3 * scale) / 2;
    label(list, 16, {from.x + (size.x - text.x) / 2, top}, blend(ink, base, heat), name);
    label(list, 12, {from.x + (size.x - below.x) / 2, top + text.y - 3 * scale}, blend(soft, base, heat), extra);
}
ImVec2 keystrokes(ImDrawList* list, const Module& entry, ImVec2 from) {
    const float cell = 38 * scale;
    const float gap = 4 * scale;
    const float row = cell + gap;
    const float half = (cell * 3 + gap) / 2;
    float y = from.y + row * 2;
    keycap(list, {from.x + row, from.y}, {cell, cell}, "W", input::keyDown('W'));
    keycap(list, {from.x, from.y + row}, {cell, cell}, "A", input::keyDown('A'));
    keycap(list, {from.x + row, from.y + row}, {cell, cell}, "S", input::keyDown('S'));
    keycap(list, {from.x + row * 2, from.y + row}, {cell, cell}, "D", input::keyDown('D'));
    if (entry.flag("mouse")) {
        const auto rate = [&](int button) { return entry.flag("clicks") ? std::format("{} CPS", game::clicks(button)) : std::string(); };
        const float tall = entry.flag("clicks") ? cell : cell * 0.8f;
        keycap(list, {from.x, y}, {half, tall}, "LMB", game::held(0), rate(0));
        keycap(list, {from.x + half + gap, y}, {half, tall}, "RMB", game::held(1), rate(1));
        y += tall + gap;
    }
    if (entry.flag("space")) {
        keycap(list, {from.x, y}, {row * 2 + cell, cell * 0.6f}, "Space", input::keyDown(VK_SPACE));
        y += cell * 0.6f + gap;
    }
    return {row * 2 + cell, y - gap - from.y};
}
ImVec2 bar(ImDrawList* list, ImVec2 from, float amount) {
    const ImVec2 size{120 * scale, 12 * scale};
    const ImVec2 inner = from + ImVec2{3 * scale, 3 * scale};
    plate(list, from, size);
    if (amount > 0.02f) list->AddRectFilled(inner, {inner.x + (size.x - 6 * scale) * std::min(amount, 1.0f), from.y + size.y - 3 * scale}, tint(bright, 1), 3 * scale);
    return size;
}
ImVec2 compass(ImDrawList* list, ImVec2 from) {
    static constexpr std::array<const char*, 8> names = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const ImVec2 size{340 * scale, 40 * scale};
    const float heading = std::fmod(now.yaw + 540.0f, 360.0f);
    const float center = from.x + size.x / 2;
    plate(list, from, size);
    for (int mark = 0; mark < 24; ++mark) {
        const float angle = static_cast<float>(mark) * 15;
        const float away = std::remainder(angle - heading, 360.0f);
        const float x = center + away * 2.2f * scale;
        const float glow = std::clamp((size.x / 2 - 8 * scale - std::abs(x - center)) / (40 * scale), 0.0f, 1.0f);
        if (glow <= 0) continue;
        if (mark % 3) {
            list->AddLine({x, from.y + 16 * scale}, {x, from.y + 24 * scale}, tint(soft, glow * 0.6f), 1.5f * scale);
            continue;
        }
        const std::string name = names[static_cast<std::size_t>(mark / 3)];
        const float height = mark % 6 ? 14.0f : 18.0f;
        const ImVec2 text = measure(medium, height, name);
        list->AddText(medium, height * scale, {std::floor(x - text.x / 2), std::floor(from.y + (size.y - text.y) / 2)}, tint(mark % 6 ? soft : ink, glow), name.c_str());
    }
    list->AddRectFilled({center - scale, from.y + size.y - 5 * scale}, {center + scale, from.y + size.y}, tint(ink, 1));
    return size;
}
ImVec2 itemRows(ImDrawList* list, const Module& entry, ImVec2 from, bool editing) {
    struct Row {
        int armor;
        int counted;
        std::string text;
    };
    std::vector<Row> rows;
    float width = 0;
    if (entry.id == Id::Armor) {
        for (int slot = 0; slot < 5; ++slot) {
            const world::Item& item = now.armor[static_cast<std::size_t>(slot)];
            if (!item.present || (slot == 4 && !entry.flag("held"))) continue;
            const bool wears = item.durability > 0 && entry.flag("durability");
            rows.push_back({slot, -1, wears ? entry.flag("percent") ? std::format("{}%", item.left * 100 / item.durability) : std::format("{}", item.left) : item.count > 1 ? std::format("{}", item.count) : ""});
        }
    } else {
        for (int kind = 0; kind < 5; ++kind) {
            const int count = now.counts[static_cast<std::size_t>(kind)];
            if (count > 0 && entry.flag(counters[static_cast<std::size_t>(kind)])) rows.push_back({0, kind, std::format("{}", count)});
        }
    }
    if (rows.empty()) {
        if (!editing) return {};
        label(list, 15, from + ImVec2{8 * scale, 6 * scale}, ink, entry.name);
        return {measure(medium, 15, entry.name).x + 16 * scale, 32 * scale};
    }
    const bool horizontal = entry.flag("horizontal");
    const float icon = iconSize * scale;
    const float step = iconStep * scale;
    for (const auto& row : rows) width = std::max(width, measure(medium, 16, row.text).x);
    const float cell = std::max(icon, width) + 6 * scale;
    const ImVec2 size = horizontal ? ImVec2{cell * rows.size(), step + (width ? 18 * scale : 0)} : ImVec2{icon + (width ? width + 6 * scale : 0), step * rows.size()};
    const auto screen = ImGui::GetIO().DisplaySize;
    from.x = std::clamp(from.x, 0.f, std::max(0.f, screen.x - size.x));
    from.y = std::clamp(from.y, 0.f, std::max(0.f, screen.y - size.y));
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const auto& row = rows[index];
        const float x = from.x + (horizontal ? cell * index + (cell - icon) / 2 : 0);
        const float y = from.y + (horizontal ? 0 : index * step);
        const ImVec2 text = measure(medium, 16, row.text);
        nextIcons.push_back({x, y, icon, row.armor, row.counted});
        const ImVec2 place = horizontal ? ImVec2{x + (icon - text.x) / 2, y + step} : ImVec2{x + icon + 6 * scale, y + (icon - text.y) / 2};
        if (!row.text.empty()) {
            if (entry.flag("background")) list->AddRectFilled(place - ImVec2{2, 1}, place + text + ImVec2{2, 1}, IM_COL32(17, 18, 19, 170), 3 * scale);
            label(list, 16, place, ink, row.text);
        }
    }
    return size;
}
std::string clockText(const Module& entry) {
    const std::time_t moment = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &moment);
    const bool full = entry.flag("full");
    const int hour = full ? local.tm_hour : (local.tm_hour + 11) % 12 + 1;
    std::string text = full ? std::format("{:02}:{:02}", hour, local.tm_min) : std::format("{}:{:02}", hour, local.tm_min);
    if (entry.flag("seconds")) text += std::format(":{:02}", local.tm_sec);
    return text;
}
std::string dateText(const Module& entry) {
    const std::time_t moment = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &moment);
    std::string text = entry.flag("full") ? "" : local.tm_hour < 12 ? "AM" : "PM";
    if (entry.flag("date")) text += std::format("{}{}-{:02}-{:02}", text.empty() ? "" : "  ", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    return text;
}
std::string dimensionText() {
    return now.dimension == "TheEnd" ? "The End" : now.dimension;
}
ImVec2 widget(ImDrawList* list, const Module& entry, ImVec2 from, bool editing) {
    if (entry.id == Id::Locator) {
        if (now.heads.empty() && !editing) return {};
        const ImVec2 size{280 * scale, 28 * scale};
        plate(list, from, size);
        const float middle = from.x + size.x / 2;
        list->AddLine({middle, from.y}, {middle, from.y + size.y}, soft, 2 * scale);
        if (now.heads.empty()) label(list, 15, from + ImVec2{6 * scale, 5 * scale}, ink, entry.name);
        for (const auto& head : now.heads) {
            const float x = middle + std::clamp(head.angle / 90.f, -1.f, 1.f) * 126 * scale;
            const ImVec2 origin{x - 12 * scale, from.y + 2 * scale};
            for (int i = 0; i < 64; ++i) {
                const auto p = origin + ImVec2{i % 8 * 3 * scale, i / 8 * 3 * scale};
                list->AddRectFilled(p, p + ImVec2{3 * scale, 3 * scale}, head.pixels[i]);
            }
        }
        return size;
    }
    if (entry.id == Id::Waypoints || entry.id == Id::TntTimer) {
        std::vector<std::string> lines;
        if (entry.id == Id::Waypoints) {
            const auto p = world::feet(now.position);
            for (const auto& m : now.markers) {
                if (m.dimension != now.dimension || (m.death && !entry.flag("death"))) continue;
                const auto b = m.block;
                lines.push_back(std::format("{}  {} {} {}   {:.0f} m", m.death ? "Death" : "Mark", b.x, b.y, b.z, std::hypot(p.x - b.x, p.y - b.y, p.z - b.z)));
            }
        } else {
            for (const auto& fuse : now.fuses) {
                if (lines.size() == 5) break;
                lines.push_back(std::format("TNT  {:.1f} s   {:.0f} m", fuse.seconds, fuse.distance));
            }
        }
        if (editing && lines.empty()) lines.push_back(entry.name);
        ImVec2 size{};
        for (const auto& line : lines) {
            const auto row = figure(list, from + ImVec2{0, size.y}, line, "");
            size.x = std::max(size.x, row.x);
            size.y += row.y + 2 * scale;
        }
        return size;
    }
    if (entry.id == Id::Chunkbase) {
        const auto rows = ui::nearbyStructures();
        if (rows.empty()) {
            if (!editing) return {};
            label(list, 15, from + ImVec2{8 * scale, 6 * scale}, ink, entry.name);
            return {measure(medium, 15, entry.name).x + 16 * scale, 32 * scale};
        }
        ImVec2 size{};
        const std::size_t count = std::min<std::size_t>(rows.size(), 5);
        for (std::size_t index = 0; index < count; ++index) {
            const auto row = structureFigure(list, from + ImVec2{0, size.y}, rows[index]);
            size.x = std::max(size.x, row.x);
            size.y += row.y + 2 * scale;
        }
        return size;
    }
    if (entry.id == Id::Fps) return figure(list, from, std::format("{:.0f}", averageFrames), "FPS", entry.flag("lows") ? std::format("{:.0f} low", lowFrames) : "");
    if (entry.id == Id::FrameTime) return figure(list, from, std::format("{:.1f}", shownTime * 1000), "ms");
    if (entry.id == Id::Cps) {
        const int mode = static_cast<int>(entry.number("buttons"));
        return figure(list, from, mode == 0 ? std::format("{} | {}", game::clicks(0), game::clicks(1)) : std::format("{}", game::clicks(mode - 1)), "CPS");
    }
    if (entry.id == Id::Keystrokes) return keystrokes(list, entry, from);
    if (entry.id == Id::Coordinates) return figure(list, from, std::format("{:.0f} {:.0f} {:.0f}", std::floor(now.position.x), std::floor(now.position.y - 1.62f), std::floor(now.position.z)), "XYZ", entry.flag("dimension") ? dimensionText() : "");
    if (entry.id == Id::Clock) return figure(list, from, clockText(entry), dateText(entry));
    if (entry.id == Id::Ping) return figure(list, from, now.ping < 0 ? "-" : std::format("{}", now.ping), "ms");
    if (entry.id == Id::Server) return figure(list, from, now.server.empty() ? "Single player" : now.server, "");
    if (entry.id == Id::Speed) {
        const float x = now.position.x - now.before.x;
        const float y = entry.flag("vertical") ? now.position.y - now.before.y : 0;
        const float z = now.position.z - now.before.z;
        return figure(list, from, std::format("{:.1f}", std::sqrt(x * x + y * y + z * z) * 20), "blocks/s");
    }
    if (entry.id == Id::Compass) return compass(list, from);
    if (entry.id == Id::Armor || entry.id == Id::ItemCounter) return itemRows(list, entry, from, editing);
    if (entry.id == Id::BowCharge) return now.drawn >= 0 || editing ? bar(list, from, std::max(now.drawn, 0.0f)) : ImVec2{};
    if (entry.id == Id::BreakProgress) return now.breaking > 0 || editing ? bar(list, from, now.breaking) : ImVec2{};
    if (entry.id == Id::Combo) return figure(list, from, std::format("{}", effects::fight().combo), "combo");
    if (entry.id == Id::Reach) return figure(list, from, std::format("{:.2f}", effects::fight().reach), "blocks");
    if (entry.id == Id::BlockInfo) return now.block.empty() && !editing ? ImVec2{} : figure(list, from, now.block.empty() ? "Block name" : now.block, "");
    if (entry.id == Id::SprintStatus) {
        const bool sprint = module(Id::AlwaysSprint).enabled || input::latched(Id::Sprint);
        const bool sneak = input::latched(Id::Sneak);
        return sprint || sneak || editing ? figure(list, from, sneak ? "Sneaking" : "Sprinting", module(Id::AlwaysSprint).enabled && !sneak ? "always" : "locked") : ImVec2{};
    }
    return {};
}
void drag(ImDrawList* list, ImVec2 screen, Module& entry, ImVec2 from, ImVec2 size, float ui) {
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const bool over = mouse.x >= from.x && mouse.y >= from.y && mouse.x <= from.x + size.x && mouse.y <= from.y + size.y;
    if (over && ImGui::IsMouseClicked(0) && !dragged) {
        dragged = &entry;
        dragOffset = mouse - from;
    }
    list->AddRect(from - ImVec2{3, 3}, from + size + ImVec2{3, 3}, tint(ink, dragged == &entry || over ? 1.0f : 0.6f), 11 * ui, 0, 1.5f * ui);
    if (dragged != &entry) return;
    const ImVec2 room{std::max(1.0f, screen.x - size.x), std::max(1.0f, screen.y - size.y)};
    const float centered = (screen.x - size.x) / 2;
    float x = std::clamp(mouse.x - dragOffset.x, 0.0f, room.x);
    float top = std::clamp(mouse.y - dragOffset.y, 0.0f, room.y);
    if (std::abs(x - centered) < 8 * ui) {
        x = centered;
        list->AddLine({screen.x / 2, 0}, {screen.x / 2, screen.y}, tint(ink, 0.7f));
    }
    for (const Module& other : modules()) {
        if (&other == &entry || other.surface == Surface::None || !other.enabled) continue;
        if (std::abs(x / screen.x - other.x) < gridSnap) x = other.x * screen.x;
        if (std::abs(top / screen.y - other.y) < gridSnap) top = other.y * screen.y;
    }
    entry.x = x / screen.x;
    entry.y = top / screen.y;
    if (ImGui::IsMouseReleased(0)) drop();
}
void healthWarning(ImDrawList* list, ImVec2 screen) {
    const Module& entry = module(Id::HealthWarning);
    const float limit = entry.number("health");
    const float amount = spring(ImGui::GetID("health"), now.health < limit ? 1.0f : 0.0f, 60, 16);
    if (amount < 0.01f) return;
    const ImU32 edge = tint(unpack(entry.number("color")), std::min(amount, 1.0f) * 0.55f);
    const ImU32 clear = edge & ~IM_COL32_A_MASK;
    const ImVec2 depth{screen.x * 0.16f, screen.y * 0.22f};
    list->AddRectFilledMultiColor({0, 0}, {depth.x, screen.y}, edge, clear, clear, edge);
    list->AddRectFilledMultiColor({screen.x - depth.x, 0}, screen, clear, edge, edge, clear);
    list->AddRectFilledMultiColor({0, 0}, {screen.x, depth.y}, edge, edge, clear, clear);
    list->AddRectFilledMultiColor({0, screen.y - depth.y}, screen, clear, clear, edge, edge);
}
void playerList(ImDrawList* list, ImVec2 screen) {
    constexpr std::size_t rows = 20;
    const std::size_t columns = std::max<std::size_t>(1, (now.players.size() + rows - 1) / rows);
    const std::size_t tall = std::min(rows, std::max<std::size_t>(1, now.players.size()));
    const ImVec2 size{static_cast<float>(columns) * 180 * scale + 24 * scale, static_cast<float>(tall) * 24 * scale + 60 * scale};
    const ImVec2 from{(screen.x - size.x) / 2, screen.y * 0.08f};
    list->AddRectFilled(from, from + size, tint(IM_COL32(17, 18, 19, 225), 1), 12 * scale);
    write(list, medium, 16, from + ImVec2{20 * scale, 14 * scale}, ink, now.players.size() == 1 ? "1 player" : std::format("{} players", now.players.size()));
    for (std::size_t index = 0; index < now.players.size(); ++index) {
        const ImVec2 place{from.x + 20 * scale + static_cast<float>(index / rows) * 180 * scale, from.y + 44 * scale + static_cast<float>(index % rows) * 24 * scale};
        write(list, medium, 15, place, soft, now.players[index]);
    }
}
void debugInfo(ImDrawList* list) {
    static constexpr std::array<const char*, 4> facing = {"south", "west", "north", "east"};
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    GlobalMemoryStatusEx(&memory);
    const float gigabyte = 1024.0f * 1024.0f * 1024.0f;
    const int x = static_cast<int>(std::floor(now.position.x));
    const int y = static_cast<int>(std::floor(now.position.y - 1.62f));
    const int z = static_cast<int>(std::floor(now.position.z));
    const std::size_t side = static_cast<std::size_t>(std::lround(std::fmod(now.yaw + 360.0f, 360.0f) / 90)) % 4;
    std::vector<std::string> lines = {
        std::format("Ferrum Client, Minecraft 1.26.71"),
        std::format("{:.0f} FPS, {:.0f} low, {:.1f} ms", averageFrames, lowFrames, shownTime * 1000),
        std::format("Position {:.2f} {:.2f} {:.2f}", now.position.x, now.position.y - 1.62f, now.position.z),
        std::format("Block {} {} {}, chunk {} {}, {} {} inside", x, y, z, x >> 4, z >> 4, x & 15, z & 15),
        std::format("Facing {}, {:.1f} / {:.1f}", facing[side], now.yaw, now.pitch),
        std::format("Dimension {}", dimensionText()),
        std::format("Memory {:.1f} of {:.1f} GB", static_cast<float>(memory.ullTotalPhys - memory.ullAvailPhys) / gigabyte, static_cast<float>(memory.ullTotalPhys) / gigabyte)};
    if (!now.block.empty()) lines.insert(lines.end() - 1, std::format("Looking at {}, {} {} {}", now.block, now.aim.x, now.aim.y, now.aim.z));
    if (!now.server.empty()) lines.push_back(std::format("Server {}", now.server));
    float place = 12 * scale;
    for (const std::string& line : lines) {
        const ImVec2 size = measure(medium, 15, line);
        list->AddRectFilled({12 * scale, place}, {28 * scale + size.x, place + 23 * scale}, tint(IM_COL32(17, 18, 19, 170), 1), 5 * scale);
        write(list, medium, 15, {20 * scale, place + 2 * scale}, ink, line);
        place += 25 * scale;
    }
}
}
void sample(float seconds) {
    if (times.size() < 600) times.push_back(seconds);
    else times[timeCursor] = seconds;
    timeCursor = (timeCursor + 1) % 600;
    refresh -= seconds;
    if (refresh > 0 || times.size() < 10) return;
    std::vector<float> recent;
    float total = 0;
    refresh = 0.25f;
    for (std::size_t index = 0; index < times.size() && total < 1; ++index) {
        const float value = times[(timeCursor + times.size() - 1 - index) % times.size()];
        recent.push_back(value);
        total += value;
    }
    averageFrames = static_cast<float>(recent.size()) / std::max(total, 0.001f);
    shownTime = total / static_cast<float>(recent.size());
    std::vector<float> sorted = times;
    std::ranges::sort(sorted, std::greater<>());
    const std::size_t worst = std::max<std::size_t>(1, sorted.size() / 100);
    float slow = 0;
    for (std::size_t index = 0; index < worst; ++index) slow += sorted[index];
    lowFrames = static_cast<float>(worst) / std::max(slow, 0.001f);
}
float framesPerSecond() {
    return averageFrames;
}
void render(ImDrawList* list, ImVec2 screen, bool editing) {
    const float ui = scale;
    const bool debug = module(Id::DebugInfo).enabled && !editing;
    const Module& players = module(Id::PlayerList);
    now = world::snapshot();
    if (!now.skinStatus.empty()) label(list, 18, {screen.x * 0.4f, screen.y * 0.3f}, ink, now.skinStatus);
    nextIcons.clear();
    if (game::playing() && module(Id::HealthWarning).enabled) healthWarning(list, screen);
    for (Module& entry : modules()) {
        if (entry.surface == Surface::None || !entry.enabled || !entry.available || (debug && entry.surface == Surface::Overlay)) continue;
        ImVec2 from{std::floor(entry.x * screen.x), std::floor(entry.y * screen.y)};
        ImVec2 size{std::max(entry.width * screen.x, 90 * ui), std::max(entry.height * screen.y, 40 * ui)};
        if (entry.surface == Surface::Overlay) {
            scale = ui * entry.number("size") / 100;
            plated = entry.id == Id::Armor || entry.id == Id::ItemCounter ? false : entry.flag("background");
            size = widget(list, entry, from, editing);
            if (entry.id == Id::Armor || entry.id == Id::ItemCounter) {
                from.x = std::clamp(from.x, 0.f, std::max(0.f, screen.x - size.x));
                from.y = std::clamp(from.y, 0.f, std::max(0.f, screen.y - size.y));
            }
            scale = ui;
        } else if (editing) {
            write(list, medium, 14, from + ImVec2{8 * ui, 6 * ui}, ink, entry.name);
        }
        if (editing && size.x > 0) drag(list, screen, entry, from, size, ui);
    }
    if (debug && game::playing()) debugInfo(list);
    if (players.enabled && game::playing() && input::keyDown(players.bind)) playerList(list, screen);
    const std::scoped_lock lock(iconGuard);
    shownIcons.swap(nextIcons);
}
void renderCounts(ImDrawList* list) {
    for (const shulker::Count& count : shulker::counts()) {
        const std::string text = std::format("{}", count.amount);
        const float height = count.size / scale;
        const ImVec2 size = measure(medium, height, text);
        const ImVec2 place{count.x - size.x, count.y - size.y};
        write(list, medium, height, {place.x + scale, place.y + scale}, IM_COL32(0, 0, 0, 220), text);
        write(list, medium, height, place, IM_COL32_WHITE, text);
    }
}
void drop() {
    if (dragged) saveConfig();
    dragged = nullptr;
}
std::vector<Icon> icons() {
    const std::scoped_lock lock(iconGuard);
    return shownIcons;
}
}
