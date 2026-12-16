#!/bin/bash
set -euo pipefail
ui=$(realpath "$1")
assets=$(realpath "$2")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/roms/nds" "$tmp/data"
cat >"$tmp/systems.conf" <<'CONF'
[nds]
name = Nintendo DS
folder = nds
ext = nds zip
run = /bin/true
CONF
export AZEEZOS_CPAD_CATALOG="$tmp/catalog.dat"
python3 - "$tmp" <<'PY'
from pathlib import Path
import struct,sys,zlib,zipfile
p=Path(sys.argv[1]);rom=p/'roms/nds'
h=bytearray(512);h[12:16]=b'TEST'
a=bytes(h)+bytes(512)
(rom/'Alpha.nds').write_bytes(a)
h[50]^=1
(rom/'Wrong.nds').write_bytes(bytes(h)+bytes(512))
with zipfile.ZipFile(rom/'Zipped.zip','w',compression=zipfile.ZIP_DEFLATED) as z:
 z.writestr('subdir/main.nds',a)
with zipfile.ZipFile(rom/'Ignored.zip','w') as z:
 z.writestr('one.nds',a);z.writestr('two.nds',a)
(rom/'gamelist.xml').write_text('<gameList>'+''.join(f'<game><path>./{n}</path><genre>Puzzle</genre></game>' for n in ('Alpha.nds','Wrong.nds','Zipped.zip','Ignored.zip'))+'</gameList>')
data=bytearray(288);data[:12]=b'R4 CheatCode'
struct.pack_into('<4sIQ',data,256,b'TEST',zlib.crc32(a[:512])^0xffffffff,288)
data+=b'TEST\0\0\0\0'+struct.pack('<9I',1,*([0]*8))
data+=struct.pack('<I',5)+b'CPAD\0\0\0\0'+struct.pack('<3I',2,0x02000000,1)
(p/'catalog.dat').write_bytes(data)
PY
run(){ "$ui" --headless "$tmp/render-" --size 640x480 --assets "$assets" --roms "$tmp/roms" --data "$tmp/data" --systems "$tmp/systems.conf" --script "$1" >"$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }; cat "$tmp/log"; }
run 'home 0; press a; press down; press down; press a; press x' | tee "$tmp/list.log"
grep -Fq 'genre CPAD Games: 2 games' "$tmp/list.log"
grep -Fq 'game page title: Alpha' "$tmp/list.log"
mv "$AZEEZOS_CPAD_CATALOG" "$tmp/cached.dat"
run 'home 0; press a; press down; press down; press a; press b; press a; press a' | tee "$tmp/offline.log"
grep -Fq 'genre All Games: 4 games' "$tmp/offline.log"
! grep -Fq 'genre CPAD Games' "$tmp/offline.log"
echo 'PASS: CPAD shelf revision matching, safe ZIP matching, offline catalog, and All Games.'
