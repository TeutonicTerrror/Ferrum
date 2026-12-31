// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use std::env;
use std::path::PathBuf;
fn setting(name: &str) -> Option<PathBuf> {
    println!("cargo:rerun-if-env-changed={name}");
    env::var_os(name).filter(|value| !value.is_empty()).map(PathBuf::from)
}
fn main() {
    let build = setting("FERRUM_BUILD").unwrap_or_else(|| PathBuf::from(env!("CARGO_MANIFEST_DIR")).parent().unwrap().join("build"));
    let fonts = setting("FERRUM_FONTS").unwrap_or_else(|| {
        let cache = setting("XDG_CACHE_HOME").unwrap_or_else(|| setting("HOME").expect("Missing HOME").join(".cache"));
        cache.join("ferrum-client/build-deps/fonts")
    });
    let source = fonts.parent().unwrap().join("cubiomes-bedrock-b790b76");
    println!("cargo:rustc-env=FERRUM_BUILD={}", build.display());
    println!("cargo:rustc-env=FERRUM_FONTS={}", fonts.display());
    println!("cargo:rerun-if-changed={}", source.display());
    println!("cargo:rerun-if-changed=src/structures.c");
    println!("cargo:rustc-env=CUBIOMES_LICENSE={}", source.join("LICENSE").display());
    cc::Build::new().include(&source).flag("-fwrapv").opt_level(3).file("src/structures.c").compile("ferrum_structures");
    let mut native = cc::Build::new();
    native.include(&source).flag("-include").flag("limits.h").flag("-fwrapv").flag("-fno-strict-aliasing").opt_level(3);
    native.flag_if_supported("-Wno-unused-parameter").flag_if_supported("-Wno-unused-variable");
    for file in ["noise", "biomes", "layers", "biomenoise", "cave", "generator", "finders", "jigsaw", "util", "mt"] {
        native.file(source.join(format!("{file}.c")));
    }
    native.compile("cubiomes");
    println!("cargo:rustc-link-lib=m");
}
