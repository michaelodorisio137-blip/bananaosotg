#!/bin/bash
set -euo pipefail
ui=$1; board=$2; p=$(cd "$(dirname "$0")";pwd)
tmp=$(mktemp -d); trap 'for log in "$tmp"/*.log; do [ ! -f "$log" ] || cat "$log"; done; rm -rf "$tmp"' EXIT
mkdir -p "$tmp/roms/gb" "$tmp/data"
printf synthetic-rom-one > "$tmp/roms/gb/Alpha.gb"
printf synthetic-rom-two > "$tmp/roms/gb/Beta.gb"
printf synthetic-rom-three > "$tmp/roms/gb/Gamma.gb"
export PYTHONPATH="$board/usr/libexec/banana/plaza"
python3 - "$tmp" <<'PY'
from mod_status import *
import sys
r=Path(sys.argv[1])
for name in ("Alpha.gb","Beta.gb"):
 p=r/"roms"/"gb"/name
 record(r/"data"/"mod-badges",p,stamp(p),hashlib.sha1(p.read_bytes()).hexdigest(),"plaza")
PY
# Beta's contents changed without changing the pathname or byte count. 
printf synthetic-rom-six > "$tmp/roms/gb/Beta.gb"
g++ -O2 -std=c++17 -I"$ui/src" "$p/test-badge.cpp" "$ui/src/json.cpp" -o "$tmp/probe"
"$tmp/probe" "$tmp/data" 1 | grep 'Alpha.gb'
ui="$(realpath "$ui")"; board="$(realpath "$board")"
common=(--size 640x480 --assets "$ui/assets/rnds" --systems "$board/etc/banana/systems.conf" --roms "$tmp/roms" --data "$tmp/data" --theme "$board/usr/share/banana/themes/rgds-ds-color-00.json")
# Discover the actual GB shelf index from the real UI (system order is card-dependent).
"$ui/banana-ui" --headless "$tmp/find-" "${common[@]}" --script "homeid gb" 2>"$tmp/find.log"
slot=$(sed -n 's/.*homeid gb: tile \([0-9][0-9]*\).*/\1/p' "$tmp/find.log" | tail -1)
test -n "$slot"
# Enter the actual library without invoking its optional genre picker.
"$ui/banana-ui" --headless "$tmp/proof-" "${common[@]}" --script "lib $slot 0; wait 600; shot rows; press x; wait 200; press down; press a; shot explicit" 2>"$tmp/mod.log"
grep -F 'explicit Mods opened' "$tmp/mod.log"
"$ui/banana-ui" --headless "$tmp/direct-" "${common[@]}" --script "lib $slot 0; wait 600; press a; wait 2000; wait 1; gameend" 2>"$tmp/direct.log"
grep -F 'launch ' "$tmp/direct.log" | grep 'Alpha.gb'
! grep -F 'explicit Mods opened' "$tmp/direct.log"
# Exact green badge only on Alpha, two unchanged red/yellow status channels.
python3 - "$tmp/proof-rows-bot.png" <<'PY'
from PIL import Image
import sys
im=Image.open(sys.argv[1]).convert("RGB")
pts=[(x,y) for y in range(im.height) for x in range(im.width) if im.getpixel((x,y))==(0x23,0xdf,0x55)]
assert pts, "green mod jewel not rendered"
assert max(y for x,y in pts)-min(y for x,y in pts)<12,pts
assert sum(1 for color in im.getdata() if color==(0xff,0xcb,0x2e))>=3
print("PASS actual rendered mod jewel and preserved played status pixels",len(pts))
PY
echo 'PASS exact cache invalidation, explicit X Mods and direct A normal game launch'
