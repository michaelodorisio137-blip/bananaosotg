#!/bin/bash
set -euo pipefail
version=${OTA_VERSION:?}
base=3.0.1
file=banana-rgds-$base.update.tar
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/$file" -o baseline.tar
echo "c456d0b63aaf26820138da889869c12f4ba597c528f84a6427defd0f9aa2d0b2  baseline.tar" | sha256sum -c -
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
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\]/\1/p' | sort; }
gba=native-gba/t2mgba
readelf -h "$gba" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/t2mgba) <(needed "$gba")
for marker in 'TAP FOR MENU' 'LAYERS' 'T2MGBA_PREFS_FILE' 'extended_layers' 'ON: LCD  EXTEND: LCD + MARGIN'; do
  strings "$gba" | grep -F "$marker" >/dev/null
done
if strings "$gba" | grep -F 'CHANGING RESOLUTION' >/dev/null; then
  echo 'In-game resolution restart unexpectedly retained' >&2
  exit 1
fi
sudo install -m755 "$gba" rootfs/usr/bin/t2mgba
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
assert changed=={"usr/bin/t2mgba", "etc/banana/version"}, changed
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
