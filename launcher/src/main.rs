// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
mod account;
mod chunkbase;
mod desktop;
mod download;
mod engine;
mod launch;
mod metal;
mod packs;
mod paths;
mod prefix;
mod process;
mod versions;
mod window;
mod xbox;
use std::sync::Mutex;
const HELP: &str = "Ferrum Client

ferrum                  Open the launcher
ferrum setup            Download the game engine
ferrum login            Sign in with Microsoft
ferrum xbox-login       Sign in to Xbox Live
ferrum logout           Sign out of both
ferrum versions         List Minecraft versions
ferrum install [name]   Install a Minecraft version
ferrum launch [name]    Start Minecraft with Ferrum
ferrum stop             Close Minecraft
ferrum status           Show what is ready";
fn execute(arguments: &[String]) -> Result<(), String> {
    let last = Mutex::new((String::new(), -1));
    let report = |text: &str, value: f32| {
        let step = (value * 10.0) as i32;
        let mut last = last.lock().unwrap_or_else(|error| error.into_inner());
        if last.0 != text || last.1 != step {
            println!("{text} {:.0}%", value * 100.0);
            *last = (text.into(), step);
        }
    };
    let version = arguments.get(1).map(String::as_str).unwrap_or(versions::SUPPORTED);
    paths::prepare()?;
    match arguments.first().map(String::as_str) {
        None => window::show()?,
        Some("map-helper") => crate::chunkbase::watch(version.parse().map_err(|_| "Invalid game process")?),
        Some("setup") => {
            engine::ensure(&report)?;
            prefix::ensure(&report)?;
            println!("Ferrum is ready");
        }
        Some("login") => {
            engine::ensure(&report)?;
            account::sign_in()?;
            println!("Signed in with Microsoft");
        }
        Some("xbox-login") => {
            let code = xbox::begin()?;
            println!("Open {} and enter {}", code.address, code.user);
            xbox::finish(&code, &|| false)?;
            println!("Signed in to Xbox Live");
        }
        Some("logout") => {
            xbox::sign_out();
            account::sign_out()?;
            println!("Signed out");
        }
        Some("versions") => {
            for entry in versions::list()? {
                println!("{}{}{}", entry.name, if entry.name == versions::SUPPORTED { "  supported" } else { "" }, if versions::installed(&entry.name) { "  installed" } else { "" });
            }
        }
        Some("install") => {
            engine::ensure(&report)?;
            let entry = versions::list()?.into_iter().find(|entry| entry.name == version).ok_or("That version is not available")?;
            versions::install(&entry, &report)?;
            println!("Minecraft {version} is installed");
        }
        Some("launch") => {
            let started = launch::launch(version, &report)?;
            for note in started.notes {
                println!("Note: {note}");
            }
            println!("Minecraft is running (process {})", started.process);
        }
        Some("stop") => launch::stop(),
        Some("status") => {
            println!("Engine: {}", engine::ready());
            println!("Windows support: {}", prefix::ready());
            println!("Microsoft: {}", account::microsoft());
            println!("Xbox Live: {}", xbox::name().unwrap_or_else(|| xbox::signed_in().to_string()));
            println!("Minecraft {}: {}", versions::SUPPORTED, versions::installed(versions::SUPPORTED));
            println!("Missing programs: {:?}", launch::requirements());
        }
        _ => println!("{HELP}"),
    }
    Ok(())
}
fn main() {
    let arguments: Vec<String> = std::env::args().skip(1).collect();
    if let Err(error) = execute(&arguments) {
        eprintln!("{error}");
        std::process::exit(1);
    }
}
