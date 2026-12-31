// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include <array>
#include <filesystem>
#include <string>
#include <vector>
namespace ferrum {
enum class Id {
    FpsBoost, DirectX11, LowFire, NoFog, AdaptiveLod, FramePacing, LighterEffects,
    Fps, FrameTime, Cps, Keystrokes, Coordinates, Clock, Ping, Server, Speed, Compass, Armor, ItemCounter, BowCharge, BreakProgress, Combo, Reach, BlockInfo, SprintStatus, PlayerList, DebugInfo, Scoreboard, BossBar, PaperDoll, GameCoordinates, GuiScale, ShulkerPreview,
    Fullbright, XRay, Freelook, Zoom, LookBehind, CinematicCamera, MotionBlur, TimeChanger, ClearWeather, SkyColor, Hitboxes, BlockOutline, ChunkBorders, HealthWarning, OwnNametag, Nickname,
    AlwaysSprint, Sprint, Sneak, TextHotkey, CommandShortcuts, KillSound, Chunkbase, CopyCoordinates, Waypoints, TntTimer, PackSwitcher, Locator, SkinStealer, Glass, LiquidTints,
    Count
};
enum class Category { Performance, Hud, Visual, Gameplay, Count };
enum class Kind { Toggle, Slider, Choice, Color, Text };
enum class Surface { None, Overlay, Native };
struct Setting {
    std::string id = {};
    std::string name = {};
    std::string description = {};
    Kind kind = Kind::Toggle;
    float value = 0;
    float minimum = 0;
    float maximum = 1;
    std::string unit = {};
    std::vector<std::string> choices = {};
    std::string text = {};
};
struct Module {
    Id id = Id::Count;
    std::string key = {};
    std::string name = {};
    std::string description = {};
    Category category = Category::Hud;
    bool enabled = false;
    int bind = 0;
    bool bindable = false;
    bool holds = false;
    bool triggers = false;
    std::vector<Setting> settings = {};

    Surface surface = Surface::None;
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;

    bool available = true;
    float number(std::string_view setting) const;
    bool flag(std::string_view setting) const;
    std::string text(std::string_view setting) const;
};
struct Restore {
    std::string option;
    float original = 0;
    float applied = 0;
    bool undone = false;
};
using Modules = std::array<Module, static_cast<std::size_t>(Id::Count)>;
Modules& modules();
Module& module(Id id);
std::vector<Restore>& restores();
int& menuKey();
std::filesystem::path clientFolder();
void loadConfig(const std::filesystem::path& file);
void saveConfig();
void setText(Setting& setting, const std::string& value);
void resetModule(Module& entry);
std::string keyName(int key);
}
