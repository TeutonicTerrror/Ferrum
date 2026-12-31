// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::paths;
use std::env;
use std::fs;
const ICON: &[u8] = include_bytes!("../assets/ferrum.svg");
fn entry(program: &str) -> String {
    let mut quoted = String::new();
    for letter in program.chars() {
        match letter {
            '\\' => quoted.push_str("\\\\\\\\"),
            '"' | '`' | '$' => {
                quoted.push_str("\\\\");
                quoted.push(letter);
            }
            '%' => quoted.push_str("%%"),
            _ => quoted.push(letter),
        }
    }
    format!("# Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)\n[Desktop Entry]\nType=Application\nName=Ferrum\nComment=Minecraft Bedrock client\nExec=\"{quoted}\"\nIcon=ferrum\nCategories=Game;\nStartupWMClass=ferrum\nTerminal=false\n")
}
pub fn register() -> Result<(), String> {
    let program = env::current_exe().map_err(|error| error.to_string())?;
    let program = program.to_str().ok_or("Ferrum's folder name is not valid text")?;
    let icons = paths::data().join("icons/hicolor/scalable/apps");
    let applications = paths::data().join("applications");
    for folder in [&icons, &applications] {
        fs::create_dir_all(folder).map_err(|error| format!("Could not create {}: {error}", folder.display()))?;
    }
    paths::write_if_changed(&icons.join("ferrum.svg"), ICON, 0o644)?;
    paths::write_if_changed(&applications.join("ferrum.desktop"), entry(program).as_bytes(), 0o644)
}
#[cfg(test)]
mod tests {
    use super::entry;
    #[test]
    fn quotes_program_paths() {
        assert!(entry("/home/a b/100%/ferrum").contains("\nExec=\"/home/a b/100%%/ferrum\"\n"));
        assert!(entry("/a$b\\c").contains("\nExec=\"/a\\\\$b\\\\\\\\c\"\n"));
    }
}
