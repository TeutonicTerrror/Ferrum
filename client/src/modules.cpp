// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "modules.hpp"
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <format>
#include <fstream>
#include <mutex>
#include <unordered_map>
namespace ferrum {
namespace {
std::filesystem::path configFile;
std::vector<Restore> saved;
std::mutex guard;
std::mutex textGuard;
int menu = VK_RSHIFT;
Setting toggle(std::string id, std::string name, std::string description, bool value) {
    return {.id = std::move(id), .name = std::move(name), .description = std::move(description), .kind = Kind::Toggle, .value = value ? 1.0f : 0.0f};
}
Setting slider(std::string id, std::string name, std::string description, float value, float minimum, float maximum, std::string unit) {
    return {.id = std::move(id), .name = std::move(name), .description = std::move(description), .kind = Kind::Slider, .value = value, .minimum = minimum, .maximum = maximum, .unit = std::move(unit)};
}
Setting choice(std::string id, std::string name, std::vector<std::string> choices) {
    const float last = static_cast<float>(choices.size() - 1);
    return {.id = std::move(id), .name = std::move(name), .kind = Kind::Choice, .maximum = last, .choices = std::move(choices)};
}
Setting color(std::string id, std::string name, int value) {
    return {.id = std::move(id), .name = std::move(name), .kind = Kind::Color, .value = static_cast<float>(value), .maximum = 0xFFFFFF};
}
Setting text(std::string id, std::string name, std::string description, std::string value) {
    return {.id = std::move(id), .name = std::move(name), .description = std::move(description), .kind = Kind::Text, .text = std::move(value)};
}
std::vector<Setting> chunkbaseSettings() {
    std::vector<Setting> list = {toggle("hud", "Always-on HUD", "Shows nearby structures on screen", true), toggle("minor", "Minor structures", "Ruined portals, witch huts, igloos, shipwrecks, ocean ruins and trail ruins", true), text("seed", "Seed override", "Leave blank to detect the active local save", "")};
    for (const StructureType& info : structureTypes) list.push_back(toggle(structureSetting(info.id), info.name, std::format("Show {} on the always-on HUD", info.name), true));
    return list;
}
Modules build() {
    Modules list;
    const auto add = [&](Module entry) {
        if (entry.surface == Surface::Overlay) {
            entry.settings.push_back(slider("size", "Size", "", 100, 60, 250, "%"));
            entry.settings.push_back(toggle("background", "Background", "A dark plate behind it", true));
        }
        list[static_cast<std::size_t>(entry.id)] = std::move(entry);
    };
    add({.id = Id::FpsBoost, .key = "fps_boost", .name = "FPS Boost", .description = "Switches the game to its fastest graphics", .category = Category::Performance, .enabled = true,
         .settings = {toggle("mode", "Simple graphics", "Turns off Vibrant Visuals, the biggest cost", true), toggle("vsync", "VSync off", "Lets frames pass your screen's refresh rate", true), toggle("smoothing", "Anti-aliasing off", "Edges look a little sharper", true), toggle("leaves", "Solid leaves", "", true), toggle("sky", "Plain sky", "", true), toggle("lighting", "Flat lighting", "Small gain, and blocks look flatter", false)}});
    add({.id = Id::DirectX11, .key = "directx_11", .name = "DirectX 11", .description = "Faster than 12. Applies next launch", .category = Category::Performance, .enabled = true});
    add({.id = Id::LowFire, .key = "low_fire", .name = "Low Fire", .description = "Shorter flames. Applies next launch", .category = Category::Performance, .enabled = true});
    add({.id = Id::NoFog, .key = "no_fog", .name = "No Fog", .description = "Hides fog. Applies next launch", .category = Category::Performance, .enabled = true,
         .settings = {toggle("overworld", "Overworld", "Clears air fog in the Overworld and End", true), toggle("nether", "Nether", "Clears air fog in the Nether", true), toggle("water", "Water", "Clears fog under water", true), toggle("lava", "Lava", "Clears fog in lava", true)}});
    add({.id = Id::AdaptiveLod, .key = "adaptive_lod", .name = "Adaptive LOD", .description = "Lowers render distance if frames stay low", .category = Category::Performance, .enabled = true,
         .settings = {slider("goal", "Goal", "Only acts when the frame rate stays below this", 60, 30, 360, " FPS"), slider("minimum", "Lowest distance", "Never goes below this", 8, 6, 24, " chunks")}});
    add({.id = Id::FramePacing, .key = "frame_pacing", .name = "Frame Pacing", .description = "Caps frames at even gaps", .category = Category::Performance, .enabled = false,
         .settings = {slider("limit", "Frame rate", "Set it slightly under what you usually get", 60, 30, 360, " FPS")}});
    add({.id = Id::FrameGeneration, .key = "frame_generation", .name = "Frame Generation", .description = "Generates in-between frames. Adds latency", .category = Category::Performance, .enabled = false,
         .settings = {choice("multiplier", "Multiplier", {"2x", "3x", "4x"})}});
    add({.id = Id::LighterEffects, .key = "lighter_effects", .name = "Lighter Effects", .description = "Cheaper shadows, clouds and reflections", .category = Category::Performance, .enabled = true});
    add({.id = Id::Fps, .key = "fps", .name = "FPS Counter", .description = "Your frame rate", .enabled = true, .settings = {toggle("lows", "1% low", "The frame rate during your worst moments", true)}, .surface = Surface::Overlay, .x = 0.012f, .y = 0.02f});
    add({.id = Id::FrameTime, .key = "frame_time", .name = "Frame Time", .description = "Milliseconds per frame", .surface = Surface::Overlay, .x = 0.012f, .y = 0.28f});
    add({.id = Id::Cps, .key = "cps", .name = "CPS Counter", .description = "Clicks per second", .settings = {choice("buttons", "Buttons", {"Both", "Left", "Right"})}, .surface = Surface::Overlay, .x = 0.012f, .y = 0.085f});
    add({.id = Id::Keystrokes, .key = "keystrokes", .name = "Keystrokes", .description = "Movement keys and mouse buttons", .enabled = true, .settings = {toggle("mouse", "Mouse buttons", "", true), toggle("clicks", "Clicks per second", "Shown on each mouse button", true), toggle("space", "Space bar", "", true)}, .surface = Surface::Overlay, .x = 0.012f, .y = 0.62f});
    add({.id = Id::Coordinates, .key = "coordinates", .name = "Coordinates", .description = "Your position in the world", .settings = {toggle("dimension", "Dimension", "Shows which dimension you are in", false)}, .surface = Surface::Overlay, .x = 0.012f, .y = 0.15f});
    add({.id = Id::Clock, .key = "clock", .name = "Clock", .description = "Your local time", .settings = {toggle("full", "24-hour clock", "", true), toggle("seconds", "Seconds", "", false), toggle("date", "Date", "", false)}, .surface = Surface::Overlay, .x = 0.012f, .y = 0.215f});
    add({.id = Id::Ping, .key = "ping", .name = "Ping", .description = "Delay to the server", .surface = Surface::Overlay, .x = 0.012f, .y = 0.345f});
    add({.id = Id::Server, .key = "server", .name = "Server Address", .description = "The server you are on", .surface = Surface::Overlay, .x = 0.012f, .y = 0.41f});
    add({.id = Id::Speed, .key = "speed", .name = "Speed", .description = "Blocks moved per second", .settings = {toggle("vertical", "Count height", "Includes falling and flying up", false)}, .surface = Surface::Overlay, .x = 0.012f, .y = 0.475f});
    add({.id = Id::Compass, .key = "compass", .name = "Compass", .description = "The direction you face", .surface = Surface::Overlay, .x = 0.36f, .y = 0.02f});
    add({.id = Id::Armor, .key = "armor", .name = "Armor", .description = "Worn armor and held item", .settings = {toggle("horizontal", "Horizontal", "Display equipped items side by side", false), toggle("durability", "Durability", "", true), toggle("percent", "As percent", "", false), toggle("held", "Held item", "", true)}, .surface = Surface::Overlay, .x = 0.9f, .y = 0.6f});
    add({.id = Id::ItemCounter, .key = "item_counter", .name = "Item Counter", .description = "Potions, arrows, totems and more", .settings = {toggle("potion", "Splash potions", "", true), toggle("arrow", "Arrows", "", true), toggle("totem", "Totems", "", true), toggle("experience", "Experience bottles", "", true), toggle("crystal", "End crystals", "", true)}, .surface = Surface::Overlay, .x = 0.9f, .y = 0.3f});
    add({.id = Id::BowCharge, .key = "bow_charge", .name = "Bow Charge", .description = "How far a bow or crossbow is drawn", .surface = Surface::Overlay, .x = 0.45f, .y = 0.58f});
    add({.id = Id::BreakProgress, .key = "break_progress", .name = "Break Progress", .description = "How far the block is broken", .surface = Surface::Overlay, .x = 0.45f, .y = 0.62f});
    add({.id = Id::Combo, .key = "combo", .name = "Combo Counter", .description = "Hits in a row without being hit", .surface = Surface::Overlay, .x = 0.85f, .y = 0.02f});
    add({.id = Id::Reach, .key = "reach", .name = "Reach Display", .description = "Distance of your last hit", .surface = Surface::Overlay, .x = 0.85f, .y = 0.085f});
    add({.id = Id::BlockInfo, .key = "block_info", .name = "Block Info", .description = "Names the block you look at", .surface = Surface::Overlay, .x = 0.45f, .y = 0.09f});
    add({.id = Id::SprintStatus, .key = "sprint_status", .name = "Sprint Status", .description = "Shows when sprint or sneak is locked", .surface = Surface::Overlay, .x = 0.012f, .y = 0.55f});
    add({.id = Id::PlayerList, .key = "player_list", .name = "Player List", .description = "Hold a key to see who is online", .bind = VK_TAB, .bindable = true, .holds = true});
    add({.id = Id::DebugInfo, .key = "debug_info", .name = "Debug Info", .description = "Position, facing, block and memory", .bind = VK_F3, .bindable = true});
    add({.id = Id::Scoreboard, .key = "scoreboard", .name = "Scoreboard", .description = "Moves or hides the game's scoreboard", .settings = {toggle("hidden", "Hide it", "", false)}, .surface = Surface::Native, .x = 0.84f, .y = 0.35f});
    add({.id = Id::BossBar, .key = "boss_bar", .name = "Boss Bar", .description = "Moves or hides the game's boss bar", .settings = {toggle("hidden", "Hide it", "", false)}, .surface = Surface::Native, .x = 0.36f, .y = 0.02f});
    add({.id = Id::PaperDoll, .key = "paper_doll", .name = "Paper Doll", .description = "Moves the small player model", .settings = {toggle("always", "Always show", "Normally it only shows while you act", true)}, .surface = Surface::Native, .x = 0.02f, .y = 0.12f});
    add({.id = Id::GameCoordinates, .key = "game_coordinates", .name = "Game Coordinates", .description = "Moves or hides the game's own coordinates", .settings = {toggle("hidden", "Hide it", "", false)}, .surface = Surface::Native, .x = 0.012f, .y = 0.15f});
    add({.id = Id::GuiScale, .key = "gui_scale", .name = "GUI Scale", .description = "Finer interface sizes than the game has", .settings = {slider("scale", "Scale", "", 3, 1, 8, "x")}});
    add({.id = Id::ShulkerPreview, .key = "shulker_preview", .name = "Shulker Preview", .description = "Shows what is inside when you point at one", .enabled = true});
    add({.id = Id::Fullbright, .key = "fullbright", .name = "Fullbright", .description = "See clearly in caves and at night", .category = Category::Exploits, .bindable = true, .settings = {slider("gamma", "Brightness", "", 12, 1, 25, "x")}});
    add({.id = Id::XRay, .key = "xray", .name = "XRay", .description = "Shows only ores", .category = Category::Exploits, .bind = 'X', .bindable = true, .settings = {toggle("ores", "Ores", "", true), toggle("storage", "Chests and spawners", "", true), toggle("lava", "Lava", "", true)}});
    add({.id = Id::Freelook, .key = "freelook", .name = "Freelook", .description = "Look around without turning", .category = Category::Visual, .enabled = true, .bind = VK_LMENU, .bindable = true, .holds = true});
    add({.id = Id::Zoom, .key = "zoom", .name = "Zoom", .description = "Zoom in, scroll to adjust", .category = Category::Visual, .enabled = true, .bind = 'C', .bindable = true, .holds = true,
         .settings = {slider("strength", "Strength", "", 4, 2, 20, "x"), toggle("smooth", "Smooth zoom", "Glides in and out", true), toggle("steady", "Steady aim", "Lowers sensitivity while zoomed", true), toggle("cinematic", "Cinematic", "Smooths the camera while zoomed", false)}});
    add({.id = Id::LookBehind, .key = "look_behind", .name = "Look Behind", .description = "Switches the camera while held", .category = Category::Visual, .bind = 'V', .bindable = true, .holds = true, .settings = {choice("view", "View", {"In front of you", "Behind you"})}});
    add({.id = Id::CinematicCamera, .key = "cinematic_camera", .name = "Cinematic Camera", .description = "Smooth, slow camera turns", .category = Category::Visual, .bindable = true});
    add({.id = Id::MotionBlur, .key = "motion_blur", .name = "Motion Blur", .description = "Blends frames together", .category = Category::Visual, .bindable = true, .settings = {slider("strength", "Strength", "", 40, 10, 90, "%")}});
    add({.id = Id::TimeChanger, .key = "time", .name = "Time Changer", .description = "Changes the sky for you only", .category = Category::Visual, .bindable = true, .settings = {slider("hour", "Time of day", "", 12, 0, 24, ":00")}});
    add({.id = Id::ClearWeather, .key = "clear_weather", .name = "Clear Weather", .description = "Hides rain and storms for you only", .category = Category::Visual, .bindable = true});
    add({.id = Id::SkyColor, .key = "sky_color", .name = "Sky Color", .description = "Your own sky color", .category = Category::Visual, .bindable = true, .settings = {color("color", "Color", 0x7A5CFF)}});
    add({.id = Id::Hitboxes, .key = "hitboxes", .name = "Hitboxes", .description = "Outlines players and mobs you can see", .category = Category::Visual, .bindable = true, .settings = {color("color", "Color", 0xFFFFFF), toggle("eyes", "Eye line", "A red line at eye height", true), toggle("items", "Dropped items", "", false)}});
    add({.id = Id::BlockOutline, .key = "block_outline", .name = "Block Outline", .description = "Recolors the outline of the block you aim at", .category = Category::Visual, .settings = {color("color", "Color", 0xFFFFFF), toggle("fill", "Fill", "Tints the whole block", false)}});
    add({.id = Id::ChunkBorders, .key = "chunk_borders", .name = "Chunk Borders", .description = "Shows where chunks begin and end", .category = Category::Visual, .bindable = true});
    add({.id = Id::HealthWarning, .key = "health_warning", .name = "Health Warning", .description = "Colors the screen edges at low health", .category = Category::Visual, .settings = {slider("health", "Below", "", 6, 1, 19, " health"), color("color", "Color", 0xE03020)}});
    add({.id = Id::OwnNametag, .key = "own_nametag", .name = "Own Nametag", .description = "See your name in third person", .category = Category::Visual});
    add({.id = Id::Nickname, .key = "nickname", .name = "Nickname", .description = "Changes your nametag on your screen only", .category = Category::Visual, .settings = {text("name", "Name", "", "")}});
    add({.id = Id::AlwaysSprint, .key = "always_sprint", .name = "Always Sprint", .description = "Sprints whenever you walk forward", .category = Category::Gameplay, .bindable = true});
    add({.id = Id::Sprint, .key = "sprint", .name = "Toggle Sprint", .description = "Tap sprint once to keep sprinting", .category = Category::Gameplay, .enabled = true, .bind = VK_LCONTROL, .bindable = true, .holds = true});
    add({.id = Id::Sneak, .key = "sneak", .name = "Toggle Sneak", .description = "Tap sneak once to keep sneaking", .category = Category::Gameplay, .bind = VK_LSHIFT, .bindable = true, .holds = true});
    add({.id = Id::TextHotkey, .key = "text_hotkey", .name = "Text Hotkey", .description = "Sends a message or command with one key", .category = Category::Gameplay, .bindable = true, .triggers = true, .settings = {text("message", "Message", "Start with / to run a command", "")}});
    add({.id = Id::CommandShortcuts, .key = "command_shortcuts", .name = "Command Shortcuts", .description = "Type /gmc, /gms, /gma or /gmsp", .category = Category::Gameplay});
    add({.id = Id::KillSound, .key = "kill_sound", .name = "Kill Sound", .description = "Plays a sound when you get a kill", .category = Category::Gameplay, .settings = {choice("sound", "Sound", {"Orb", "Explosion", "Camera"})}});
    add({.id = Id::Locator, .key = "locator", .name = "Better Locator Bar", .description = "Player heads for nearby loaded players", .surface = Surface::Overlay, .x = 0.39f, .y = 0.84f});
    add({.id = Id::SkinStealer, .key = "skin_stealer", .name = "Skin Stealer", .description = "Save the named player or nearest skin as PNG", .category = Category::Gameplay, .bind = VK_F8, .bindable = true, .triggers = true, .settings = {text("player", "Player name", "Leave empty for nearest player", "")}});
    add({.id = Id::Glass, .key = "connected_glass", .name = "Connected Glass", .description = "Borderless glass textures. Applies next launch", .category = Category::Visual});
    add({.id = Id::LiquidTints, .key = "liquid_tints", .name = "Liquid Tints", .description = "Removes water and lava fog, tint and distortion. Applies next launch", .category = Category::Visual, .enabled = true,
         .settings = {toggle("water", "Water", "Clears fog, tint and distortion under water", true), toggle("lava", "Lava", "Clears fog, tint and distortion in lava", true)}});
    add({.id = Id::MilkBucket, .key = "no_darkness", .name = "Milk Bucket", .description = "Clears selected effects on your client", .category = Category::Exploits, .bindable = true, .settings = {toggle("darkness", "Darkness", "", true), toggle("nausea", "Nausea", "", true), toggle("blindness", "Blindness", "", true)}});
    add({.id = Id::VeinMiner, .key = "vein_miner", .name = "Vein Miner", .description = "Mine connected ores with a pickaxe in worlds you host", .category = Category::Exploits, .bindable = true, .settings = {slider("limit", "Block limit", "Includes the first ore you mine", 32, 2, 64, " blocks"), toggle("diagonal", "Diagonal connections", "Include ores touching at edges and corners", true)}});
    add({.id = Id::AutoTotem, .key = "auto_totem", .name = "Auto Totem", .description = "Swaps an inventory totem into your off-hand", .category = Category::Exploits, .bindable = true});
    add({.id = Id::InstantPortal, .key = "instant_portal", .name = "Instant Portal", .description = "Skips Nether portal delays in worlds you host", .category = Category::Exploits, .bindable = true});
    add({.id = Id::GiveXP, .key = "give_xp", .name = "Give XP", .description = "Runs /xp on worlds, servers and Realms with permission", .category = Category::Exploits, .bindable = true, .settings = {slider("levels", "Levels to Give:", "", 10, 1, 1000, "")}});
    add({.id = Id::Trajectories, .key = "trajectories", .name = "Trajectories", .description = "Predicts projectile paths and landing points", .category = Category::Exploits, .bindable = true, .settings = {color("arc", "Arc Color", 0x54DEFF), color("hit", "Hit Color", 0xFF7043), slider("width", "Width", "", 2, 1, 8, "")}});
    add({.id = Id::DynamicLighting, .key = "dynamic_lighting", .name = "Dynamic Lighting", .description = "Lights nearby surfaces while holding a light source", .category = Category::Visual, .bindable = true});
    add({.id = Id::Freecam, .key = "freecam", .name = "Freecam", .description = "Moves the camera off your body. WASD to fly, Space up, Shift down", .category = Category::Exploits, .bind = 'G', .bindable = true,
         .settings = {slider("speed", "Speed", "Blocks per second", 12, 2, 50, " blocks/s")}});
    add({.id = Id::Chunkbase, .key = "chunkbase", .name = "Structure Finder", .description = "Live nearby structures and portal coordinates", .category = Category::Exploits, .bind = VK_F9, .bindable = true, .triggers = true, .settings = chunkbaseSettings(), .surface = Surface::Overlay, .x = 0.012f, .y = 0.72f});
    add({.id = Id::CopyCoordinates, .key = "copy_coordinates", .name = "Copy Coordinates", .description = "Copy block coordinates to the clipboard", .category = Category::Gameplay, .bind = VK_F6, .bindable = true, .triggers = true});
    add({.id = Id::Waypoints, .key = "waypoints", .name = "Waypoints", .description = "Mark this session. Press again nearby to remove", .bind = VK_F7, .bindable = true, .triggers = true, .settings = {toggle("death", "Automatic death waypoint", "Keep the latest death in each dimension", true)}, .surface = Surface::Overlay, .x = 0.02f, .y = 0.32f});
    add({.id = Id::TntTimer, .key = "tnt_timer", .name = "TNT Timer", .description = "Remaining fuse and distance for nearby TNT", .surface = Surface::Overlay, .x = 0.45f, .y = 0.25f});
    add({.id = Id::PackSwitcher, .key = "pack_switcher", .name = "Texture Pack Switcher", .description = "Access resource packs in world settings", .category = Category::Gameplay, .enabled = true});
    return list;
}
float parse(const std::string& text, float fallback) {
    float value = fallback;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}
std::string encodeName(const std::string& name) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string encoded;
    for (const unsigned char value : name) {
        encoded.push_back(digits[value >> 4]);
        encoded.push_back(digits[value & 15]);
    }
    return encoded;
}
int decodeDigit(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}
bool decodeName(const std::string& encoded, std::string& name) {
    if (encoded.empty() || encoded.size() % 2 != 0) return false;
    std::string decoded;
    for (std::size_t index = 0; index < encoded.size(); index += 2) {
        const int high = decodeDigit(encoded[index]);
        const int low = decodeDigit(encoded[index + 1]);
        if (high < 0 || low < 0) return false;
        decoded.push_back(static_cast<char>(high << 4 | low));
    }
    name = std::move(decoded);
    return true;
}
std::filesystem::path presetFolder() {
    return clientFolder() / "presets";
}
std::filesystem::path presetFile(const std::string& name, const char* extension) {
    return presetFolder() / (encodeName(name) + extension);
}
std::string serializeConfig(bool favorites) {
    std::string text = std::format("menu_key={}\n", menu);
    for (const Module& entry : modules()) {
        text += std::format("{0}.enabled={1}\n{0}.key={2}\n", entry.key, entry.enabled ? 1 : 0, entry.bind);
        if (favorites) text += std::format("{}.favorite={}\n", entry.key, entry.favorite ? 1 : 0);
        if (entry.surface != Surface::None) text += std::format("{0}.x={1}\n{0}.y={2}\n", entry.key, entry.x, entry.y);
        for (const Setting& setting : entry.settings) {
            if (setting.kind == Kind::Text) text += std::format("{}.{}={}\n", entry.key, setting.id, setting.text);
            else text += std::format("{}.{}={}\n", entry.key, setting.id, setting.value);
        }
    }
    return text;
}
void applyValues(const std::unordered_map<std::string, std::string>& values, bool restores) {
    const auto read = [&](const std::string& key, float fallback) { return values.contains(key) ? parse(values.at(key), fallback) : fallback; };
    menu = static_cast<int>(read("menu_key", static_cast<float>(menu)));
    for (Module& entry : modules()) {
        entry.enabled = read(entry.key + ".enabled", entry.enabled ? 1.0f : 0.0f) > 0.5f;
        entry.favorite = read(entry.key + ".favorite", entry.favorite ? 1.0f : 0.0f) > 0.5f;
        entry.bind = static_cast<int>(read(entry.key + ".key", static_cast<float>(entry.bind)));
        entry.x = std::clamp(read(entry.key + ".x", entry.x), 0.0f, 1.0f);
        entry.y = std::clamp(read(entry.key + ".y", entry.y), 0.0f, 1.0f);
        for (Setting& setting : entry.settings) {
            const std::string key = entry.key + "." + setting.id;
            if (setting.kind == Kind::Text) {
                if (values.contains(key)) setText(setting, values.at(key));
            } else {
                setting.value = std::clamp(read(key, setting.value), setting.minimum, setting.maximum);
            }
        }
    }
    if (!restores) return;
    for (const auto& [key, value] : values) {
        if (!key.starts_with("restore.")) continue;
        const std::size_t split = value.find(',');
        if (split != std::string::npos) saved.push_back({key.substr(8), parse(value.substr(0, split), 0), parse(value.substr(split + 1), 0), false});
    }
}
void writeConfig() {
    const std::filesystem::path pending = configFile.wstring() + L".new";
    std::ofstream output(pending, std::ios::trunc);
    std::error_code error;
    output << "# Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)\n";
    output << serializeConfig(true);
    for (const Restore& entry : saved) output << std::format("restore.{}={},{}\n", entry.option, entry.original, entry.applied);
    output.close();
    if (output) std::filesystem::rename(pending, configFile, error);
}
}
std::string structureSetting(int id) {
    return std::format("hud_{}", id);
}
float Module::number(std::string_view setting) const {
    for (const Setting& entry : settings) {
        if (entry.id == setting) return entry.value;
    }
    return 0;
}
bool Module::flag(std::string_view setting) const {
    return number(setting) > 0.5f;
}
std::string Module::text(std::string_view setting) const {
    const std::scoped_lock lock(textGuard);
    for (const Setting& entry : settings) {
        if (entry.id == setting) return entry.text;
    }
    return {};
}
void setText(Setting& setting, const std::string& value) {
    const std::scoped_lock lock(textGuard);
    setting.text = value;
}
Modules& modules() {
    static Modules list = build();
    return list;
}
Module& module(Id id) {
    return modules()[static_cast<std::size_t>(id)];
}
std::vector<Restore>& restores() {
    return saved;
}
int& menuKey() {
    return menu;
}
std::filesystem::path clientFolder() {
    return configFile.parent_path();
}
void loadConfig(const std::filesystem::path& file) {
    const std::scoped_lock lock(guard);
    std::ifstream input(file);
    std::unordered_map<std::string, std::string> values;
    std::string line;
    configFile = file;
    while (std::getline(input, line)) {
        const std::size_t split = line.find('=');
        if (split != std::string::npos && !line.empty() && line[0] != '#') values[line.substr(0, split)] = line.substr(split + 1);
    }
    applyValues(values, true);
}
void saveConfig() {
    const std::scoped_lock lock(guard);
    writeConfig();
}
std::vector<std::string> configPresets() {
    std::vector<std::string> names;
    std::error_code error;
    const auto folder = presetFolder();
    if (!std::filesystem::is_directory(folder, error)) return names;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (error) break;
        std::error_code fileError;
        if (!entry.is_regular_file(fileError) || entry.path().extension() != ".conf") continue;
        std::string name;
        if (decodeName(entry.path().stem().string(), name)) names.push_back(std::move(name));
    }
    std::sort(names.begin(), names.end());
    return names;
}
bool savePreset(const std::string& name) {
    if (name.empty()) return false;
    const std::scoped_lock lock(guard);
    const auto folder = presetFolder();
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error) return false;
    const auto pending = presetFile(name, ".tmp");
    const auto target = presetFile(name, ".conf");
    std::ofstream output(pending, std::ios::trunc);
    output << "# Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)\n" << serializeConfig(false);
    output.close();
    if (!output) return false;
    std::filesystem::copy_file(pending, target, std::filesystem::copy_options::overwrite_existing, error);
    std::error_code ignored;
    std::filesystem::remove(pending, ignored);
    return !error;
}
bool loadPreset(const std::string& name) {
    if (name.empty()) return false;
    const std::scoped_lock lock(guard);
    std::ifstream input(presetFile(name, ".conf"));
    if (!input) return false;
    std::unordered_map<std::string, std::string> values;
    std::string line;
    while (std::getline(input, line)) {
        const std::size_t split = line.find('=');
        if (split != std::string::npos && !line.empty() && line[0] != '#') values[line.substr(0, split)] = line.substr(split + 1);
    }
    applyValues(values, false);
    writeConfig();
    return true;
}
bool deletePreset(const std::string& name) {
    if (name.empty()) return false;
    const std::scoped_lock lock(guard);
    std::error_code error;
    return std::filesystem::remove(presetFile(name, ".conf"), error) && !error;
}
void resetModule(Module& entry) {
    const Modules fresh = build();
    const Module& initial = fresh[static_cast<std::size_t>(entry.id)];
    entry.bind = initial.bind;
    entry.x = initial.x;
    entry.y = initial.y;
    for (std::size_t index = 0; index < entry.settings.size(); ++index) {
        entry.settings[index].value = initial.settings[index].value;
        setText(entry.settings[index], initial.settings[index].text);
    }
    saveConfig();
}
std::string keyName(int key) {
    static const std::unordered_map<int, std::string> names = {{VK_LMENU, "Left Alt"}, {VK_RMENU, "Right Alt"}, {VK_LCONTROL, "Left Ctrl"}, {VK_RCONTROL, "Right Ctrl"}, {VK_LSHIFT, "Left Shift"}, {VK_RSHIFT, "Right Shift"}, {VK_SPACE, "Space"}, {VK_TAB, "Tab"}, {VK_CAPITAL, "Caps Lock"}, {VK_RETURN, "Enter"}, {VK_BACK, "Backspace"}, {VK_INSERT, "Insert"}, {VK_DELETE, "Delete"}, {VK_HOME, "Home"}, {VK_END, "End"}, {VK_PRIOR, "Page Up"}, {VK_NEXT, "Page Down"}, {VK_LEFT, "Left"}, {VK_RIGHT, "Right"}, {VK_UP, "Up"}, {VK_DOWN, "Down"}};
    const auto known = names.find(key);
    if (key == 0) return "None";
    if (known != names.end()) return known->second;
    if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z')) return std::string(1, static_cast<char>(key));
    if (key >= VK_F1 && key <= VK_F24) return std::format("F{}", key - VK_F1 + 1);
    return std::format("Key {}", key);
}
}
