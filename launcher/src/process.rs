// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::paths;
use std::fs::{self, File, OpenOptions};
use std::os::unix::process::CommandExt;
use std::path::Path;
use std::process::{Child, Command, Stdio};
use std::thread::sleep;
use std::time::{Duration, Instant};
pub fn log(name: &str) -> Stdio {
    OpenOptions::new().create(true).append(true).open(paths::log(name)).map(Stdio::from).unwrap_or_else(|_| Stdio::null())
}
pub fn fresh_log(name: &str) -> Stdio {
    File::create(paths::log(name)).map(Stdio::from).unwrap_or_else(|_| Stdio::null())
}
pub fn logged<'a>(command: &'a mut Command, name: &str) -> &'a mut Command {
    command.stdin(Stdio::null()).stdout(log(name)).stderr(log(name)).process_group(0)
}
pub fn signal_group(child: &Child, signal: &str) {
    let _ = Command::new("kill").args([signal, "--", &format!("-{}", child.id())]).stderr(Stdio::null()).status();
}
pub fn wait(child: &mut Child, limit: Duration) -> Option<i32> {
    let started = Instant::now();
    loop {
        match child.try_wait() {
            Ok(Some(status)) => return Some(status.code().unwrap_or(-1)),
            Err(_) => return None,
            Ok(None) => {}
        }
        if started.elapsed() > limit {
            signal_group(child, "-TERM");
            sleep(Duration::from_secs(2));
            signal_group(child, "-KILL");
            let _ = child.wait();
            return None;
        }
        sleep(Duration::from_millis(50));
    }
}
pub fn run(command: &mut Command, limit: Duration, action: &str) -> Result<i32, String> {
    let mut child = command.spawn().map_err(|error| format!("{action} could not start: {error}"))?;
    wait(&mut child, limit).ok_or_else(|| format!("{action} took too long"))
}
fn belongs_to_prefix(process: &Path) -> bool {
    let wanted = [b"WINEPREFIX=", paths::prefix().as_os_str().as_encoded_bytes()].concat();
    fs::read(process.join("environ")).is_ok_and(|text| text.split(|byte| *byte == 0).any(|entry| entry.strip_prefix(wanted.as_slice()).is_some_and(|rest| rest.is_empty() || rest[0] == b'/')))
}
pub fn prefix_processes() -> Vec<(u32, String)> {
    let entries = fs::read_dir("/proc").into_iter().flatten().flatten();
    entries
        .filter_map(|entry| {
            let id = entry.file_name().to_str()?.parse::<u32>().ok()?;
            let line = fs::read(entry.path().join("cmdline")).ok()?;
            let first = line.split(|byte| *byte == 0).next()?;
            let name = String::from_utf8_lossy(first).replace('\\', "/");
            belongs_to_prefix(&entry.path()).then_some((id, name))
        })
        .collect()
}
pub fn game() -> Option<u32> {
    prefix_processes().into_iter().find(|(_, name)| name.to_lowercase().ends_with("/minecraft.windows.exe")).map(|(id, _)| id)
}
pub fn alive(id: u32) -> bool {
    fs::read_to_string(format!("/proc/{id}/stat")).is_ok_and(|text| text.rsplit(')').next().is_some_and(|rest| !rest.trim_start().starts_with(['Z', 'X'])))
}
