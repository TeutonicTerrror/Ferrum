// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::paths;
use serde_json::{Value, json};
use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};
const MAGIC: [u8; 8] = [0x7D, 0x27, 0x25, 0xB1, 0xA0, 0x52, 0x70, 0x26];
const ENTRY: usize = 256;
const FLAME_SHIFT: usize = 7;
struct Pack {
    folder: &'static str,
    name: &'static str,
    id: &'static str,
    module: &'static str,
    setting: &'static str,
}
const LOW_FIRE: Pack = Pack { folder: "ferrum-low-fire", name: "Ferrum Low Fire", id: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d01", module: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d02", setting: "low_fire.enabled" };
const NO_FOG: Pack = Pack { folder: "ferrum-no-fog", name: "Ferrum No Fog", id: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d03", module: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d04", setting: "no_fog.enabled" };
const GLASS: Pack = Pack { folder: "ferrum-glass", name: "Ferrum Connected Glass", id: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d05", module: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d06", setting: "connected_glass.enabled" };
const LIQUID_TINTS: Pack = Pack { folder: "ferrum-liquid-tints", name: "Ferrum Liquid Tints", id: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d07", module: "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d08", setting: "liquid_tints.enabled" };
#[derive(Clone, Copy)]
struct FogChoices {
    overworld: bool,
    nether: bool,
    water: bool,
    lava: bool,
}
impl FogChoices {
    fn none() -> Self {
        Self { overworld: false, nether: false, water: false, lava: false }
    }
    fn read(config: &str) -> Self {
        Self { overworld: wanted(config, "no_fog.overworld"), nether: wanted(config, "no_fog.nether"), water: wanted(config, "no_fog.water"), lava: wanted(config, "no_fog.lava") }
    }
    fn active(self) -> bool {
        self.overworld || self.nether || self.water || self.lava
    }
    fn stamp(self) -> String {
        format!("{}{}{}{}", self.overworld as u8, self.nether as u8, self.water as u8, self.lava as u8)
    }
}
#[derive(Clone, Copy)]
struct LiquidChoices {
    water: bool,
    lava: bool,
}
impl LiquidChoices {
    fn none() -> Self {
        Self { water: false, lava: false }
    }
    fn read(config: &str) -> Self {
        Self { water: wanted(config, "liquid_tints.water"), lava: wanted(config, "liquid_tints.lava") }
    }
    fn active(self) -> bool {
        self.water || self.lava
    }
    fn stamp(self) -> String {
        format!("{}{}", self.water as u8, self.lava as u8)
    }
}
type Files = BTreeMap<String, Vec<u8>>;
fn number(bytes: &[u8], at: usize) -> Option<usize> {
    Some(u32::from_le_bytes(bytes.get(at..at + 4)?.try_into().ok()?) as usize)
}
fn unarchive(bytes: &[u8]) -> Option<Files> {
    let count = number(bytes, 8)?;
    let data = 16 + count.checked_mul(ENTRY)?;
    let mut files = Files::new();
    if bytes.get(..8)? != MAGIC {
        return None;
    }
    for index in 0..count {
        let entry = bytes.get(16 + index * ENTRY..16 + (index + 1) * ENTRY)?;
        let name = std::str::from_utf8(entry.get(1..1 + entry[0] as usize)?).ok()?;
        let start = data.checked_add(number(entry, 248)?)?;
        files.insert(name.into(), bytes.get(start..start.checked_add(number(entry, 252)?)?)?.to_vec());
    }
    Some(files)
}
fn order(folder: &Path) -> Vec<u32> {
    folder.file_name().and_then(|name| name.to_str()).and_then(|name| name.strip_prefix("vanilla_")).unwrap_or_default().split('.').filter_map(|part| part.parse().ok()).collect()
}
fn merged(game: &Path, archive: &str) -> Files {
    let entries = fs::read_dir(game.join("data/resource_packs")).into_iter().flatten().flatten().map(|entry| entry.path());
    let mut folders: Vec<PathBuf> = entries.filter(|path| path.file_name().is_some_and(|name| name == "vanilla") || !order(path).is_empty()).collect();
    let mut files = Files::new();
    folders.sort_by_key(|path| order(path));
    for folder in folders {
        files.extend(fs::read(folder.join("__brarchive").join(archive)).ok().and_then(|bytes| unarchive(&bytes)).unwrap_or_default());
    }
    files
}
fn transform(image: &[u8], glass: bool) -> Option<Vec<u8>> {
    let mut decoder = png::Decoder::new(std::io::Cursor::new(image));
    decoder.set_transformations(png::Transformations::EXPAND | png::Transformations::ALPHA | png::Transformations::STRIP_16);
    let mut reader = decoder.read_info().ok()?;
    let mut pixels = vec![0u8; reader.output_buffer_size()?];
    let details = reader.next_frame(&mut pixels).ok()?;
    let stride = details.line_size;
    let frame = details.width as usize;
    let shift = frame * FLAME_SHIFT / 16;
    let mut output = vec![0u8; stride * details.height as usize];
    let mut encoded = Vec::new();
    if frame == 0 || !(details.height as usize).is_multiple_of(frame) {
        return None;
    }
    if glass {
        if frame < 4 || details.height as usize != frame || stride != frame * 4 {
            return None;
        }
        let edge = (frame / 16).max(1);
        output.copy_from_slice(&pixels[..frame * stride]);
        for y in 0..frame {
            for x in 0..frame {
                if x < edge || y < edge || x >= frame - edge || y >= frame - edge {
                    let at = y * stride + x * 4;
                    let center = (frame / 2) * (stride + 4);
                    output[at..at + 4].copy_from_slice(&pixels[center..center + 4]);
                }
            }
        }
    } else {
        for top in (0..details.height as usize).step_by(frame) {
            let length = (frame - shift) * stride;
            output[(top + shift) * stride..][..length].copy_from_slice(&pixels[top * stride..][..length]);
        }
    }
    let mut encoder = png::Encoder::new(&mut encoded, details.width, details.height);
    encoder.set_color(details.color_type);
    encoder.set_depth(png::BitDepth::Eight);
    encoder.write_header().ok()?.write_image_data(&output).ok()?;
    Some(encoded)
}
fn lower(image: &[u8]) -> Option<Vec<u8>> {
    transform(image, false)
}
fn glass(game: &Path) -> Files {
    merged(game, "textures/blocks.brarchive").into_iter().filter(|(name, _)| name == "glass.png" || (name.starts_with("glass_") && !name.starts_with("glass_pane") && name.ends_with(".png"))).filter_map(|(name, image)| Some((format!("textures/blocks/{name}"), transform(&image, true)?))).collect()
}
fn clear_medium(distance: &mut serde_json::Map<String, Value>, medium: &str, fallback: &str, neutral: bool) {
    let color = if neutral { json!("#FFFFFF") } else { distance.get(medium).and_then(|value| value.get("fog_color")).cloned().unwrap_or_else(|| json!(fallback)) };
    distance.insert(medium.into(), json!({ "fog_start": 9999.0, "fog_end": 10000.0, "fog_color": color, "render_distance_type": "fixed" }));
}
fn clear(fog: &[u8], choices: FogChoices, liquid: LiquidChoices, nether: bool) -> Option<Vec<u8>> {
    let mut document: Value = serde_json::from_slice(fog).ok()?;
    let settings = document.get_mut("minecraft:fog_settings")?.as_object_mut()?;
    let distance = settings.entry("distance").or_insert_with(|| json!({})).as_object_mut()?;
    if nether && choices.nether || !nether && choices.overworld {
        clear_medium(distance, "air", "#ABD2FF", false);
        clear_medium(distance, "weather", "#ABD2FF", false);
    }
    if choices.water || liquid.water {
        clear_medium(distance, "water", "#44AFF5", liquid.water);
    }
    if choices.lava || liquid.lava {
        clear_medium(distance, "lava", "#991A00", liquid.lava);
        clear_medium(distance, "lava_resistance", "#991A00", liquid.lava);
    }
    serde_json::to_vec(&document).ok()
}
fn nether_fog(name: &str) -> bool {
    ["hell", "basalt_deltas", "crimson_forest", "soulsand_valley", "warped_forest"].iter().any(|biome| name.starts_with(biome))
}
fn flames(game: &Path) -> Files {
    let source = merged(game, "textures.brarchive");
    let image = source.get("flame_atlas.png").and_then(|image| lower(image));
    image.map(|image| Files::from([("textures/flame_atlas.png".into(), image)])).unwrap_or_default()
}
fn fogs(game: &Path, choices: FogChoices, liquid: LiquidChoices) -> Files {
    merged(game, "fogs.brarchive").into_iter().filter_map(|(name, fog)| Some((format!("fogs/{name}"), clear(&fog, choices, liquid, nether_fog(&name))?))).collect()
}
fn write(pack: &Pack, target: &Path, version: &str, stamp: &str, files: Files) -> Result<(), String> {
    let pending = target.with_file_name(format!("{}.pending", pack.folder));
    let manifest = json!({
        "format_version": 2,
        "header": { "name": pack.name, "description": format!("Made on this computer for {version}"), "uuid": pack.id, "version": [1, 0, 0], "min_engine_version": [1, 21, 0] },
        "modules": [{ "type": "resources", "uuid": pack.module, "version": [1, 0, 0] }]
    });
    let result = (|| -> std::io::Result<()> {
        let _ = fs::remove_dir_all(&pending);
        fs::create_dir_all(&pending)?;
        fs::write(pending.join("manifest.json"), manifest.to_string())?;
        fs::write(pending.join(".ferrum-version"), stamp)?;
        for (name, content) in files {
            let path = pending.join(name);
            fs::create_dir_all(path.parent().unwrap_or(&pending))?;
            fs::write(path, content)?;
        }
        let _ = fs::remove_dir_all(target);
        fs::rename(&pending, target)
    })();
    result.map_err(|error| format!("Could not create {}: {error}", pack.name))
}
fn select(list: &Path, enabled: &[(&Pack, bool)]) -> Result<(), String> {
    let text = fs::read_to_string(list).unwrap_or_else(|_| "[]".into());
    let Ok(Value::Array(mut entries)) = serde_json::from_str::<Value>(&text) else { return Ok(()) };
    let before = entries.clone();
    for (pack, wanted) in enabled {
        let present = entries.iter().any(|entry| entry["pack_id"] == pack.id);
        if *wanted && !present {
            entries.insert(0, json!({ "pack_id": pack.id, "version": [1, 0, 0] }));
        }
        if !wanted {
            entries.retain(|entry| entry["pack_id"] != pack.id);
        }
    }
    if entries == before {
        return Ok(());
    }
    paths::write_private(list, Value::Array(entries).to_string().as_bytes(), 0o644)
}
pub fn wanted(config: &str, key: &str) -> bool {
    config.lines().find_map(|line| line.strip_prefix(key)?.strip_prefix('=')).is_none_or(|value| value.trim() != "0")
}
fn install_helpers(shared: &Path) -> Result<(), String> {
    let folder = shared.join("behavior_packs/ferrum_helpers");
    let manifest = json!({
        "format_version": 2,
        "header": {
            "name": "Ferrum Helpers",
            "description": "Auto Totem and Instant Portal for Ferrum Client",
            "uuid": "83d9d66e-4fe3-4648-a326-c1d2f3b4439c",
            "version": [1, 0, 0],
            "min_engine_version": [1, 21, 100]
        },
        "modules": [{
            "type": "script", "language": "javascript", "entry": "scripts/main.js",
            "uuid": "145b7231-3b96-46b3-828f-0c61bdc50171",
            "version": [1, 0, 0]
        }],
        "dependencies": [{"module_name": "@minecraft/server", "version": "2.0.0"}]
    });
    fs::create_dir_all(folder.join("scripts")).map_err(|error| error.to_string())?;
    paths::write_if_changed(&folder.join("scripts/main.js"), include_bytes!("helpers.js"), 0o644)?;
    paths::write_if_changed(&folder.join("manifest.json"), manifest.to_string().as_bytes(), 0o644)
}
pub fn prepare(game: &Path, version: &str) -> Result<(), String> {
    let config = fs::read_to_string(paths::client("ferrum.conf")).unwrap_or_default();
    let fog = FogChoices::read(&config);
    let fog_on = wanted(&config, NO_FOG.setting) && fog.active();
    let fog = if fog_on { fog } else { FogChoices::none() };
    let liquid = LiquidChoices::read(&config);
    let liquid_on = wanted(&config, LIQUID_TINTS.setting) && liquid.active();
    let liquid = if liquid_on { liquid } else { LiquidChoices::none() };
    let fog_stamp = format!("{}{}", fog.stamp(), liquid.stamp());
    let choices = [(&LOW_FIRE, wanted(&config, LOW_FIRE.setting)), (&NO_FOG, fog_on), (&GLASS, config.lines().any(|line| line.trim() == "connected_glass.enabled=1")), (&LIQUID_TINTS, liquid_on)];
    let shared = paths::users().join("Shared/games/com.mojang");
    install_helpers(&shared)?;
    fs::create_dir_all(shared.join("minecraftpe")).map_err(|error| error.to_string())?;
    fs::create_dir_all(shared.join("resource_packs")).map_err(|error| error.to_string())?;
    for (pack, enabled) in choices {
        let target = shared.join("resource_packs").join(pack.folder);
        let stamp = if pack.id == NO_FOG.id || pack.id == LIQUID_TINTS.id { format!("{version}:{fog_stamp}") } else { version.to_string() };
        if !enabled || fs::read_to_string(target.join(".ferrum-version")).is_ok_and(|text| text == stamp) {
            continue;
        }
        let files = if pack.id == LOW_FIRE.id { flames(game) } else if pack.id == GLASS.id { glass(game) } else { fogs(game, fog, liquid) };
        if files.is_empty() {
            return Err(format!("{} could not be made from this Minecraft version", pack.name));
        }
        write(pack, &target, version, &stamp, files)?;
    }
    for entry in fs::read_dir(paths::users()).into_iter().flatten().flatten() {
        let folder = entry.path().join("games/com.mojang/minecraftpe");
        if folder.is_dir() {
            select(&folder.join("global_resource_packs.json"), &choices)?;
        }
    }
    Ok(())
}
#[cfg(test)]
mod tests {
    use super::*;
    fn archive(files: &[(&str, &[u8])]) -> Vec<u8> {
        let mut bytes = [MAGIC.as_slice(), &(files.len() as u32).to_le_bytes(), &1u32.to_le_bytes()].concat();
        let mut data = Vec::new();
        for (name, content) in files {
            let mut entry = vec![0u8; ENTRY];
            entry[0] = name.len() as u8;
            entry[1..1 + name.len()].copy_from_slice(name.as_bytes());
            entry[248..252].copy_from_slice(&(data.len() as u32).to_le_bytes());
            entry[252..256].copy_from_slice(&(content.len() as u32).to_le_bytes());
            bytes.extend(entry);
            data.extend_from_slice(content);
        }
        bytes.extend(data);
        bytes
    }
    #[test]
    fn reads_archives_and_rejects_damaged_ones() {
        let bytes = archive(&[("a.json", b"one"), ("b.json", b"two!")]);
        assert_eq!(unarchive(&bytes).unwrap()["b.json"], b"two!");
        assert!(unarchive(&bytes[..bytes.len() - 1]).is_none());
        assert!(unarchive(b"nonsense").is_none());
    }
    #[test]
    fn clears_selected_fog_and_keeps_the_rest() {
        let fog = br##"{"minecraft:fog_settings":{"distance":{"air":{"fog_start":0.1,"fog_color":"#112233"},"water":{"fog_end":60,"fog_color":"#445566"},"lava":{"fog_end":0.64},"lava_resistance":{"fog_end":4.0}}}}"##;
        let choices = FogChoices { overworld: true, nether: true, water: false, lava: false };
        let result: Value = serde_json::from_slice(&clear(fog, choices, LiquidChoices::none(), false).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["air"]["fog_start"], 9999.0);
        assert_eq!(distance["air"]["fog_color"], "#112233");
        assert_eq!(distance["water"]["fog_end"], 60);
        assert_eq!(distance["lava"]["fog_end"], 0.64);
        assert!(distance["weather"].is_object());
        let choices = FogChoices { overworld: false, nether: false, water: true, lava: true };
        let result: Value = serde_json::from_slice(&clear(fog, choices, LiquidChoices::none(), false).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["air"]["fog_start"], 0.1);
        assert_eq!(distance["water"]["fog_start"], 9999.0);
        assert_eq!(distance["water"]["fog_color"], "#445566");
        assert_eq!(distance["lava"]["fog_start"], 9999.0);
        assert_eq!(distance["lava_resistance"]["fog_start"], 9999.0);
    }
    #[test]
    fn liquid_tints_clear_distortion_and_neutralize_color() {
        let fog = br##"{"minecraft:fog_settings":{"distance":{"air":{"fog_start":0.1,"fog_color":"#112233"},"water":{"fog_start":0.0,"fog_end":60,"fog_color":"#44AFF5","render_distance_type":"render","transition_fog":{"fog_start":0.0,"fog_end":10.0}},"lava":{"fog_end":0.64,"fog_color":"#991A00"},"lava_resistance":{"fog_end":4.0,"fog_color":"#991A00"}}}}"##;
        let liquid = LiquidChoices { water: true, lava: true };
        let result: Value = serde_json::from_slice(&clear(fog, FogChoices::none(), liquid, false).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["air"]["fog_start"], 0.1);
        for medium in ["water", "lava", "lava_resistance"] {
            assert_eq!(distance[medium]["fog_start"], 9999.0);
            assert_eq!(distance[medium]["fog_end"], 10000.0);
            assert_eq!(distance[medium]["fog_color"], "#FFFFFF");
            assert_eq!(distance[medium]["render_distance_type"], "fixed");
            assert!(distance[medium].get("transition_fog").is_none());
        }
        let liquid = LiquidChoices { water: true, lava: false };
        let result: Value = serde_json::from_slice(&clear(fog, FogChoices::none(), liquid, false).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["water"]["fog_color"], "#FFFFFF");
        assert_eq!(distance["lava"]["fog_end"], 0.64);
        assert_eq!(distance["lava"]["fog_color"], "#991A00");
    }
    #[test]
    fn liquid_tints_merge_with_no_fog() {
        let fog = br##"{"minecraft:fog_settings":{"distance":{"air":{"fog_start":0.1,"fog_color":"#112233"},"weather":{"fog_start":0.2},"water":{"fog_start":0.0,"fog_color":"#44AFF5"},"lava":{"fog_start":0.0,"fog_color":"#991A00"}}}}"##;
        let choices = FogChoices { overworld: true, nether: false, water: true, lava: false };
        let liquid = LiquidChoices { water: true, lava: true };
        let result: Value = serde_json::from_slice(&clear(fog, choices, liquid, false).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["air"]["fog_start"], 9999.0);
        assert_eq!(distance["air"]["fog_color"], "#112233");
        assert_eq!(distance["weather"]["fog_start"], 9999.0);
        assert_eq!(distance["water"]["fog_color"], "#FFFFFF");
        assert_eq!(distance["lava"]["fog_color"], "#FFFFFF");
        let liquid = LiquidChoices::none();
        let result: Value = serde_json::from_slice(&clear(fog, choices, liquid, false).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["water"]["fog_color"], "#44AFF5");
        assert_eq!(distance["lava"]["fog_start"], 0.0);
    }
    #[test]
    fn separates_nether_fog_from_the_rest() {
        let fog = br##"{"minecraft:fog_settings":{"distance":{"air":{"fog_start":10.0},"weather":{"fog_start":10.0},"water":{"fog_end":15.0}}}}"##;
        let choices = FogChoices { overworld: true, nether: false, water: false, lava: false };
        let result: Value = serde_json::from_slice(&clear(fog, choices, LiquidChoices::none(), true).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["air"]["fog_start"], 10.0);
        assert_eq!(distance["weather"]["fog_start"], 10.0);
        let choices = FogChoices { overworld: false, nether: true, water: false, lava: false };
        let result: Value = serde_json::from_slice(&clear(fog, choices, LiquidChoices::none(), true).unwrap()).unwrap();
        let distance = &result["minecraft:fog_settings"]["distance"];
        assert_eq!(distance["air"]["fog_start"], 9999.0);
        assert!(nether_fog("hell_fog_setting.json"));
        assert!(nether_fog("soulsand_valley_fog_setting.json"));
        assert!(!nether_fog("plains_fog_setting.json"));
    }
    #[test]
    fn fog_settings_default_to_hidden_and_parse() {
        let fog = FogChoices::read("");
        assert!(fog.overworld && fog.nether && fog.water && fog.lava);
        assert!(fog.active());
        let fog = FogChoices::read("no_fog.water=0\nno_fog.lava=0\n");
        assert!(fog.overworld && fog.nether && !fog.water && !fog.lava);
        assert!(fog.active());
        assert_eq!(fog.stamp(), "1100");
        let fog = FogChoices::read("no_fog.overworld=0\nno_fog.nether=0\nno_fog.water=0\nno_fog.lava=0\n");
        assert!(!fog.active());
    }
    #[test]
    fn liquid_tints_settings_default_to_on_and_parse() {
        let liquid = LiquidChoices::read("");
        assert!(liquid.water && liquid.lava);
        assert!(liquid.active());
        let liquid = LiquidChoices::read("liquid_tints.water=0\n");
        assert!(!liquid.water && liquid.lava);
        assert!(liquid.active());
        assert_eq!(liquid.stamp(), "01");
        let liquid = LiquidChoices::read("liquid_tints.water=0\nliquid_tints.lava=0\n");
        assert!(!liquid.active());
        assert_eq!(liquid.stamp(), "00");
    }
    #[test]
    fn moves_every_flame_frame_down() {
        let mut image = Vec::new();
        let mut encoder = png::Encoder::new(&mut image, 16, 32);
        encoder.set_color(png::ColorType::Rgba);
        encoder.write_header().unwrap().write_image_data(&[255u8; 16 * 32 * 4]).unwrap();
        let mut reader = png::Decoder::new(std::io::Cursor::new(lower(&image).unwrap())).read_info().unwrap();
        let mut pixels = vec![0u8; reader.output_buffer_size().unwrap()];
        reader.next_frame(&mut pixels).unwrap();
        let row = |index: usize| pixels[index * 64];
        assert_eq!([row(0), row(6), row(7), row(15), row(16), row(22), row(23)], [0, 0, 255, 255, 0, 0, 255]);
    }
    #[test]
    fn indexes_installed_game_when_supplied() {
        let Some(root) = std::env::var_os("FERRUM_TEST_GAME") else { return };
        let game = Path::new(&root);
        let textures = glass(game);
        assert!(textures.contains_key("textures/blocks/glass.png"));
        assert!(!textures.contains_key("textures/blocks/glass_pane_top.png"));
    }
    #[test]
    fn settings_default_to_on() {
        assert!(wanted("", NO_FOG.setting));
        assert!(!wanted("no_fog.enabled=0\n", NO_FOG.setting));
        assert!(wanted("", "no_fog.water"));
        assert!(!wanted("no_fog.water=0\n", "no_fog.water"));
        assert!(wanted("", LIQUID_TINTS.setting));
        assert!(!wanted("liquid_tints.enabled=0\n", LIQUID_TINTS.setting));
        assert!(wanted("", "liquid_tints.water"));
        assert!(!wanted("liquid_tints.water=0\n", "liquid_tints.water"));
    }
}
