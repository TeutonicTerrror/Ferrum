// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "effects.hpp"
#include "game.hpp"
#include "hud.hpp"
#include "log.hpp"
#include "modules.hpp"
#include "packs.hpp"
#include "shulker.hpp"
#include "world.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <format>
#include <mutex>
#include <set>
namespace ferrum::effects {
namespace {
using memory::at;
using memory::callVirtual;
using native::Block;
using native::Color;
using native::List;
using native::Shared;
using native::Text;
using native::Vector;
using Word = std::uintptr_t;
struct Bounds {
    Vector low;
    Vector high;
};
constexpr int lineList = 4;
constexpr int quadList = 1;
constexpr int textPacket = 9;
constexpr int commandPacket = 0x4D;
constexpr int actorEventPacket = 0x1B;
constexpr std::uint8_t hurtEvent = 2;
constexpr std::uint8_t deathEvent = 3;
constexpr std::uint32_t inputType = 0x018B1887;
constexpr std::uint32_t runtimeType = 0xFC0DBBB5;
constexpr std::uint32_t actorType = 0x4F6BA419;
constexpr std::uint32_t droppedItem = 64;
constexpr std::uint32_t mobEffectsType = 0xE6A1B550;
constexpr std::uint32_t darknessEffect = 30;
void (*removeEffect)(void*, unsigned) = nullptr;

void (*begin)(void*, int, int, int, bool) = nullptr;
void (*vertex)(void*, float, float, float) = nullptr;
void (*renderMesh)(void*, void*, void*, void*) = nullptr;
void* (*createPacket)(Shared*, int) = nullptr;
void* (*makeRenderContext)(void*, void*, void*, void*) = nullptr;
void (*renderItem)(void*, void*, void*, int, float, float, bool, float, float, float, int) = nullptr;
std::byte* materials = nullptr;
std::byte* nametagJump = nullptr;
std::array<std::byte, 2> nametagBytes{};
bool nametagPatched = false;
Shared boxMaterial{};
Shared overlayMaterial{};
Block outlined{};
std::atomic<bool> outlining = false;

void* (*originalAttack)(void*, void*, void*, void*, void*) = nullptr;
void (*originalOutline)(void*, void*, void*, void*, Block*) = nullptr;
void (*originalWeather)(void*) = nullptr;
Color* (*originalSky)(void*, Color*, void*, float) = nullptr;
void (*originalPacket)(void*, void*, void*, Shared*) = nullptr;
void (*originalSend)(void*, void*) = nullptr;
void (*originalNametag)(void*, void*, Text*, void*, void*) = nullptr;
void (*originalScreen)(void*, void*) = nullptr;
void (*originalInput)(Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word) = nullptr;

std::mutex fightGuard;
std::set<std::uint64_t> targets;
std::uint64_t lastTarget = 0;
ULONGLONG lastAttack = 0;
bool awaitingHit = false;
Fight current;
std::atomic<int> requestedLevels = 0;
std::atomic<bool> hotkey = false;
std::atomic<bool> killed = false;
float originalScale = 0;
float appliedScale = 0;

Color unpack(float packed, float alpha) {
    const int value = static_cast<int>(packed);
    return {static_cast<float>(value >> 16 & 0xFF) / 255.0f, static_cast<float>(value >> 8 & 0xFF) / 255.0f, static_cast<float>(value & 0xFF) / 255.0f, alpha};
}
void clearEffects() {
    const auto& milk = module(Id::MilkBucket);
    auto* self = world::player();
    if (!milk.enabled || !removeEffect || !self || !world::component(self, mobEffectsType, 0x18)) return;
    if (milk.flag("darkness")) removeEffect(self, darknessEffect);
    if (milk.flag("nausea")) removeEffect(self, 9);
    if (milk.flag("blindness")) removeEffect(self, 15);
}
void* material(Shared& slot, std::string name) {
    if (slot.object || !materials) return slot.object;
    native::Name key = native::name(name);
    callVirtual<void>(materials, 1, &slot, &key);
    return slot.object;
}
class Pen {
public:
    Pen(std::byte* renderer, std::byte* context, void* surface) : context(context), surface(surface) {
        auto* view = at<std::byte*>(renderer, 0x488);
        mesh = at<std::byte*>(context, 0xB0);
        if (view) origin = at<Vector>(view, 0x660);
        usable = view && mesh && surface;
    }
    void start(int kind, int count) {
        if (!usable) return;
        *at<Color*>(context, 0x30) = {};
        begin(mesh, 0, kind, count, false);
    }
    void color(const Color& value) {
        if (!usable || at<bool>(mesh, 0x254)) return;
        const auto part = [](float amount) { return static_cast<std::uint32_t>(std::clamp(amount, 0.0f, 1.0f) * 255.0f); };
        at<std::uint32_t>(mesh, 0x1B0) = part(value.a) << 24 | part(value.b) << 16 | part(value.g) << 8 | part(value.r);
        at<bool>(mesh, 0x1B4) = true;
        if (!at<bool>(mesh, 0)) at<bool>(mesh, 0x159) = true;
    }
    void point(const Vector& place) {
        if (usable) vertex(mesh, place.x - origin.x, place.y - origin.y, place.z - origin.z);
    }
    void line(const Vector& from, const Vector& to) {
        point(from);
        point(to);
    }
    void box(const Bounds& area) {
        const auto corner = [&](int index) { return Vector{index & 1 ? area.high.x : area.low.x, index & 2 ? area.high.y : area.low.y, index & 4 ? area.high.z : area.low.z}; };
        for (int index = 0; index < 8; ++index) {
            for (int axis = 1; axis < 8; axis <<= 1) {
                if (!(index & axis)) line(corner(index), corner(index | axis));
            }
        }
    }
    void quad(const Vector& a, const Vector& b, const Vector& c, const Vector& d) {
        for (const Vector& place : {a, b, c, d, d, c, b, a}) point(place);
    }
    void finish() {
        char extra[0x58]{};
        if (usable) renderMesh(context, mesh, surface, extra);
    }
private:
    std::byte* context;
    void* surface;
    std::byte* mesh = nullptr;
    Vector origin;
    bool usable = false;
};
Vector operator+(Vector a, Vector b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vector operator*(Vector a, float scale) {
    return {a.x * scale, a.y * scale, a.z * scale};
}
Block cell(Vector p) {
    return {static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z))};
}
std::string_view blockName(std::byte* region, Block place) {
    auto* block = callVirtual<std::byte*>(region, 2, &place);
    auto* type = block ? at<std::byte*>(block, 0x68) : nullptr;
    return type ? native::view(at<Text>(type, 0x98)) : std::string_view{};
}
bool solid(std::byte* region, Block place) {
    const auto name = blockName(region, place);
    return !name.empty() && name != "air" && name != "water" && name != "flowing_water" && name != "lava" && name != "flowing_lava" && name != "tallgrass" && name != "short_grass" && !name.ends_with("torch");
}
float crossing(float p, float speed, int coord) {
    return speed == 0 ? 2.f : (static_cast<float>(coord + (speed > 0)) - p) / speed;
}
bool impact(std::byte* region, Vector p, Vector velocity, Vector& end) {
    Block b = cell(p);
    for (int step = 0; step < 16; ++step) {
        const float x = crossing(p.x, velocity.x, b.x);
        const float y = crossing(p.y, velocity.y, b.y);
        const float z = crossing(p.z, velocity.z, b.z);
        const float t = std::min({x, y, z});
        if (t > 1) return false;
        if (t == x) b.x += velocity.x > 0 ? 1 : -1;
        if (t == y) b.y += velocity.y > 0 ? 1 : -1;
        if (t == z) b.z += velocity.z > 0 ? 1 : -1;
        if (solid(region, b)) {
            end = p + velocity * t;
            return true;
        }
    }
    return false;
}
bool intercept(Vector p, Vector delta, Bounds box, float& closest) {
    float nearTime = 0, farTime = closest;
    const auto slab = [&](float origin, float step, float low, float high) {
        low -= 0.15f;
        high += 0.15f;
        if (std::abs(step) < 1e-7f) return origin >= low && origin <= high;
        float a = (low - origin) / step, b = (high - origin) / step;
        if (a > b) std::swap(a, b);
        nearTime = std::max(nearTime, a);
        farTime = std::min(farTime, b);
        return nearTime <= farTime;
    };
    if (!slab(p.x, delta.x, box.low.x, box.high.x) || !slab(p.y, delta.y, box.low.y, box.high.y) || !slab(p.z, delta.z, box.low.z, box.high.z)) return false;
    closest = nearTime;
    return true;
}
std::vector<Bounds> targetsInWorld() {
    auto* level = world::level();
    auto* self = world::player();
    std::vector<Bounds> boxes;
    if (!level || !self) return boxes;
    List<std::byte*> actors{};
    callVirtual<void>(level, 0x145, &actors);
    for (auto* actor : actors) {
        if (!actor || actor == self || callVirtual<bool>(actor, 0x1F)) continue;
        auto* shape = at<Bounds*>(actor, 0x250);
        if (!shape || shape->high.y <= shape->low.y) continue;
        auto* type = world::component(actor, actorType, 4);
        if (type && (at<unsigned>(type, 0) & 0x100)) boxes.push_back(*shape);
    }
    native::release(actors);
    return boxes;
}
void trajectory(Pen& pen, std::byte* region, const world::Snapshot& state, std::string_view item) {
    const auto& mod = module(Id::Trajectories);
    float speed = 1.5f;
    const bool wind = item == "wind_charge";
    const bool noDrag = wind || item == "ender_pearl";
    float gravity = wind ? 0.f : item == "ender_pearl" ? 0.025f : 0.03f;
    const float inertia = noDrag ? 1.f : 0.99f;
    const float submerged = noDrag ? 1.f : item == "trident" ? 0.99f : 0.6f;
    float pitch = state.pitch;
    if (item == "bow" || item == "crossbow" || item == "trident") {
        const float charge = state.drawn < 0 ? 1 : state.drawn;
        speed = item == "bow" ? charge * (charge + 2) : item == "crossbow" ? 3.15f : 4.f;
        if (speed < 0.3f) return;
        gravity = item == "trident" ? 0.1f : 0.05f;
    } else if (item == "splash_potion" || item == "lingering_potion" || item == "experience_bottle" || item == "xp_bottle") {
        speed = 0.5f;
        gravity = 0.05f;
        pitch -= 20;
    } else if (!wind && item != "ender_pearl" && item != "snowball" && item != "egg") return;
    const float yaw = state.yaw * 0.017453293f;
    pitch *= 0.017453293f;
    const Vector right{std::cos(yaw), 0, std::sin(yaw)};
    const Vector forward{-right.z, 0, right.x};
    Vector velocity = forward * (speed * std::cos(pitch)) + Vector{0, -speed * std::sin(pitch), 0};
    Vector p = state.position + Vector{0, -0.1f, 0};
    const auto boxes = targetsInWorld();
    const float width = mod.number("width") * 0.005f;
    const Vector side = right * width;
    pen.start(quadList, 160 * 16 + 24);
    pen.color(unpack(mod.number("arc"), 1));
    for (int tick = 0; tick < 160 && p.y > -128; ++tick) {
        Vector end = p + velocity;
        bool hit = impact(region, p, velocity, end);
        const auto delta = end + p * -1;
        float closest = 1;
        for (const auto& box : boxes) {
            if (intercept(p, delta, box, closest)) hit = true;
        }
        if (closest < 1) end = p + delta * closest;
        const Vector up = forward * (-velocity.y * width / speed) + Vector{0, width * std::cos(pitch), 0};
        for (Vector offset : {side, up}) pen.quad(p + offset, end + offset, end + offset * -1, p + offset * -1);
        if (hit) {
            pen.color(unpack(mod.number("hit"), 1));
            const std::array<Vector, 3> axes{{{0.14f,0,0},{0,0.14f,0},{0,0,0.14f}}};
            for (int i = 0; i < 3; ++i) {
                const Vector a = axes[i], b = axes[(i + 1) % 3];
                pen.quad(end + a, end + b, end + a * -1, end + b * -1);
            }
            break;
        }
        p = end;
        const auto medium = blockName(region, cell(p));
        velocity = velocity * (medium == "water" || medium == "flowing_water" ? submerged : inertia);
        velocity.y -= gravity;
    }
    pen.finish();
}
void collectFaces(std::byte* region, Block origin, std::vector<Vector>& vertices) {
    vertices.clear();
    constexpr int radius = 6;
    constexpr int span = radius * 2 + 1;
    constexpr int volume = span * span * span;
    std::array<unsigned char, volume> cells{};
    std::array<Block, volume> queue{};
    queue[0] = origin;
    cells[volume / 2] = 1;
    int count = 1;
    constexpr std::array<Vector, 3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
    for (int index = 0; index < count; ++index) {
        const auto b = queue[index];
        const Vector center{b.x + .5f, b.y + .5f, b.z + .5f};
        for (int i = 0; i < 3; ++i) {
            for (float sign : {-1.f, 1.f}) {
                const Vector normal = axes[i] * sign;
                const auto next = cell(center + normal);
                const int x = next.x - origin.x, y = next.y - origin.y, z = next.z - origin.z;
                if (x*x + y*y + z*z > radius*radius) continue;
                auto& status = cells[volume / 2 + x + span * (y + span * z)];
                if (!status) {
                    status = solid(region, next) ? 2 : 1;
                    if (status == 1) queue[count++] = next;
                }
                if (status != 2) continue;
                const Vector face = center + normal * .497f;
                const Vector a = axes[(i+1)%3] * .5f, c = axes[(i+2)%3] * .5f;
                const Vector edge = a * sign;
                for (float winding : {1.f, -1.f}) {
                    const Vector u = edge * winding;
                    vertices.push_back(face + u + c);
                    vertices.push_back(face + u * -1 + c);
                    vertices.push_back(face + u * -1 + c * -1);
                    vertices.push_back(face + u + c * -1);
                }
            }
        }
    }
}
void lighting(Pen& pen, std::byte* region, Vector eye, std::string_view item) {
    if (!item.ends_with("torch") && !item.ends_with("lantern") && item != "glowstone" && item != "lava_bucket" && item != "shroomlight" && item != "magma" && item != "end_rod") return;
    static thread_local std::vector<Vector> vertices;
    static thread_local Block previous{};
    static thread_local ULONGLONG refresh = 0;
    const auto now = GetTickCount64();
    const Block origin = cell(eye);
    if (now >= refresh || origin.x != previous.x || origin.y != previous.y || origin.z != previous.z) {
        collectFaces(region, origin, vertices);
        previous = origin;
        refresh = now + 100;
    }
    if (vertices.empty()) return;
    const bool blue = item.starts_with("soul_");
    pen.start(quadList, static_cast<int>(vertices.size()));
    for (Vector v : vertices) {
        const Vector d = v + eye * -1;
        const float falloff = std::max(0.f, 1 - std::sqrt(d.x*d.x + d.y*d.y + d.z*d.z) / 5.4f);
        const float alpha = .46f * falloff * falloff;
        pen.color(blue ? Color{.4f,.85f,1,alpha} : Color{1,.82f,.48f,alpha});
        pen.point(v);
    }
    pen.finish();
}
void drawHitboxes(std::byte* renderer, std::byte* context) {
    const Module& entry = module(Id::Hitboxes);
    const bool eyes = entry.flag("eyes");
    const bool items = entry.flag("items");
    const Color color = unpack(entry.number("color"), 1);
    auto* world = world::level();
    auto* self = world::player();
    auto* owner = at<std::byte*>(world::client(), 0x1E0);
    auto* timer = at<std::byte*>(owner, 0xF8);
    List<std::byte*> actors{};
    if (!world || !timer) return;
    const float blend = at<float>(timer, 8);
    callVirtual<void>(world, 0x145, &actors);
    Pen pen(renderer, context, material(boxMaterial, "selection_box"));
    for (std::byte* actor : actors) {
        auto* state = actor && actor != self ? at<Vector*>(actor, 0x248) : nullptr;
        auto* shape = state ? at<Bounds*>(actor, 0x250) : nullptr;
        if (!shape || callVirtual<bool>(actor, 0x1F)) continue;
        const auto* kind = reinterpret_cast<std::uint32_t*>(world::component(actor, actorType, 4));
        if (!items && kind && *kind == droppedItem) continue;
        const Vector shift{(state[1].x - state[0].x) * (1 - blend), (state[1].y - state[0].y) * (1 - blend), (state[1].z - state[0].z) * (1 - blend)};
        const Bounds area{{shape->low.x + shift.x, shape->low.y + shift.y, shape->low.z + shift.z}, {shape->high.x + shift.x, shape->high.y + shift.y, shape->high.z + shift.z}};
        const float offset = state[0].y - shape->low.y;
        const float height = offset > 0.05f ? offset : (shape->high.y - shape->low.y) * 0.85f;
        pen.start(lineList, 32);
        pen.color(color);
        pen.box(area);
        if (eyes) {
            const float y = area.low.y + height;
            pen.color({1, 0.2f, 0.2f, 1});
            pen.line({area.low.x, y, area.low.z}, {area.high.x, y, area.low.z});
            pen.line({area.high.x, y, area.low.z}, {area.high.x, y, area.high.z});
            pen.line({area.high.x, y, area.high.z}, {area.low.x, y, area.high.z});
            pen.line({area.low.x, y, area.high.z}, {area.low.x, y, area.low.z});
        }
        pen.finish();
    }
    native::release(actors);
}
void drawBorders(std::byte* renderer, std::byte* context) {
    constexpr float bottom = -64;
    constexpr float top = 320;
    const Vector place = world::snapshot().position;
    const float x = std::floor(place.x / 16) * 16;
    const float z = std::floor(place.z / 16) * 16;
    Pen pen(renderer, context, material(boxMaterial, "selection_box"));
    pen.start(lineList, 1024);
    pen.color({0.9f, 0.25f, 0.2f, 1});
    for (int column = -1; column <= 2; ++column) {
        for (int row = -1; row <= 2; ++row) pen.line({x + static_cast<float>(column) * 16, bottom, z + static_cast<float>(row) * 16}, {x + static_cast<float>(column) * 16, top, z + static_cast<float>(row) * 16});
    }
    for (float y = bottom; y <= top; y += 4) {
        if (std::abs(y - place.y) > 48 && std::fmod(y, 16.0f) != 0) continue;
        pen.color(std::fmod(y, 16.0f) == 0 ? Color{0.3f, 0.5f, 1, 1} : Color{0.95f, 0.8f, 0.25f, 1});
        pen.line({x, y, z}, {x + 16, y, z});
        pen.line({x + 16, y, z}, {x + 16, y, z + 16});
        pen.line({x + 16, y, z + 16}, {x, y, z + 16});
        pen.line({x, y, z + 16}, {x, y, z});
    }
    pen.color({0.95f, 0.8f, 0.25f, 1});
    for (float step = 4; step < 16; step += 4) {
        pen.line({x + step, bottom, z}, {x + step, top, z});
        pen.line({x + step, bottom, z + 16}, {x + step, top, z + 16});
        pen.line({x, bottom, z + step}, {x, top, z + step});
        pen.line({x + 16, bottom, z + step}, {x + 16, top, z + step});
    }
    pen.finish();
}
void hookOutline(void* self, void* context, void* block, void* region, Block* place) {
    if (!module(Id::BlockOutline).enabled || !place) {
        originalOutline(self, context, block, region, place);
        return;
    }
    outlined = *place;
    outlining = true;
}
void drawOutline(std::byte* renderer, std::byte* context) {
    const Module& entry = module(Id::BlockOutline);
    const Vector low{static_cast<float>(outlined.x) - 0.002f, static_cast<float>(outlined.y) - 0.002f, static_cast<float>(outlined.z) - 0.002f};
    const Vector high{low.x + 1.004f, low.y + 1.004f, low.z + 1.004f};
    if (entry.flag("fill")) {
        Pen pen(renderer, context, material(overlayMaterial, "selection_overlay"));
        pen.start(quadList, 48);
        pen.color(unpack(entry.number("color"), 0.25f));
        pen.quad({low.x, low.y, low.z}, {high.x, low.y, low.z}, {high.x, low.y, high.z}, {low.x, low.y, high.z});
        pen.quad({low.x, high.y, low.z}, {high.x, high.y, low.z}, {high.x, high.y, high.z}, {low.x, high.y, high.z});
        pen.quad({low.x, low.y, low.z}, {low.x, high.y, low.z}, {high.x, high.y, low.z}, {high.x, low.y, low.z});
        pen.quad({low.x, low.y, high.z}, {low.x, high.y, high.z}, {high.x, high.y, high.z}, {high.x, low.y, high.z});
        pen.quad({low.x, low.y, low.z}, {low.x, high.y, low.z}, {low.x, high.y, high.z}, {low.x, low.y, high.z});
        pen.quad({high.x, low.y, low.z}, {high.x, high.y, low.z}, {high.x, high.y, high.z}, {high.x, low.y, high.z});
        pen.finish();
    }
    Pen pen(renderer, context, material(boxMaterial, "selection_box"));
    pen.start(lineList, 24);
    pen.color(unpack(entry.number("color"), 1));
    pen.box({low, high});
    pen.finish();
}
void* hookAttack(void* self, void* result, void* target, void* cause, void* extra) {
    if (self == world::player() && target) {
        const auto* id = reinterpret_cast<std::uint64_t*>(world::component(static_cast<std::byte*>(target), runtimeType, 8));
        auto* hit = world::hit();
        const std::scoped_lock lock(fightGuard);
        if (id) {
            if (*id != lastTarget) current.combo = 0;
            lastTarget = *id;
            targets.insert(*id);
            awaitingHit = true;
        }
        if (hit) {
            const Vector& from = at<Vector>(hit, 0);
            const Vector& to = at<Vector>(hit, 44);
            current.reach = std::sqrt((to.x - from.x) * (to.x - from.x) + (to.y - from.y) * (to.y - from.y) + (to.z - from.z) * (to.z - from.z));
        }
        lastAttack = GetTickCount64();
    }
    return originalAttack(self, result, target, cause, extra);
}
void hookPacket(void* self, void* source, void* events, Shared* packet) {
    if (packet && packet->object && callVirtual<std::uint8_t>(packet->object, 1) == actorEventPacket) {
        const auto actor = at<std::uint64_t>(packet->object, 0x30);
        const auto event = at<std::uint8_t>(packet->object, 0x38);
        const std::scoped_lock lock(fightGuard);
        if (event == hurtEvent && awaitingHit && actor == lastTarget) {
            ++current.combo;
            awaitingHit = false;
        }
        if (event == deathEvent && targets.erase(actor)) killed = true;
    }
    originalPacket(self, source, events, packet);
}
void hookWeather(void* self) {
    if (module(Id::ClearWeather).enabled && self == world::dimension()) {
        auto* weather = at<std::byte*>(self, 0x1E8);
        if (weather) std::memset(weather + 0x34, 0, 28);
    }
    originalWeather(self);
}
Color* hookSky(void* self, Color* out, void* actor, float partial) {
    Color* result = originalSky(self, out, actor, partial);
    const Module& entry = module(Id::SkyColor);
    if (entry.enabled) *out = unpack(entry.number("color"), 1);
    return result;
}
void hookSend(void* self, void* packet) {
    constexpr std::array<std::pair<std::string_view, std::string_view>, 4> shortcuts = {{{"/gmc", "/gamemode creative"}, {"/gms", "/gamemode survival"}, {"/gma", "/gamemode adventure"}, {"/gmsp", "/gamemode spectator"}}};
    if (module(Id::CommandShortcuts).enabled && packet && callVirtual<std::uint8_t>(packet, 1) == commandPacket) {
        Text& command = at<Text>(packet, 0x30);
        const auto known = std::ranges::find(shortcuts, native::view(command), &std::pair<std::string_view, std::string_view>::first);
        if (known != shortcuts.end()) native::assign(command, known->second);
    }
    originalSend(self, packet);
}
void hookNametag(void* context, void* view, Text* tag, void* font, void* mesh) {
    auto* self = world::player();
    const std::string nickname = module(Id::Nickname).enabled ? module(Id::Nickname).text("name") : std::string();
    const std::string_view real = self ? native::view(at<Text>(self, 0xC00)) : std::string_view();
    std::string shown(native::view(*tag));
    const std::size_t place = nickname.empty() || real.empty() ? std::string::npos : shown.find(real);
    if (place == std::string::npos) {
        originalNametag(context, view, tag, font, mesh);
        return;
    }
    shown.replace(place, real.size(), nickname);
    const Text before = *tag;
    *tag = native::borrow(shown);
    originalNametag(context, view, tag, font, mesh);
    *tag = before;
}
void hookInput(Word a, Word b, Word c, Word d, Word e, Word f, Word g, Word h, Word i, Word j, Word k, Word l, Word m, Word n, Word o, Word p, Word q, Word r) {
    const auto hold = [] {
        if ((module(Id::Freecam).enabled && module(Id::Freecam).available) || !module(Id::AlwaysSprint).enabled || !game::playing()) return;
        if (auto* input = world::component(world::player(), inputType, 100)) at<std::uint8_t>(input, 17) |= 1;
    };
    const auto freeze = [] {
        const Module& entry = module(Id::Freecam);
        if (!entry.enabled || !entry.available || !world::player()) return;
        auto* input = world::component(world::player(), inputType, 100);
        if (!input) return;
        std::memset(input, 0, 4);
        std::memset(input + 4, 0, 8);
        std::memset(input + 16, 0, 4);
        std::memset(input + 20, 0, 8);
        std::memset(input + 36, 0, 8);
    };
    freeze();
    hold();
    originalInput(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r);
    hold();
    freeze();
}
std::byte* find(std::byte* control, std::string_view name) {
    if (!control) return nullptr;
    if (native::view(at<Text>(control, 0x20)) == name) return control;
    for (const Shared& child : at<List<Shared>>(control, 0x98)) {
        if (std::byte* found = find(child.object, name)) return found;
    }
    return nullptr;
}
void place(std::byte* control) {
    for (const Shared& child : at<List<Shared>>(control, 0x98)) {
        if (!child.object) continue;
        const auto& offset = at<native::Flat>(child.object, 0x40);
        const auto& base = at<native::Flat>(control, 0x10);
        at<native::Flat>(child.object, 0x10) = {base.x + offset.x, base.y + offset.y};
        at<std::uint64_t>(child.object, 0x18) &= ~1ULL;
        place(child.object);
    }
}
void moveControls(std::byte* root) {
    constexpr std::array<std::pair<Id, std::string_view>, 4> controls = {{{Id::Scoreboard, "sidebar"}, {Id::BossBar, "boss_health_grid"}, {Id::PaperDoll, "hud_player"}, {Id::GameCoordinates, "player_position"}}};
    auto* interface = world::interfaceData();
    if (!interface) return;
    const auto screen = at<native::Flat>(interface, 0x40);
    const float scale = at<float>(interface, 0x5C);
    for (const auto& [id, name] : controls) {
        Module& entry = module(id);
        std::byte* control = entry.enabled ? find(root, name) : nullptr;
        if (!control) continue;
        const auto size = at<native::Flat>(control, 0x48);
        const bool doll = id == Id::PaperDoll;
        entry.width = (doll ? 15 : size.x) * scale / screen.x;
        entry.height = (doll ? 30 : size.y) * scale / screen.y;
        at<native::Flat>(control, 0x10) = entry.flag("hidden") ? native::Flat{9999, 9999} : native::Flat{entry.x * screen.x / scale, entry.y * screen.y / scale};
        if (!doll) {
            place(control);
            continue;
        }
        const auto& parts = at<List<std::byte*>>(control, 0xB8);
        auto* renderer = entry.flag("always") && parts.size() > 4 ? at<std::byte*>(parts.first[4], 0x20) : nullptr;
        if (renderer) at<float>(renderer, 0x10) = 1;
    }
}
void drawItems(std::byte* context) {
    auto* interface = world::interfaceData();
    std::vector<Stack> stacks;
    if (!interface) return;
    const float ratio = at<float>(interface, 0x60);
    for (const hud::Icon& icon : hud::icons()) {
        auto* stack = icon.counted >= 0 ? world::countedItem(icon.counted) : icon.armor < 4 ? world::armorItem(icon.armor) : world::held();
        if (stack) stacks.push_back({stack, icon.x * ratio, icon.y * ratio, icon.size * ratio / 16});
    }
    drawStacks(context, stacks);
}
void hookScreen(void* view, void* context) {
    auto* tree = at<std::byte*>(view, 0x50);
    auto* root = tree ? at<std::byte*>(tree, 8) : nullptr;
    const bool replace = root && module(Id::Locator).enabled && !module(Id::DebugInfo).enabled && native::view(at<Text>(root, 0x20)) == "hud_screen" && !world::snapshot().heads.empty();
    auto* locator = replace ? find(root, "locator_bar") : nullptr;
    const auto previous = locator ? at<native::Flat>(locator, 0x10) : native::Flat{};
    if (locator) at<native::Flat>(locator, 0x10) = {9999, 9999};
    originalScreen(view, context);
    if (locator) at<native::Flat>(locator, 0x10) = previous;
    tree = at<std::byte*>(view, 0x50);
    root = tree ? at<std::byte*>(tree, 8) : nullptr;
    if (!root || !world::player()) return;
    packs::screen(native::view(at<Text>(root, 0x20)));
    if (native::view(at<Text>(root, 0x20)) != "hud_screen") return;
    moveControls(root);
    drawItems(static_cast<std::byte*>(context));
}
void send(std::string message) {
    auto* self = world::player();
    auto* sender = self ? at<std::byte*>(self, 0x838) : nullptr;
    const bool command = message.starts_with('/');
    Shared packet{};
    if (!sender || !createPacket || message.empty() || message.size() > 200) return;
    createPacket(&packet, command ? commandPacket : textPacket);
    if (!packet.object) return;
    if (command) {
        native::assign(at<Text>(packet.object, 0x30), message);
        at<std::uint8_t>(packet.object, 0x50) = 0;
        at<bool>(packet.object, 0x94) = true;
    } else {
        at<std::uint8_t>(packet.object, 0xA0) = 1;
        native::assign(at<Text>(packet.object, 0xA8), native::view(at<Text>(self, 0xC00)));
        at<Text>(packet.object, 0xC8) = {.local = {}, .length = 0, .capacity = 15};
        native::assign(at<Text>(packet.object, 0xC8), message);
        at<std::uint8_t>(packet.object, 0xE8) = 1;
    }
    callVirtual<void>(sender, 2, packet.object);
    native::release(packet.control);
}
void playSound(std::string name) {
    struct {
        Shared life;
        std::byte* player;
    } sounds{};
    Text text = native::borrow(name);
    callVirtual<void>(world::client(), 0x120, &sounds);
    if (sounds.player && sounds.life.object && at<bool>(sounds.life.object, 0)) callVirtual<std::uint64_t>(sounds.player, 3, &text, 1.0f, 1.0f);
    native::release(sounds.life.control);
}
void updateScale() {
    const Module& entry = module(Id::GuiScale);
    auto* interface = world::interfaceData();
    if (!interface || at<native::Flat>(interface, 0x40).x <= 0) return;
    float& scale = at<float>(interface, 0x5C);
    const auto apply = [&](float value) {
        const auto screen = at<native::Flat>(interface, 0x40);
        scale = value;
        at<float>(interface, 0x60) = 1 / value;
        at<native::Flat>(interface, 0x50) = {screen.x / value, screen.y / value};
    };
    if (entry.enabled) {
        if (!game::playing() && appliedScale == 0) return;
        if (scale != appliedScale) originalScale = scale;
        appliedScale = entry.number("scale");
        if (scale != appliedScale) apply(appliedScale);
    } else if (appliedScale > 0) {
        if (scale == appliedScale && originalScale > 0) apply(originalScale);
        appliedScale = 0;
    }
}
void updateNametag() {
    constexpr std::array<std::byte, 2> skip = {std::byte{0x90}, std::byte{0x90}};
    const bool wanted = module(Id::OwnNametag).enabled;
    if (!nametagJump || wanted == nametagPatched) return;
    if (wanted) std::memcpy(nametagBytes.data(), nametagJump, nametagBytes.size());
    memory::patch(nametagJump, wanted ? skip.data() : nametagBytes.data(), skip.size());
    nametagPatched = wanted;
}
template <typename Detour, typename Original>
void hook(const char* name, std::byte* target, Detour detour, Original& original, std::initializer_list<Id> users) {
    const bool done = memory::hook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original));
    if (!done) {
        for (const Id id : users) module(id).available = false;
    }
    log::info("{} {}", done ? "Attached" : "Missing", name);
}
void hookPackets() {
    auto* self = world::player();
    auto* sender = self ? at<std::byte*>(self, 0x838) : nullptr;
    Shared packet{};
    if (sender) hook("sending", static_cast<std::byte*>(at<void**>(sender, 0)[2]), hookSend, originalSend, {Id::CommandShortcuts});
    if (!createPacket) return;
    createPacket(&packet, actorEventPacket);
    auto** handler = packet.object ? at<void**>(packet.object, 0x20) : nullptr;
    if (handler) {
        void** table = static_cast<void**>(*handler);
        const bool done = memory::hook(table[1], reinterpret_cast<void*>(hookPacket), reinterpret_cast<void**>(&originalPacket));
        log::info("{} combat events", done ? "Attached" : "Missing");
    }
    native::release(packet.control);
}
}
void attach() {
    removeEffect = reinterpret_cast<decltype(removeEffect)>(memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 83 EC 68 48 8D 6C 24 60 48 C7 45 00 FE FF FF FF 4C 8B 41 10 8B 41 18 4D 8B 48 48 4D 8B 50 50 4D 29 CA 49 C1 EA 03 41 FF CA 41 81 E2 50 B5 A1 E6"));
    module(Id::MilkBucket).available = removeEffect != nullptr;
    log::info("Milk Bucket {}", module(Id::MilkBucket).available);
    void* probe = memory::allocate(16);
    memory::release(probe);
    log::info("Game memory {}", probe ? "found" : "missing");
    const auto called = [](std::string_view pattern) { return memory::relative(memory::findUnique(pattern), 1); };
    begin = reinterpret_cast<decltype(begin)>(memory::findUnique("56 57 55 53 48 83 EC ? 48 8B 05 ? ? ? ? 48 31 E0 48 89 44 24 ? 80 B9 ? ? ? ? ? 0F 85 ? ? ? ? 48 89 CE 80 B9"));
    vertex = reinterpret_cast<decltype(vertex)>(memory::findUnique("41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC ? 44 0F 29 4C 24 ? 44 0F 29 44 24 ? 0F 29 7C 24 ? 0F 29 74 24 ? 8B 81"));
    renderMesh = reinterpret_cast<decltype(renderMesh)>(memory::findUnique("55 41 57 41 56 41 54 56 57 53 48 81 EC ? ? ? ? 48 8D AC 24 ? ? ? ? 48 C7 85 ? ? ? ? ? ? ? ? 80 BA ? ? ? ? ? 0F 85 ? ? ? ? 4C 89 CF"));
    createPacket = reinterpret_cast<decltype(createPacket)>(memory::findUnique("56 48 83 EC ? 48 89 CE 81 FA"));
    if (!createPacket) module(Id::GiveXP).available = false;
    makeRenderContext = reinterpret_cast<decltype(makeRenderContext)>(memory::findUnique("55 41 57 41 56 56 57 53 48 83 EC ? 48 8D 6C 24 ? 48 C7 45 ? ? ? ? ? 4C 89 C6 48 89 D7 49 89 CF"));
    renderItem = reinterpret_cast<decltype(renderItem)>(called("E8 ? ? ? ? 90 48 8D 55 ? 4C 8D 85 ? ? ? ? 48 89 F1 E8 ? ? ? ? 90 80 BF"));
    materials = memory::relative(memory::findUnique("48 8D 15 ? ? ? ? 4C 8D 45 ? E8 ? ? ? ? 90 48 8D 4D ? E8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? E9 ? ? ? ? 48 8D 0D"), 3);
    nametagJump = memory::findUnique("74 ? 48 8B 03 48 8B 80 ? ? ? ? 48 89 D9 FF 15 ? ? ? ? 90 84 C0 75 ? 48 8B 4B");
    module(Id::OwnNametag).available = nametagJump != nullptr;
    if (!begin || !vertex || !renderMesh || !materials) module(Id::DynamicLighting).available = module(Id::Trajectories).available = module(Id::Hitboxes).available = module(Id::ChunkBorders).available = module(Id::BlockOutline).available = false;
    hook("block outline", memory::findUnique("55 41 57 41 56 41 54 56 57 53 48 81 EC ? ? ? ? 48 8D AC 24 ? ? ? ? 44 0F 29 85 ? ? ? ? 0F 29 BD ? ? ? ? 0F 29 B5 ? ? ? ? 48 C7 85 ? ? ? ? ? ? ? ? 4C 89 CB 4D 89 C7"), hookOutline, originalOutline, {Id::BlockOutline});
    hook("attacks", memory::findUnique("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC ? ? ? ? 48 8D AC 24 ? ? ? ? 0F 29 BD ? ? ? ? 0F 29 B5 ? ? ? ? 48 C7 85 ? ? ? ? ? ? ? ? 4D 89 CF 4D 89 C6 48 89 D6 48 89 CF 41 8B 80"), hookAttack, originalAttack, {Id::Combo, Id::Reach, Id::KillSound});
    hook("weather", memory::find("55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC ? ? ? ? 48 8D AC 24 ? ? ? ? 0F 29 BD ? ? ? ? 0F 29 B5 ? ? ? ? 48 C7 85 ? ? ? ? ? ? ? ? 48 89 CE 48 8B 81 ? ? ? ? 48 3B 81", false), hookWeather, originalWeather, {Id::ClearWeather});
    hook("sky", memory::findUnique("48 89 D0 41 0F 10 00 0F 11 02 F3 0F 10 05"), hookSky, originalSky, {Id::SkyColor});
    hook("nametags", called("E8 ? ? ? ? 49 81 C7 ? ? ? ? 4D 39 E7 75 ? 48 83 C4"), hookNametag, originalNametag, {Id::Nickname});
    hook("movement", memory::findUnique("41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC ? ? ? ? 4C 8B 94 24"), hookInput, originalInput, {Id::AlwaysSprint, Id::Freecam});
    hook("game interface", called("E8 ? ? ? ? 90 48 8B 4B ? 48 85 C9 74 ? 48 8B 01 48 8B 40 ? 48 89 FA FF 15 ? ? ? ? 90 48 8D 4D"), hookScreen, originalScreen, {Id::Scoreboard, Id::BossBar, Id::PaperDoll, Id::GameCoordinates, Id::Armor, Id::ItemCounter});
    shulker::attach();
}
void update() {
    static bool packets = false;
    packs::attach();
    clearEffects();
    const int levels = requestedLevels.exchange(0);
    if (levels > 0 && module(Id::GiveXP).enabled && world::player() && world::level()) send(std::format("/xp {}L @s", levels));
    auto* self = world::player();
    updateScale();
    updateNametag();
    if (!self) return;
    if (!packets) hookPackets();
    packets = true;
    {
        const std::scoped_lock lock(fightGuard);
        const ULONGLONG quiet = GetTickCount64() - lastAttack;
        if (quiet > 3000) {
            current = {};
            lastTarget = 0;
        }
        if (quiet > 10000) targets.clear();
        if (at<int>(self, 0x1C4) > 8) current.combo = 0;
    }
    if (hotkey.exchange(false)) send(module(Id::TextHotkey).text("message"));
    if (killed.exchange(false) && module(Id::KillSound).enabled) {
        constexpr std::array sounds = {"random.orb", "random.explode", "random.screenshot"};
        playSound(sounds[static_cast<std::size_t>(module(Id::KillSound).number("sound"))]);
    }
}
void drawStacks(std::byte* context, const std::vector<Stack>& stacks) {
    alignas(16) std::byte storage[0x800]{};
    if (stacks.empty() || !makeRenderContext || !renderItem) return;
    makeRenderContext(storage, at<void*>(context, 0x10), world::client(), world::game());
    auto* renderer = at<std::byte*>(storage, 0x58);
    if (!renderer) return;
    for (const Stack& icon : stacks) {
        auto* holder = at<std::byte*>(icon.stack, 8);
        auto* item = holder ? at<std::byte*>(holder, 0) : nullptr;
        if (!item) continue;
        renderItem(renderer, storage, icon.stack, 0, icon.x, icon.y, false, 1, 1, icon.scale, 17);
        if (callVirtual<bool>(item, 0x27, icon.stack)) renderItem(renderer, storage, icon.stack, 0, icon.x, icon.y, true, 1, 1, icon.scale, 17);
    }
}
void drawWorld(void* renderer, void* context) {
    if (!world::player()) return;
    const auto shown = [](Id id) { return module(id).enabled && module(id).available; };
    if (shown(Id::Trajectories) || shown(Id::DynamicLighting)) {
        auto* region = callVirtual<std::byte*>(world::client(), 0xC);
        const auto item = world::heldName();
        if (region && !item.empty()) {
            const auto state = world::snapshot();
            Pen pen(static_cast<std::byte*>(renderer), static_cast<std::byte*>(context), material(overlayMaterial, "selection_overlay"));
            if (state.inside && shown(Id::DynamicLighting)) lighting(pen, region, state.position, item);
            if (state.inside && shown(Id::Trajectories)) trajectory(pen, region, state, item);
        }
    }
    if (shown(Id::Hitboxes)) drawHitboxes(static_cast<std::byte*>(renderer), static_cast<std::byte*>(context));
    if (outlining.exchange(false) && shown(Id::BlockOutline)) drawOutline(static_cast<std::byte*>(renderer), static_cast<std::byte*>(context));
    if (shown(Id::ChunkBorders)) drawBorders(static_cast<std::byte*>(renderer), static_cast<std::byte*>(context));
}
void giveXP() {
    requestedLevels = static_cast<int>(module(Id::GiveXP).number("levels"));
}
void trigger() {
    hotkey = true;
}
Fight fight() {
    const std::scoped_lock lock(fightGuard);
    return current;
}
}
