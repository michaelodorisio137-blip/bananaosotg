#!/bin/bash
set -euo pipefail
bin=$(realpath "$1"); assets=$(realpath "$2"); theme=$(realpath "$3"); shift 3
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp"/{data,roms/n64}
touch "$tmp/roms/n64/Fixture.z64"
cat > "$tmp/systems.conf" <<'CONF'
[n64]
name = Nintendo 64
folder = n64
ext = z64
run = /usr/libexec/banana/run-n64-standalone opengl480 %ROM%
CONF
printf 'n64_native_graphics = opengl480\ncore.n64 = parallel_n64\nra_swap_ab.n64 = on\n' > "$tmp/data/settings.conf"
MIKEOS_N64_UI_TEST=1 "$@" "$bin" --headless "$tmp/shot-" --assets "$assets" --theme "$theme" --roms "$tmp/roms" --data "$tmp/data" --systems "$tmp/systems.conf" --script 'n64swaptest; shot n64'
grep -Eq '^ra_swap_dpad_stick.n64[[:space:]]*=[[:space:]]*off$' "$tmp/data/settings.conf"
grep -Eq '^ra_swap_ab.n64[[:space:]]*=[[:space:]]*on$' "$tmp/data/settings.conf"
test -s "$tmp/shot-n64-top.png"
test -s "$tmp/shot-n64-bot.png"
echo 'PASS ARM64 production Settings Nintendo 64 Buttons row persisted both directions without touching A/B settings'
