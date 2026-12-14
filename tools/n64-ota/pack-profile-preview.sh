#!/bin/bash
set -euo pipefail
tag=v3.0.0-dev.49413200987
base="banana-rgds-3.0.0-dev.49413200987.update.tar"
mkdir -p base original ota
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/$base" > "base/$base"
echo "aae060ed42b3097bf3d0d17f44512326fe831dd6be85c9a09b6e3d8fa33bdbd6  base/$base" | sha256sum -c -
sudo tar --numeric-owner -xf "base/$base" -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" = 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = 3.0.0-dev.49413200987
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
sudo install -m755 native/mupen64plus-video-GLideN64.so rootfs/usr/lib/azeez-n64/lib/
sudo install -m755 tools/n64-ota/run-n64-standalone rootfs/usr/libexec/banana/
sudo install -m644 tools/n64-ota/rom_geometry.py rootfs/usr/libexec/banana/
test -f rootfs/usr/bin/BasiliskII
version=3.0.0-dev.$GITHUB_RUN_ID
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
manifest = runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
before,after = map(lambda name:manifest(Path(name)), ("old-rootfs","verified-rootfs"))
changed = {p for p in before.keys() | after.keys() if before.get(p) != after.get(p)}
assert changed == {
    "usr/lib/azeez-n64/lib/mupen64plus-video-GLideN64.so",
    "usr/libexec/banana/run-n64-standalone", "usr/libexec/banana/rom_geometry.py",
    "etc/banana/version",
}, changed
print("PASS: preserves kernel, DTB, Mac emulator, other cores, modes, UI and data.")
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
cp native/gliden64-corresponding-source.tar.gz ota/
(cd ota; sha256sum *.update.tar gliden64-corresponding-source.tar.gz > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
