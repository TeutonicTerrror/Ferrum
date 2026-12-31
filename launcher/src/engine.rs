// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::download::{self, Report};
use crate::paths;
use crate::process;
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::Duration;
pub const REVISION: &str = "wow64-archs-native31";
const ENGINE_URL: &str = "https://github.com/Wyze3306/BedrockOnLinux/releases/download/files/GDK-Proton-xuser-wow64-archs-native31.tar.gz";
const ENGINE_HASH: &str = "80852ba9db9e0b4544435a31d47a96f2e66fc435771550e0e392c932f8495d56";
const UMU_URL: &str = "https://github.com/Open-Wine-Components/umu-launcher/releases/download/1.4.3/umu-launcher-1.4.3-zipapp.tar";
const UMU_HASH: &str = "3f8fdc033f547afdb3408ea48ad07194769405148dcfa2b2f945b7fb368a33bb";
const UMU_RUN_HASH: &str = "577181dbff2eccdaa78b411c0fd1aa7fde574028449c3e0e99f508536a76870e";
const XODUS_REVISION: &str = "64d39eb87a56-p15";
const XODUS_URL: &str = "https://github.com/Wyze3306/BedrockOnLinux/releases/download/xodus-64d39eb87a56-p15/xodus-cli-64d39eb87a56-p15.tar.gz";
const XODUS_HASH: &str = "438a4b7189043b1a82a062ebd059fffedcc30741352ad8ddcb43ed1a03f5c42b";
const RUNTIME_HASH: &str = "594ed109e3a4d88c89543564c03daee43d61dcf0d96bc305795fd7ede11ca2bc";
const CERTIFICATE_JUMP: usize = 0xEA52;
const JUMP_BEFORE: [u8; 6] = [0x0F, 0x84, 0xBB, 0xF6, 0xFF, 0xFF];
const JUMP_AFTER: [u8; 6] = [0x0F, 0x84, 0x1C, 0xFD, 0xFF, 0xFF];
fn has_data(path: &Path) -> bool {
    fs::metadata(path).is_ok_and(|details| details.is_file() && details.len() > 0)
}
fn recorded(path: PathBuf, expected: &str) -> bool {
    fs::read_to_string(path).is_ok_and(|text| text.trim() == expected)
}
fn complete(folder: &Path) -> bool {
    ["files/bin/wine", "files/bin-wow64/wineserver", "files/lib/wine/x86_64-windows/cryptbase.dll"].iter().all(|name| has_data(&folder.join(name)))
}
fn proton_ready() -> bool {
    complete(&paths::proton()) && recorded(paths::root().join("proton/engine.rev"), REVISION)
}
fn umu_ready() -> bool {
    download::hash(&paths::umu()).as_deref() == Some(UMU_RUN_HASH)
}
fn xodus_ready() -> bool {
    has_data(&paths::xodus()) && recorded(paths::root().join("xodus/.rev"), XODUS_REVISION)
}
pub fn ready() -> bool {
    proton_ready() && umu_ready() && xodus_ready()
}
fn unpack(archive: &Path, name: &str) -> Result<PathBuf, String> {
    let target = paths::cache(name);
    let _ = fs::remove_dir_all(&target);
    fs::create_dir_all(&target).map_err(|error| error.to_string())?;
    let mut command = Command::new("tar");
    command.arg("-xf").arg(archive).arg("-C").arg(&target).arg("--no-same-owner");
    match process::run(process::logged(&mut command, "setup.log"), Duration::from_secs(1200), "Unpacking")? {
        0 => Ok(target),
        code => Err(format!("Unpacking {} failed with code {code}", archive.display())),
    }
}
fn replace(source: &Path, target: &Path) -> Result<(), String> {
    let old = target.with_extension("old");
    let _ = fs::remove_dir_all(&old);
    if target.exists() {
        fs::rename(target, &old).map_err(|error| error.to_string())?;
    }
    fs::rename(source, target).map_err(|error| error.to_string())?;
    let _ = fs::remove_dir_all(&old);
    Ok(())
}
fn install_proton(report: Report) -> Result<(), String> {
    let archive = paths::cache("engine.tar.gz");
    download::file(ENGINE_URL, &archive, Some(ENGINE_HASH), "Downloading the game engine", report)?;
    report("Unpacking the game engine", 1.0);
    let folder = unpack(&archive, "engine-unpacked")?;
    let inner = folder.join("GDK-Proton-xuser");
    if !complete(&inner) {
        return Err("The game engine download is incomplete".into());
    }
    replace(&inner, &paths::proton())?;
    paths::write_private(&paths::root().join("proton/engine.rev"), REVISION.as_bytes(), 0o600)?;
    let _ = fs::remove_dir_all(folder);
    let _ = fs::remove_file(archive);
    Ok(())
}
fn find(folder: &Path, name: &str) -> Option<PathBuf> {
    let entries: Vec<PathBuf> = fs::read_dir(folder).ok()?.flatten().map(|entry| entry.path()).collect();
    let here = entries.iter().find(|path| path.is_file() && path.file_name().is_some_and(|file| file == name)).cloned();
    here.or_else(|| entries.iter().filter(|path| path.is_dir() && !path.is_symlink()).find_map(|path| find(path, name)))
}
fn install_umu(report: Report) -> Result<(), String> {
    let archive = paths::cache("umu.tar");
    download::file(UMU_URL, &archive, Some(UMU_HASH), "Downloading the runtime launcher", report)?;
    let folder = unpack(&archive, "umu-unpacked")?;
    let source = find(&folder, "umu-run").ok_or("The runtime launcher download is incomplete")?;
    if download::hash(&source).as_deref() != Some(UMU_RUN_HASH) {
        return Err("The runtime launcher does not match its expected fingerprint".into());
    }
    let content = fs::read(&source).map_err(|error| error.to_string())?;
    paths::write_private(&paths::umu(), &content, 0o700)?;
    let _ = fs::remove_dir_all(folder);
    let _ = fs::remove_file(archive);
    Ok(())
}
fn install_xodus(report: Report) -> Result<(), String> {
    let archive = paths::cache("xodus.tar.gz");
    download::file(XODUS_URL, &archive, Some(XODUS_HASH), "Downloading the Store installer", report)?;
    let folder = unpack(&archive, "xodus-unpacked")?;
    if !has_data(&folder.join("xodus-cli")) {
        return Err("The Store installer download is incomplete".into());
    }
    fs::write(folder.join(".rev"), XODUS_REVISION).map_err(|error| error.to_string())?;
    fs::set_permissions(folder.join("xodus-cli"), fs::Permissions::from_mode(0o700)).map_err(|error| error.to_string())?;
    replace(&folder, &paths::root().join("xodus"))?;
    let _ = fs::remove_file(archive);
    Ok(())
}
fn patch_runtime() -> Result<(), String> {
    let path = paths::proton().join("files/lib/wine/x86_64-windows/xgameruntime.dll");
    let mut content = fs::read(&path).map_err(|error| error.to_string())?;
    let site = CERTIFICATE_JUMP..CERTIFICATE_JUMP + JUMP_BEFORE.len();
    if content.get(site.clone()) != Some(&JUMP_BEFORE) || download::hash(&path).as_deref() != Some(RUNTIME_HASH) {
        return Ok(());
    }
    content[site].copy_from_slice(&JUMP_AFTER);
    paths::write_private(&path, &content, 0o644)
}
pub fn ensure(report: Report) -> Result<(), String> {
    paths::prepare()?;
    if !proton_ready() {
        install_proton(report)?;
    }
    if !umu_ready() {
        install_umu(report)?;
    }
    if !xodus_ready() {
        install_xodus(report)?;
    }
    patch_runtime()
}
