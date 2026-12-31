// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "packs.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "world.hpp"
#include <atomic>
#include <string>
namespace ferrum::packs {
namespace {
constexpr std::size_t pregameSlot = 0x91;

bool (*originalPregame)(void*) = nullptr;
std::atomic<bool> unlocked = false;

bool hookPregame(void* self) {
    static const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto caller = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)) - base;
    const bool packCall = caller - 0x65e7e90 < 11104 || caller - 0x6870000 < 0xD0000 || caller == 0x6779cd1;
    return (packCall && unlocked && module(Id::PackSwitcher).enabled) || originalPregame(self);
}
}
void attach() {
    static bool attempted = false;
    if (attempted) return;
    auto* instance = world::client();
    void* target = instance ? memory::at<void**>(instance, 0)[pregameSlot] : nullptr;
    if (!target) return;
    attempted = true;
    const bool done = memory::hook(target, reinterpret_cast<void*>(hookPregame), reinterpret_cast<void**>(&originalPregame));
    log::info("{} pack screen", done ? "Attached" : "Missing");
}
void screen(std::string_view name) {
    if (name.contains("settings") || name.contains("pack") || name.contains("pause")) unlocked = true;
    else if (world::grabbed()) unlocked = false;
}
}
