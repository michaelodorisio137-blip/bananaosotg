#!/bin/sh
set -eu
helper=$(realpath "$1")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
printf 'synthetic GB fixture' > 'Mario Land - DX (USA).gbc'
printf 'synthetic GBA fixture' > 'Wario Land 4 (USA).gba'
printf 'metadata only' > README.txt
for format in zip 7z; do
    7zz a -t"$format" "gb.$format" 'Mario Land - DX (USA).gbc' README.txt >/dev/null
    7zz a -t"$format" "gba.$format" 'Wario Land 4 (USA).gba' README.txt >/dev/null
    touch "$tmp/out"
    [ "$("$helper" gb "$tmp/gb.$format" "$tmp/out")" = 'Mario Land - DX (USA).gbc' ]
    cmp "$tmp/out" 'Mario Land - DX (USA).gbc'
    [ "$("$helper" gba "$tmp/gba.$format" "$tmp/out")" = 'Wario Land 4 (USA).gba' ]
    cmp "$tmp/out" 'Wario Land 4 (USA).gba'
    if "$helper" gaba "$tmp/gb.$format" "$tmp/out"; then exit 1; fi
    if "$helper" gb "$tmp/gba.$format" "$tmp/out"; then exit 1; fi
    cp 'Mario Land - DX (USA).gbc' Other.gb
    7zz a -t"$format" "multi.$format" Other.gb 'Mario Land - DX (USA).gbc' >/dev/null
    if "$helper" gb "$tmp/multi.$format" "$tmp/out"; then exit 1; fi
    truncate -s 8388609 oversize.gb
    7zz a -t"$format" "huge.$format" oversize.gb >/dev/null
    if "$helper" gb "$tmp/huge.$format" "$tmp/out"; then exit 1; fi
done
printf 'PASS actual ZIP/7z single-member extraction, mixed metadata, wrong platform, multiple ROM and oversize rejection\n'
