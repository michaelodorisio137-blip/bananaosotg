#!/bin/bash
set -euo pipefail
bin=$(realpath "$1")
assets=$(realpath "$2")
theme=$(realpath "$3")
shift 3
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp"/{roms/nds,data}
touch "$tmp/roms/nds/Played.nds" "$tmp/roms/nds/Unplayed.nds"
cat > "$tmp/systems.conf" <<'CONF'
[nds]
name = Nintendo DS
folder = nds
ext = nds
run = /bin/true
CONF
shot() {
    local theme_path=$1 prefix=$2 script=$3
    shift 3
    "$@" "$bin" --headless "$tmp/$prefix-" --assets "$assets" --theme "$theme_path" --roms "$tmp/roms" --data "$tmp/data" --systems "$tmp/systems.conf" --script "$script"
}
list='home 0; press a; press a; wait 1000; shot list'
shot "$theme" first "$list" "$@"
printf 'nds/Played.nds\t1\t300\t1700000000\n' > "$tmp/data/playstats.tsv"
cp "$tmp/data/playstats.tsv" "$tmp/before"
shot "$theme" history "$list" "$@"
cmp "$tmp/before" "$tmp/data/playstats.tsv"
python3 - "$tmp/first-list-bot.png" "$tmp/history-list-bot.png" <<'PY2'
from PIL import Image
from sys import argv
def analyze(path):
    im = Image.open(path).convert("RGB")
    out = []
    for color in [(255, 203, 46), (233, 54, 77)]:
        ys = {i//im.width for i,p in enumerate(im.getdata()) if p == color and 35 <= i%im.width <= 65}
        out.append({y for y in ys if y-1 not in ys})
    return out
unplayed, played = analyze(argv[1])
new_unplayed, new_played = analyze(argv[2])
assert len(unplayed) == 2 and not played, (unplayed, played)
assert len(new_unplayed) == len(new_played) == 1 and new_unplayed.isdisjoint(new_played) and new_unplayed|new_played == unplayed, (new_unplayed,new_played,unplayed)
print("PASS: two yellow game jewels; only the previously played game becomes red, history untouched")
PY2
