#!/bin/bash
set -euo pipefail
base=3.0.23
version=${OTA_VERSION:?}
test "$version" = 3.0.24
mkdir native original ota
url="https://github.com/$GITHUB_REPOSITORY/releases/download/v$base"
curl -fsSL --retry 4 "$url/banana-rgds-$base.update.tar" -o baseline.tar
echo '6f3e32a146121782e85fcb57bdc0233d79aced7352114da11268999aade2c306  baseline.tar' | sha256sum -c -
for srcfile in gliden64-corresponding-source.tar.gz gliden64-test-corresponding-source.tar.gz mupen64plus-input-sdl-corresponding-source.tar.gz; do
    curl -fsSL --retry 4 "$url/$srcfile" -o "ota/$srcfile"
done
sha256sum -c - <<'SUMS'
46944b37ad01f7dc84fc61ca9c2dc974f4fbc078515f6a7332f7e888b86bc4c3  ota/gliden64-corresponding-source.tar.gz
31f97e48711dc2825aa53c70d8e148888ea92c3a7aa2e10f66540fe61f4a6c49  ota/gliden64-test-corresponding-source.tar.gz
5f23b93d14f7840c0a2d30ef47b3d50fade62d5f511622186d3f80436b904d41  ota/mupen64plus-input-sdl-corresponding-source.tar.gz
SUMS

sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "$base"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -no-progress -d old-rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -no-progress -d rootfs "$dir/rootfs.squashfs"
board="$PWD/rootfs"
links="$PWD/board-links"
mkdir "$links"
for pair in freetype:libfreetype.so.6 drm:libdrm.so.2 z:libz.so.1 asound:libasound.so.2; do
  name=${pair%:*}; so=${pair#*:}
  f=$(find "$board/usr/lib" -name "$so" -print -quit)
  test -n "$f"
  # The rootfs's symlinks are usually relative SONAME aliases.
  [[ "$(realpath "$f")" == "$board/"* ]] 
  ln -s "$(realpath "$f")" "$links/lib$name.so"
done
linkflags="-L$links -Wl,-rpath-link,$board/usr/lib -Wl,-rpath-link,$board/lib"
# Use cross compiler's real architecture-specific system headers first.
# Vendor libraries' public headers are architecture independent.
# Debian/Ubuntu SDL includes an architecture-specific config; copy only SDL's
# config header to an isolated header tree, not the host libc include path.
mkdir -p cross-inc/SDL2
if test -f /usr/include/x86_64-linux-gnu/SDL2/_real_SDL_config.h; then
    sed -E "/^#define HAVE_(IMMINTRIN|MMINTRIN|XMMINTRIN|EMMINTRIN|PMMINTRIN|TMMINTRIN|SMMINTRIN|NMMINTRIN|AVXINTRIN)_H/d" /usr/include/x86_64-linux-gnu/SDL2/_real_SDL_config.h > cross-inc/SDL2/_real_SDL_config.h
fi
ui="$PWD/ui-recipes/BananaLinux/ui"
theme="$PWD/rgds-ds-classic.json"
make -C "$ui" banana-ui -j4 CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ CXXFLAGS="-O2 -mcpu=cortex-a55 -idirafter /usr/include" LDFLAGS="$linkflags"
readelf -h "$ui/banana-ui" | grep 'Machine:.*AArch64'
for marker in 'MikeOS ' 'CPAD Games' experimental_cart experimental_dd; do
    strings "$ui/banana-ui" | grep -F "$marker" >/dev/null
done
bash tools/played-dot/test.sh "$ui/banana-ui" "$ui/assets/rnds" "$theme" qemu-aarch64 -L "$board"
sudo install -m755 "$ui/banana-ui" rootfs/usr/bin/banana-ui
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4 -no-progress
sudo unsquashfs -no-progress -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
manifest=runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
a,b=map(lambda name:manifest(Path(name)),("old-rootfs","verified-rootfs"))
changed={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
expected={"etc/banana/version", "usr/bin/banana-ui"}
assert changed==expected, sorted(changed)
print("PASS: only the menu binary and OTA version changed")
PY
test "$(cat verified-rootfs/etc/banana/version)" = "$version"
cmp "$ui/banana-ui" verified-rootfs/usr/bin/banana-ui
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
asset=banana-rgds-$version.update.tar
sudo tar --numeric-owner -cf "ota/$asset" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/$asset"
test "$(stat -c %s "ota/$asset")" -le 268435456
(cd ota; sha256sum "$asset" > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt; cat SHA256SUMS-rgds.txt)
