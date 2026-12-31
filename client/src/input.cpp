// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "input.hpp"
#include "effects.hpp"
#include "game.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "ui.hpp"
#include "world.hpp"
#include <imgui.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <format>
#include <cstring>
#include <vector>
namespace ferrum::input {
namespace {
enum class Type { Move, Button, Wheel, Key, Letter };
struct Event {
    Type type;
    float x = 0;
    float y = 0;
    int code = 0;
    bool down = false;
};
struct Latch {
    Id id;
    std::atomic<bool> on = false;
    std::atomic<bool> held = false;
};

HWND target = nullptr;
WNDPROC original = nullptr;
std::array<std::atomic<bool>, 256> keys;
std::atomic<int> pressed = 0;
std::array<Latch, 2> latches = {Latch{Id::Sprint}, Latch{Id::Sneak}};
std::mutex guard;
std::vector<Event> events;
std::atomic<bool> cleared = false;

void push(const Event& event) {
    const std::scoped_lock lock(guard);
    if (events.size() < 512) events.push_back(event);
}
int sided(WPARAM key, LPARAM details) {
    const bool extended = HIWORD(details) & KF_EXTENDED;
    if (key == VK_SHIFT) return static_cast<int>(MapVirtualKeyW(LOBYTE(HIWORD(details)), MAPVK_VSC_TO_VK_EX));
    if (key == VK_CONTROL) return extended ? VK_RCONTROL : VK_LCONTROL;
    if (key == VK_MENU) return extended ? VK_RMENU : VK_LMENU;
    return static_cast<int>(key & 0xFF);
}
ImGuiKey translate(int key) {
    if (key == VK_ESCAPE) return ImGuiKey_Escape;
    if (key == VK_BACK) return ImGuiKey_Backspace;
    if (key == VK_RETURN) return ImGuiKey_Enter;
    if (key == VK_DELETE) return ImGuiKey_Delete;
    if (key == VK_HOME) return ImGuiKey_Home;
    if (key == VK_END) return ImGuiKey_End;
    if (key == VK_LEFT) return ImGuiKey_LeftArrow;
    if (key == VK_RIGHT) return ImGuiKey_RightArrow;
    if (key == VK_UP) return ImGuiKey_UpArrow;
    if (key == VK_DOWN) return ImGuiKey_DownArrow;
    if (key == 'A') return ImGuiKey_A;
    if (key == 'C') return ImGuiKey_C;
    if (key == 'V') return ImGuiKey_V;
    if (key == 'X') return ImGuiKey_X;
    return ImGuiKey_None;
}
void press(Latch& latch, bool down) {
    const int bind = module(latch.id).bind;
    if (latch.held.exchange(down) == down || !original || !bind || keys[bind]) return;
    const LPARAM details = static_cast<LPARAM>(MapVirtualKeyW(bind, MAPVK_VK_TO_VSC) << 16) | (down ? 0x00000001 : 0xC0000001);
    const int plain = bind == VK_LCONTROL || bind == VK_RCONTROL ? VK_CONTROL : bind == VK_LSHIFT || bind == VK_RSHIFT ? VK_SHIFT : bind;
    CallWindowProcW(original, target, down ? WM_KEYDOWN : WM_KEYUP, plain, details);
}
void release(Latch& latch) {
    latch.on = false;
    press(latch, false);
}
void settle() {
    const bool wanted = game::playing();
    for (Latch& latch : latches) {
        if (latch.on && latch.held != wanted) press(latch, wanted);
    }
}
void copyCoordinates() {
    const auto snapshot = world::snapshot();
    if (!snapshot.inside) return;
    const auto p = world::feet(snapshot.position);
    const auto text = std::format(L"{} {} {}", p.x, p.y, p.z);
    const auto bytes = (text.size() + 1) * sizeof(wchar_t);
    auto block = GlobalAlloc(GMEM_MOVEABLE, bytes);
    auto* buffer = block ? GlobalLock(block) : nullptr;
    if (buffer) {
        std::memcpy(buffer, text.c_str(), bytes);
        GlobalUnlock(block);
        if (OpenClipboard(target)) {
            if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, block)) block = nullptr;
            CloseClipboard();
        }
    }
    if (block) GlobalFree(block);
}
bool handleKey(int key, bool down, bool repeated) {
    keys[key] = down;
    if (down && !repeated) pressed = key;
    if (ui::capturingKey()) return down;
    if (down && !repeated && key == menuKey() && !ui::typing()) {
        ui::toggle();
        return true;
    }
    if (ui::open()) {
        if (down && !repeated && (key == VK_ESCAPE || (ui::showingStructures() && key == module(Id::Chunkbase).bind))) ui::back();
        push({Type::Key, 0, 0, key, down});
        return down;
    }
    if (!game::playing()) return false;
    const auto& flight = module(Id::Freecam);
    if (flight.enabled && flight.available && key != flight.bind && (key == 'W' || key == 'A' || key == 'S' || key == 'D' || key == VK_SPACE || key == VK_LSHIFT || key == VK_RSHIFT)) return down;
    for (Latch& latch : latches) {
        const Module& entry = module(latch.id);
        if (!entry.enabled) release(latch);
        if (!entry.enabled || key != entry.bind) continue;
        if (!down || repeated) return latch.on || repeated;
        if (latch.on) {
            release(latch);
            return true;
        }
        latch.on = true;
        latch.held = true;
        return false;
    }
    if (!down || repeated) return false;
    for (Module& entry : modules()) {
        if (!entry.bindable || entry.holds || !entry.bind || entry.bind != key) continue;
        if (entry.triggers) {
            if (!entry.enabled) continue;
            if (entry.id == Id::CopyCoordinates) copyCoordinates();
            else if (entry.id == Id::Chunkbase) {
                ui::structures();
                return true;
            }
            else if (entry.id == Id::Waypoints) world::mark();
            else if (entry.id == Id::SkinStealer) world::saveSkin();
            else if (entry.id == Id::TextHotkey) effects::trigger();
            continue;
        }
        entry.enabled = !entry.enabled;
        saveConfig();
    }
    return false;
}
void updateCursor() {
    if (ui::open()) SetCursor(nullptr);
    else if (!GetCursor() && !world::grabbed()) SetCursor(LoadCursorW(nullptr, IDC_ARROW));
}
LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM first, LPARAM second) {
    const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const bool up = message == WM_KEYUP || message == WM_SYSKEYUP;
    settle();
    if (down || up) {
        if (handleKey(sided(first, second), down, down && (HIWORD(second) & KF_REPEAT))) return 0;
    } else if (message == WM_CHAR && ui::open()) {
        push({Type::Letter, 0, 0, static_cast<int>(first), true});
        return 0;
    } else if (message == WM_SETCURSOR) {
        updateCursor();
        if (ui::open()) return TRUE;
    } else if (message == WM_MOUSEMOVE) {
        push({Type::Move, static_cast<float>(GET_X_LPARAM(second)), static_cast<float>(GET_Y_LPARAM(second))});
        updateCursor();
    } else if (message == WM_KILLFOCUS) {
        for (auto& key : keys) key = false;
        for (Latch& latch : latches) release(latch);
        clear();
    }
    return CallWindowProcW(original, window, message, first, second);
}
}
void attach(HWND window) {
    if (target == window || !window) return;
    detach();
    target = window;
    original = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(procedure)));
    log::info("Input {}", original ? "attached" : "unavailable");
}
void detach() {
    if (target && original) SetWindowLongPtrW(target, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original));
    target = nullptr;
}
void clear() {
    const std::scoped_lock lock(guard);
    events.clear();
    cleared = true;
}
bool keyDown(int key) {
    return key > 0 && key < 256 && keys[key];
}
void mouseButton(int button, bool down) {
    push({Type::Button, 0, 0, button, down});
}
void mouseWheel(float steps) {
    push({Type::Wheel, 0, steps});
}
native::Flat cursor() {
    POINT place{};
    if (target && GetCursorPos(&place)) ScreenToClient(target, &place);
    return {static_cast<float>(place.x), static_cast<float>(place.y)};
}
void feed() {
    std::vector<Event> pending;
    ImGuiIO& io = ImGui::GetIO();
    const native::Flat place = cursor();
    {
        const std::scoped_lock lock(guard);
        pending.swap(events);
    }
    if (target) io.AddMousePosEvent(place.x, place.y);
    if (cleared.exchange(false)) {
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
    io.AddKeyEvent(ImGuiMod_Ctrl, keys[VK_LCONTROL] || keys[VK_RCONTROL]);
    io.AddKeyEvent(ImGuiMod_Shift, keys[VK_LSHIFT] || keys[VK_RSHIFT]);
    for (const Event& event : pending) {
        if (event.type == Type::Move) io.AddMousePosEvent(event.x, event.y);
        if (event.type == Type::Button) io.AddMouseButtonEvent(event.code, event.down);
        if (event.type == Type::Wheel) io.AddMouseWheelEvent(0, event.y);
        if (event.type == Type::Letter) io.AddInputCharacterUTF16(static_cast<ImWchar16>(event.code));
        if (event.type == Type::Key && translate(event.code) != ImGuiKey_None) io.AddKeyEvent(translate(event.code), event.down);
    }
}
void refreshCursor() {
    if (target) PostMessageW(target, WM_SETCURSOR, reinterpret_cast<WPARAM>(target), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}
bool latched(Id id) {
    const auto known = std::ranges::find(latches, id, &Latch::id);
    return known != latches.end() && known->on;
}
int takePressed() {
    return pressed.exchange(0);
}
}
