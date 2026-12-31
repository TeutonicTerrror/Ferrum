// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use std::env;
use std::fs;
use std::io::Write;
use std::os::unix::fs::{DirBuilderExt, OpenOptionsExt};
use std::path::{Path, PathBuf};
pub fn home() -> PathBuf {
    env::var_os("HOME").map(PathBuf::from).unwrap_or_else(|| PathBuf::from("/"))
}
pub fn data() -> PathBuf {
    let base = env::var_os("XDG_DATA_HOME").map(PathBuf::from).filter(|path| path.is_absolute());
    base.unwrap_or_else(|| home().join(".local/share"))
}
pub fn root() -> PathBuf {
    data().join("Ferrum")
}
pub fn proton() -> PathBuf {
    root().join("proton/GDK-Proton-xuser")
}
pub fn umu() -> PathBuf {
    root().join("umu/umu-run")
}
pub fn xodus() -> PathBuf {
    root().join("xodus/xodus-cli")
}
pub fn xodus_home() -> PathBuf {
    env::var_os("FERRUM_XODUS_HOME").map(PathBuf::from).unwrap_or_else(|| root().join("xodus-home"))
}
pub fn prefix() -> PathBuf {
    root().join("compatdata/pfx")
}
pub fn users() -> PathBuf {
    prefix().join("drive_c/users/steamuser/AppData/Roaming/Minecraft Bedrock/Users")
}
pub fn games() -> PathBuf {
    root().join("games")
}
pub fn game(version: &str) -> PathBuf {
    games().join(version)
}
pub fn cache(name: &str) -> PathBuf {
    root().join("cache").join(name)
}
pub fn log(name: &str) -> PathBuf {
    root().join("logs").join(name)
}
pub fn client(name: &str) -> PathBuf {
    root().join("client").join(name)
}
pub fn run(name: &str) -> PathBuf {
    root().join("run").join(name)
}
pub fn account(name: &str) -> PathBuf {
    root().join("account").join(name)
}
pub fn prepare() -> Result<(), String> {
    let mut builder = fs::DirBuilder::new();
    builder.recursive(true).mode(0o700);
    for name in ["", "proton", "umu", "xodus", "xodus-home", "compatdata", "games", "cache", "logs", "client", "run", "account", "graphics-cache", "steamcompat"] {
        builder.create(root().join(name)).map_err(|error| format!("Could not create Ferrum's data folder: {error}"))?;
    }
    Ok(())
}
pub fn windows(path: &Path) -> String {
    format!("Z:{}", path.display().to_string().replace('/', "\\"))
}
pub fn write_private(path: &Path, content: &[u8], mode: u32) -> Result<(), String> {
    let pending = path.with_extension("pending");
    let result = (|| {
        let _ = fs::remove_file(&pending);
        let mut file = fs::OpenOptions::new().write(true).create_new(true).mode(mode).open(&pending)?;
        file.write_all(content)?;
        file.sync_all()?;
        fs::rename(&pending, path)
    })();
    result.map_err(|error| format!("Could not write {}: {error}", path.display()))
}
pub fn write_if_changed(path: &Path, content: &[u8], mode: u32) -> Result<(), String> {
    if fs::read(path).is_ok_and(|current| current == content) {
        return Ok(());
    }
    write_private(path, content, mode)
}
