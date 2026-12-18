#!/bin/bash
set -euo pipefail
base=3.0.11
version=${OTA_VERSION:?}
test "$version" = 3.0.12
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/banana-rgds-$base.update.tar" -o baseline.tar
echo 'c5f7c50442fce00f9c1d3ae85b1b7388d92775381ad843140b9d3ea245034a09  baseline.tar' | sha256sum -c -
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
lib=usr/lib/azeez-n64/lib/mupen64plus-video-GLideN64.so
renderer=native/mupen64plus-video-GLideN64.so
menu=usr/lib/azeez-n64/lib/rgds-n64-companion.so
launcher=usr/libexec/banana/run-n64-standalone
test -s "old-rootfs/$menu"
(cd native; sha256sum -c SHA256SUMS)
echo 'd3206c3f5cf57a8ebcc29729837fb9f5c1645a6c571e68aa08a178db2e950b36  old-rootfs/usr/lib/azeez-n64/share/mupencheat.txt' | sha256sum -c -
readelf -h native/rgds-n64-companion.so | grep 'Machine:.*AArch64'
for symbol in SDL_PumpEvents SDL_GL_SwapWindow; do
  nm -D --defined-only native/rgds-n64-companion.so | awk '{print $3}' | grep -Fx "$symbol"
done
cmp tools/n64-ota/run-n64-standalone "old-rootfs/$launcher"
readelf -h "$renderer" | grep 'Machine:.*AArch64'
for symbol in PluginStartup PluginShutdown PluginGetVersion InitiateGFX ProcessDList ProcessRDPList UpdateScreen RomOpen RomClosed; do
  nm -D --defined-only "$renderer" | awk '{print $3}' | grep -Fx "$symbol"
done
for marker in AZEEZ_N64_PROFILE_RECT AZEEZ_N64_LIVE_GEOMETRY AZEEZ_N64_KEEP_STAGING_READBACK; do
  strings "$renderer" | grep -Fx "$marker"
done
readelf -d "$renderer" native/rgds-n64-companion.so | sed -n 's/.*Shared library: \[\([^]]*\)\].*/\1/p' > /tmp/renderer-needed
test -s /tmp/renderer-needed
while read -r so; do
  test -e "old-rootfs/usr/lib/$so" || test -e "old-rootfs/lib/$so" || test -e "old-rootfs/usr/lib/azeez-n64/lib/$so" || { echo "Missing runtime library: $so"; exit 1; }
done </tmp/renderer-needed
sudo install -m755 "$renderer" "rootfs/$lib"
sudo install -m755 native/rgds-n64-companion.so "rootfs/$menu"
test -s native/gliden64-corresponding-source.tar.gz
tar -tzf native/gliden64-corresponding-source.tar.gz >/tmp/gliden64-source-list
grep -Fx GLideN64/src/GraphicsDrawer.cpp /tmp/gliden64-source-list
install -m644 native/gliden64-corresponding-source.tar.gz ota/gliden64-corresponding-source.tar.gz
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
 "etc/banana/version","usr/lib/azeez-n64/lib/mupen64plus-video-GLideN64.so",
 "usr/lib/azeez-n64/lib/rgds-n64-companion.so"
},changed
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
