#!/bin/sh
set -eu
target=/data/bananads/usrcheat-analog.dat
[ ! -s "$target" ] || exit 0
mkdir -p /data/bananads
tmp=$(mktemp "$target.XXXXXX")
trap 'rm -f "$tmp"' EXIT HUP INT TERM
url=https://raw.githubusercontent.com/beebono/DSperate/c8e573ad10d2d3cea2445dd605f6502e890793d9/src/core/cheat/analog_db/usrcheat-analog.dat
curl -fsSL --connect-timeout 3 --max-time 7 "$url" -o "$tmp"
printf '%s  %s\n' cf1a7920d9fa708ae97ac478228737f2b8d37b72a6e059c03651ae52708423c6 "$tmp" | sha256sum -c - >/dev/null
chmod 644 "$tmp"
mv -f "$tmp" "$target"
