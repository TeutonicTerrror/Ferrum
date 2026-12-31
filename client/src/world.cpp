// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "world.hpp"
#include "log.hpp"
#include "skins.hpp"
#include "modules.hpp"
#include <algorithm>
#include <mutex>
#include <optional>
#include <atomic>
#include <cmath>
#include <cstring>
#include <unordered_map>
namespace ferrum::world {
namespace {
using memory::at;
using memory::callVirtual;
using native::List;
using native::Shared;
using native::Text;
struct Pool {
    std::size_t next;
    std::uint32_t type;
    std::byte* storage;
    std::byte* control;
};
static_assert(sizeof(Pool) == 32);
constexpr std::uint32_t entityMask = 0x3FFFF;
constexpr std::uint32_t stateType = 0x1B5D5238;
constexpr std::uint32_t equipmentType = 0xB06141A9;
constexpr std::uint32_t attributesType = 0xFD3B0613;
constexpr std::uint32_t healthAttribute = 7;
constexpr std::size_t attributeSize = 0x88;
constexpr int inventorySlots = 36;
constexpr std::array<std::string_view, 5> countedNames = {"splash_potion", "arrow", "totem", "experience_bottle", "end_crystal"};

std::byte* platformSlot = nullptr;
short (*damageValue)(void*) = nullptr;
std::byte* registry = nullptr;
std::size_t poolsOffset = 0;
std::unordered_map<std::uint32_t, std::byte*> storages;
std::mutex guard;
Snapshot current;
ULONGLONG lastSlow = 0;

std::byte* lookup(std::byte* storage, std::uint32_t entity, std::size_t size) {
    const auto& pages = at<List<std::uint32_t*>>(storage, 0x08);
    const auto& data = at<List<std::byte*>>(storage, 0x50);
    const std::uint32_t index = entity & entityMask;
    if (index / 2048 >= pages.size() || !pages.first[index / 2048]) return nullptr;
    const std::uint32_t slot = pages.first[index / 2048][index % 2048];
    const std::uint32_t place = slot & entityMask;
    if (((slot ^ entity) & ~entityMask) || place == entityMask || place / 128 >= data.size()) return nullptr;
    return data.first[place / 128] + place % 128 * size;
}
std::byte* storageOf(std::uint32_t type) {
    const auto known = storages.find(type);
    if (known != storages.end()) return known->second;
    for (const Pool& pool : at<List<Pool>>(registry, poolsOffset)) {
        if (pool.type != type) continue;
        storages[type] = pool.storage;
        return pool.storage;
    }
    return nullptr;
}
bool learnRegistry(std::byte* actor) {
    auto* found = at<std::byte*>(actor, 0x10);
    const auto entity = at<std::uint32_t>(actor, 0x18);
    auto* state = at<std::byte*>(actor, 0x248);
    if (found == registry && poolsOffset) return true;
    registry = found;
    poolsOffset = 0;
    storages.clear();
    for (std::size_t offset = 0; offset < 0x100; offset += 8) {
        if (!memory::readable(found + offset, sizeof(List<Pool>))) break;
        const auto& pools = at<List<Pool>>(found, offset);
        const auto bytes = reinterpret_cast<std::byte*>(pools.last) - reinterpret_cast<std::byte*>(pools.first);
        if (bytes < 640 || bytes > 1 << 20 || bytes % static_cast<std::ptrdiff_t>(sizeof(Pool)) || !memory::readable(pools.first, static_cast<std::size_t>(bytes))) continue;
        const Pool* match = std::ranges::find(pools, stateType, &Pool::type);
        if (match == pools.last || lookup(match->storage, entity, 36) != state) continue;
        poolsOffset = offset;
        log::info("Entity data found at {:#x} with {} kinds", offset, pools.size());
        return true;
    }
    static bool reported = false;
    if (!reported) log::info("Entity data not found");
    reported = true;
    return false;
}
std::byte* itemOf(std::byte* stack) {
    auto* holder = stack ? at<std::byte*>(stack, 0x08) : nullptr;
    return holder && at<std::uint8_t>(stack, 0x22) ? at<std::byte*>(holder, 0) : nullptr;
}
std::string_view itemName(std::byte* item) {
    return native::view(at<Text>(item, 0xD8));
}
constexpr std::uint32_t runtimeType = 0xFC0DBBB5;
constexpr std::uint32_t portalType = 0x94211021;

std::atomic<std::uint64_t> hostRuntime = 0;
std::atomic<int> requestedLevels = 0;
std::atomic<bool> trackHostXP = false;
std::byte* addLevels = nullptr;
std::atomic<bool> autoTotem = false;
std::atomic<ULONGLONG> lastHostTick = 0;
std::atomic<bool> instantPortal = false;
std::byte* serverOffhand = nullptr;
void* (*copyStack)(void*, void*) = nullptr;
void (*tickPortal)(std::byte*) = nullptr;
bool (*canTravel)(std::byte*) = nullptr;
std::byte* portalCaller = nullptr;

std::byte* entityComponent(std::byte* owner, std::uint32_t entity, std::uint32_t type, std::size_t size) {
    if (!owner) return nullptr;
    const auto& pools = at<List<Pool>>(owner, 0x68);
    if (pools.size() > 32768) return nullptr;
    const auto* pool = std::ranges::find(pools, type, &Pool::type);
    return pool != pools.last && pool->storage ? lookup(pool->storage, entity, size) : nullptr;
}
std::byte* serverComponent(std::byte* actor, std::uint32_t type, std::size_t size) {
    return entityComponent(at<std::byte*>(actor, 0x10), at<std::uint32_t>(actor, 0x18), type, size);
}
bool hostPlayer(std::byte* actor) {
    const auto expected = hostRuntime.load();
    if (!expected || !actor || at<std::byte**>(actor, 0)[78] != serverOffhand) return false;
    auto* runtime = serverComponent(actor, runtimeType, 8);
    return runtime && at<std::uint64_t>(runtime, 0) == expected;
}
std::atomic<int> veinLimit = 0;
std::atomic<bool> diagonalVeins = true;
bool (*destroyBlock)(std::byte*, const native::Block*, unsigned char) = nullptr;

std::string_view oreFamily(std::string_view name) {
    if (name.starts_with("minecraft:")) name.remove_prefix(10);
    if (name.starts_with("lit_")) name.remove_prefix(4);
    if (name.starts_with("deepslate_")) name.remove_prefix(10);
    if (name == "lit_redstone_ore") return "redstone_ore";
    return name.ends_with("_ore") || name == "ancient_debris" ? name : std::string_view{};
}
std::string_view oreAt(std::byte* region, const native::Block& block) {
    auto* value = callVirtual<std::byte*>(region, 2, &block);
    auto* type = value ? at<std::byte*>(value, 0x68) : nullptr;
    return type ? oreFamily(native::view(at<Text>(type, 0x98))) : std::string_view{};
}
template <typename Mine>
void mineVein(native::Block first, int limit, bool diagonal, Mine mine) {
    std::array<native::Block, 64> queue{first};
    int count = 1;
    for (int i = 0; i < count; ++i) {
        const auto origin = queue[i];
        for (int x = -1; x <= 1; ++x) {
            for (int y = -1; y <= 1; ++y) {
                for (int z = -1; z <= 1; ++z) {
                    const int axes = (x != 0) + (y != 0) + (z != 0);
                    if (!axes || (!diagonal && axes != 1)) continue;
                    const native::Block next{origin.x + x, origin.y + y, origin.z + z};
                    const auto mined = mine(next);
                    if (!mined.has_value()) return;
                    if (!*mined) continue;
                    queue[count++] = next;
                    if (count >= limit) return;
                }
            }
        }
    }
}
bool breakOre(std::byte* mode, const native::Block* position, unsigned char face) {
    const int limit = veinLimit.load();
    auto* actor = at<std::byte*>(mode, 8);
    if (!limit || !position || !hostPlayer(actor)) return destroyBlock(mode, position, face);
    auto* dimension = at<std::byte*>(actor, 0x1F0);
    auto* region = dimension ? callVirtual<std::byte*>(dimension, 13) : nullptr;
    const auto heldTool = [&] { return itemOf(callVirtual<std::byte*>(actor, 77)); };
    auto* tool = heldTool();
    if (!region || !tool || !itemName(tool).ends_with("_pickaxe")) return destroyBlock(mode, position, face);
    const auto first = *position;
    const auto ore = oreAt(region, first);
    const bool result = destroyBlock(mode, position, face);
    if (!result || ore.empty() || dimension != at<std::byte*>(actor, 0x1F0) || oreAt(region, first) == ore) return result;
    mineVein(first, limit, diagonalVeins.load(), [&](const native::Block& next) -> std::optional<bool> {
        if (oreAt(region, next) != ore) return false;
        if (heldTool() != tool || !destroyBlock(mode, &next, face)) return std::nullopt;
        if (dimension != at<std::byte*>(actor, 0x1F0) || oreAt(region, next) == ore) return std::nullopt;
        return true;
    });
    return result;
}
bool isTotem(std::byte* stack) {
    auto* item = itemOf(stack);
    if (!item) return false;
    const auto name = itemName(item);
    return name == "totem" || name == "totem_of_undying";
}
struct RequestSlot {
    std::uint8_t container;
    std::byte dynamic[11]{};
    std::uint8_t slot;
    alignas(8) std::byte networkId[24]{};
};
static_assert(sizeof(RequestSlot) == 40 && offsetof(RequestSlot, networkId) == 16);
void (*beginSwap)(void*, bool) = nullptr;
void* (*makeSwap)(void**, const RequestSlot*, const RequestSlot*) = nullptr;
void (*submitSwap)(void*, void**) = nullptr;
void (*finishSwap)(void*) = nullptr;
bool remoteSwap = false;
bool hostedSwap = false;

void attachSwap() {
    beginSwap = reinterpret_cast<decltype(beginSwap)>(memory::findUnique("55 41 57 41 56 56 57 53 48 83 EC 68 48 8D 6C 24 60 48 C7 45 00 FE FF FF FF 48 89 CE 48 8B 41 38 48 8B 48 20 48 85 C9 0F 84 ? ? ? ? 84 D2 74 18"));
    makeSwap = reinterpret_cast<decltype(makeSwap)>(memory::findUnique("41 56 56 57 53 48 83 EC 28 4C 89 C7 48 89 D3 48 89 CE 48 8B 0D ? ? ? ? 48 8B 01 48 8B 40 08 BA 68 00 00 00 FF 15 ? ? ? ? 48 85 C0 0F 84 ? ? ? ? C6 40 08 02"));
    submitSwap = reinterpret_cast<decltype(submitSwap)>(memory::findUnique("55 56 57 53 48 81 EC F8 00 00 00 48 8D AC 24 80 00 00 00 48 C7 45 70 FE FF FF FF 48 89 CE 48 89 55 68 48 8B 12 E8 ? ? ? ? 90 84 C0"));
    finishSwap = reinterpret_cast<decltype(finishSwap)>(memory::findUnique("55 56 57 53 48 83 EC 38 48 8D 6C 24 30 48 C7 45 00 FE FF FF FF 48 89 CE 48 8D 55 F0 E8 ? ? ? ? 48 8B 5D F0 48 85 DB 0F 84 ? ? ? ? 48 8B 7E 70"));
    remoteSwap = copyStack && beginSwap && makeSwap && submitSwap && finishSwap;
    log::info("Network inventory swaps {}", remoteSwap);
}
bool requestSwap(std::byte* manager, int index, std::byte* stack, std::byte* previous) {
    if (!manager || !at<bool>(manager, 9) || !at<void*>(manager, 0x38) || at<void*>(manager, 0x68)) return false;
    if (at<unsigned char>(stack, 0x90) != 0 || at<int>(stack, 0x80) <= 0) return false;
    RequestSlot source{.container = 12, .slot = static_cast<std::uint8_t>(index)};
    RequestSlot destination{.container = 34, .slot = 0};
    std::memcpy(source.networkId, stack + 0x80, 4);
    if (itemOf(previous)) {
        if (at<unsigned char>(previous, 0x90) != 0 || at<int>(previous, 0x80) <= 0) return false;
        std::memcpy(destination.networkId, previous + 0x80, 4);
    }
    beginSwap(manager, false);
    auto* request = at<std::byte*>(manager, 0x68);
    if (!request) return false;
    void* action = nullptr;
    makeSwap(&action, &source, &destination);
    auto* before = at<void*>(request, 0x38);
    if (action) submitSwap(manager, &action);
    if (at<void*>(request, 0x38) != before) return true;
    finishSwap(manager);
    return false;
}
void equipTotem(std::byte* actor, bool remote = false) {
    auto* gear = remote ? component(actor, equipmentType, 16) : serverComponent(actor, equipmentType, 16);
    auto* hands = gear ? at<std::byte*>(gear, 0) : nullptr;
    auto* supplies = at<std::byte*>(actor, 0x5F8);
    auto* inventory = supplies ? at<std::byte*>(supplies, 0xB8) : nullptr;
    if (!hands || !inventory || at<bool>(supplies, 0xB0)) return;
    auto* previous = callVirtual<std::byte*>(hands, 7, 1);
    if (!previous || isTotem(previous)) return;
    for (int slot = 0; slot < inventorySlots; ++slot) {
        auto* stack = callVirtual<std::byte*>(inventory, 7, slot);
        if (!isTotem(stack) || at<std::uint8_t>(stack, 0x22) != 1) continue;
        auto* manager = remote ? at<std::byte*>(actor, 0xAF8) : nullptr;
        if (remote && !requestSwap(manager, slot, stack, previous)) return;
        alignas(16) std::byte saved[0x98]{};
        copyStack(saved, previous);
        callVirtual<void>(actor, 78, stack);
        if (isTotem(callVirtual<std::byte*>(hands, 7, 1))) {
            callVirtual<void>(inventory, 12, slot, saved);
            if (isTotem(callVirtual<std::byte*>(inventory, 7, slot))) callVirtual<void>(actor, 78, saved);
        }
        callVirtual<void>(saved, 0, 0);
        if (remote) finishSwap(manager);
        return;
    }
}
void applyLevels(std::byte* player) {
    constexpr std::size_t levelSlot = 0x6C0 / sizeof(void*);
    if (!requestedLevels.load()) return;
    const int levels = requestedLevels.exchange(0);
    if (levels <= 0 || !addLevels) return;
    if (at<std::byte**>(player, 0)[levelSlot] != addLevels) {
        log::info("Give XP skipped an unrecognized player method");
        return;
    }
    callVirtual<void>(player, levelSlot, levels);
}
void playerTick(std::byte* actor) {
    if ((autoTotem || trackHostXP) && hostPlayer(actor)) {
        lastHostTick = GetTickCount64();
        if (trackHostXP) applyLevels(actor);
        if (autoTotem) equipTotem(actor);
    }
    tickPortal(actor);
}
bool travel(std::byte* actor) {
    const bool allowed = canTravel(actor);
    if (allowed && instantPortal && __builtin_return_address(0) == portalCaller && hostPlayer(actor)) {
        auto* state = serverComponent(actor, portalType, 28);
        if (state && at<int>(state, 0x10) <= 0) at<int>(state, 0x14) = at<int>(state, 0x18);
    }
    return allowed;
}
void attachHost() {
    serverOffhand = memory::findUnique("55 56 48 81 EC E8 00 00 00 48 8D AC 24 80 00 00 00 48 C7 45 60 FE FF FF FF 48 89 CE E8 ? ? ? ? 48 8D 4D A0 B2 77 49 89 F0");
    copyStack = reinterpret_cast<decltype(copyStack)>(memory::findUnique("56 57 48 83 EC 28 48 89 D6 48 89 CF E8 ? ? ? ? 48 8D 05 ? ? ? ? 48 89 07 48 8D 87 80 00 00 00 C7 87 80 00 00 00 00 00 00 00 C6 87 90 00 00 00 00 48 89 44 24 20 48 0F BE 8E 90 00"));
    auto* destroy = memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 83 EC 78 48 8D 6C 24 70 48 C7 45 00 FE FF FF FF 44 89 C3 48 89 D7 48 89 CE 48 8B 49 08 48 8B 91 F8 01 00 00");
    module(Id::VeinMiner).available = serverOffhand && destroy && memory::hook(destroy, reinterpret_cast<void*>(breakOre), reinterpret_cast<void**>(&destroyBlock));
    log::info("Vein Miner {}", module(Id::VeinMiner).available);
    auto* tick = memory::findUnique("55 41 57 41 56 56 57 53 48 81 EC B8 00 00 00 48 8D AC 24 80 00 00 00 48 C7 45 30 FE FF FF FF 48 89 CE 4C 8B 41 10 8B 41 18 49 8B 50 48");
    auto* check = memory::findUnique("48 83 EC 28 80 B9 99 02 00 00 00 74 07 31 C0 48 83 C4 28 C3 48 83 C1 08 E8 ? ? ? ? 85 C0 0F 9F C0 48 83 C4 28");
    portalCaller = memory::findUnique("84 C0 74 41 8B 4B 14 8B 43 18 8D 51 01 89 53 14 39 C1 7C 31 89 43 14");
    attachSwap();
    addLevels = memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC 08 02 00 00 48 8D AC 24 80 00 00 00 48 C7 85 80 01 00 00 FE FF FF FF 89 D7 48 89 CE 4C 8D 05 ? ? ? ? 48 8D 55 C8 E8 ? ? ? ? 48 8B 45 C8 F3 0F 2C 40 7C");
    module(Id::GiveXP).available = addLevels != nullptr;
    const bool hosted = serverOffhand && tick && memory::hook(tick, reinterpret_cast<void*>(playerTick), reinterpret_cast<void**>(&tickPortal));
    hostedSwap = hosted && copyStack;
    log::info("Give XP {}, integrated player tick {}", addLevels != nullptr, hosted);
    module(Id::AutoTotem).available = remoteSwap || hostedSwap;
    module(Id::InstantPortal).available = serverOffhand && portalCaller && check && memory::hook(check, reinterpret_cast<void*>(travel), reinterpret_cast<void**>(&canTravel));
    log::info("Auto Totem {}, Instant Portal {}", module(Id::AutoTotem).available, module(Id::InstantPortal).available);
}
void updateHost(std::byte* self) {
    const auto& totem = module(Id::AutoTotem);
    const auto& portal = module(Id::InstantPortal);
    autoTotem = totem.enabled && hostedSwap;
    static ULONGLONG nextSwap = 0;
    static std::byte* lastPlayer = nullptr;
    const auto now = GetTickCount64();
    const auto& xp = module(Id::GiveXP);
    const bool activeXP = self && xp.enabled && xp.available;
    static ULONGLONG localXPAfter = 0;
    if (activeXP && (!trackHostXP || self != lastPlayer)) localXPAfter = now + 500;
    trackHostXP = activeXP && tickPortal;
    if (!activeXP || self != lastPlayer) requestedLevels = 0;
    if (self != lastPlayer) {
        lastPlayer = self;
        nextSwap = now + 500;
    }
    if (activeXP && (!trackHostXP || (now >= localXPAfter && now > lastHostTick.load() + 500))) applyLevels(self);
    if (self && remoteSwap && totem.enabled && grabbed() && now >= nextSwap) {
        nextSwap = now + 150;
        if (now > lastHostTick.load() + 500) equipTotem(self, true);
    }
    instantPortal = portal.enabled && portal.available;
    const auto& miner = module(Id::VeinMiner);
    const bool mining = miner.enabled && miner.available;
    if (mining) diagonalVeins = miner.flag("diagonal");
    veinLimit = mining ? std::clamp(static_cast<int>(miner.number("limit")), 2, 64) : 0;
    auto* runtime = self && (autoTotem || instantPortal || mining || trackHostXP) ? component(self, runtimeType, 8) : nullptr;
    hostRuntime = runtime ? at<std::uint64_t>(runtime, 0) : 0;
}
Item describe(std::byte* stack) {
    auto* item = itemOf(stack);
    if (!item) return {};
    const int durability = callVirtual<int>(item, 0x23);
    const int damage = durability > 0 && damageValue ? damageValue(stack) : 0;
    return {true, at<std::uint8_t>(stack, 0x22), durability, durability - damage};
}
float health(std::byte* self) {
    auto* attributes = component(self, attributesType, 0x50);
    if (!attributes) return 20;
    const auto& ids = at<List<std::uint32_t>>(attributes, 0);
    auto* values = at<std::byte*>(attributes, 0x18);
    for (std::size_t index = 0; index < ids.size(); ++index) {
        if (ids.first[index] == healthAttribute) return at<float>(values + index * attributeSize, 0x7C);
    }
    return 20;
}
float bowDraw(std::byte* self) {
    auto* stack = held();
    auto* item = itemOf(stack);
    if (!item) return -1;
    const std::string_view name = itemName(item);
    if (name != "bow" && name != "crossbow" && name != "trident") return -1;
    const int remaining = callVirtual<int>(self, 0x95);
    const int total = callVirtual<int>(item, 5, stack);
    const float full = name == "crossbow" ? static_cast<float>(total) : name == "trident" ? 10.0f : 20.0f;
    return remaining <= 0 || full <= 0 ? -1 : std::clamp(static_cast<float>(total - remaining) / full, 0.0f, 1.0f);
}
std::byte* network() {
    auto* instance = client();
    auto* sender = instance ? at<std::byte*>(instance, 0x200) : nullptr;
    return sender ? at<std::byte*>(sender, 0x20) : nullptr;
}
std::byte* connectionInfo() {
    auto* system = network();
    auto* composite = system ? at<std::byte*>(system, 0x120) : nullptr;
    auto* connector = composite ? at<std::byte*>(composite, 0x90) : nullptr;
    auto* info = connector ? callVirtual<std::byte*>(connector, 3) : nullptr;
    return info;
}
std::string serverName() {
    auto* info = connectionInfo();
    if (!info || at<Text>(info, 0x20).length == 0) return {};
    const Text& address = at<Text>(info, at<Text>(info, 0x40).length ? 0x40 : 0x20);
    return std::string(native::view(address));
}
int measurePing() {
    struct Status {
        std::int32_t level;
        std::int64_t now;
        std::int64_t average;
        char rest[0x30];
    };
    auto* system = network();
    if (!system) return -1;
    for (std::byte* connection : at<List<std::byte*>>(system, 0xE0)) {
        auto* peer = connection && !at<bool>(connection, 0x199) ? at<std::byte*>(connection, 0x118) : nullptr;
        if (!peer) continue;
        Status status{};
        callVirtual<void>(peer, 2, &status);
        return static_cast<int>(status.now);
    }
    return -1;
}
std::vector<std::string> playerNames() {
    std::vector<std::string> names;
    auto* world = level();
    auto* table = world ? at<std::byte*>(world, 0x4E0) : nullptr;
    auto* head = table ? at<std::byte*>(table, 0x08) : nullptr;
    if (!head) return names;
    for (auto* node = at<std::byte*>(head, 0); node != head && names.size() < 200; node = at<std::byte*>(node, 0)) names.emplace_back(native::view(at<Text>(node, 0x38)));
    std::ranges::sort(names);
    return names;
}
std::string readable(std::string_view name) {
    std::string result(name);
    std::ranges::replace(result, '_', ' ');
    if (!result.empty()) result[0] = static_cast<char>(std::toupper(result[0]));
    return result;
}
std::string aimedBlock(native::Block& place) {
    auto* target = hit();
    if (!target || at<int>(target, 24) != 0) return {};
    place = at<native::Block>(target, 32);
    auto* region = callVirtual<std::byte*>(client(), 0xC);
    auto* block = region ? callVirtual<std::byte*>(region, 2, &place) : nullptr;
    auto* type = block ? at<std::byte*>(block, 0x68) : nullptr;
    return type ? readable(native::view(at<Text>(type, 0x98))) : std::string();
}
std::atomic<bool> markRequested = false;
std::atomic<bool> exportRequested = false;
ULONGLONG statusUntil = 0;
void readSkin(std::byte* node, float angle, bool locate, bool save, Snapshot& next) {
    auto* skin = at<std::byte*>(node, 0xA0);
    if (!memory::readable(skin, 0xD0)) return;
    const auto width = at<unsigned>(skin, 0xA4);
    const auto height = at<unsigned>(skin, 0xA8);
    auto* pixels = at<std::byte*>(skin, 0xC0);
    const auto bytes = at<std::size_t>(skin, 0xC8);
    if (at<int>(skin, 0xA0) != 3 || (width != 64 && width != 128 && width != 256) || (height != width && height != width / 2) || bytes != width * height * 4 || !memory::readable(pixels, bytes)) return;
    if (save) {
        const std::string name(native::view(at<Text>(node, 0x38)));
        next.skinStatus = skins::write(name, width, height, pixels) ? "Saved skin for " + name : "Could not save skin";
    }
    if (!locate) return;
    Head head{angle, {}};
    const unsigned step = width / 64;
    for (unsigned i = 0; i < 64; ++i) {
        const unsigned offset = ((8 + i / 8) * width + 8 + i % 8) * step * 4;
        const auto hat = at<std::uint32_t>(pixels, offset + 32 * step * 4);
        head.pixels[i] = (hat >> 24) >= 128 ? hat : at<std::uint32_t>(pixels, offset);
    }
    next.heads.push_back(head);
}
void nearby(Snapshot& next) {
    List<std::byte*> actors{};
    auto* owner = level();
    const bool locate = module(Id::Locator).enabled;
    const bool timers = module(Id::TntTimer).enabled;
    const bool save = exportRequested.exchange(false);
    const auto now = GetTickCount64();
    next.fuses.clear();
    next.heads.clear();
    if (now >= statusUntil) next.skinStatus.clear();
    if (!owner || !(locate || timers || save)) return;
    const auto requested = save ? module(Id::SkinStealer).text("player") : std::string();
    std::unordered_map<std::uint64_t, std::byte*> players;
    std::byte* selected = nullptr;
    float closest = INFINITY;
    auto* table = locate || save ? at<std::byte*>(owner, 0x4E0) : nullptr;
    auto* head = table ? at<std::byte*>(table, 8) : nullptr;
    if (head) {
        auto* node = at<std::byte*>(head, 0);
        for (int i = 0; node != head && i < 200 && memory::readable(node, 0xB0); ++i, node = at<std::byte*>(node, 0)) {
            players.emplace(at<std::uint64_t>(node, 0x20), node);
            if (!requested.empty() && native::view(at<Text>(node, 0x38)) == requested) selected = node;
        }
    }
    callVirtual<void>(owner, 0x145, &actors);
    auto* self = player();
    for (auto* actor : actors) {
        if (!actor || actor == self) continue;
        auto* pos = at<native::Vector*>(actor, 0x248);
        if (!pos) continue;
        const auto p = next.position;
        const float dx = pos->x - p.x;
        const float dz = pos->z - p.z;
        const float distance = std::hypot(dx, pos->y - p.y, dz);
        if (!players.empty()) {
            auto* id = component(actor, 0x18F957AF, 8);
            const auto found = id ? players.find(at<std::uint64_t>(id, 0)) : players.end();
            if (found != players.end()) {
                if (save && requested.empty() && distance < closest) {
                    closest = distance;
                    selected = found->second;
                }
                const float angle = std::remainder(std::atan2(-dx, dz) * 57.2957795f - next.yaw, 360.f);
                if (locate && std::isfinite(angle)) readSkin(found->second, angle, true, false, next);
                continue;
            }
        }
        if (!timers) continue;
        auto* type = component(actor, 0x4F6BA419, 4);
        if (!type || (at<unsigned>(type, 0) & 0xFF) != 65) continue;
        auto* data = component(actor, 0xE642016B, 0x48);
        if (!memory::readable(data, 24)) continue;
        const auto& items = at<List<std::byte*>>(data, 0);
        if (items.size() <= 55 || items.size() > 512 || !memory::readable(items.first, 56 * sizeof(void*))) continue;
        auto* fuse = items.first[55];
        if (!memory::readable(fuse, 16)) continue;
        const int ticks = at<int>(fuse, 12);
        if (ticks >= 0 && ticks < 72000) next.fuses.push_back({ticks / 20.f, distance});
    }
    native::release(actors);
    std::ranges::sort(next.fuses, {}, &Fuse::distance);
    if (save) {
        statusUntil = now + 3000;
        next.skinStatus = "Player or skin unavailable";
        if (selected) readSkin(selected, 0, false, true, next);
    }
}
void updateSlow(std::byte* self, Snapshot& next) {
    auto* place = dimension();
    auto* mode = at<std::byte*>(self, 0xAE0);
    const bool alive = next.health > 0;
    next.health = health(self);
    next.breaking = mode ? at<float>(mode, 0x24) : 0;
    if (place) next.dimension = native::view(at<Text>(place, 0x20));
    for (int slot = 0; slot < 4; ++slot) next.armor[static_cast<std::size_t>(slot)] = describe(armorItem(slot));
    next.armor[4] = describe(held());
    nearby(next);
    const auto& waypoints = module(Id::Waypoints);
    const bool manual = markRequested.exchange(false);
    if (waypoints.enabled && (manual || (alive && next.health <= 0 && waypoints.flag("death")))) {
        const auto b = feet(next.position);
        const bool death = next.health <= 0;
        const auto removed = std::erase_if(next.markers, [&](const Marker& m) {
            return m.dimension == next.dimension && m.death == death && (death || std::hypot(m.block.x - b.x, m.block.y - b.y, m.block.z - b.z) <= 2);
        });
        if (death || !removed) next.markers.push_back({b, next.dimension, death});
    }
    if (module(Id::ItemCounter).enabled) {
        next.counts = {};
        for (int slot = 0; slot < inventorySlots; ++slot) {
            auto* stack = inventoryItem(slot);
            auto* item = itemOf(stack);
            if (!item) continue;
            const auto kind = std::ranges::find_if(countedNames, [&](std::string_view name) { return itemName(item).contains(name); });
            if (kind != countedNames.end()) next.counts[static_cast<std::size_t>(kind - countedNames.begin())] += at<std::uint8_t>(stack, 0x22);
        }
    }
    if (module(Id::BlockInfo).enabled || module(Id::DebugInfo).enabled) next.block = aimedBlock(next.aim);
    next.server = serverName();
    if (module(Id::Ping).enabled) next.ping = next.server.empty() ? 0 : measurePing();
    if (module(Id::PlayerList).enabled) next.players = playerNames();
}
}
std::byte* cameraComponent(std::byte* context) {
    return entityComponent(at<std::byte*>(context, 8), at<std::uint32_t>(context, 16), 0x4F6047C7, 0x128);
}
std::string_view heldName() {
    auto* item = itemOf(held());
    return item ? itemName(item) : std::string_view{};
}
std::byte* game() {
    if (!platformSlot) return nullptr;
    auto* main = *reinterpret_cast<std::byte**>(platformSlot);
    auto* platform = main ? at<std::byte*>(main, 0x18) : nullptr;
    auto* holder = platform ? at<std::byte*>(platform, 0x20) : nullptr;
    return holder ? at<std::byte*>(holder, 0x48) : nullptr;
}
std::byte* client() {
    std::byte* owner = game();
    if (!owner || at<std::size_t>(owner, 0xA00) == 0) return nullptr;
    auto* head = at<std::byte*>(owner, 0x9F8);
    auto* first = at<std::byte*>(head, 0);
    return at<std::byte*>(first, 0x40);
}
std::byte* player() {
    std::byte* instance = client();
    return instance ? callVirtual<std::byte*>(instance, 0xD) : nullptr;
}
std::byte* level() {
    auto* instance = client();
    auto* owner = instance ? at<std::byte*>(instance, 0x1E0) : nullptr;
    auto* session = owner ? at<std::byte*>(owner, 0xE0) : nullptr;
    if (!session || at<std::uint8_t>(session, 0x28) != 1) return nullptr;
    auto* control = at<std::uint8_t*>(session, 0x30);
    return control && *control == 1 ? at<std::byte*>(session, 0x40) : nullptr;
}
std::byte* interfaceData() {
    auto* instance = client();
    return instance ? at<std::byte*>(instance, 0x678) : nullptr;
}
std::byte* dimension() {
    auto* self = player();
    return self ? at<std::byte*>(self, 0x1F0) : nullptr;
}
std::byte* hit() {
    auto* world = level();
    return world ? callVirtual<std::byte*>(world, 0x14F) : nullptr;
}
std::byte* component(std::byte* actor, std::uint32_t type, std::size_t size) {
    if (!actor || !learnRegistry(actor)) return nullptr;
    auto* storage = storageOf(type);
    return storage ? lookup(storage, at<std::uint32_t>(actor, 0x18), size) : nullptr;
}
std::byte* inventoryItem(int slot) {
    auto* self = player();
    auto* supplies = self ? at<std::byte*>(self, 0x5F8) : nullptr;
    auto* inventory = supplies ? at<std::byte*>(supplies, 0xB8) : nullptr;
    return inventory ? callVirtual<std::byte*>(inventory, 7, slot) : nullptr;
}
std::byte* held() {
    auto* self = player();
    auto* supplies = self ? at<std::byte*>(self, 0x5F8) : nullptr;
    return supplies ? inventoryItem(at<int>(supplies, 0x10)) : nullptr;
}
std::byte* armorItem(int slot) {
    auto* equipment = component(player(), equipmentType, 16);
    auto* armor = equipment ? at<std::byte*>(equipment, 8) : nullptr;
    return armor ? callVirtual<std::byte*>(armor, 7, slot) : nullptr;
}
std::byte* countedItem(int kind) {
    for (int slot = 0; slot < inventorySlots; ++slot) {
        auto* stack = inventoryItem(slot);
        auto* item = itemOf(stack);
        if (item && itemName(item).contains(countedNames[static_cast<std::size_t>(kind)])) return stack;
    }
    return nullptr;
}
bool grabbed() {
    auto* owner = game();
    return owner && at<bool>(owner, 0x200);
}
void attach() {
    attachHost();
    platformSlot = memory::relative(memory::findUnique("4C 89 3D ? ? ? ? 4D 85 FF"), 3);
    damageValue = reinterpret_cast<short (*)(void*)>(memory::findUnique("56 57 48 83 EC ? 48 8B 05 ? ? ? ? 48 31 E0 48 89 44 24 ? 48 8B 41 ? 48 85 C0 74 ? 48 83 38"));
}
void update() {
    static std::byte* session = nullptr;
    auto* active = level();
    auto* self = player();
    updateHost(active ? self : nullptr);
    auto* state = self ? at<native::Vector*>(self, 0x248) : nullptr;
    auto* turn = self ? at<native::Flat*>(self, 0x258) : nullptr;
    const ULONGLONG now = GetTickCount64();
    Snapshot next = snapshot();
    const bool changed = active != session;
    if (changed) {
        session = active;
        next = {};
        lastSlow = 0;
    }
    if (!state || !turn) {
        if (!next.inside && !changed) return;
        exportRequested = false;
        markRequested = false;
        auto markers = std::move(next.markers);
        next = {};
        if (active) next.markers = std::move(markers);
    } else {
        next.inside = true;
        next.position = state[0];
        next.before = state[1];
        next.drawn = bowDraw(self);
        next.pitch = turn->x;
        next.yaw = turn->y;
        if (now - lastSlow >= 50) {
            lastSlow = now;
            updateSlow(self, next);
        }
    }
    const std::scoped_lock lock(guard);
    current = std::move(next);
}
void giveXP() {
    const auto& xp = module(Id::GiveXP);
    if (xp.enabled && xp.available && player() && level()) requestedLevels.fetch_add(std::clamp(static_cast<int>(xp.number("levels")), 1, 1000));
}
void saveSkin() {
    exportRequested = true;
}
void mark() {
    markRequested = true;
}
native::Block feet(native::Vector p) {
    return {static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y - 1.62f)), static_cast<int>(std::floor(p.z))};
}
Snapshot snapshot() {
    const std::scoped_lock lock(guard);
    return current;
}
}
