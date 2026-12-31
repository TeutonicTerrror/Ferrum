#!/bin/bash
# Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
set -euo pipefail
project=$(cd "$(dirname "$0")/.." && pwd)
deps="${XDG_CACHE_HOME:-$HOME/.cache}/ferrum-client/build-deps"
output="$project/build"
objects="$output/objects"
fonts=https://raw.githubusercontent.com/google/fonts/6d63f9ffb47704699f74fed2aa77f378bd908081/ofl/barlow
fetch() {
    local file="$deps/$1"
    if ! echo "$3  $file" | sha256sum --check --status 2> /dev/null; then
        echo "Downloading $1"
        curl --fail --silent --show-error --location --output "$file.part" "$2"
        echo "$3  $file.part" | sha256sum --check --status || { echo "$1 does not match its expected fingerprint" >&2; exit 1; }
        mv "$file.part" "$file"
    fi
}
unpack() {
    if [[ ! -e "$deps/$2/.ready" ]]; then
        rm -rf "${deps:?}/$2"
        mkdir -p "$deps/$2"
        tar -xf "$deps/$1" -C "$deps/$2" --strip-components=1
        touch "$deps/$2/.ready"
    fi
}
mkdir -p "$deps/fonts" "$objects"
fetch toolchain.tar.xz https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz 7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be
fetch cubiomes-bedrock-b790b76.tar.gz https://codeload.github.com/FragrantResult186/cubiomes-bedrock/tar.gz/b790b76f54fdd3afd1cb99674eb3fea1923a1bd7 0bcc6e1d9fcceb4ee4241f5f84dcf7827e52056318d8ff51d2087b91f9955869
fetch imgui.tar.gz https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
fetch minhook.tar.gz https://github.com/TsudaKageyu/minhook/archive/refs/tags/v1.3.4.tar.gz 1aebeae4ca898330c507860acc2fca2eb335fe446a3a2b8444c3bf8b2660a14e
fetch fonts/Barlow-Medium.ttf "$fonts/Barlow-Medium.ttf" f8906f762cb73dca441da034bc363b2d8e2e68bc10d5c05e58717646c20cc4b4
fetch fonts/Barlow-SemiBold.ttf "$fonts/Barlow-SemiBold.ttf" 86577cb32f8abe3673db53ca0f4221e6856751a4f6730c867e00f720f8bb1fc5
unpack toolchain.tar.xz toolchain
unpack cubiomes-bedrock-b790b76.tar.gz cubiomes-bedrock-b790b76
unpack imgui.tar.gz imgui
unpack minhook.tar.gz minhook
cc="$deps/toolchain/bin/x86_64-w64-mingw32-clang"
includes=("-I$deps/imgui" "-I$deps/imgui/backends" "-I$deps/minhook/include")
flags=(-O2 -std=c++23 -msse4.2 -Wall -Wextra -Wno-c23-extensions -Wno-cast-function-type-mismatch -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN "--embed-dir=$deps/fonts")
jobs=()
rm -f "$objects"/*.o
for source in "$deps"/minhook/src/*.c "$deps"/minhook/src/hde/hde64.c; do
    "$cc" -O2 "${includes[@]}" -c "$source" -o "$objects/$(basename "$source").o" &
    jobs+=($!)
done
for source in "$deps"/imgui/{imgui,imgui_draw,imgui_tables,imgui_widgets}.cpp "$deps"/imgui/backends/imgui_impl_dx1{1,2}.cpp; do
    "$cc++" -O2 -std=c++23 "${includes[@]}" -c "$source" -o "$objects/$(basename "$source").o" &
    jobs+=($!)
done
for source in "$project"/client/src/*.cpp; do
    "$cc++" "${flags[@]}" "${includes[@]}" -c "$source" -o "$objects/ferrum-$(basename "$source").o" &
    jobs+=($!)
done
for job in "${jobs[@]}"; do
    wait "$job"
done
"$cc++" -shared -static -s "$objects"/*.o -o "$output/ferrum.dll" -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -luser32 -lole32 -lwindowscodecs
"$cc++" -O2 -std=c++23 -DNOMINMAX -municode -static -s "$project/injector/src/main.cpp" -lntdll -o "$output/ferrum-injector.exe"
"$cc++" -O2 -std=c++23 -shared -static -s "$project/blocker/src/main.cpp" -o "$output/d3d12.dll"
FERRUM_BUILD="$output" FERRUM_FONTS="$deps/fonts" cargo build --release --manifest-path "$project/launcher/Cargo.toml" --target-dir "$output/cargo"
install -m 755 "$output/cargo/release/ferrum" "$output/ferrum"
echo "Built $output/ferrum"
