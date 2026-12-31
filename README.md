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

## Test

```sh
FERRUM_BUILD="$PWD/build" FERRUM_FONTS="$HOME/.cache/ferrum-client/build-deps/fonts" cargo test --manifest-path launcher/Cargo.toml --target-dir build/cargo
```

## License

GPL-3.0. See [LICENSE](LICENSE) and [CREDITS.md](CREDITS.md). Ferrum is not affiliated with Mojang or Microsoft.
