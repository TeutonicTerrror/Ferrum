// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "visuals.hpp"
#include "game.hpp"
#include "effects.hpp"
#include "input.hpp"
#include "log.hpp"
#include "memory.hpp"
#include "modules.hpp"
#include "world.hpp"
#include "xray.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>
#include <format>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
namespace ferrum::game {
namespace {
using memory::at;
struct Quaternion {
    float x = 0;
    float y = 0;
    float z = 0;
    float w = 0;
};
struct Turn {
    float x = 0;
    float y = 0;
};
struct MouseAction {
    short x;
    short y;
    short dx;
    short dy;
    signed char action;
    signed char data;
    int pointer;
    bool still;
};
static_assert(sizeof(MouseAction) == 20);
struct GameString {
    union {
        char local[16];
        const char* remote;
    };
    std::size_t length;
    std::size_t capacity;
};
struct Tweak {
    Id id;
    const char* setting;
    const char* option;
    float value;
};
struct LiquidState {
    std::byte* view = nullptr;
    unsigned char water = 0;
    unsigned char liquid = 0;
    unsigned char lava = 0;
    bool changed = false;
};
constexpr std::size_t optionCount = 837;
constexpr std::size_t optionTableStart = 4;
constexpr std::size_t firstMouseList = 0x18;
constexpr int scrollAction = 4;
constexpr std::size_t optionParse = 4;
constexpr std::size_t optionMaximum = 0x10;
constexpr std::size_t optionMinimum = 0x14;
constexpr std::array<Tweak, 15> tweaks = {{
    {Id::LighterEffects, "", "shadow_quality", 0}, {Id::LighterEffects, "", "cloud_quality", 0}, {Id::LighterEffects, "", "volumetric_fog_quality", 0}, {Id::LighterEffects, "", "reflections_quality", 0}, {Id::LighterEffects, "", "block_light_quality", 0},
    {Id::LighterEffects, "", "bloom_strength", 0}, {Id::LighterEffects, "", "gfx_toggleclouds", 0}, {Id::LighterEffects, "", "gfx_bubble_particles", 0}, {Id::LighterEffects, "", "enable_dithering_blocks", 0},
    {Id::FpsBoost, "vsync", "gfx_vsync", 0}, {Id::FpsBoost, "mode", "graphics_mode", 0}, {Id::FpsBoost, "smoothing", "gfx_msaa", 1}, {Id::FpsBoost, "leaves", "gfx_transparentleaves", 0}, {Id::FpsBoost, "sky", "gfx_fancyskies", 0}, {Id::FpsBoost, "lighting", "gfx_smoothlighting", 0}}};
constexpr int vibrantVisuals = 2;
constexpr int rayTracing = 3;

std::byte* mouseDevice = nullptr;
float (*originalGamma)(void*, void*) = nullptr;
int (*originalPerspective)(void*) = nullptr;
bool (*originalHideHand)(void*) = nullptr;
void (*originalRenderLevel)(void*, void*, void*) = nullptr;
void (*originalFrame)(void*, void*, void*) = nullptr;
void (*originalUpdatePlayer)(void*, void*, void*) = nullptr;
void (*originalTurn)(void*, Turn&) = nullptr;
bool (*originalMouse)(void*, void*, void*, void*) = nullptr;
float (*originalTime)(void*, int, float) = nullptr;
void (*originalGrab)(void*) = nullptr;
void (*releaseCursor)(void*) = nullptr;

std::unordered_map<std::string, std::byte*> options;
void* optionOwner = nullptr;
std::byte* boolTable = nullptr;
std::mutex clickGuard;
std::array<std::deque<double>, 2> clickTimes;
std::array<std::atomic<bool>, 2> buttons;
std::atomic<bool> menuOpen = false;
bool regrab = false;
bool freelookActive = false;
Quaternion freelookAngles;
void (*originalView)(void*, void*) = nullptr;
void* (*resolveCamera)(void*, void*) = nullptr;
std::byte* freecamOwner = nullptr;
bool freecamActive = false;
Quaternion freecamBody;
native::Vector freecamPosition;
double freecamLast = 0;
std::atomic<float> zoomScroll = 0;
std::atomic<float> zoomLevel = 1;
std::array<bool, tweaks.size()> tweaksApplied{};
std::string distanceOption;
int distanceFloor = 0;
float distanceTop = 0;
float distanceLimit = 0;
Turn glide;
double lastOptions = 0;
std::atomic<float> measuredFrames = 0;
float appliedChunks = 0;
double lastTurn = 0;
double chunkTimer = 0;
double lowTimer = 0;
double highTimer = 0;
bool wasInWorld = false;
bool leftoversUndone = false;
std::byte* liquidView = nullptr;

double seconds() {
    LARGE_INTEGER count{};
    LARGE_INTEGER frequency{};
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(count.QuadPart) / static_cast<double>(frequency.QuadPart);
}
bool active(Id id) {
    const Module& entry = module(id);
    if (!entry.enabled || !entry.available || menuOpen) return false;
    return !entry.holds || (entry.bind && playing() && input::keyDown(entry.bind));
}
bool freecamWanted() {
    const Module& entry = module(Id::Freecam);
    return entry.enabled && entry.available && world::player() != nullptr;
}
native::Vector rotate(const Quaternion& q, native::Vector v) {
    const float tx = 2 * (q.y * v.z - q.z * v.y);
    const float ty = 2 * (q.z * v.x - q.x * v.z);
    const float tz = 2 * (q.x * v.y - q.y * v.x);
    return {v.x + q.w * tx + (q.y * tz - q.z * ty), v.y + q.w * ty + (q.z * tx - q.x * tz), v.z + q.w * tz + (q.x * ty - q.y * tx)};
}
std::string text(const std::byte* address) {
    const auto& value = *reinterpret_cast<const GameString*>(address);
    if (!memory::readable(address, sizeof(GameString)) || value.length == 0 || value.length > 100 || value.capacity < 15) return {};
    const char* data = value.capacity > 15 ? value.remote : value.local;
    return memory::readable(data, value.length) ? std::string(data, value.length) : std::string();
}
void findOptions() {
    std::byte* instance = world::client();
    auto* table = instance ? at<std::byte*>(instance, 0xEB0) : nullptr;
    if (!table || table == optionOwner) return;
    std::unordered_map<std::string, std::byte*> found;
    for (std::size_t index = optionTableStart; index < optionTableStart + optionCount; ++index) {
        auto* option = at<std::byte*>(table, index * sizeof(void*));
        if (!memory::readable(option, 0x20)) continue;
        auto* details = at<std::byte*>(option, 8);
        if (!memory::readable(details, 0x1D0)) continue;
        std::string name = text(details + 0x188);
        if (!name.empty()) found.emplace(std::move(name), option);
    }
    if (!found.contains("gfx_viewdistance") || !found.contains("gfx_toggleclouds")) return;
    boolTable = at<std::byte*>(found["gfx_toggleclouds"], 0);
    options = std::move(found);
    optionOwner = table;
    log::info("Found {} game options", options.size());
}
bool isFloat(const std::string& name) {
    return name == "bloom_strength" || name == "gfx_particleviewdistance";
}
float readOption(const std::string& name) {
    const auto found = options.find(name);
    if (found == options.end()) return 0;
    if (at<std::byte*>(found->second, 0) == boolTable) return at<bool>(found->second, 0x10) ? 1.0f : 0.0f;
    if (isFloat(name)) return at<float>(found->second, 0x18);
    return static_cast<float>(at<int>(found->second, 0x18));
}
void writeOption(const std::string& name, float value) {
    const auto found = options.find(name);
    if (found == options.end() || readOption(name) == value) return;
    const std::string text = std::format("{}", value);
    GameString argument{.local = {}, .length = text.size(), .capacity = sizeof(argument.local) - 1};
    if (text.size() > argument.capacity) return;
    std::memcpy(argument.local, text.data(), text.size());
    memory::callVirtual<void>(found->second, optionParse, &argument);
}
void override(const std::string& name, float value) {
    if (!options.contains(name)) return;
    const float current = readOption(name);
    const auto known = std::ranges::find(restores(), name, &Restore::option);
    if (known == restores().end()) {
        restores().push_back({name, current, value, false});
    } else {
        if (current != known->applied) known->original = current;
        known->applied = value;
        known->undone = false;
    }
    writeOption(name, value);
}
void restore(const std::string& name) {
    const auto known = std::ranges::find(restores(), name, &Restore::option);
    if (known == restores().end() || known->undone || !options.contains(name)) return;
    if (readOption(name) == known->applied && known->applied != known->original) {
        writeOption(name, known->original);
        if (readOption(name) != known->original && at<std::byte*>(options[name], 0) != boolTable && !isFloat(name)) at<int>(options[name], 0x18) = static_cast<int>(known->original);
        known->undone = true;
        return;
    }
    restores().erase(known);
}
bool tweaked(const Tweak& tweak) {
    const Module& entry = module(tweak.id);
    return entry.enabled && (!*tweak.setting || entry.flag(tweak.setting));
}
void undoLeftovers() {
    std::vector<std::string> names;
    for (Restore& entry : restores()) {
        const float current = options.contains(entry.option) ? readOption(entry.option) : entry.applied;
        const bool reduced = entry.option.ends_with("viewdistance") && !entry.undone && current > entry.applied && current < entry.original;
        const bool kept = std::ranges::any_of(tweaks, [&](const Tweak& tweak) { return entry.option == tweak.option && current == tweak.value && tweaked(tweak); });
        if (reduced) entry.applied = current;
        if (!kept) names.push_back(entry.option);
    }
    for (const std::string& name : names) restore(name);
    if (!names.empty()) saveConfig();
}
void updateTweaks() {
    bool changed = false;
    for (std::size_t index = 0; index < tweaks.size(); ++index) {
        const bool wanted = tweaked(tweaks[index]);
        if (wanted == tweaksApplied[index]) continue;
        if (wanted) override(tweaks[index].option, tweaks[index].value);
        else restore(tweaks[index].option);
        tweaksApplied[index] = wanted;
        changed = true;
    }
    if (changed) saveConfig();
}
std::string currentDistanceOption() {
    const int mode = static_cast<int>(readOption("graphics_mode"));
    if (mode == vibrantVisuals && options.contains("deferred_viewdistance")) return "deferred_viewdistance";
    if (mode == rayTracing && options.contains("raytracing_viewdistance")) return "raytracing_viewdistance";
    return "gfx_viewdistance";
}
void releaseDistance() {
    if (distanceOption.empty()) return;
    at<int>(options[distanceOption], optionMinimum) = distanceFloor;
    restore(distanceOption);
    distanceOption.clear();
    saveConfig();
}
void updateDistance(float elapsed, float framesPerSecond) {
    const Module& entry = module(Id::AdaptiveLod);
    const bool wanted = entry.enabled && inWorld();
    const std::string current = currentDistanceOption();
    if (!wanted || (!distanceOption.empty() && distanceOption != current)) releaseDistance();
    if (!wanted) {
        lowTimer = highTimer = 0;
        return;
    }
    if (distanceOption.empty()) {
        distanceOption = current;
        distanceFloor = at<int>(options[current], optionMinimum);
        distanceTop = std::min(readOption(current), static_cast<float>(at<int>(options[current], optionMaximum)));
        distanceLimit = distanceTop;
        appliedChunks = distanceTop;
        chunkTimer = 20;
    }
    const float goal = entry.number("goal");
    const float lowest = std::min(entry.number("minimum"), distanceTop);
    const float previous = appliedChunks;
    const bool settled = playing();
    lowTimer = settled && framesPerSecond < goal * 0.9f ? lowTimer + elapsed : 0;
    highTimer = settled && framesPerSecond > goal * 1.5f ? highTimer + elapsed : 0;
    chunkTimer -= elapsed;
    if (chunkTimer <= 0 && lowTimer > 8 && appliedChunks > lowest) {
        distanceLimit = appliedChunks - 1;
        appliedChunks = std::clamp(std::floor(appliedChunks * std::clamp(framesPerSecond / goal, 0.5f, 0.85f)), lowest, distanceLimit);
        chunkTimer = 60;
    } else if (chunkTimer <= 0 && highTimer > 60 && appliedChunks < distanceLimit) {
        appliedChunks = std::min(distanceLimit, appliedChunks + 4);
        chunkTimer = 120;
    }
    if (appliedChunks == previous) return;
    lowTimer = highTimer = 0;
    at<int>(options[current], optionMinimum) = std::min(distanceFloor, static_cast<int>(appliedChunks));
    override(current, appliedChunks);
    saveConfig();
    log::info("Render distance {} chunks at {:.0f} FPS", appliedChunks, framesPerSecond);
}
void rebuildChunks() {
    const std::string option = "gfx_transparentleaves";
    const float value = readOption(option);
    writeOption(option, value > 0.5f ? 0.0f : 1.0f);
    writeOption(option, value);
}
void updateOptions() {
    if (!world::player()) {
        freecamActive = false;
        freecamOwner = nullptr;
    }
    const double now = seconds();
    const float elapsed = static_cast<float>(std::clamp(now - lastOptions, 0.0, 0.25));
    const bool world = inWorld();
    if (now - lastOptions < 0.05) return;
    lastOptions = now;
    findOptions();
    if (options.empty()) return;
    if (world && !wasInWorld) tweaksApplied.fill(false);
    wasInWorld = world;
    if (!leftoversUndone) undoLeftovers();
    leftoversUndone = true;
    updateTweaks();
    if (xray::update()) rebuildChunks();
    updateDistance(elapsed, measuredFrames);
}
void updateZoom(float elapsed) {
    const Module& zoom = module(Id::Zoom);
    const bool wanted = active(Id::Zoom);
    if (!wanted) zoomScroll = 0;
    const float target = wanted ? std::clamp(zoom.number("strength") + zoomScroll, 1.0f, 30.0f) : 1.0f;
    if (!zoom.flag("smooth")) {
        zoomLevel = target;
        return;
    }
    zoomLevel = target + (zoomLevel - target) * std::exp(-14.0f * elapsed);
    if (std::abs(zoomLevel - target) < 0.002f) zoomLevel = target;
}
float hookGamma(void* self, void* extra) {
    const float value = originalGamma(self, extra);
    const Module& bright = module(Id::Fullbright);
    if (bright.enabled) return bright.number("gamma");
    return xray::active() ? 12.0f : value;
}
int hookPerspective(void* self) {
    if (active(Id::LookBehind)) return module(Id::LookBehind).number("view") > 0.5f ? 1 : 2;
    if (freecamWanted()) return 0;
    return active(Id::Freelook) ? 1 : originalPerspective(self);
}
bool hookHideHand(void* self) {
    return zoomLevel > 1.05f || freecamWanted() || originalHideHand(self);
}
LiquidState hideLiquid(std::byte* view) {
    LiquidState state{.view = view};
    const Module& entry = module(Id::LiquidTints);
    if (!view || !entry.enabled || !entry.available) return state;
    state.water = at<unsigned char>(view, 0x970);
    state.liquid = at<unsigned char>(view, 0x971);
    state.lava = at<unsigned char>(view, 0x973);
    const bool hideWater = state.water && entry.flag("water");
    const bool hideLava = state.lava && entry.flag("lava");
    if (!hideWater && !hideLava) return state;
    if (hideWater) at<unsigned char>(view, 0x970) = 0;
    if (hideLava) at<unsigned char>(view, 0x973) = 0;
    if (state.liquid) at<unsigned char>(view, 0x971) = (state.water && !hideWater) || (state.lava && !hideLava) ? 1 : 0;
    state.changed = true;
    return state;
}
void showLiquid(const LiquidState& state) {
    if (!state.changed || !state.view) return;
    at<unsigned char>(state.view, 0x970) = state.water;
    at<unsigned char>(state.view, 0x971) = state.liquid;
    at<unsigned char>(state.view, 0x973) = state.lava;
}
void hookRenderLevel(void* self, void* context, void* extra) {
    auto* view = at<std::byte*>(self, 0x488);
    liquidView = view;
    const LiquidState state = hideLiquid(view);
    originalRenderLevel(self, context, extra);
    showLiquid(state);
    effects::drawWorld(self, context);
    if (zoomLevel != 1.0f && view) {
        at<float>(view, 0xF58) *= zoomLevel;
        at<float>(view, 0xF6C) *= zoomLevel;
    }
}
void hookFrame(void* self, void* context, void* extra) {
    const LiquidState state = inWorld() ? hideLiquid(liquidView) : LiquidState{};
    originalFrame(self, context, extra);
    showLiquid(state);
}
void hookView(void* view, void* context) {
    auto* source = at<void*>(view, 0x1168);
    if (!freecamWanted() || !source || !resolveCamera) {
        freecamOwner = nullptr;
        originalView(view, context);
        return;
    }
    alignas(16) std::byte handle[32]{};
    resolveCamera(handle, source);
    auto* camera = at<bool>(handle, 24) ? world::cameraComponent(handle) : nullptr;
    if (!camera) {
        originalView(view, context);
        return;
    }
    auto& position = at<native::Vector>(camera, 0x48);
    const auto saved = position;
    const auto live = at<Quaternion>(camera, 0x38);
    if (!freecamOwner || freecamOwner != world::dimension()) {
        freecamOwner = world::dimension();
        freecamPosition = saved;
        freecamLast = seconds();
    }
    const double now = seconds();
    const float elapsed = static_cast<float>(std::clamp(now - freecamLast, 0.0, 0.1));
    freecamLast = now;
    if (playing()) {
        const float forwardAxis = (input::keyDown('W') ? 1.0f : 0.0f) - (input::keyDown('S') ? 1.0f : 0.0f);
        const float sideAxis = (input::keyDown('D') ? 1.0f : 0.0f) - (input::keyDown('A') ? 1.0f : 0.0f);
        const float upAxis = (input::keyDown(VK_SPACE) ? 1.0f : 0.0f) - ((input::keyDown(VK_LSHIFT) || input::keyDown(VK_RSHIFT)) ? 1.0f : 0.0f);
        const native::Vector forward = rotate(live, {0, 0, -1});
        const native::Vector right = rotate(live, {1, 0, 0});
        const float x = forward.x * forwardAxis + right.x * sideAxis;
        const float y = forward.y * forwardAxis + upAxis;
        const float z = forward.z * forwardAxis + right.z * sideAxis;
        const float length = std::sqrt(x * x + y * y + z * z);
        if (length > 0.0001f) {
            const float step = module(Id::Freecam).number("speed") * elapsed / std::max(1.0f, length);
            freecamPosition.x += x * step;
            freecamPosition.y += y * step;
            freecamPosition.z += z * step;
        }
    }
    position = freecamPosition;
    originalView(view, context);
    position = saved;
}
void hookUpdatePlayer(void* camera, void* first, void* second) {
    Quaternion& angles = at<Quaternion>(camera, 0x38);
    const Quaternion live = angles;
    if (freecamWanted()) {
        if (!freecamActive) freecamBody = freelookActive ? freelookAngles : live;
        freecamActive = true;
        freelookActive = false;
        angles = freecamBody;
        originalUpdatePlayer(camera, first, second);
        angles = live;
        return;
    }
    if (freecamActive) {
        freecamActive = false;
        freecamOwner = nullptr;
        angles = freecamBody;
        originalUpdatePlayer(camera, first, second);
        return;
    }
    const bool wanted = active(Id::Freelook);
    if (wanted && !freelookActive) freelookAngles = live;
    if (!wanted && freelookActive) angles = freelookAngles;
    if (wanted) angles = freelookAngles;
    originalUpdatePlayer(camera, first, second);
    if (wanted) angles = live;
    freelookActive = wanted;
}
void hookTurn(void* self, Turn& turn) {
    if (menuOpen) return;
    if (module(Id::Zoom).flag("steady") && zoomLevel > 1) {
        turn.x /= zoomLevel;
        turn.y /= zoomLevel;
    }
    const double now = seconds();
    const float elapsed = static_cast<float>(std::clamp(now - lastTurn, 0.0, 0.1));
    lastTurn = now;
    if (!module(Id::CinematicCamera).enabled && !(active(Id::Zoom) && module(Id::Zoom).flag("cinematic"))) {
        glide = {};
        originalTurn(self, turn);
        return;
    }
    glide.x += turn.x;
    glide.y += turn.y;
    const float share = 1 - std::exp(-5.0f * elapsed);
    Turn step{glide.x * share, glide.y * share};
    glide.x -= step.x;
    glide.y -= step.y;
    originalTurn(self, step);
}
bool hookMouse(void* first, void* second, void* third, void* fourth) {
    world::update();
    effects::update();
    updateOptions();
    auto*& begin = at<MouseAction*>(mouseDevice, firstMouseList);
    auto*& end = at<MouseAction*>(mouseDevice, firstMouseList + 8);
    MouseAction* keep = begin;
    for (MouseAction* entry = begin; entry != end; ++entry) {
        const bool button = entry->action == 1 || entry->action == 2;
        const bool down = button && entry->data != 0;
        bool consume = false;
        if (button) {
            const std::scoped_lock lock(clickGuard);
            buttons[entry->action - 1] = down;
            if (down && !menuOpen) clickTimes[entry->action - 1].push_back(seconds());
        }
        if (menuOpen) {
            if (button) input::mouseButton(entry->action - 1, down);
            if (entry->action == scrollAction) input::mouseWheel(entry->data < 0 ? -1.0f : 1.0f);
            consume = !button || down;
        } else if (entry->action == scrollAction && active(Id::Zoom)) {
            zoomScroll = std::clamp(zoomScroll + (entry->data < 0 ? -1.0f : 1.0f), -20.0f, 26.0f);
            consume = true;
        }
        if (!consume) *keep++ = *entry;
    }
    end = keep;
    return originalMouse(first, second, third, fourth);
}
float hookTime(void* self, int time, float partial) {
    const Module& changer = module(Id::TimeChanger);
    if (!changer.enabled || self != world::dimension()) return originalTime(self, time, partial);
    return std::fmod(changer.number("hour") / 24.0f + 0.5f, 1.0f);
}
void hookGrab(void* self) {
    if (menuOpen) {
        regrab = true;
        return;
    }
    originalGrab(self);
}
template <typename Detour, typename Original>
void attach(const char* name, std::string_view pattern, Detour detour, Original& original, std::initializer_list<Id> users) {
    const bool done = memory::hook(memory::findUnique(pattern), reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original));
    if (!done) {
        for (const Id id : users) module(id).available = false;
    }
    log::info("{} {}", done ? "Attached" : "Missing", name);
}
}
void install() {
    visuals::install();
    world::attach();
    mouseDevice = memory::relative(memory::findUnique("48 8D 0D ? ? ? ? 31 D2 45 31 C0 EB"), 3);
    releaseCursor = reinterpret_cast<void (*)(void*)>(memory::findUnique("56 48 83 EC ? 48 89 CE 48 8B 01 48 8B 80 ? ? ? ? FF 15 ? ? ? ? 84 C0 74 ? 48 8B 8E ? ? ? ? 48 8B 01 48 8B 80 ? ? ? ? 48 8B 15 ? ? ? ? 48 83 C4 ? 5E 48 FF E2 48 83 C4 ? 5E C3 CC CC CC CC CC CC CC CC CC CC CC CC CC CC 56 53"));
    attach("cursor", "56 48 83 EC ? 48 89 CE 48 8B 01 48 8B 80 ? ? ? ? FF 15 ? ? ? ? 84 C0 74 ? 48 8B 8E ? ? ? ? 48 8B 01 48 8B 80 ? ? ? ? 48 8B 15 ? ? ? ? 48 83 C4 ? 5E 48 FF E2 48 83 C4 ? 5E C3 CC CC CC CC CC CC CC CC CC CC CC CC CC CC 56 48 83 EC", hookGrab, originalGrab, {});
    attach("gamma", "48 83 EC 38 48 8B 05 ? ? ? ? 48 31 E0 48 89 44 24 ? 48 8B 01 48 8B 40 08 48 8D 54 24 ? 41 B8 32 00 00 00", hookGamma, originalGamma, {Id::Fullbright});
    attach("perspective", "48 83 EC 38 48 8B 05 ? ? ? ? 48 31 E0 48 89 44 24 ? 48 8B 01 48 8B 40 08 48 8D 54 24 ? 41 B8 03 00 00 00", hookPerspective, originalPerspective, {Id::Freecam, Id::Freelook, Id::LookBehind});
    attach("hand", "48 83 EC 38 48 8B 05 ? ? ? ? 48 31 E0 48 89 44 24 ? 48 8B 01 48 8B 40 08 48 8D 54 24 ? 41 B8 A6 01 00 00", hookHideHand, originalHideHand, {});
    attach("world view", "55 41 57 41 56 41 54 56 57 53 48 81 EC ? ? ? ? 48 8D AC 24 ? ? ? ? 44 0F 29 9D ? ? ? ? 44 0F 29 95 ? ? ? ? 66 44 0F 7F 8D", hookRenderLevel, originalRenderLevel, {Id::Zoom, Id::LiquidTints, Id::DynamicLighting, Id::Trajectories});
    attach("frame", "55 41 57 41 56 41 54 56 57 53 48 81 EC C0 00 00 00 48 8D AC 24 80 00 00 00 48 C7 45 38 FE FF FF FF 4C 89 C3", hookFrame, originalFrame, {});
    auto* resolver = memory::findUnique("48 8B 96 68 11 00 00 48 8D 4C 24 60 E8 ? ? ? ? 80 7C 24 78 01 0F 85 11 08 00 00");
    if (resolver) resolveCamera = reinterpret_cast<decltype(resolveCamera)>(memory::relative(resolver + 12, 1));
    if (!resolveCamera) module(Id::Freecam).available = false;
    attach("camera view", "41 57 41 56 41 54 56 57 53 48 81 EC E8 00 00 00 44 0F 29 9C 24 D0 00 00 00 44 0F 29 94 24 C0 00 00 00 44 0F 29 8C 24 B0 00 00 00 44 0F 29 84 24 A0 00 00 00 0F 29 BC 24 90 00 00 00 0F 29 B4 24 80 00 00 00 49 89 D6 48 89 CE C6 42 38 01", hookView, originalView, {Id::Freecam});
    attach("camera", "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC ? ? ? ? 44 0F 29 94 24 ? ? ? ? 44 0F 29 8C 24 ? ? ? ? 44 0F 29 84 24 ? ? ? ? 0F 29 BC 24 ? ? ? ? 0F 29 B4 24 ? ? ? ? 4C 89 C6", hookUpdatePlayer, originalUpdatePlayer, {Id::Freecam, Id::Freelook});
    attach("turning", "55 41 57 41 56 41 54 56 57 53 48 81 EC ? ? ? ? 48 8D AC 24 ? ? ? ? 44 0F 29 55 ? 44 0F 29 4D ? 44 0F 29 45 ? 0F 29 7D ? 0F 29 75 ? 48 C7 45 ? ? ? ? ? 48 89 D7", hookTurn, originalTurn, {Id::CinematicCamera});
    attach("time", "48 63 C2 48 69 C8 ? ? ? ? 48 89 CA 48 C1 EA ? 48 C1 F9 ? 01 D1 69 C9 ? ? ? ? 29 C8 F3 0F 2A C0 F3 0F 58 C2", hookTime, originalTime, {Id::TimeChanger});
    if (mouseDevice) attach("mouse", "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC ? ? ? ? 44 0F 29 44 24 ? 0F 29 7C 24 ? 0F 29 74 24 ? 48 89 4C 24", hookMouse, originalMouse, {Id::Cps});
    effects::attach();
    xray::attach();
}
void frame(float elapsed, float framesPerSecond) {
    measuredFrames = framesPerSecond;
    updateZoom(elapsed);
}
void setMenuOpen(bool open) {
    std::byte* instance = world::client();
    if (open == menuOpen || !instance || !releaseCursor || !originalGrab) return;
    if (open) {
        regrab = world::grabbed();
        menuOpen = true;
        releaseCursor(instance);
        input::refreshCursor();
        return;
    }
    menuOpen = false;
    if (regrab) originalGrab(instance);
    else input::refreshCursor();
    regrab = false;
}
bool playing() {
    return world::grabbed() && !menuOpen;
}
bool inWorld() {
    return world::player() != nullptr;
}
int clicks(int button) {
    const std::scoped_lock lock(clickGuard);
    const double limit = seconds() - 1;
    while (!clickTimes[button].empty() && clickTimes[button].front() < limit) clickTimes[button].pop_front();
    return static_cast<int>(clickTimes[button].size());
}
bool held(int button) {
    return buttons[button];
}
}
