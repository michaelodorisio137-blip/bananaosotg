#!/bin/bash
set -euo pipefail
base=3.0.14
version=${OTA_VERSION:?}
test "$version" = 3.0.14.1
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/banana-rgds-$base.update.tar" -o baseline.tar
echo '2a0f927dd72e4e5a36f2e41a4f4407ddafad8268805b0183008e548c1a8c557b  baseline.tar' | sha256sum -c -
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
# Build only the menu and input plugin against the actual released target
# libraries, avoiding the unrelated Mesa/whole-firmware rebuild.
board="$PWD/rootfs"
links="$PWD/board-links"
mkdir "$links"
for pair in freetype:libfreetype.so.6 drm:libdrm.so.2 z:libz.so.1 asound:libasound.so.2 SDL2:libSDL2-2.0.so.0; do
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
# Compile isolated Mupen input plugin, no renderer or GPU dependency.
mkdir -p n64-source native
get() { git init -q "$3"; git -C "$3" fetch --depth=1 "https://github.com/$1.git" "$2"; git -C "$3" checkout -q --detach FETCH_HEAD; test "$(git -C "$3" rev-parse HEAD)" = "$2"; }
get mupen64plus/mupen64plus-core eb403312affbf1e17ad3338367e9a998b2dc90a0 n64-source/core
get mupen64plus/mupen64plus-input-sdl 744d5c02840dbcaad2e8ebbd762409328fc536cd n64-source/input
python3 tools/michael64-ota/apply-n64-mirror.py n64-source/input
make -C n64-source/input/projects/unix -j4 HOST_CPU=aarch64 CROSS_COMPILE=aarch64-linux-gnu- PKG_CONFIG=pkg-config OPTFLAGS="-O3 -mcpu=cortex-a55" APIDIR="$PWD/n64-source/core/src/api" SDL_CFLAGS="$(pkg-config --cflags sdl2) -DSDL_DISABLE_IMMINTRIN_H -I$PWD/cross-inc -idirafter /usr/include" SDL_LDLIBS="$linkflags -lSDL2" all
plugin=n64-source/input/projects/unix/mupen64plus-input-sdl.so
readelf -h "$plugin" | grep 'Machine:.*AArch64'
nm -D --defined-only "$plugin" | grep ' GetKeys$'
sudo install -m755 "$plugin" rootfs/usr/lib/azeez-n64/lib/mupen64plus-input-sdl.so
# Verified distinct OpenGL test renderer, not a replacement of the old one.
run=50353106691
test "$(gh api "repos/$GITHUB_REPOSITORY/actions/runs/$run" --jq .head_sha)" = 6cc442ca27ceeeb140c5a371b9c610992a499a74
test "$(gh api "repos/$GITHUB_REPOSITORY/actions/runs/$run" --jq .conclusion)" = success
gh api "repos/$GITHUB_REPOSITORY/actions/artifacts/17252780272/zip" > renderer.zip
echo 'e2898f94327f92312e46502dcf231da7793ceb09ab1803d2aeb230ac560b0586  renderer.zip' | sha256sum -c -
mkdir renderer-verified
unzip -q renderer.zip -d renderer-verified
renderer=$(find renderer-verified -name mupen64plus-video-GLideN64.so -type f -print -quit)
srcarchive=$(find renderer-verified -name gliden64-corresponding-source.tar.gz -type f -print -quit)
test -s "$renderer"; test -s "$srcarchive"
readelf -h "$renderer" | grep 'Machine:.*AArch64'
nm -D --defined-only "$renderer" | grep ' ProcessDList$'
sudo install -m755 "$renderer" rootfs/usr/lib/azeez-n64/lib/mupen64plus-video-GLideN64-test.so
install -m644 "$srcarchive" ota/gliden64-test-corresponding-source.tar.gz
tar --exclude=.git --exclude='*.o' --exclude='*.so' -czf ota/mupen64plus-input-sdl-corresponding-source.tar.gz -C n64-source input

cflags="-O2 -mcpu=cortex-a55 -idirafter /usr/include -I$PWD/cross-inc"
ui="$PWD/ui-recipes/BananaLinux/ui"
# Header and code sources were patched in the exact released UI recipe.
make -C "$ui" banana-ui -j4 CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ CXXFLAGS="$cflags" LDFLAGS="$linkflags"
readelf -h "$ui/banana-ui" | grep 'Machine:.*AArch64'
for label in 'Michael64 Experimental: 64DD' 'Michael64 Experimental: cartridge test' 'experimental_dd' 'experimental_cart' 'OpenGL ES 240p (2x)' 'OpenGL ES 240p (renderer test)' 'opengl240test' 'CPAD Games' 'MikeOS '; do
  strings "$ui/banana-ui" | grep -F -- "$label" >/dev/null
done
# Headless native ARM64 startup uses the shipped sysroot; both mode tokens
# must be accepted by production defaults and present in the production binary.
mkdir -p headless/{roms,data}
qemu-aarch64 -L "$board" "$ui/banana-ui" --headless "$PWD/headless/render-" --assets "$ui/assets/rnds" --roms "$PWD/headless/roms" --data "$PWD/headless/data" --systems "$board/etc/banana/systems.conf" --script 'home 0; shot home'
test -s headless/render-home-top.png
test -s headless/render-home-bot.png
readelf -d "$ui/banana-ui" | grep NEEDED
sudo install -m755 "$ui/banana-ui" rootfs/usr/bin/banana-ui

sudo install -m755 tools/michael64-ota/run-n64-standalone rootfs/usr/libexec/banana/run-n64-standalone
sudo install -m644 tools/michael64-ota/michael64_experimental.py rootfs/usr/libexec/banana/michael64_experimental.py
sudo python3 tools/michael64-ota/share-policy.py rootfs/usr/libexec/banana/share
sh -n rootfs/usr/libexec/banana/share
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
a,b=map(lambda n:m(Path(n)),("old-rootfs","verified-rootfs"))
changed={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
assert changed=={
 "etc/banana/version","usr/bin/banana-ui","usr/libexec/banana/run-n64-standalone",
 "usr/libexec/banana/michael64_experimental.py","usr/libexec/banana/share",
 "usr/lib/azeez-n64/lib/mupen64plus-input-sdl.so",
 "usr/lib/azeez-n64/lib/mupen64plus-video-GLideN64-test.so"
},changed
print("PASS: strictly limited menu, N64 input/launch, SMB and version changes")
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
