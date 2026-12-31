// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::account;
use crate::download::Report;
use crate::engine;
use crate::paths;
use crate::prefix;
use crate::process;
use crate::versions;
use crate::xbox;
use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::thread::sleep;
use std::time::{Duration, Instant};
const CLIENT: &[u8] = include_bytes!(concat!(env!("FERRUM_BUILD"), "/ferrum.dll"));
const INJECTOR: &[u8] = include_bytes!(concat!(env!("FERRUM_BUILD"), "/ferrum-injector.exe"));
const BLOCKER: &[u8] = include_bytes!(concat!(env!("FERRUM_BUILD"), "/d3d12.dll"));
const BLOCKER_MARK: &[u8] = b"FerrumBlocker";
const STAGE: &str = include_str!("stage.sh");
const OVERRIDES: &str = "cryptbase=n,b;vrclient=;vrclient_x64=;openvr_api=;wineopenxr=;amd_ags_x64=;gameinput=d";
fn locked(name: &str) -> bool {
    fs::read_dir(paths::users()).into_iter().flatten().flatten().any(|entry| entry.path().join("games/com.mojang/minecraftpe").join(name).exists())
}
fn install_client() -> Result<(), String> {
    paths::write_if_changed(&paths::client("cubiomes-LICENSE.txt"), include_bytes!(env!("CUBIOMES_LICENSE")), 0o600)?;
    paths::write_if_changed(&paths::client("ferrum.dll"), CLIENT, 0o600)?;
    paths::write_if_changed(&paths::client("ferrum-injector.exe"), INJECTOR, 0o600)?;
    paths::write_if_changed(&paths::run("stage.sh"), STAGE.as_bytes(), 0o700)
}
fn retire_overrides() -> Result<(), String> {
    const LEGACY: [&str; 4] = ["5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d01", "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d03", "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d05", "5c1b0d5e-6f0a-4d0e-9a53-2f5b8a7c1d07"];
    for entry in fs::read_dir(paths::users()).into_iter().flatten().flatten() {
        let file = entry.path().join("games/com.mojang/minecraftpe/global_resource_packs.json");
        let Ok(bytes) = fs::read(&file) else { continue };
        let Ok(serde_json::Value::Array(mut list)) = serde_json::from_slice(&bytes) else { continue };
        let before = list.len();
        list.retain(|value| !value["pack_id"].as_str().is_some_and(|id| LEGACY.contains(&id)));
        if list.len() != before {
            paths::write_private(&file, serde_json::Value::Array(list).to_string().as_bytes(), 0o644)?;
        }
    }
    Ok(())
}
fn choose_graphics(game: &Path) -> Result<(), String> {
    let config = fs::read_to_string(paths::client("ferrum.conf")).unwrap_or_default();
    let file = game.join("d3d12.dll");
    if config.lines().find_map(|line| line.strip_prefix("directx_11.enabled=")).is_none_or(|value| value.trim() != "0") {
        return paths::write_if_changed(&file, BLOCKER, 0o600);
    }
    if fs::read(&file).is_ok_and(|bytes| bytes.windows(BLOCKER_MARK.len()).any(|part| part == BLOCKER_MARK)) {
        fs::remove_file(&file).map_err(|error| error.to_string())?;
    }
    Ok(())
}
fn start(game: &Path, session: Option<&xbox::Session>) -> Result<Child, String> {
    let mut command = Command::new(paths::xodus());
    command.arg("run").arg(game).arg(paths::run("stage.sh")).current_dir(game);
    prefix::environment(&mut command);
    command.env("FERRUM_HOME", paths::home()).env("FERRUM_UMU", paths::umu());
    for name in ["DATA", "CACHE", "STATE"] {
        if let Some(value) = env::var_os(format!("XDG_{name}_HOME")) {
            command.env(format!("FERRUM_XDG_{name}_HOME"), value);
        }
    }
    account::environment(&mut command);
    command.env("WINEDLLOVERRIDES", OVERRIDES).env("WINEDEBUG", "-all").env("PROTON_ENABLE_WAYLAND", "0").env("PROTON_PREFER_SDL", "1");
    command.env("VKD3D_CONFIG", "force_raw_va_cbv,nodxr").env("VKD3D_DEBUG", "info").env("DXVK_LOG_LEVEL", "info").env("VKD3D_SHADER_CACHE_PATH", paths::root().join("graphics-cache")).env("DXVK_SHADER_CACHE_PATH", paths::root().join("graphics-cache"));
    for name in ["BOOTSTRAP_INITIALIZE_SHOWUI", "BOOTSTRAP_INITIALIZE_FAILFAST", "DEPLOYMENT_INITIALIZE_ONERRORSHOWUI"] {
        command.env(format!("MICROSOFT_WINDOWSAPPRUNTIME_{name}"), "0");
    }
    if env::var_os("WAYLAND_DISPLAY").is_some() {
        command.env("WINE_DISABLE_VULKAN_OPWR", "1");
    }
    command.env_remove("WINEGDK_PREAUTH_DEVICE");
    if let Some(session) = session {
        command.env("WINEGDK_PREAUTH_DEVICE", paths::windows(&session.file));
    }
    process::logged(&mut command, "minecraft.log").stdout(process::fresh_log("minecraft.log"));
    command.spawn().map_err(|error| format!("Minecraft could not start: {error}"))
}
fn failure() -> String {
    let text = fs::read(paths::log("minecraft.log")).map(|bytes| String::from_utf8_lossy(&bytes).to_lowercase()).unwrap_or_default();
    if text.contains("device group is full") {
        return "Your Microsoft account has reached its limit of ten download devices. Remove one at account.microsoft.com/devices/content".into();
    }
    if text.contains("no user token") || text.contains("not logged in") || text.contains("http 401") {
        return "Your Microsoft sign-in has expired. Sign in again".into();
    }
    format!("Minecraft closed before it finished starting. See {}", paths::log("minecraft.log").display())
}
fn has_window() -> bool {
    let bytes = fs::read(paths::log("minecraft.log")).unwrap_or_default();
    String::from_utf8_lossy(&bytes).lines().filter_map(|line| line.split_once("Creating swapchain (")?.1.split(' ').next()?.parse::<u32>().ok()).any(|width| width > 100)
}
fn wait_for_game(child: &mut Child) -> Result<u32, String> {
    let started = Instant::now();
    let mut exited: Option<Instant> = None;
    while started.elapsed() < Duration::from_secs(120) {
        if let Some(id) = process::game() {
            return Ok(id);
        }
        if exited.is_none() && !matches!(child.try_wait(), Ok(None)) {
            exited = Some(Instant::now());
        }
        if exited.is_some_and(|time| time.elapsed() > Duration::from_secs(3)) {
            return Err(failure());
        }
        sleep(Duration::from_millis(100));
    }
    process::signal_group(child, "-TERM");
    Err("Minecraft took too long to start".into())
}
fn wait_for_menu(id: u32) -> Result<(), String> {
    let started = Instant::now();
    let mut menu = false;
    let mut busy: Option<Instant> = None;
    let mut window: Option<Instant> = None;
    let mut checked = Instant::now();
    while started.elapsed() < Duration::from_secs(120) {
        let loading = locked("menu_load_lock");
        menu |= loading;
        if loading || locked("resource_init_lock") {
            busy = Some(Instant::now());
        } else if busy.is_some_and(|time| menu || time.elapsed() > Duration::from_secs(1)) {
            return Ok(());
        }
        if window.is_none() && checked.elapsed() > Duration::from_millis(500) {
            checked = Instant::now();
            window = has_window().then(Instant::now);
        }
        if busy.is_none() && window.is_some_and(|time| time.elapsed() > Duration::from_secs(30)) {
            return Ok(());
        }
        if !process::alive(id) {
            return Err(failure());
        }
        sleep(Duration::from_millis(10));
    }
    Ok(())
}
fn inject(id: u32) -> Result<(), String> {
    let started = Instant::now();
    loop {
        let mut command = Command::new(paths::proton().join("files/bin/wine"));
        command.arg(paths::client("ferrum-injector.exe")).arg("Minecraft.Windows.exe").arg(paths::windows(&paths::client("ferrum.dll")));
        command.env("WINEPREFIX", paths::prefix()).env("WINEESYNC", "1").env("WINEFSYNC", "1").env("WINEDEBUG", "-all");
        let code = process::run(process::logged(&mut command, "injector.log"), Duration::from_secs(25), "Loading Ferrum")?;
        if code == 0 {
            return Ok(());
        }
        if !process::alive(id) {
            return Err(failure());
        }
        if ![3, 4, 6].contains(&code) || started.elapsed() > Duration::from_secs(5) {
            return Err(format!("Ferrum could not be loaded into Minecraft (code {code})"));
        }
        sleep(Duration::from_millis(200));
    }
}
pub struct Started {
    pub process: u32,
    pub notes: Vec<String>,
}
pub fn launch(version: &str, report: Report) -> Result<Started, String> {
    let game: PathBuf = paths::game(version);
    let mut notes = Vec::new();
    if process::game().is_some() {
        return Err("Minecraft is already running".into());
    }
    if !versions::installed(version) {
        return Err(format!("Minecraft {version} is not installed"));
    }
    if !account::microsoft() {
        return Err("Sign in with Microsoft first".into());
    }
    engine::ensure(report)?;
    if !process::prefix_processes().is_empty() {
        prefix::stop();
    }
    report("Preparing Minecraft", 0.0);
    install_client()?;
    prefix::ensure(report)?;
    prefix::prepare_game(&game)?;
    choose_graphics(&game)?;
    if let Err(error) = retire_overrides() {
        notes.push(error);
    }
    let session = if xbox::signed_in() {
        report("Connecting to Xbox Live", 0.0);
        xbox::refresh().map_err(|error| notes.push(error)).ok()
    } else {
        None
    };
    if let Some(session) = &session {
        prefix::registry(&format!("[HKEY_LOCAL_MACHINE\\Software\\Wine\\WineGDK]\n\"RefreshToken\"=\"{}\"\n", session.refresh.replace('\\', "\\\\").replace('"', "\\\"")))?;
    }
    report("Starting Minecraft", 0.0);
    let mut child = start(&game, session.as_ref())?;
    let id = wait_for_game(&mut child)?;
    std::thread::spawn(move || child.wait());
    report("Waiting for the main menu", 0.5);
    wait_for_menu(id)?;
    if version == versions::SUPPORTED {
        report("Loading Ferrum", 0.9);
        inject(id)?;
        if let Err(error) = crate::chunkbase::start(id) {
            notes.push(error);
        }
    } else {
        notes.push(format!("Minecraft {version} started without Ferrum, which supports {}", versions::SUPPORTED));
    }
    Ok(Started { process: id, notes })
}
pub fn stop() {
    prefix::stop();
}
pub fn requirements() -> Vec<&'static str> {
    let present = |name: &&str| !Command::new("sh").args(["-c", "command -v \"$0\"", name]).stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|status| status.success());
    ["python3", "tar", "script", "od", "dd"].into_iter().filter(|name| present(name)).collect()
}
