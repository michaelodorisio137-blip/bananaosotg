#!/bin/bash
set -euo pipefail
export MIKEOS_TEST_CLASSIC_TOUCH=1
bin=$(realpath "$1"); assets=$(realpath "$2"); theme=$(realpath "$3"); shift 3
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp"/{data,roms/nes,cores}
mkdir -m700 "$tmp/session" "$tmp/session2" "$tmp/session3"
touch "$tmp/cores/fceumm_libretro.so"
python3 "$here/test.py" nes ignored "$tmp/roms/nes/one.nes"
cp "$tmp/roms/nes/one.nes" "$tmp/roms/nes/renamed.nes"
cat > "$tmp/systems.conf" <<'EOF'
[nes]
name = Nintendo NES
folder = nes
ext = nes
run = /bin/true
EOF
python3 - "$here" "$tmp" <<'PY'
import sys,os
from pathlib import Path
sys.path.insert(0,sys.argv[1]);import session
p=Path(sys.argv[2]);os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
result=session.prepare(p/'session',p/'data/classic-layers','nes',str(p/'cores/fceumm_libretro.so'),str(p/'roms/nes/one.nes'),p/'cores')
assert Path(result).read_bytes().hex()=='4d4c595201000000010000000a000000'
PY
launch() {
  "$@" "$bin" --headless "$tmp/test-" --assets "$assets" --theme "$theme" --roms "$tmp/roms" --data "$tmp/data" --systems "$tmp/systems.conf" --script "$script"
}
script="classicpanel $tmp/session; gtouch 500 450; gshot unavailable"
launch "$@" >"$tmp/noready.log" 2>&1
! grep -q 'view layers' "$tmp/noready.log"
# Actual patched core emits this ack, separately exercised in matrix fixtures.
python3 - "$tmp/session/ready" <<'PY'
import os,sys,struct
fd=os.open(sys.argv[1],os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600)
os.write(fd,struct.pack('<II',0x52594c4d,1));os.close(fd)
PY
mirror=""; [ "${TEST_ALPHA_HUD:-0}" != 1 ] || mirror="classicmirror; "
script="classicpanel $tmp/session; gshot before; ${mirror}gtouch 500 450; gtouch 230 105; gshot active; ${mirror}gtouch 100 448; gshot return"
launch "$@" >"$tmp/ready.log" 2>&1
cat "$tmp/ready.log"
if [ "${TEST_ALPHA_HUD:-0}" = 1 ]; then
  test "$(grep -c "classicmirror: RGBA footer text pixels [1-9]" "$tmp/ready.log")" -eq 2
fi
grep -F 'gtouch 500 450: action 0 keys 0 view layers' "$tmp/ready.log"
grep -F 'gtouch 230 105: action 0 keys 0 view layers' "$tmp/ready.log"
test -s "$tmp/test-active-bot.png"
python3 - "$tmp" <<'PY'
from pathlib import Path
from PIL import Image,ImageChops
import sys
p=Path(sys.argv[1])
def load(n):return Image.open(p/('test-'+n+'-bot.png')).convert('RGB')
unavailable,before,active,after=[load(x) for x in ('unavailable','before','active','return')]
w,h=before.size
button=(int(w*470/640),int(h*428/480),int(w*622/640),int(h*472/480))
assert ImageChops.difference(before.crop(button),unavailable.crop(button)).getbbox(), 'Layer entry not visibly rendered when ready'
assert ImageChops.difference(active,before).getbbox(), 'Layer page not visibly rendered'
assert ImageChops.difference(after,active).getbbox(), 'Layer back action did not visibly return'
print('PASS visible real layer menu entry, active layer panel and Back restoration')
PY
python3 - "$here" "$tmp" <<'PY'
import os,sys,struct
from pathlib import Path
sys.path.insert(0,sys.argv[1]);import session
p=Path(sys.argv[2]);os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
state=struct.unpack('<4I',(p/'session/control').read_bytes())
assert state==(0x52594c4d,1,1,8),state
profiles=list((p/'data/classic-layers').glob('*.profile'));assert len(profiles)==1
assert profiles[0].read_bytes()==(p/'session/control').read_bytes()
assert profiles[0].stat().st_mode&0o777==0o600
r=session.prepare(p/'session2',p/'data/classic-layers','nes',str(p/'cores/fceumm_libretro.so'),str(p/'roms/nes/renamed.nes'),p/'cores')
assert Path(r).read_bytes()==(p/'session/control').read_bytes()
mod=p/'roms/nes/mod.nes';raw=bytearray((p/'roms/nes/one.nes').read_bytes());raw[-1]^=1;mod.write_bytes(raw)
r=session.prepare(p/'session3',p/'data/classic-layers','nes',str(p/'cores/fceumm_libretro.so'),str(mod),p/'cores')
assert struct.unpack('<4I',Path(r).read_bytes())[-1]==10
print('PASS: real panel touch selects Off; exact per-game persistence reloads by ROM bytes despite rename; patched content isolated.')
PY
