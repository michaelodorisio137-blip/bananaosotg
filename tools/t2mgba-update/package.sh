#!/bin/bash
set -euo pipefail
version=3.0.0-dev.$GITHUB_RUN_ID
base=3.0.0-dev.49637830144
file=banana-rgds-$base.update.tar
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/$file" -o baseline.tar
echo "a4417a39f5ed325bbf9e2e9eac70bef22c21e199d70029286e0ae2b4e9ea90ff  baseline.tar" | sha256sum -c -
mkdir -p original ota
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "$base"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
bin=native-ui/banana-ui
readelf -h "$bin" | grep 'Machine:.*AArch64'
for sym in 'Genres' 'All Games' 'genre picker:' 'Display shader' 'Wireless display' 'settingsAccentInk' 'CPAD stick' 'Hidden regions'; do
  strings "$bin" | grep -F "$sym" >/dev/null
done
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\]/\1/p' | sort; }
diff -u <(needed old-rootfs/usr/bin/banana-ui) <(needed "$bin")
sudo install -m755 "$bin" rootfs/usr/bin/banana-ui
ds=native-ds/bananads
readelf -h "$ds" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/bananads) <(needed "$ds")
for marker in 'input.cpad_stick' 'right stick %s' 'usrcheat-analog.dat' '[az-mali]' 'Display style (System Settings)'; do
  strings "$ds" | grep -F "$marker" >/dev/null
done
sudo install -m755 "$ds" rootfs/usr/bin/bananads
gba=native-gba/t2mgba
readelf -h "$gba" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/t2mgba) <(needed "$gba")
printf '%s  %s\n' b7e0c00450fcd7462a99c050eff63dd32f9796b953ce812c5be36b2c7534504f old-rootfs/usr/libexec/banana/run-t2mgba | sha256sum -c -
sh -n native-gba/run-t2mgba
for marker in 'TAP FOR MENU' 'LAYERS' 'T2MGBA_PREFS_FILE'; do
  strings "$gba" | grep -F "$marker" >/dev/null
done
if strings "$gba" | grep -F 'CHANGING RESOLUTION' >/dev/null; then
  echo 'In-game resolution restart unexpectedly retained' >&2
  exit 1
fi
sudo install -m755 "$gba" rootfs/usr/bin/t2mgba
sudo install -m755 native-gba/run-t2mgba rootfs/usr/libexec/banana/run-t2mgba
sudo python3 tools/menu-cleanup/rootfs.py rootfs
sh -n rootfs/usr/bin/banana-ui-session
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
assert changed=={"usr/bin/banana-ui", "usr/bin/bananads", "etc/banana/systems.conf",
                 "usr/bin/banana-ui-session", "etc/banana/version",
                 "usr/bin/t2mgba", "usr/libexec/banana/run-t2mgba"}, changed
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
