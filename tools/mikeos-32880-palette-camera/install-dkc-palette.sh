#!/bin/sh
# Fetch exact author palette data on demand before emulation starts.
# Cached verified files avoid all later downloads or rendering work.
# Download only the author's two public graphics patches (no ROMs/BIOS/music).
set -eu
target=/data/banana/palette-restoration
one=
if [ "${1:-}" = "--one" ]; then
    one=${2:-}
    [ "$#" -eq 2 ] || exit 2
else
    target=${1:-$target}
fi
case "$one" in
 ""|donkey_kong_country_gba_color_restoration_usa_v2.bps|donkey_kong_country_gba_color_restoration_eur_v2.bps|donkey_kong_country_gba_color_restoration_jap_v2.bps|donkey_kong_country_2_gba_color_restoration_usa_v1.bps|donkey_kong_country_2_gba_color_restoration_eur_v1.bps|donkey_kong_country_2_gba_color_restoration_jap_v1.bps) ;;
 *) exit 2;;
esac
mkdir -p "$target"
tmp=$(mktemp -d "$target/.dkc-palette.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fetch(){
 url=$1; expected=$2; path=$3
 curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --connect-timeout 3 --max-time 12 -o "$path" "$url"
 printf '%s  %s\n' "$expected" "$path" | sha256sum -c -
}
extract(){
 zip=$1; member=$2; expected=$3
 unzip -p "$zip" "$member" > "$tmp/$member"
 printf '%s  %s\n' "$expected" "$tmp/$member" | sha256sum -c -
}
case "$one" in
 ""|donkey_kong_country_gba_color_restoration_*)
  fetch 'https://www.marcrobledo.com/game-boy-advance/donkey-kong-country-color-restoration/donkey_kong_country_gba_color_restoration_v2.zip' 'da0d783cc4a9274dd5d33014bdb0762461630eb6e98e1a411b202583dd7ac2ab' "$tmp/dkc1.zip"
  extract "$tmp/dkc1.zip" donkey_kong_country_gba_color_restoration_usa_v2.bps e735aa0fb92e776f8b7a58af958df7c3dab1356349d34d7a43aa4eaafa6e3c7a
  extract "$tmp/dkc1.zip" donkey_kong_country_gba_color_restoration_eur_v2.bps d4d6593092f2a3e9497323e6177b42ed9de26ed2c052e690797aa45e1d9926ae
  extract "$tmp/dkc1.zip" donkey_kong_country_gba_color_restoration_jap_v2.bps 55346a97b96f71780bc4fe513ff8225a756ba5b4640d1cc50e5ad10156590d15
  unzip -p "$tmp/dkc1.zip" readme.txt > "$tmp/dkc1-author-readme.txt"
 ;;
esac
case "$one" in
 ""|donkey_kong_country_2_gba_color_restoration_*)
  fetch 'https://www.marcrobledo.com/game-boy-advance/donkey-kong-country-2-color-restoration/donkey_kong_country_2_gba_color_restoration_v1.zip' 'e6467f017fc1c2506db18e04361b3b8e40c3c8654f6b4c86737d29abde0f2290' "$tmp/dkc2.zip"
  extract "$tmp/dkc2.zip" donkey_kong_country_2_gba_color_restoration_usa_v1.bps e02a3dbe0247dbcf81e6fc5f57f74aec9dbc0af7fa8fa1fa50b2ecdafe8a8157
  extract "$tmp/dkc2.zip" donkey_kong_country_2_gba_color_restoration_eur_v1.bps dc06e0569a8a609d3cf412d6b4e661d0328dd84d531794aebec2fad33ee1956e
  extract "$tmp/dkc2.zip" donkey_kong_country_2_gba_color_restoration_jap_v1.bps 094525eab293b8f2d71b116908feaafea14f7116bc1b6f7064a1a478bf6e9fc5
  unzip -p "$tmp/dkc2.zip" readme.txt > "$tmp/dkc2-author-readme.txt"
 ;;
esac
for f in "$tmp"/*.bps "$tmp"/*-author-readme.txt; do mv -f "$f" "$target/"; done
printf '%s\n' 'Verified DKC author palette patches installed.'
