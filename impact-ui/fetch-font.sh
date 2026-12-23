#!/bin/sh
set -eu
d="${1:-/tmp/mikeos-font}"
mkdir -p "$d"
url=https://raw.githubusercontent.com/google/fonts/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/anton
curl -fsSL --retry 3 "$url/Anton-Regular.ttf" -o "$d/Anton-Regular.ttf"
curl -fsSL --retry 3 "$url/OFL.txt" -o "$d/Anton-LICENSE.txt"
(cd "$d"; printf '%s\n' 'a4ba3a92350ebb031da0cb47630ac49eb265082ca1bc0450442f4a83ab947cab  Anton-Regular.ttf' 'ee67e6ee22790b7929f1a3769ca2801d565c64b5a9096942c1adf5596de9c9e4  Anton-LICENSE.txt' | sha256sum -c -)
