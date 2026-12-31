// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::{paths, process};
use std::collections::BTreeSet;
use std::ffi::c_int;
use std::fs;
use std::time::Duration;
unsafe extern "C" {
    fn ferrum_nearest(seed: u64, id: c_int, x: c_int, z: c_int, result: *mut c_int) -> c_int;
}
fn seed(data: &[u8]) -> Option<i64> {
    let tag = b"\x04\x0a\x00RandomSeed";
    let length = u32::from_le_bytes(data.get(4..8)?.try_into().ok()?) as usize;
    let payload = data.get(8..8 + length)?;
    let mut found = payload.windows(tag.len()).enumerate().filter(|(_, bytes)| *bytes == tag);
    let start = found.next()?.0 + tag.len();
    if found.next().is_some() {
        return None;
    }
    Some(i64::from_le_bytes(payload.get(start..start + 8)?.try_into().ok()?))
}
fn active_seed(pid: u32) -> Option<i64> {
    let users = paths::users().canonicalize().ok()?;
    let mut saves = BTreeSet::new();
    for entry in fs::read_dir(format!("/proc/{pid}/fd")).ok()?.flatten() {
        let Ok(path) = fs::read_link(entry.path()) else { continue };
        let Some(db) = path.parent() else { continue };
        if !db.ends_with("db") || !db.starts_with(&users) {
            continue;
        }
        let folder = db.parent()?;
        if folder.parent()?.ends_with("minecraftWorlds") {
            saves.insert(folder.to_path_buf());
        }
    }
    if saves.len() != 1 {
        return None;
    }
    let level = saves.first()?.join("level.dat");
    let info = level.symlink_metadata().ok()?;
    if !info.is_file() || info.len() > 16777216 {
        return None;
    }
    seed(&fs::read(level).ok()?)
}
fn target_dimension(id: usize) -> Option<&'static str> {
    match id {
        3..=5 => Some("nether"),
        13 => Some("end"),
        1..=12 | 14..=19 => Some("overworld"),
        _ => None,
    }
}
fn destination(source: &str, x: i64, z: i64, target: usize) -> Option<(&'static str, i64, i64)> {
    let dimension = target_dimension(target)?;
    match (source, dimension) {
        ("nether", "overworld") => Some((dimension, x.checked_mul(8)?, z.checked_mul(8)?)),
        ("overworld", "nether") => Some((dimension, x.div_euclid(8), z.div_euclid(8))),
        ("end", "end") | ("overworld", "overworld") | ("nether", "nether") => Some((dimension, x, z)),
        _ => None,
    }
}
fn targets(source: &str) -> Option<Vec<usize>> {
    match source {
        "overworld" | "nether" => Some((1..=19).filter(|id| *id != 13).collect()),
        "end" => Some(vec![13]),
        _ => None,
    }
}
fn nearest(seed: i64, id: usize, x: i32, z: i32) -> Option<(i32, Option<i32>, i32)> {
    let mut result = [0 as c_int; 3];
    let found = unsafe { ferrum_nearest(seed as u64, id as c_int, x, z, result.as_mut_ptr()) };
    if found == 0 {
        return None;
    }
    let y = (result[1] != i32::MIN).then_some(result[1]);
    Some((result[0], y, result[2]))
}
fn lookup(pid: u32, request: &str) {
    let Some((token, body)) = request.split_once(' ') else { return };
    let Ok(token) = token.parse::<u64>() else { return };
    let mut fields = body.split_whitespace();
    let Some(source) = fields.next() else { publish(token, "error", ""); return };
    let Some(Ok(x)) = fields.next().map(str::parse::<i32>) else { publish(token, "error", ""); return };
    let Some(Ok(z)) = fields.next().map(str::parse::<i32>) else { publish(token, "error", ""); return };
    let Some(value) = fields.next() else { publish(token, "error", ""); return };
    let Some(ids) = targets(source) else { publish(token, "error", ""); return };
    let seed = if value == "auto" { active_seed(pid) } else { value.parse::<i64>().ok() };
    let Some(seed) = seed else { publish(token, "seed", ""); return };
    let mut rows = Vec::new();
    for id in ids {
        let Some((_, px, pz)) = destination(source, x.into(), z.into(), id) else { continue };
        let (Ok(px), Ok(pz)) = (i32::try_from(px), i32::try_from(pz)) else { continue };
        let Some((fx, y, fz)) = nearest(seed, id, px, pz) else { continue };
        let dx = i64::from(fx) - i64::from(px);
        let dz = i64::from(fz) - i64::from(pz);
        rows.push((dx * dx + dz * dz, id, fx, y, fz));
    }
    rows.sort_unstable_by_key(|row| row.0);
    let mut content = String::new();
    for (_, id, fx, y, fz) in rows {
        let y = y.map_or_else(|| "-".to_string(), |value| value.to_string());
        content.push_str(&format!("{id} {fx} {y} {fz}\n"));
    }
    publish(token, "done", &content);
}
fn publish(token: u64, status: &str, results: &str) {
    let content = format!("{token} {status}\n{results}");
    let _ = paths::write_private(&paths::client("map.results"), content.as_bytes(), 0o600);
}
pub fn start(pid: u32) -> Result<(), String> {
    let _ = fs::remove_file(paths::client("map.request"));
    let exe = std::env::current_exe().map_err(|error| error.to_string())?;
    process::logged(std::process::Command::new(exe).arg("map-helper").arg(pid.to_string()), "map.log").spawn().map_err(|error| error.to_string())?;
    Ok(())
}
pub fn watch(pid: u32) {
    let file = paths::client("map.request");
    while process::alive(pid) {
        if file.is_file() {
            let request = fs::read_to_string(&file).unwrap_or_default();
            let _ = fs::remove_file(&file);
            lookup(pid, &request);
        }
        std::thread::sleep(Duration::from_millis(50));
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn seed_tag() {
        let mut data = vec![0; 8];
        data.extend(b"\x04\x0a\x00RandomSeed");
        data.extend(i64::MIN.to_le_bytes());
        let size = (data.len() - 8) as u32;
        data[4..8].copy_from_slice(&size.to_le_bytes());
        assert_eq!(seed(&data), Some(i64::MIN));
        data.pop();
        assert_eq!(seed(&data), None);
        if let Some(file) = std::env::var_os("FERRUM_TEST_LEVEL") {
            let path = std::path::PathBuf::from(file);
            let expected = seed(&fs::read(&path).unwrap());
            assert!(expected.is_some());
            if path.starts_with(paths::users()) {
                let _handle = fs::File::open(path.parent().unwrap().join("db/CURRENT")).unwrap();
                assert_eq!(active_seed(std::process::id()), expected);
            }
        }
    }
    #[test]
    fn structure_queries() {
        assert_eq!(targets("overworld").unwrap().len(), 18);
        assert_eq!(targets("end").unwrap(), vec![13]);
        assert!(targets("invalid").is_none());
        assert_eq!(nearest(123456789012345, 1, 0, 0), Some((-408, None, -232)));
        assert_eq!(nearest(123456789012345, 13, 0, 0), Some((1048, None, 56)));
    }
    #[test]
    fn projects_portals() {
        assert_eq!(destination("overworld", -1, 81, 3), Some(("nether", -1, 10)));
        assert_eq!(destination("nether", -12, 4, 1), Some(("overworld", -96, 32)));
        assert_eq!(destination("end", 1, 1, 3), None);
        assert_eq!(destination("overworld", 8, -9, 3), Some(("nether", 1, -2)));
        assert_eq!(destination("overworld", 0, 0, 14), Some(("overworld", 0, 0)));
    }
}
