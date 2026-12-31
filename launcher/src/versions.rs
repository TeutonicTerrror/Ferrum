// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::account;
use crate::download::{self, Report};
use crate::paths;
use crate::process;
use serde_json::Value;
use std::fs;
use std::io::Read;
use std::os::unix::process::CommandExt;
use std::path::Path;
use std::process::{Command, Stdio};
use std::sync::mpsc;
use std::time::{Duration, Instant, SystemTime};
pub const SUPPORTED: &str = "1.26.71";
const LIST: &str = "https://raw.githubusercontent.com/MinecraftBedrockArchiver/GdkLinks/master/urls.json";
const PRODUCT: &str = "7792d9ce-355a-493c-afbd-768f4a77c3b0";
const PACKAGE: &str = ".xodus-streaming.msixvc";
const INCOMPLETE: &str = ".ferrum-installing";
#[derive(Clone, Debug, PartialEq)]
pub struct Version {
    pub name: String,
    pub urls: Vec<String>,
}
fn trusted(url: &str) -> bool {
    let Some(rest) = url.strip_prefix("https://").or_else(|| url.strip_prefix("http://")) else { return false };
    let Some((host, path)) = rest.split_once('/') else { return false };
    let host = host.to_lowercase();
    let plain = !url.chars().any(|character| character.is_whitespace() || character.is_control());
    plain && host.ends_with(".xboxlive.com") && path.to_lowercase().ends_with(".msixvc") && path.split('/').any(|part| part.eq_ignore_ascii_case(PRODUCT))
}
pub fn parse(text: &str) -> Vec<Version> {
    let document: Value = serde_json::from_str(text).unwrap_or_default();
    let mut found: Vec<(Vec<u32>, Version)> = Vec::new();
    for (name, urls) in document["release"].as_object().into_iter().flatten() {
        let numbers: Vec<u32> = name.split('.').filter_map(|part| part.parse().ok()).collect();
        let urls: Vec<String> = urls.as_array().into_iter().flatten().filter_map(|url| url.as_str()).filter(|url| trusted(url)).map(String::from).collect();
        if numbers.len() == 4 && name.split('.').count() == 4 && !urls.is_empty() {
            found.push((numbers.clone(), Version { name: format!("{}.{}.{}", numbers[0], numbers[1], numbers[2]), urls }));
        }
    }
    found.sort_by(|left, right| right.0.cmp(&left.0));
    found.dedup_by(|left, right| left.1.name == right.1.name);
    found.into_iter().map(|(_, version)| version).collect()
}
pub fn list() -> Result<Vec<Version>, String> {
    let cached = paths::cache("versions.json");
    let previous = fs::read_to_string(&cached).map(|text| parse(&text)).unwrap_or_default();
    let age = fs::metadata(&cached).and_then(|details| details.modified()).ok().and_then(|time| SystemTime::now().duration_since(time).ok());
    if !previous.is_empty() && age.is_some_and(|age| age < Duration::from_secs(43200)) {
        return Ok(previous);
    }
    match download::text(LIST) {
        Ok(text) if !parse(&text).is_empty() => {
            paths::write_private(&cached, text.as_bytes(), 0o600)?;
            Ok(parse(&text))
        }
        _ if !previous.is_empty() => Ok(previous),
        Ok(_) => Err("The version list is empty".into()),
        Err(error) => Err(format!("Could not load the version list. Check your connection. {error}")),
    }
}
pub fn installed(name: &str) -> bool {
    let folder = paths::game(name);
    let present = |file: &str| fs::metadata(folder.join(file)).is_ok_and(|details| details.len() > 0);
    !folder.join(INCOMPLETE).exists() && ["Minecraft.Windows.exe", "appxmanifest.xml", PACKAGE].iter().all(|file| present(file))
}
fn plain(text: &str) -> String {
    let mut result = String::new();
    let mut escaped = false;
    for character in text.chars() {
        if escaped {
            escaped = !character.is_ascii_alphabetic();
        } else if character == '\u{1b}' {
            escaped = true;
        } else if !character.is_control() {
            result.push(character);
        }
    }
    result
}
fn amount(number: &str, unit: &str) -> Option<f64> {
    let scale = ["B", "KiB", "MiB", "GiB", "TiB"].iter().position(|name| *name == unit)?;
    Some(number.parse::<f64>().ok()? * 1024f64.powi(scale as i32))
}
pub fn progress(line: &str) -> Option<f32> {
    let mut spaced = String::new();
    let mut digit = false;
    for character in plain(line).chars() {
        if character == '/' || (digit && character.is_ascii_alphabetic()) {
            spaced.push(' ');
        }
        spaced.push(character);
        if character == '/' {
            spaced.push(' ');
        }
        digit = character.is_ascii_digit();
    }
    let words: Vec<&str> = spaced.split_whitespace().collect();
    let slash = words.iter().position(|word| *word == "/")?;
    if slash < 3 || !["Initializing", "Downloading", "Downloading ntfs..."].contains(&words[..slash - 2].join(" ").as_str()) {
        return None;
    }
    let done = amount(words[slash - 2], words[slash - 1])?;
    let total = amount(words.get(slash + 1)?, words.get(slash + 2)?)?;
    (total > 0.0).then(|| (done / total).min(1.0) as f32)
}
fn explain(line: &str) -> Option<&'static str> {
    let text = line.to_lowercase();
    let has = |parts: &[&str]| parts.iter().any(|part| text.contains(part));
    if has(&["device group is full"]) {
        return Some("Your Microsoft account has reached its limit of ten download devices. Remove one at account.microsoft.com/devices/content, then try again.");
    }
    if has(&["package was not found", "is it owned by the user", "not entitled to this content"]) {
        return Some("This Microsoft account does not own Minecraft for Windows.");
    }
    if has(&["unable to initialize credentials", "invalid sts token", "no user token", "not logged in", "didn't log in", "http 401"]) {
        return Some("Your Microsoft sign-in has expired. Sign in again.");
    }
    if has(&["not enough free disk space", "no space left on device", "disk quota exceeded"]) {
        return Some("There is not enough free disk space for Minecraft.");
    }
    None
}
fn stream(url: &str, folder: &Path, report: Report) -> Result<(), (bool, String)> {
    let mut command = Command::new("script");
    command.args(["-qec", "stty cols 120 rows 24 2>/dev/null; exec \"$FERRUM_TOOL\" streaming \"$FERRUM_SOURCE\" \"$FERRUM_TARGET\"", "/dev/null"]);
    account::environment(&mut command).env("SHELL", "/bin/sh").env("TERM", "xterm-256color").env("FERRUM_TOOL", paths::xodus()).env("FERRUM_SOURCE", url).env("FERRUM_TARGET", folder);
    command.stdin(Stdio::null()).stdout(Stdio::piped()).stderr(process::log("install.log")).process_group(0);
    let mut child = command.spawn().map_err(|error| (true, format!("The download could not start: {error}")))?;
    let mut output = child.stdout.take().ok_or((true, String::from("The download could not start")))?;
    let (sender, lines) = mpsc::channel::<String>();
    std::thread::spawn(move || {
        let mut buffer = [0u8; 8192];
        let mut line = Vec::new();
        while let Ok(count) = output.read(&mut buffer) {
            if count == 0 {
                break;
            }
            for byte in &buffer[..count] {
                if *byte != b'\r' && *byte != b'\n' {
                    line.push(*byte);
                } else if !line.is_empty() {
                    let _ = sender.send(String::from_utf8_lossy(&line).into_owned());
                    line.clear();
                }
            }
        }
    });
    let mut last = Instant::now();
    let mut best = -1.0;
    let mut failure = String::from("The download stopped before it finished");
    loop {
        match lines.recv_timeout(Duration::from_secs(2)) {
            Ok(line) => {
                if let Some(value) = progress(&line) {
                    if value != best {
                        best = value;
                        last = Instant::now();
                        report("Downloading Minecraft", value);
                    }
                } else if let Some(reason) = explain(&line) {
                    process::signal_group(&child, "-TERM");
                    let _ = child.wait();
                    return Err((true, reason.into()));
                } else if line.to_lowercase().contains("error") {
                    failure = plain(&line).split("http").next().unwrap_or_default().trim().to_string();
                }
            }
            Err(mpsc::RecvTimeoutError::Disconnected) => break,
            Err(mpsc::RecvTimeoutError::Timeout) => {}
        }
        if last.elapsed() > Duration::from_secs(180) {
            process::signal_group(&child, "-TERM");
            let _ = child.wait();
            return Err((false, "The download made no progress for three minutes".into()));
        }
    }
    let code = process::wait(&mut child, Duration::from_secs(30));
    if code == Some(0) { Ok(()) } else { Err((false, failure)) }
}
pub fn install(version: &Version, report: Report) -> Result<(), String> {
    let folder = paths::game(&version.name);
    let mut failure = String::from("The download failed");
    if installed(&version.name) {
        return Ok(());
    }
    if !account::microsoft() {
        return Err("Sign in with Microsoft first".into());
    }
    fs::create_dir_all(&folder).map_err(|error| error.to_string())?;
    fs::write(folder.join(INCOMPLETE), "").map_err(|error| error.to_string())?;
    report("Downloading Minecraft", 0.0);
    for url in &version.urls {
        let _ = fs::remove_file(folder.join(PACKAGE));
        match stream(url, &folder, report) {
            Ok(()) => {
                fs::remove_file(folder.join(INCOMPLETE)).map_err(|error| error.to_string())?;
                if installed(&version.name) {
                    return Ok(());
                }
                fs::write(folder.join(INCOMPLETE), "").map_err(|error| error.to_string())?;
            }
            Err((true, reason)) => return Err(reason),
            Err((false, reason)) => failure = reason,
        }
    }
    Err(format!("{failure}. See {}", paths::log("install.log").display()))
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn reads_overall_progress_only() {
        assert_eq!(progress("\u{1b}[2KDownloading  512.00 MiB/1.00 GiB [###] 50%"), Some(0.5));
        assert_eq!(progress("Initializing 1.00 GiB / 1.00 GiB"), Some(1.0));
        assert_eq!(progress("Downloading data/file.png 1 MiB/2 MiB"), None);
        assert_eq!(progress("nothing here"), None);
    }
    #[test]
    fn keeps_only_official_downloads_newest_first() {
        let good = format!("http://assets1.xboxlive.com/1/{PRODUCT}/a.msixvc");
        let text = format!(r#"{{"release":{{"1.26.9.1":["{good}"],"1.26.71.1":["{good}","https://example.com/{PRODUCT}/a.msixvc"],"odd":["{good}"]}}}}"#);
        let list = parse(&text);
        assert_eq!(list.iter().map(|version| version.name.as_str()).collect::<Vec<_>>(), ["1.26.71", "1.26.9"]);
        assert_eq!(list[0].urls, [good]);
    }
    #[test]
    fn explains_known_failures() {
        assert!(explain("Error: device group is full").is_some_and(|text| text.contains("ten")));
        assert!(explain("all good").is_none());
    }
}
