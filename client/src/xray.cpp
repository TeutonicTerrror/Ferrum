// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "xray.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "world.hpp"
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string_view>
#include <unordered_map>
namespace ferrum::xray {
namespace {
using memory::at;
using Lookup = std::byte* (*)(std::byte*, const native::Block&);
constexpr std::size_t tableSize = 192;
constexpr std::size_t placeSlot = 1;
constexpr std::size_t blockSlot = 2;
constexpr std::size_t extraSlot = 4;
constexpr int aboveWorld = 30000;

void* (*originalBuild)(void*, void*, int, int, bool, void*) = nullptr;
void* (*originalRegion)(void*, std::byte*) = nullptr;
std::mutex guard;
void** regionTable = nullptr;
std::array<void*, tableSize + 1> table{};
Lookup originalBlock = nullptr;
Lookup originalExtra = nullptr;
std::atomic<bool> on = false;
std::atomic<int> choices = 0;
thread_local bool building = false;
thread_local std::unordered_map<std::byte*, bool> known;
ULONGLONG nextCheck = 0;
bool ownWorld = false;
int appliedChoices = 0;

bool wanted(std::string_view name) {
    constexpr std::array<std::string_view, 7> storage = {"chest", "trapped_chest", "ender_chest", "barrel", "mob_spawner", "trial_spawner", "vault"};
    const int chosen = choices;
    if ((chosen & 1) && (name.ends_with("_ore") || name == "ancient_debris")) return true;
    if ((chosen & 2) && (std::ranges::contains(storage, name) || name.ends_with("shulker_box"))) return true;
    return (chosen & 4) && (name == "lava" || name == "flowing_lava");
}
std::byte* filter(std::byte* region, std::byte* block) {
    auto* type = building && block ? at<std::byte*>(block, 0x68) : nullptr;
    if (!type) return block;
    auto found = known.find(type);
    if (found == known.end()) found = known.emplace(type, wanted(native::view(at<native::Text>(type, 0x98)))).first;
    return found->second ? block : originalBlock(region, {0, aboveWorld, 0});
}
std::byte* seeBlock(std::byte* region, const native::Block& place) {
    return filter(region, originalBlock(region, place));
}
std::byte* seePlace(std::byte* region, int x, int y, int z) {
    return seeBlock(region, {x, y, z});
}
std::byte* seeExtra(std::byte* region, const native::Block& place) {
    return filter(region, originalExtra(region, place));
}
void* hookBuild(void* builder, void* chunk, int first, int second, bool third, void* fourth) {
    building = on;
    known.clear();
    void* result = originalBuild(builder, chunk, first, second, third, fourth);
    building = false;
    return result;
}
void prepare(void** source) {
    const std::scoped_lock lock(guard);
    if (regionTable) return;
    std::memcpy(table.data(), source - 1, sizeof(table));
    originalBlock = reinterpret_cast<Lookup>(source[blockSlot]);
    originalExtra = reinterpret_cast<Lookup>(source[extraSlot]);
    table[placeSlot + 1] = reinterpret_cast<void*>(seePlace);
    table[blockSlot + 1] = reinterpret_cast<void*>(seeBlock);
    table[extraSlot + 1] = reinterpret_cast<void*>(seeExtra);
    regionTable = source;
}
void* hookRegion(void* tessellator, std::byte* region) {
    if (building && region) {
        void**& current = at<void**>(region, 0);
        prepare(current);
        if (current == regionTable) current = table.data() + 1;
    }
    return originalRegion(tessellator, region);
}
bool hosting() {
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry{};
    bool found = false;
    entry.dwSize = sizeof(entry);
    if (list == INVALID_HANDLE_VALUE) return false;
    for (BOOL more = Thread32First(list, &entry); more && !found; more = Thread32Next(list, &entry)) {
        const HANDLE thread = entry.th32OwnerProcessID == GetCurrentProcessId() ? OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID) : nullptr;
        PWSTR name = nullptr;
        if (!thread) continue;
        if (SUCCEEDED(GetThreadDescription(thread, &name)) && name) found = std::wcsstr(name, L"MC_SERVER") != nullptr;
        LocalFree(name);
        CloseHandle(thread);
    }
    CloseHandle(list);
    return found;
}
}
void attach() {
    auto* build = memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC 18 0C 00 00 48 8D AC 24 ? ? ? ? 44 0F 29 B5");
    auto* region = memory::findUnique("41 57 41 56 56 57 53 48 83 EC 50 48 89 D7 48 89 CE 48 8B 05 ? ? ? ? 48 31 E0 48 89 44 24 48 48 89 51 08");
    const bool done = build && region && memory::hook(region, reinterpret_cast<void*>(hookRegion), reinterpret_cast<void**>(&originalRegion)) && memory::hook(build, reinterpret_cast<void*>(hookBuild), reinterpret_cast<void**>(&originalBuild));
    module(Id::XRay).available = done;
    log::info("{} chunk building", done ? "Attached" : "Missing");
}
bool active() {
    return on;
}
bool update() {
    const Module& entry = module(Id::XRay);
    const ULONGLONG now = GetTickCount64();
    const bool inside = world::player() != nullptr;
    if (entry.enabled && inside && now >= nextCheck) {
        ownWorld = world::snapshot().server.empty() && hosting();
        nextCheck = now + 1000;
    }
    if (!inside) {
        ownWorld = false;
        nextCheck = 0;
    }
    const int chosen = (entry.flag("ores") ? 1 : 0) | (entry.flag("storage") ? 2 : 0) | (entry.flag("lava") ? 4 : 0);
    const bool next = entry.enabled && entry.available && ownWorld;
    const bool changed = next != on || (next && chosen != appliedChoices);
    choices = chosen;
    appliedChoices = chosen;
    on = next;
    return changed;
}
}
