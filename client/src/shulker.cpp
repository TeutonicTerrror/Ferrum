// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "shulker.hpp"
#include "effects.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "world.hpp"
#include <algorithm>
#include <array>
#include <mutex>
#include <string>
#include <string_view>
namespace ferrum::shulker {
namespace {
using memory::at;
using native::Color;
using native::Flat;
using native::List;
struct Area {
    float left;
    float right;
    float top;
    float bottom;
};
constexpr int columns = 9;
constexpr int rows = 3;
constexpr int slots = columns * rows;
constexpr float cell = 18;
constexpr float edge = 5;
constexpr float lineHeight = 10;
constexpr ULONGLONG lifetime = 100;
constexpr std::uint8_t byteTag = 1;
constexpr std::uint8_t listTag = 9;
constexpr std::uint8_t compoundTag = 10;
struct alignas(16) Stack {
    std::array<std::byte, 0xA0> storage{};
    bool loaded = false;
};

void* (*construct)(void*) = nullptr;
void (*load)(void*, void*) = nullptr;
void (*destroy)(void*) = nullptr;
void* (*originalText)(void*, std::byte*) = nullptr;
void (*originalTooltip)(std::byte*, std::byte*, void*, void*, int, void*) = nullptr;
std::array<Stack, slots> stacks;
std::string listing;
std::mutex guard;
std::vector<Count> shown;
ULONGLONG drawn = 0;

std::byte* entry(std::byte* compound, std::string_view name, std::uint8_t type) {
    auto* head = at<std::byte*>(compound, 8);
    for (auto* node = at<std::byte*>(head, 8); !at<bool>(node, 0x19);) {
        const std::string_view key = native::view(at<native::Text>(node, 0x20));
        if (key == name) return at<std::uint8_t>(node, 0x68) == type ? node + 0x40 : nullptr;
        node = at<std::byte*>(node, key < name ? 0x10 : 0);
    }
    return nullptr;
}
void clear() {
    for (Stack& stack : stacks) {
        if (stack.loaded) destroy(stack.storage.data());
        stack.loaded = false;
    }
}
void read(std::byte* compound) {
    auto* items = entry(compound, "Items", listTag);
    clear();
    if (!items) return;
    for (std::byte* tag : at<List<std::byte*>>(items, 8)) {
        if (!tag || memory::callVirtual<std::uint8_t>(tag, 5) != compoundTag) continue;
        auto* place = entry(tag, "Slot", byteTag);
        const std::size_t slot = place ? at<std::uint8_t>(place, 8) : slots;
        if (slot >= slots || stacks[slot].loaded) continue;
        construct(stacks[slot].storage.data());
        load(stacks[slot].storage.data(), tag);
        stacks[slot].loaded = true;
    }
}
void* hookText(void* out, std::byte* compound) {
    void* result = originalText(out, compound);
    if (!module(Id::ShulkerPreview).enabled || !compound) return result;
    listing = native::view(at<native::Text>(out, 0));
    read(compound);
    return result;
}
void draw(std::byte* context, Flat place, float tall) {
    auto* interface = world::interfaceData();
    std::vector<effects::Stack> icons;
    std::vector<Count> next;
    if (!interface) return;
    const float ratio = at<float>(interface, 0x60);
    const Flat screen = at<Flat>(interface, 0x50);
    const Flat size{columns * cell + edge * 2, rows * cell + edge * 2};
    const float x = std::clamp(place.x, 2.0f, std::max(2.0f, screen.x - size.x - 2));
    const float above = place.y - size.y - 3;
    const float y = above > 2 ? above : std::min(place.y + tall + 3, screen.y - size.y - 2);
    const auto fill = [&](float left, float top, float width, float height, const Color& color) {
        const Area area{left, left + width, top, top + height};
        memory::callVirtual<void>(context, 0x10, &area, &color, color.a);
    };
    fill(x, y, size.x, size.y, {0.16f, 0.03f, 0.33f, 1});
    fill(x + 1, y + 1, size.x - 2, size.y - 2, {0.085f, 0.03f, 0.1f, 1});
    for (int slot = 0; slot < slots; ++slot) {
        const float left = x + edge + static_cast<float>(slot % columns) * cell;
        const float top = y + edge + static_cast<float>(slot / columns) * cell;
        Stack& stack = stacks[static_cast<std::size_t>(slot)];
        fill(left + 0.5f, top + 0.5f, cell - 1, cell - 1, {0.17f, 0.12f, 0.19f, 1});
        if (!stack.loaded) continue;
        const int amount = at<std::uint8_t>(stack.storage.data(), 0x22);
        icons.push_back({stack.storage.data(), left + 1, top + 1, 1});
        if (amount > 1) next.push_back({(left + cell - 1) / ratio, (top + cell) / ratio, 9 / ratio, amount});
    }
    effects::drawStacks(context, icons);
    const std::scoped_lock lock(guard);
    shown.swap(next);
    drawn = GetTickCount64();
}
void hookTooltip(std::byte* self, std::byte* context, void* client, void* control, int pass, void* area) {
    originalTooltip(self, context, client, control, pass, area);
    const std::string_view text = native::view(at<native::Text>(self, 0x10));
    if (!module(Id::ShulkerPreview).enabled || listing.empty() || !text.contains(listing)) return;
    const float tall = static_cast<float>(std::ranges::count(text, '\n') + 1) * lineHeight + 7;
    draw(context, {at<float>(self, 0x50) + at<float>(self, 0x58), at<float>(self, 0x54) + at<float>(self, 0x5C)}, tall);
}
}
void attach() {
    auto* text = memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC A8 01 00 00 48 8D AC 24 ? ? ? ? 0F 29 B5 ? ? ? ? 48 C7 85 ? ? ? ? FE FF FF FF 0F 57 C0 0F 11 01");
    construct = reinterpret_cast<decltype(construct)>(memory::findUnique("56 48 83 EC 50 48 89 CE 48 8D 05 ? ? ? ? 48 89 01 0F 57 C0 0F 11 41 08 0F 11 41 13 66 C7 41 23 01 01 C6 41 25 00 0F 11 41 28 0F 11 41 38 0F 11 41 48 0F 11 41 58 0F 11 41 68 48 C7 41 78 00 00 00 00 C6 44 24 48 00 48 8D 54 24 28 E8 ? ? ? ? 48 8D 05 ? ? ? ? 48 89 06 C7 86 ? ? ? ? 00 00 00 00"));
    load = reinterpret_cast<decltype(load)>(memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC 28 01 00 00 48 8D AC 24 ? ? ? ? 48 C7 85 ? ? ? ? FE FF FF FF 48 89 D7 48 89 8D"));
    destroy = reinterpret_cast<decltype(destroy)>(memory::findUnique("56 57 48 83 EC 28 48 89 CE 48 8D 05 ? ? ? ? 48 89 01 48 8B 49 78 48 85 C9 74 11"));
    auto* tooltip = memory::findUnique("55 56 57 53 48 81 EC 78 01 00 00 48 8D AC 24 ? ? ? ? 44 0F 29 8D ? ? ? ? 44 0F 29 85 ? ? ? ? 0F 29 BD ? ? ? ? 0F 29 B5 ? ? ? ? 48 C7 85 ? ? ? ? FE FF FF FF 48 83 79 20 00");
    const bool done = construct && load && destroy && memory::hook(text, reinterpret_cast<void*>(hookText), reinterpret_cast<void**>(&originalText)) && memory::hook(tooltip, reinterpret_cast<void*>(hookTooltip), reinterpret_cast<void**>(&originalTooltip));
    module(Id::ShulkerPreview).available = done;
    log::info("{} shulker preview", done ? "Attached" : "Missing");
}
std::vector<Count> counts() {
    const std::scoped_lock lock(guard);
    return GetTickCount64() - drawn > lifetime ? std::vector<Count>() : shown;
}
}
