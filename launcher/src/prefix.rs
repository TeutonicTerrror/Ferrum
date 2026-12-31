// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::download::{self, Report};
use crate::engine;
use crate::paths;
use crate::process;
use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::Duration;
const SETUP: u32 = 1;
const DEPENDENCIES: &str = "https://github.com/minecraft-linux/mcpelauncher-gdk-dependencies/releases/download/v0.0.0";
const LIBRARIES: [(&str, &str); 2] = [
    ("libHttpClient.GDK.dll", "718f0c6842c8e35d7cac5c18ec025404c83be03ec035f0d3904e70d6508b9e24"),
    ("XCurl.dll", "28443194e9860733f24294219bcb45226677636f9721d4bf145094d977f7161f"),
];
const CERTIFICATES: &str = "https://curl.se/ca/cacert.pem";
const REGISTRY: &str = r#"[HKEY_LOCAL_MACHINE\Software\Microsoft\Windows NT\CurrentVersion\OEM]
"ConsoleMode"=dword:00000008

[HKEY_LOCAL_MACHINE\Software\Microsoft\WindowsRuntime\ActivatableClassId\Microsoft.Windows.Storage.Pickers.FileOpenPicker]
"DllPath"="C:\\windows\\system32\\windows.storage.dll"

[HKEY_LOCAL_MACHINE\Software\Microsoft\WindowsRuntime\ActivatableClassId\Windows.Storage.Pickers.FileSavePicker]
"DllPath"="C:\\windows\\system32\\windows.storage.dll"

[HKEY_LOCAL_MACHINE\Software\Microsoft\Windows\CurrentVersion\Internet Settings\WinHttp]
"DefaultSecureProtocols"=dword:000009a0

[HKEY_LOCAL_MACHINE\Software\Microsoft\SchannelTLS\Protocols\TLS 1.3\Client]
"DisabledByDefault"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Microsoft\GameInput]
"RedistDir"="C:\\Program Files\\Microsoft GameInput\\x64"

