// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::paths;
use crate::process;
use std::env;
use std::fs;
use std::path::Path;
use std::process::Command;
use std::time::Duration;
fn contains(content: &[u8], wanted: &[u8]) -> bool {
    content.windows(wanted.len()).any(|part| part == wanted)
}
pub fn microsoft() -> bool {
    fs::read(paths::xodus_home().join(".xodus-keyring.ron")).is_ok_and(|content| contains(&content, b"\"user-tokens\"") && contains(&content, b"\"user-DA\""))
}
pub fn environment(command: &mut Command) -> &mut Command {
    let home = paths::xodus_home();
    command.env("XDG_DATA_HOME", home.join(".local/share")).env("XDG_CACHE_HOME", home.join(".cache")).env("XDG_STATE_HOME", home.join(".local/state")).env("HOME", home)
}
fn forget_window() {
    for folder in [".local/share", ".cache", ".local/state"] {
        let _ = fs::remove_dir_all(paths::xodus_home().join(folder).join("xodus-cli"));
    }
}
pub fn sign_in() -> Result<(), String> {
    let mut command = Command::new(paths::xodus());
    environment(command.arg("login"));
    if Path::new("/proc/driver/nvidia/version").exists() {
        if env::var_os("WEBKIT_DISABLE_DMABUF_RENDERER").is_none() {
            command.env("WEBKIT_DISABLE_DMABUF_RENDERER", "1");
        }
        if env::var_os("GDK_BACKEND").is_none() && env::var_os("DISPLAY").is_some() {
            command.env("GDK_BACKEND", "x11");
        }
    }
    forget_window();
    process::run(process::logged(&mut command, "account.log"), Duration::from_secs(300), "Microsoft sign-in")?;
    if microsoft() { Ok(()) } else { Err("Microsoft sign-in was not finished".into()) }
}
pub fn sign_out() -> Result<(), String> {
    let mut command = Command::new(paths::xodus());
    environment(command.arg("logout"));
    process::run(process::logged(&mut command, "account.log"), Duration::from_secs(60), "Microsoft sign-out")?;
    forget_window();
    if microsoft() { Err("Microsoft sign-out did not finish. Try again".into()) } else { Ok(()) }
}
