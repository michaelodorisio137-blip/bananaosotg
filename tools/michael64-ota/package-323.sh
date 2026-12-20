#!/bin/bash
# Replace only the Michael64 experimental core and the version.
set -euo pipefail
base=3.0.22
version=${OTA_VERSION:?}
test "$version" = 3.0.23
src=experimental/fresh64
test "$(git rev-parse "HEAD:$src")" = 6d4821af3a07e498f348f6260556d313b2f49cf5
mkdir native original ota
flags=(-pthread -std=c++17 -O3 -frounding-math -Wall -Wextra -Werror -DFRESH64_RGDS)
g++ "${flags[@]}" "$src/fresh64.cpp" -ldl -o native/host
native/host native/host.ppm
echo '62ad56bfecb6517a9c824ba0aaa792639743defa73c5ace2074d704c5db8e135  native/host.ppm' | sha256sum -c -
g++ -pthread -std=c++17 -O2 -Wall -Wextra -Werror -frounding-math "$src/rdp_compute_test.cpp" -ldl -o native/compute
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 native/compute
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 MICHAEL64_RENDERER=gles SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy native/host --rgds-smoke
g++ -pthread -std=c++17 -O2 -Wall -Wextra -Werror "$src/presentation_latch_test.cpp" -ldl -o native/latch
native/latch
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=offscreen SDL_RENDER_DRIVER=opengles2 SDL_AUDIODRIVER=dummy native/host --rgds-smoke
python3 tools/michael64-ota/test-launch.py
python3 tools/michael64-ota/test-64dd-library-install.py
g++ -std=c++17 -O2 -Wall -Wextra -Werror -I/usr/include/libdrm "$src/test_dd_bottom_kms.cpp" \
    -Wl,--wrap=dlopen,--wrap=dlclose,--wrap=dlsym,--wrap=ioctl,--wrap=mmap,--wrap=munmap -ldl -o native/bottom
native/bottom
python3 tools/michael64-ota/test-render-launch.py
aarch64-linux-gnu-g++ "${flags[@]}" -mcpu=cortex-a55 -static-libstdc++ -static-libgcc "$src/fresh64.cpp" -ldl -o native/michael64
aarch64-linux-gnu-strip --strip-unneeded native/michael64
aarch64-linux-gnu-g++ -std=c++17 -O3 -mcpu=cortex-a55 -Wall -Wextra -Werror "$src/rsp_core_test.cpp" -o native/arm-rsp
qemu-aarch64 -L /usr/aarch64-linux-gnu native/arm-rsp
aarch64-linux-gnu-g++ "${flags[@]}" -mcpu=cortex-a55 -static-libstdc++ -static-libgcc "$src/test_arm64_blocks.cpp" -ldl -o native/arm-blocks
qemu-aarch64 -L /usr/aarch64-linux-gnu native/arm-blocks
g++ -std=c++17 -O2 -Wall -Wextra -Werror "$src/test_linux_pad_evdev.cpp" -Wl,--wrap=open,--wrap=close,--wrap=read,--wrap=write,--wrap=ioctl -o native/pads
native/pads
readelf -h native/michael64 | grep 'Machine:.*AArch64'
readelf -d native/michael64 | grep NEEDED
python3 "$src/make_launcher_ndd.py" native/Michael64_Launcher.ndd
echo '6710e0711b29eba264816cea7a309f1f28561b904b56f933303ff074a14c74e4  native/Michael64_Launcher.ndd' | sha256sum -c -
url="https://github.com/$GITHUB_REPOSITORY/releases/download/v$base"
curl -fsSL --retry 4 "$url/banana-rgds-$base.update.tar" -o baseline.tar
echo '917f416e747e36d09a8b79b6c59427f0ad848c21bddc4bdfadf8ed539d8d6d35  baseline.tar' | sha256sum -c -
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
pkg=usr/lib/michael64-experimental
cmp rootfs/usr/libexec/banana/run-n64-standalone tools/michael64-ota/run-n64-standalone
for label in 'Michael64 Experimental: 64DD' 'Michael64 Experimental: cartridge test' experimental_dd experimental_cart; do
    strings rootfs/usr/bin/banana-ui | grep -F -- "$label" >/dev/null
done
for lib in libSDL2-2.0.so.0 libEGL.so.1 libGLESv2.so.2; do
    find rootfs/usr/lib rootfs/lib -name "$lib" -print -quit | grep .
done
# Identify the graphics stack in the actual board image.
find rootfs/usr/lib rootfs/lib \( -iname '*panfrost*' -o -iname '*mali*' -o -iname '*dri.so' -o -name 'libEGL*' \) -print | sort
# Show the release endpoint and asset selection in the shipped updater.
grep -rInE 'api.github.com/repos|releases\?per_page|SHA256SUMS-|releases/latest' rootfs/usr/libexec/banana | head -40 || true
sudo install -m755 native/michael64 "rootfs/$pkg/michael64"
cmp native/Michael64_Launcher.ndd "rootfs/$pkg/Michael64_Launcher.ndd"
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
expected={"etc/banana/version", "usr/lib/michael64-experimental/michael64"}
assert changed==expected, sorted(changed)
print("PASS: only the Michael64 binary and OTA version changed")
PY
test "$(cat verified-rootfs/etc/banana/version)" = "$version"
grep -F '[michael64dd]' verified-rootfs/etc/banana/systems.conf
test -x verified-rootfs/usr/libexec/banana/run-64dd-library
cmp tools/michael64-ota/michael64_experimental.py verified-rootfs/usr/libexec/banana/michael64_experimental.py
cmp native/michael64 "verified-rootfs/$pkg/michael64"
cmp native/Michael64_Launcher.ndd "verified-rootfs/$pkg/Michael64_Launcher.ndd"
qemu-aarch64 -L "$PWD/verified-rootfs" "verified-rootfs/$pkg/michael64" native/board.ppm
cmp native/host.ppm native/board.ppm
sha256sum "verified-rootfs/$pkg/michael64" native/board.ppm
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
asset=banana-rgds-$version.update.tar
sudo tar --numeric-owner -cf "ota/$asset" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/$asset"
test "$(stat -c %s "ota/$asset")" -le 268435456
(cd ota; sha256sum "$asset" > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt; cat SHA256SUMS-rgds.txt)