[HKEY_LOCAL_MACHINE\Software\Wow6432Node\Microsoft\GameInput]
"RedistDir"="C:\\Program Files\\Microsoft GameInput\\x64"
"#;
fn valid() -> bool {
    ["system.reg", "user.reg"].iter().all(|name| {
        let mut start = [0u8; 22];
        fs::File::open(paths::prefix().join(name)).is_ok_and(|mut file| file.read_exact(&mut start).is_ok() && &start == b"WINE REGISTRY Version ")
    })
}
fn marker() -> PathBuf {
    paths::prefix().join(".ferrum-prefix")
}
fn expected() -> String {
    format!("{SETUP}|{}", engine::REVISION)
}
pub fn ready() -> bool {
    valid() && fs::read_to_string(marker()).is_ok_and(|text| text == expected())
}
pub fn environment(command: &mut Command) -> &mut Command {
    command.envs([("PROTON_VERB", "run"), ("UMU_RUNTIME_UPDATE", "0"), ("PROTON_USE_WOW64", "1"), ("GAMEID", "umu-default")]);
    command.env("PROTONPATH", paths::proton()).env("WINEPREFIX", paths::prefix()).env("STEAM_COMPAT_CLIENT_INSTALL_PATH", paths::root().join("steamcompat")).env("UMU_FOLDERS_PATH", paths::root())
}
fn headless(command: &mut Command) -> &mut Command {
    command.env_remove("DISPLAY").env_remove("WAYLAND_DISPLAY").env_remove("XAUTHORITY").env("SDL_VIDEODRIVER", "dummy").env("WINEDEBUG", "-all")
}
fn wineserver(argument: &str) {
    let mut command = Command::new(paths::proton().join("files/bin-wow64/wineserver"));
    command.arg(argument).env("WINEPREFIX", paths::prefix());
    let _ = process::run(process::logged(&mut command, "prefix.log"), Duration::from_secs(60), "Closing Wine");
}
pub fn stop() {
    wineserver("-k");
    wineserver("-w");
}
fn wine(arguments: &[&str], limit: Duration) -> Result<(), String> {
    let mut command = Command::new(paths::proton().join("files/bin/wine"));
    command.args(arguments).env("WINEPREFIX", paths::prefix()).env("WINEDLLOVERRIDES", "winemenubuilder.exe=d");
    let code = process::run(process::logged(headless(&mut command), "prefix.log"), limit, "Preparing Wine")?;
    wineserver("-w");
    if code == 0 { Ok(()) } else { Err(format!("Preparing Wine failed with code {code}. See {}", paths::log("prefix.log").display())) }
}
pub fn registry(entries: &str) -> Result<(), String> {
    let file = paths::run("setup.reg");
    paths::write_private(&file, format!("Windows Registry Editor Version 5.00\n\n{entries}").replace('\n', "\r\n").as_bytes(), 0o600)?;
    let result = wine(&["reg", "import", &paths::windows(&file)], Duration::from_secs(120));
    let _ = fs::remove_file(file);
    result
}
fn create() -> Result<(), String> {
    let system = paths::prefix().join("drive_c/windows/system32");
    let runtime = paths::root().join("umu/steamrt3").exists();
    let limit = Duration::from_secs(if runtime { 480 } else { 1800 });
    fs::create_dir_all(&system).map_err(|error| error.to_string())?;
    fs::copy(paths::proton().join("files/lib/wine/x86_64-windows/cryptbase.dll"), system.join("cryptbase.dll")).map_err(|error| error.to_string())?;
    let mut command = Command::new("python3");
    command.arg(paths::umu()).args(["wineboot", "-u"]).env("WINEDLLOVERRIDES", "cryptbase=n,b;winevulkan=;dxgi=;d3d11=;d3d12=");
    process::run(process::logged(headless(environment(&mut command)), "prefix.log"), limit, "Creating the Windows environment")?;
    if valid() { Ok(()) } else { Err(format!("The Windows environment could not be created. See {}", paths::log("prefix.log").display())) }
}
fn refresh() -> Result<(), String> {
    for (source, target) in [("x86_64-windows", "system32"), ("i386-windows", "syswow64")] {
        let from = paths::proton().join("files/lib/wine").join(source);
        let to = paths::prefix().join("drive_c/windows").join(target);
        for entry in fs::read_dir(from).into_iter().flatten().flatten().filter(|entry| entry.path().is_file() && to.exists()) {
            fs::copy(entry.path(), to.join(entry.file_name())).map_err(|error| error.to_string())?;
        }
    }
    Ok(())
}
pub fn ensure(report: Report) -> Result<(), String> {
    if ready() {
        return Ok(());
    }
    report("Setting up Windows support", 0.0);
    if valid() {
        refresh()?;
    } else {
        create()?;
    }
    wineserver("-w");
    registry(REGISTRY)?;
    paths::write_private(&marker(), expected().as_bytes(), 0o600)
}
fn certificates(game: &Path) -> Result<(), String> {
    let source = paths::cache("cacert.pem");
    if !source.exists() {
        download::file(CERTIFICATES, &source, None, "Downloading certificates", &|_, _| {})?;
    }
    let content = fs::read(&source).map_err(|error| error.to_string())?;
    for folder in [game.to_path_buf(), paths::games()] {
        let target = folder.join("etc/ssl/certs");
        fs::create_dir_all(&target).map_err(|error| error.to_string())?;
        paths::write_if_changed(&target.join("ca-bundle.crt"), &content, 0o644)?;
    }
    Ok(())
}
fn libraries(game: &Path) -> Result<(), String> {
    for (name, hash) in LIBRARIES {
        let source = paths::cache(&format!("gdkdeps-{name}"));
        let target = game.join(name);
        let original = game.join(format!("{name}.ferrum-original"));
        if download::hash(&target).as_deref() == Some(hash) {
            continue;
        }
        download::file(&format!("{DEPENDENCIES}/{name}"), &source, Some(hash), "Downloading network support", &|_, _| {})?;
        if target.exists() && !original.exists() {
            fs::rename(&target, &original).map_err(|error| error.to_string())?;
        }
        fs::copy(&source, &target).map_err(|error| error.to_string())?;
    }
    Ok(())
}
fn game_input(game: &Path) -> Result<(), String> {
    let installer = game.join("Installers/GameInputRedist.msi");
    let library = paths::prefix().join("drive_c/Program Files/Microsoft GameInput/x64/GameInputRedist.dll");
    if library.exists() || !installer.exists() {
        return Ok(());
    }
    wine(&["msiexec", "/i", &paths::windows(&installer), "/qn"], Duration::from_secs(180))
}
pub fn prepare_game(game: &Path) -> Result<(), String> {
    certificates(game)?;
    libraries(game)?;
    game_input(game)
}
