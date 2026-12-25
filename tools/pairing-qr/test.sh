#!/bin/bash
set -euo pipefail
bin=$(realpath "$1"); assets=$(realpath "$2"); board=$(realpath "$3")
fowl=$(realpath "$4")
temp=$(mktemp -d)
run=/run/banana/mikeos-assist
test ! -e "$run"
test ! -e /usr/bin/mikeos-assist
trap 'sudo rm -rf "$run"; sudo rm -f /usr/bin/mikeos-assist; rm -rf "$temp"' EXIT
sudo install -m755 "$board/usr/bin/mikeos-assist" /usr/bin/mikeos-assist
sudo install -d -m700 -o "$(id -u)" -g "$(id -g)" "$run"
mkdir -p "$temp"/{data,roms/nes}
touch "$temp/roms/nes/Fixture.nes"
printf '[nes]\nname = NES\nfolder = nes\next = nes\nrun = /bin/true\n' > "$temp/systems.conf"
export MIKEOS_ASSIST_QR_TEST=1 BANANA_BOARD=rgds
render(){
  "$board/lib/ld-linux-aarch64.so.1" --library-path "$board/usr/lib:$board/lib" "$bin" --headless "$temp/$1-" --assets "$assets" --theme rgds-ds-classic.json --roms "$temp/roms" --data "$temp/data" --systems "$temp/systems.conf" --size "$2" --script assistqrtest
}
# Use the exact published on-device QR encoder with a synthetic code, not a live secret.
PYTHONPATH="$fowl" python3 - "$run" <<'PY'
from pathlib import Path
from fowlbridge import qr_png,private_file
import base64,sys
p=Path(sys.argv[1])
code=base64.urlsafe_b64encode(bytes(range(16))).decode().rstrip('=')
private_file(p/'transport-code',(code+'\n').encode())
private_file(p/'pair-qr.png',qr_png(code))
private_file(p/'transport-status',b'Waiting for private code\n')
PY
expected=$(cat "$run/transport-code")
for size in 640x480 320x240; do
  render "ready-$size" "$size"
  for row in top status; do
    result=$(zbarimg --quiet --raw "$temp/ready-$size-assist-qr-$row.png" 2>/dev/null)
    test "$result" = "$expected"
  done
done
# A missing or stale QR falls back to the private text, and stale code never survives connected/disconnected state.
rm "$run/pair-qr.png"
render fallback 640x480
! zbarimg --quiet --raw "$temp/fallback-assist-qr-top.png" 2>/dev/null
PYTHONPATH="$fowl" python3 - "$run" <<'PY'
from pathlib import Path
from fowlbridge import qr_png,private_file
import sys
p=Path(sys.argv[1])
private_file(p/'pair-qr.png',qr_png((p/'transport-code').read_text().strip()))
private_file(p/'transport-status',b'Connected\n')
PY
render connected 640x480
! zbarimg --quiet --raw "$temp/connected-assist-qr-top.png" 2>/dev/null
rm -f "$run/transport-code"
printf 'Disconnected\n' > "$run/transport-status"
render disconnected 640x480
! zbarimg --quiet --raw "$temp/disconnected-assist-qr-top.png" 2>/dev/null
python3 - "$temp" <<'PY'
from PIL import Image
from pathlib import Path
import sys
p=Path(sys.argv[1])
a=Image.open(p/'fallback-assist-qr-top.png').convert('RGB')
b=Image.open(p/'connected-assist-qr-top.png').convert('RGB')
assert a.getpixel((46,210))==(0,0,0),a.getpixel((46,210))
assert b.getpixel((46,210))!=(0,0,0)
print('PASS actual settings screenshots: QR decoded at both screen sizes, fallback text, no stale QR or code')
PY
