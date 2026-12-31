<!-- Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/) -->
<img src="launcher/assets/ferrum.svg" width="96" alt="">

# Ferrum Client

A Minecraft Bedrock Edition client for Linux, built for performance and quality of life.

Ferrum downloads the Windows version of Minecraft with your own Microsoft account, runs it through Proton, and loads its features into the game. You need to own Minecraft for Windows.

## Build

You need Rust, `curl`, `tar` and `xz`. The first build downloads a compiler and libraries, checks them against fixed fingerprints, and keeps them in `~/.cache/ferrum-client`.

```sh
scripts/build.sh
```

This creates `build/ferrum`.

## Use

Run `build/ferrum` to open the launcher. The first run adds Ferrum to your app menu. Change the Minecraft version and manage your accounts under Settings. You can also use the command line:

```sh
build/ferrum login
build/ferrum xbox-login
build/ferrum install
build/ferrum launch
```

Running Ferrum also needs `python3` and `script` (util-linux). Every launch needs an internet connection, because Minecraft's license is checked each time. A Microsoft account can have ten download devices.

Ferrum's features support Minecraft 1.26.71. Other versions start without them.

Everything is stored in `~/.local/share/Ferrum`, except the app menu entry (`~/.local/share/applications/ferrum.desktop`) and its icon. Logs are in its `logs` and `client` folders. If the game crashes, `client/ferrum-crash.log` shows where.

## HUD and shortcuts

Enable the following mods before using their default keys. Change a binding in the mod settings.

| Key | Mod | Action |
| --- | --- | --- |
| F6 | Copy Coordinates | Copy the block at your feet as three space-separated numbers. |
| F7 | Waypoints | Add a marker or remove one within two blocks. Markers last for the current world session. Automatic death waypoints retain the latest death per dimension. |
| F8 | Skin Stealer | Save the named player's skin to `~/.local/share/Ferrum/client/skins`. Leave the name empty to select the nearest loaded player. |
| F9 | Chunkbase | Open or close the full nearby structures panel. |

Use **Edit HUD layout** to move Armor, Better Locator Bar, Waypoints and TNT Timer. Armor can display equipped items horizontally. Better Locator Bar uses skins available for loaded players. TNT Timer shows fuse seconds and distance for up to five nearby primed TNT entities.

Connected Glass applies on the next launch. It removes all borders on clear and stained glass blocks, including exposed edges. Pane tops are unchanged.

## Chunkbase

Enable Chunkbase in Gameplay. A live list shows the nearest structures around you while you play. The list updates as you move and when you change dimension. Press F9 for the full panel with coordinates. In the End the list only shows End cities.

The panel shows the nearest village, stronghold, desert temple, jungle temple, ancient city, ocean monument, woodland mansion, pillager outpost, trial chamber, Nether fortress, bastion remnant and ruined portal. Turn on **Minor structures** to also show ruined portals, witch huts, igloos, shipwrecks, ocean ruins and trail ruins. Hover a result to see its projected portal coordinates in the opposite dimension. Ferrum divides Overworld X and Z by eight and rounds down, or multiplies Nether coordinates by eight. Existing portals and terrain can change the exit. A dash in the Y column means the structure finder does not give a height.

The launcher reads the seed from the local save whose database Minecraft has open. For servers or when detection fails, enter a signed numeric seed in the mod settings. Clear the override when changing worlds.

Ferrum predicts structures locally with [Cubiomes Bedrock](https://github.com/FragrantResult186/cubiomes-bedrock). You do not need internet access, Node.js or a browser for this mod. Lookup failures appear in the panel.

## Test

```sh
FERRUM_BUILD="$PWD/build" FERRUM_FONTS="$HOME/.cache/ferrum-client/build-deps/fonts" cargo test --manifest-path launcher/Cargo.toml --target-dir build/cargo
```

## License

GPL-3.0. See [LICENSE](LICENSE) and [CREDITS.md](CREDITS.md). Ferrum is not affiliated with Mojang or Microsoft.
