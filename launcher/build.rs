// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use std::path::PathBuf;
fn main() {
    let fonts = PathBuf::from(std::env::var_os("FERRUM_FONTS").expect("Run scripts/build.sh first"));
    let source = fonts.parent().unwrap().join("cubiomes-bedrock-b790b76");
    println!("cargo:rerun-if-env-changed=FERRUM_FONTS");
    println!("cargo:rerun-if-changed={}", source.display());
    println!("cargo:rerun-if-changed=src/structures.c");
    println!("cargo:rustc-env=CUBIOMES_LICENSE={}", source.join("LICENSE").display());
    let mut native = cc::Build::new();
    native.include(&source).flag("-include").flag("limits.h").flag("-fwrapv").flag("-fno-strict-aliasing").opt_level(3);
    for file in ["noise", "biomes", "layers", "biomenoise", "cave", "generator", "finders", "jigsaw", "util", "mt"] {
        native.file(source.join(format!("{file}.c")));
    }
    native.file("src/structures.c").compile("ferrum_structures");
    println!("cargo:rustc-link-lib=m");
}
