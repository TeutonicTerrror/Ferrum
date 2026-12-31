// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use sha2::{Digest, Sha256};
use std::fs::File;
use std::io::{Read, Write};
use std::path::Path;
use std::time::Duration;
pub type Report<'a> = &'a (dyn Fn(&str, f32) + Sync);
pub fn agent(limit: Duration) -> ureq::Agent {
    ureq::Agent::config_builder().http_status_as_error(false).timeout_connect(Some(Duration::from_secs(15))).timeout_recv_response(Some(limit)).user_agent("Ferrum").build().new_agent()
}
pub fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|byte| format!("{byte:02x}")).collect()
}
pub fn hash(path: &Path) -> Option<String> {
    let mut file = File::open(path).ok()?;
    let mut digest = Sha256::new();
    let mut buffer = vec![0u8; 1 << 20];
    loop {
        match file.read(&mut buffer).ok()? {
            0 => return Some(hex(&digest.finalize())),
            count => digest.update(&buffer[..count]),
        }
    }
}
pub fn text(url: &str) -> Result<String, String> {
    let mut response = agent(Duration::from_secs(20)).get(url).call().map_err(|error| error.to_string())?;
    if !response.status().is_success() {
        return Err(format!("The server answered {}", response.status()));
    }
    response.body_mut().read_to_string().map_err(|error| error.to_string())
}
pub fn file(url: &str, target: &Path, expected: Option<&str>, label: &str, report: Report) -> Result<(), String> {
    let pending = target.with_extension("part");
    let mut digest = Sha256::new();
    let mut buffer = vec![0u8; 1 << 18];
    let mut done = 0u64;
    if expected.is_some() && hash(target).as_deref() == expected {
        return Ok(());
    }
    report(label, 0.0);
    let response = agent(Duration::from_secs(30)).get(url).call().map_err(|error| format!("{label} failed: {error}"))?;
    if !response.status().is_success() {
        return Err(format!("{label} failed: the server answered {}", response.status()));
    }
    let total = response.headers().get("content-length").and_then(|value| value.to_str().ok()?.parse::<u64>().ok()).unwrap_or(0);
    let mut body = response.into_body().into_reader();
    let mut output = File::create(&pending).map_err(|error| error.to_string())?;
    loop {
        let count = body.read(&mut buffer).map_err(|error| format!("{label} was interrupted: {error}"))?;
        if count == 0 {
            break;
        }
        output.write_all(&buffer[..count]).map_err(|error| format!("Could not save the download: {error}"))?;
        digest.update(&buffer[..count]);
        done += count as u64;
        report(label, if total > 0 { done as f32 / total as f32 } else { 0.0 });
    }
    let actual = hex(&digest.finalize());
    if expected.is_some_and(|value| value != actual) {
        let _ = std::fs::remove_file(&pending);
        return Err(format!("{label} failed: the file does not match its expected fingerprint"));
    }
    std::fs::rename(&pending, target).map_err(|error| error.to_string())
}
