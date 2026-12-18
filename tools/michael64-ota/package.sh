#!/bin/bash
set -euo pipefail
base=3.0.13
version=${OTA_VERSION:?}
test "$version" = 3.0.14
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/banana-rgds-$base.update.tar" -o baseline.tar
echo 'f1934394cfadafb69f53eeb8ed649285bccb1cafb60415287475907412e2a3d2  baseline.tar' | sha256sum -c -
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

src=experimental/fresh64
mkdir native
aarch64-linux-gnu-g++ -std=c++17 -O2 -Wall -Wextra -Werror -DFRESH64_RGDS -static-libstdc++ -static-libgcc "$src/fresh64.cpp" -ldl -o native/michael64
readelf -h native/michael64 | grep 'Machine:.*AArch64'
# Execute actual ARM64 core against the pinned board's loader and libraries.
qemu-aarch64 -L "$PWD/rootfs" native/michael64 native/arm64.ppm
cmp native/arm64.ppm host-smoke.ppm
find rootfs/usr/lib rootfs/lib -name 'libSDL2-2.0.so.0' -print -quit | grep .
python3 "$src/make_launcher_ndd.py" native/Michael64_Launcher.ndd
test "$(stat -c %s native/Michael64_Launcher.ndd)" -eq 64931840

launcher=usr/libexec/banana/run-n64-standalone
cmp "old-rootfs/$launcher" tools/n64-ota/run-n64-standalone
sudo install -m755 tools/michael64-ota/run-n64-standalone "rootfs/$launcher"
sudo install -m644 tools/michael64-ota/michael64_experimental.py rootfs/usr/libexec/banana/michael64_experimental.py
sudo install -Dm755 native/michael64 rootfs/usr/lib/michael64-experimental/michael64
sudo install -m644 native/Michael64_Launcher.ndd rootfs/usr/lib/michael64-experimental/Michael64_Launcher.ndd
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
 "etc/banana/version","usr/libexec/banana/run-n64-standalone",
 "usr/libexec/banana/michael64_experimental.py","usr/lib/michael64-experimental",
 "usr/lib/michael64-experimental/michael64","usr/lib/michael64-experimental/Michael64_Launcher.ndd"
},changed
print("PASS: no existing emulator binaries, menu, kernel, boot partition or settings changed")
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
