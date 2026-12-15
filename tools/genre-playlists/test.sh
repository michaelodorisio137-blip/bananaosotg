#!/bin/bash
set -euo pipefail
ui=$(realpath "${1:?path to banana-ui}")
assets=$(realpath "${2:?path to ui/assets/rnds}")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/roms/"{nds,gba} "$tmp/data"
cat > "$tmp/systems.conf" <<'CONF'
[nds]
name = Nintendo DS
folder = nds
ext = nds
run = /bin/true

[gba]
name = Game Boy Advance
folder = gba
ext = gba
run = /bin/true
CONF
for n in Alpha Beta Gamma Untagged; do truncate -s 4096 "$tmp/roms/nds/$n.nds"; done
truncate -s 4096 "$tmp/roms/gba/Other.gba"
cat > "$tmp/roms/nds/gamelist.xml" <<'XML'
<gameList>
<game><path>./Alpha.nds</path><genre>Puzzle</genre></game>
<game><path>./Beta.nds</path><genre>Racing</genre></game>
<game><path>./Gamma.nds</path><genre>racing</genre></game>
</gameList>
XML
cat > "$tmp/roms/gba/gamelist.xml" <<'XML'
<gameList><game><path>./Other.gba</path><genre>Racing</genre></game></gameList>
XML
run() { "$ui" --headless "$tmp/render-" --size 640x480 --assets "$assets" --roms "$tmp/roms" --data "$tmp/data" --systems "$tmp/systems.conf" --script "$1" >"$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }; cat "$tmp/log"; }
run 'home 0; press a; shot genres; press down; press down; press a; press x' | tee "$tmp/ds.log"
grep -Fq 'genre picker: nds' "$tmp/ds.log"
grep -Fq 'genre Racing: 2 games' "$tmp/ds.log"
grep -Fq 'game page title: Beta' "$tmp/ds.log"
run 'home 0; press a; press a; press x' | tee "$tmp/all.log"
grep -Fq 'genre All Games: 4 games' "$tmp/all.log"
grep -Fq 'game page title: Alpha' "$tmp/all.log"
run 'home 0; press a; touch 1 180 174; press x' | tee "$tmp/touch.log"
grep -Fq 'genre Racing: 2 games' "$tmp/touch.log"
grep -Fq 'game page title: Beta' "$tmp/touch.log"
run 'home 1; press a; press down; press a; press x' | tee "$tmp/gba.log"
grep -Fq 'genre picker: gba' "$tmp/gba.log"
grep -Fq 'genre Racing: 1 games' "$tmp/gba.log"
grep -Fq 'game page title: Other' "$tmp/gba.log"
run 'home 0; press a; press b; press a; press a' | tee "$tmp/back.log"
test "$(grep -cF 'genre picker: nds' "$tmp/back.log")" -eq 2
grep -Fq 'genre All Games: 4 games' "$tmp/back.log"
echo "PASS: per-system genre entry, case deduplication, game identity, touch, All Games, and Back."
