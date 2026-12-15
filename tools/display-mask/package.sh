#!/bin/bash
set -euo pipefail
tag=v3.0.0-dev.49485072119
base="banana-rgds-3.0.0-dev.49485072119.update.tar"
mkdir -p original ota
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/$base" -o baseline.tar
echo "a9294e0526b954ce4cdf18b3465be73d38710e27817a189aaa18eab2c43c2ee4  baseline.tar" | sha256sum -c -
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = 3.0.0-dev.49485072119
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
bin=native-ds/bananads
for sym in '[az-cpad]' 'usrcheat-analog.dat' 'native 480p: no frame discard' '[az-mali]' 'Display style (System Settings)'; do strings "$bin" | grep -F "$sym" >/dev/null; done
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\]/\1/p'|sort; }
diff -u <(needed old-rootfs/usr/bin/bananads) <(needed "$bin")
sudo install -m755 "$bin" rootfs/usr/bin/bananads
for sym in 'Display shader' 'LCD Grid' 'Scanlines' 'OpenGL ES 240p (2x)' 'Bottom-screen settings card' 'settingsAccentInk' 'Wireless display'; do
    strings native-ui/banana-ui | grep -F "$sym" >/dev/null
done
for bin in native-ui/banana-ui native-ds/rgds-n64-companion.so; do readelf -h "$bin" | grep 'Machine:.*AArch64'; done
sudo install -m755 native-ui/banana-ui rootfs/usr/bin/banana-ui
sudo install -m755 native-ds/rgds-n64-companion.so rootfs/usr/lib/azeez-n64/lib/
sudo install -m755 tools/n64-ota/run-n64-standalone rootfs/usr/libexec/banana/
readelf -h native-gba/t2mgba | grep 'Machine:.*AArch64'
for sym in '/sys/bus/iio/devices/iio:device' 'SDL_GameControllerRumble' 'display_shader'; do
    strings native-gba/t2mgba | grep -F "$sym" >/dev/null
done
sudo install -m755 native-gba/t2mgba rootfs/usr/bin/t2mgba
sudo mkdir -p rootfs/usr/share/banana/display-styles
sudo install -m644 tools/display-mask/{libretro.glsl,lcd_grid.glslp,scanlines.glslp} rootfs/usr/share/banana/display-styles/
sed 's/MASKED/(p.x+p.y>0.0)/; s/GAIN/0.875/' tools/display-mask/bananafront.frag | sudo tee rootfs/usr/lib/superdrastic/shaders/az-display-lcd-grid.frag >/dev/null
sed 's/MASKED/(p.y>0.0)/; s/GAIN/0.75/' tools/display-mask/bananafront.frag | sudo tee rootfs/usr/lib/superdrastic/shaders/az-display-scanlines.frag >/dev/null
sudo python3 tools/display-mask/patch-ra.py rootfs
sh -n rootfs/usr/libexec/banana/run-retroarch
sh -n rootfs/usr/libexec/banana/run-bananafront
version=3.0.0-dev.$GITHUB_RUN_ID
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
manifest=runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
a,b=map(lambda n:manifest(Path(n)),("old-rootfs","verified-rootfs"))
changed={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
expected={
 'usr/share/banana/display-styles',
 'usr/bin/bananads','usr/bin/banana-ui','usr/lib/azeez-n64/lib/rgds-n64-companion.so',
 'usr/libexec/banana/run-n64-standalone','etc/banana/version','usr/bin/t2mgba',
 'usr/libexec/banana/run-retroarch','usr/libexec/banana/run-bananafront',
 'usr/lib/superdrastic/shaders/az-display-lcd-grid.frag',
 'usr/lib/superdrastic/shaders/az-display-scanlines.frag',
 'usr/share/banana/display-styles/libretro.glsl',
 'usr/share/banana/display-styles/lcd_grid.glslp',
 'usr/share/banana/display-styles/scanlines.glslp'}
assert changed==expected, {'unexpected': sorted(changed-expected), 'missing': sorted(expected-changed)}
print('Verified exact display-style overlay including new data directory')
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
