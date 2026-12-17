#!/bin/bash
set -euo pipefail
base=3.0.7
version=${OTA_VERSION:?}
test "$version" = 3.0.8
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/banana-rgds-$base.update.tar" -o baseline.tar
echo '85e224e42c6931d0c77b94a2af9808309aabc59723e977411fc45de17a1c1b3e  baseline.tar' | sha256sum -c -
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
lib=usr/lib/azeez-n64/lib/rgds-n64-companion.so
run=usr/libexec/banana/run-n64-standalone
src=usr/lib/azeez-n64/N64-GUI-SOURCES.md
checklib=native/rgds-n64-companion.so
readelf -h "$checklib" | grep 'Machine:.*AArch64'
nm -D "$checklib" | grep -Fq SDL_PumpEvents
readelf -d "$checklib" | sed -n 's/.*Shared library: \[\([^]]*\)\].*/\1/p' | sort -u >/tmp/n64-needed
while read -r so; do
  test -e "old-rootfs/usr/lib/$so" || test -e "old-rootfs/lib/$so"
done </tmp/n64-needed
sudo install -m755 "$checklib" "rootfs/$lib"
sudo install -m755 tools/n64-ota/run-n64-standalone "rootfs/$run"
sudo install -m644 tools/n64-ota/N64-GUI-SOURCES.md "rootfs/$src"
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
 "etc/banana/version","usr/lib/azeez-n64/lib/rgds-n64-companion.so",
 "usr/libexec/banana/run-n64-standalone","usr/lib/azeez-n64/N64-GUI-SOURCES.md"
},changed
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
