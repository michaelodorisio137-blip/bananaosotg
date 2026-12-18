#!/bin/bash
set -euo pipefail
base=3.0.12
version=${OTA_VERSION:?}
test "$version" = 3.0.13
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/banana-rgds-$base.update.tar" -o baseline.tar
echo '684241bb65c2ceb5f26db47efb2c3a96c8622b86509e170bf97cfc0681caeb6b  baseline.tar' | sha256sum -c -
mkdir original ota
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "$base"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
launcher=usr/libexec/banana/run-n64-standalone
test -x "old-rootfs/$launcher"
lib=old-rootfs/usr/lib/azeez-n64/lib/libmupen64plus.so.2
readelf -h "$lib" | grep 'Machine:.*AArch64'
strings "$lib" >/tmp/michael64-core.strings
grep -Fx 'Starting R4300 emulator: Dynamic Recompiler' /tmp/michael64-core.strings
sudo install -m755 tools/n64-ota/run-n64-standalone "rootfs/$launcher"
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/gliden64-corresponding-source.tar.gz" -o ota/gliden64-corresponding-source.tar.gz
echo '46944b37ad01f7dc84fc61ca9c2dc974f4fbc078515f6a7332f7e888b86bc4c3  ota/gliden64-corresponding-source.tar.gz' | sha256sum -c -
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
m=runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
before,after=map(lambda p:m(Path(p)),("old-rootfs","verified-rootfs"))
changed={p for p in before.keys()|after.keys() if before.get(p)!=after.get(p)}
assert changed=={
 "etc/banana/version","usr/libexec/banana/run-n64-standalone"
},changed
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
