// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include "native.hpp"
#include <array>
#include <string>
#include <vector>
namespace ferrum::world {
struct Item {
    bool present = false;
    int count = 0;
    int durability = 0;
    int left = 0;
};
struct Marker {
    native::Block block;
    std::string dimension;
    bool death;
};
struct Head {
    float angle;
    std::array<std::uint32_t, 64> pixels;
};
void giveXP();
void saveSkin();
struct Fuse {
    float seconds;
    float distance;
};
void mark();
native::Block feet(native::Vector position);
struct Snapshot {
    std::vector<Marker> markers;
    std::vector<Fuse> fuses;
    std::vector<Head> heads;
    std::string skinStatus;
    bool inside = false;
    native::Vector position;
    native::Vector before;
    float yaw = 0;
    float pitch = 0;
    float health = 20;
    float breaking = 0;
    float drawn = -1;
    int ping = -1;
    std::string dimension;
    std::string server;
    std::string block;
    native::Block aim;
    std::vector<std::string> players;
    std::array<Item, 5> armor;
    std::array<int, 5> counts{};
};
std::byte* game();
std::byte* client();
std::byte* player();
std::byte* level();
std::byte* interfaceData();
std::byte* dimension();
std::byte* hit();
std::byte* held();
std::byte* cameraComponent(std::byte* context);
std::string_view heldName();
std::byte* component(std::byte* actor, std::uint32_t type, std::size_t size);
std::byte* inventoryItem(int slot);
std::byte* armorItem(int slot);
std::byte* countedItem(int kind);
bool grabbed();
void attach();
void update();
Snapshot snapshot();
}
