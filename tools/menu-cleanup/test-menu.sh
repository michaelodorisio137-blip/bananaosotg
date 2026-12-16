#!/bin/bash
set -euo pipefail
ui=$(realpath "${1:?}")
assets=$(realpath "${2:?}")
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
mkdir -p "$t/data" "$t/roms"/{nds,gba,museum}
touch "$t/roms/nds/"{'Alpha (Japan) (Rev 1)','Beta (USA)','Gamma (Japan, USA)',Untagged}.nds
touch "$t/roms/gba/"{'Europe (Europe)','Japan (Japan)'}.gba
touch "$t/roms/museum/Old Exhibit.museum"
cat >"$t/roms/nds/gamelist.xml" <<'EOF'
<gameList>
<game><path>./Alpha (Japan) (Rev 1).nds</path><genre>Racing</genre></game>
<game><path>./Beta (USA).nds</path><genre>Racing</genre><region>Europe</region></game>
<game><path>./Gamma (Japan, USA).nds</path><genre>Racing</genre></game>
</gameList>
EOF
cat >"$t/systems.conf" <<'EOF'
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
[museum]
name = Museum Mode
folder = museum
ext = museum
always = yes
[azdesktop_firefox]
name = Firefox
always = yes
[azdesktop_archive]
name = Internet Archive
always = yes
[azdesktop_files]
name = Deep File Browser
always = yes
[azdesktop_editor]
name = Text Editor
always = yes
[azdesktop_instagram]
name = Instagram
always = yes
[instagram]
name = Instagram
always = yes
EOF
run() {
    "$ui" --headless "$t/render-" --size 640x480 --assets "$assets" --roms "$t/roms" \
          --data "$t/data" --systems "$t/systems.conf" --script "$1" >"$t/log" 2>&1 ||
      { cat "$t/log"; exit 1; }
}
run 'home 0; press a; press a; press x'
grep -Fq 'genre All Games: 4 games' "$t/log"
printf '%s\n' 'hide_region.japan = hide' 'hide_region.europe = hide' 'shelf.museum = show' >"$t/data/settings.conf"
run 'home 0; press a; press a; press x'
grep -Fq 'genre All Games: 2 games' "$t/log"
grep -Fq 'game page title: Gamma' "$t/log"
printf '%s\n' 'hide_region.japan = hide' >"$t/data/settings.conf"
run 'home 2; press a'
grep -Fq 'banana:files open' "$t/log"
run 'home 0; press a; press a'
grep -Fq 'genre All Games: 3 games' "$t/log"
test -f "$t/roms/nds/Alpha (Japan) (Rev 1).nds"
test -f "$t/roms/museum/Old Exhibit.museum"
echo "PASS: region metadata, filename regions, multi-region retention, reversibility, old shelf overrides and native Files"
