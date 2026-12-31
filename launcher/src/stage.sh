#!/bin/bash
# Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
set -u
staged=""
target=""
IFS='|' read -ra entries <<< "${WINE_DLL_FILE_MAP:-}"
for entry in "${entries[@]}"; do
    descriptor="${entry%%:*}"
    name="${entry#*:}"
    [[ "$descriptor" =~ ^[0-9]+$ && -n "$name" ]] || continue
    file=$(mktemp /dev/shm/ferrum-stage-XXXXXX) || exit 1
    chmod 600 "$file"
    cat < "/proc/self/fd/$descriptor" > "$file" || { rm -f "$file"; echo "ferrum: not enough memory to prepare the game" >&2; exit 1; }
    if [[ "${name,,}" == *minecraft.windows.exe ]]; then
        target="$name"
        header=$(od -An -tu4 -j60 -N4 "$file" | tr -d ' ')
        offset=$((header + 96))
        current=$(od -An -tu8 -j"$offset" -N8 "$file" | tr -d ' ')
        ((current < 16777216)) && printf '\x00\x00\x00\x01\x00\x00\x00\x00' | dd of="$file" bs=1 seek="$offset" conv=notrunc status=none
    fi
    staged+="$file:$name|"
done
[[ -n "$target" ]] || { echo "ferrum: the game was not unlocked" >&2; exit 1; }
export WINE_DLL_FILE_MAP="${staged%|}" HOME="$FERRUM_HOME"
for name in DATA CACHE STATE; do
    saved="FERRUM_XDG_${name}_HOME"
    if [[ -n "${!saved:-}" ]]; then export "XDG_${name}_HOME=${!saved}"; else unset "XDG_${name}_HOME"; fi
done
exec python3 "$FERRUM_UMU" "$target"
