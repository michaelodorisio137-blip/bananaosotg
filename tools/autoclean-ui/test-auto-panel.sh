#!/bin/bash
set -euo pipefail
bin=$(realpath "$1"); assets=$(realpath "$2"); shift 2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp"/{data,roms/nes}
mkdir -m700 "$tmp/session" "$tmp/legacy" "$tmp/data/classic-layers"
touch "$tmp/roms/nes/Fixture.nes"
cat >"$tmp/systems.conf" <<'EOF'
[nes]
name = Nintendo NES
folder = nes
ext = nes
run = /bin/true
EOF
python3 - "$tmp" <<'PY'
from pathlib import Path
import struct,os,sys
d=Path(sys.argv[1])
for name,kind,n,c,default,value,h in [('session',1,2,3,11,11,'a'*64),('legacy',2,5,3,0x15a,0x15a,'b'*64)]:
    p=d/name
    # SNES fixture contains native modes except BG0/BG1.
    for fn,data in [('ready',struct.pack('<II',0x52594c4d,kind)),('control',struct.pack('<IIII',0x52594c4d,1,kind,value)),('meta',f'{kind} {n} {c} {default} {h}\n'.encode())]:
        q=p/fn;q.write_bytes(data);q.chmod(0o600)
PY
launch() {
 "$@" "$bin" --headless "$tmp/shots-" --assets "$assets" --theme rgds-ds-classic.json --roms "$tmp/roms" --data "$tmp/data" --systems "$tmp/systems.conf" --script "$script"
}
script="classicpanel $tmp/session; gshot before; gtouch 500 450; gshot auto; gtouch 450 105; gshot extended"
launch "$@" >"$tmp/extended.log" 2>&1
grep -F 'gtouch 450 105: action 0 keys 0 view layers' "$tmp/extended.log"
python3 - "$tmp" 10 <<'PY'
from pathlib import Path
import struct,sys
t=Path(sys.argv[1]); value=int(sys.argv[2]); profile=t/'data/classic-layers'/('1-'+'a'*64+'.profile')
actual=struct.unpack('<IIII',(t/'session/control').read_bytes())
assert actual==(0x52594c4d,1,1,value),actual
assert profile.read_bytes()==(t/'session/control').read_bytes()
assert profile.stat().st_mode&0o777==0o600
PY
script="classicpanel $tmp/session; gshot before; gtouch 500 450; gtouch 550 105; gshot auto2; gtouch 100 448; gshot back"
launch "$@" >"$tmp/auto.log" 2>&1
grep -F 'gtouch 550 105: action 0 keys 0 view layers' "$tmp/auto.log"
python3 - "$tmp" <<'PY'
from pathlib import Path
from PIL import Image,ImageChops
import struct,sys
t=Path(sys.argv[1]); p=t/'data/classic-layers'/('1-'+'a'*64+'.profile')
assert struct.unpack('<IIII',p.read_bytes())==(0x52594c4d,1,1,11)
a=Image.open(t/'shots-auto2-bot.png').convert('RGB')
b=Image.open(t/'shots-extended-bot.png').convert('RGB')
assert ImageChops.difference(a,b).getbbox()
print('PASS actual menu selects and persists both manual Extended and Auto Clean; distinct rendered button state')
PY
# Reset must restore new default after making a manual selection.
script="classicpanel $tmp/session; gshot before; gtouch 500 450; gtouch 230 105; gtouch 520 448; gshot reset"
launch "$@" >"$tmp/reset.log" 2>&1
python3 - "$tmp" <<'PY'
from pathlib import Path
import struct,sys
t=Path(sys.argv[1]); assert struct.unpack('<IIII',(t/'session/control').read_bytes())[-1]==11
print('PASS actual menu reset restores automatic default')
PY
