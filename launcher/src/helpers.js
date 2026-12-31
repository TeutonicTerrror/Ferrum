// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
import { EquipmentSlot, GameMode, system, world } from "@minecraft/server";
const enabled = new Map();
const entered = new Set();
const restoreKey = "ferrum:portal_mode";
const totem = "minecraft:totem_of_undying";
function equip(player) {
    const gear = player.getComponent("minecraft:equippable");
    const inventory = player.getComponent("minecraft:inventory")?.container;
    if (!gear || !inventory) return;
    const old = gear.getEquipment(EquipmentSlot.Offhand);
    if (old?.typeId === totem) return;
    for (let i = 0; i < inventory.size; ++i) {
        const stack = inventory.getItem(i);
        if (stack?.typeId !== totem || stack.amount !== 1) continue;
        inventory.setItem(i, old);
        let swapped = false;
        try {
            swapped = gear.setEquipment(EquipmentSlot.Offhand, stack);
        } finally {
            if (!swapped) inventory.setItem(i, stack);
        }
        return;
    }
}
function restore(player) {
    const mode = player.getDynamicProperty(restoreKey);
    if (mode === undefined) return;
    if (player.getGameMode() === GameMode.Creative) player.setGameMode(mode);
    player.setDynamicProperty(restoreKey, undefined);
}
function inPortal(player) {
    const { x, y, z } = player.location;
    for (const dx of [-0.29, 0.29]) {
        for (const dz of [-0.29, 0.29]) {
            for (const dy of [0.05, 1.0]) {
                const block = player.dimension.getBlock({ x: Math.floor(x + dx), y: Math.floor(y + dy), z: Math.floor(z + dz) });
                if (block?.typeId === "minecraft:portal") return true;
            }
        }
    }
    return false;
}
function enter(player) {
    if (!inPortal(player)) {
        entered.delete(player.id);
        return;
    }
    if (entered.has(player.id)) return;
    entered.add(player.id);
    const mode = player.getGameMode();
    if (mode !== GameMode.Survival && mode !== GameMode.Adventure) return;
    player.setDynamicProperty(restoreKey, mode);
    player.setGameMode(GameMode.Creative);
}
system.afterEvents.scriptEventReceive.subscribe(event => {
    const player = event.sourceEntity;
    if (event.id !== "ferrum:helpers" || player?.typeId !== "minecraft:player" || !/^[0-3]$/.test(event.message)) return;
    const flags = Number(event.message);
    if (flags) enabled.set(player.id, flags);
    else enabled.delete(player.id);
    if (!(flags & 2)) entered.delete(player.id);
});
world.afterEvents.playerLeave.subscribe(({ playerId }) => {
    enabled.delete(playerId);
    entered.delete(playerId);
});
world.afterEvents.playerSpawn.subscribe(({ player }) => restore(player));
world.afterEvents.playerDimensionChange.subscribe(({ player }) => restore(player));
system.runInterval(() => {
    for (const player of world.getAllPlayers()) {
        restore(player);
        const flags = enabled.get(player.id);
        if (flags & 2) enter(player);
        if (flags & 1) equip(player);
    }
}, 1);
