#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root="$PWD"
src="$root/n64-source"
mkdir -p "$src"
get() {
    local repo="$1" sha="$2" dest="$3"
    git init -q "$src/$dest"
    git -C "$src/$dest" fetch --depth=1 "https://github.com/$repo.git" "$sha"
    git -C "$src/$dest" checkout -q --detach FETCH_HEAD
    test "$(git -C "$src/$dest" rev-parse HEAD)" = "$sha"
    git -C "$src/$dest" submodule update --init --recursive
}
get mupen64plus/mupen64plus-core eb403312affbf1e17ad3338367e9a998b2dc90a0 mupen64plus-core
get mupen64plus/mupen64plus-ui-console 53926825bbefafa128e035e6ce05fb2f129065b4 console
get mupen64plus/mupen64plus-audio-sdl 2622ef76a67264c0576a5e7dd81d13a564937207 audio
get mupen64plus/mupen64plus-input-sdl 744d5c02840dbcaad2e8ebbd762409328fc536cd input
get mupen64plus/mupen64plus-rsp-cxd4 2a4a30094fdb9f593157cfec978c6560212752fd rsp
get Rosalie241/parallel-rdp-standalone 7d1281997ff5a03378c9dd51fefb164cdb4e7877 video
get gonetz/GLideN64 a04081ad6a966a9413bea63a55f502e0dc98bb18 gliden64
api="$src/mupen64plus-core/src/api"
make -C BananaLinux sdl2-rgds libpng-rgds zlib-rgds libdrm-rgds
host="$root/BananaLinux/output/rgds/host"
cc=$(find "$host/bin" -maxdepth 1 -name 'aarch64*-gcc' ! -name '*-gcc-*' -print -quit)
test -n "$cc"
prefix=$(printf '%s' "$cc" | sed 's/gcc$//')
sysroot=$("$cc" -print-sysroot)
export PATH="$host/bin:$PATH"
export PKG_CONFIG_SYSROOT_DIR="$sysroot"
export PKG_CONFIG_LIBDIR="$sysroot/usr/lib/pkgconfig:$sysroot/usr/share/pkgconfig"
pkg="$host/bin/pkg-config"
test -x "$pkg"
"$pkg" --modversion sdl2 libpng zlib
common=(HOST_CPU=aarch64 CROSS_COMPILE="$prefix" PKG_CONFIG="$pkg" OPTFLAGS="-O3 -mcpu=cortex-a55" APIDIR="$api")
make -C "$src/mupen64plus-core/projects/unix" -j4 "${common[@]}" OSD=0 USE_GLES=1 NETPLAY=0 VULKAN=1 "VULKAN_CFLAGS=-I$src/video/vulkan-headers/include" VULKAN_LDLIBS= all
for item in console audio input rsp; do
    make -C "$src/$item/projects/unix" -j4 "${common[@]}" all
done
# Some upstream Makefiles default to a prerequisite rather than the binary.
# Fail at the actual build stage, not after spending time on both renderers.
test -x "$src/console/projects/unix/mupen64plus"
test -f "$src/mupen64plus-core/projects/unix/libmupen64plus.so.2.0.0"
python3 tools/n64-standalone/renderer-probe.py "$src/video"
python3 tools/n64-standalone/canvas-scanout.py "$src/video"
cmake -S "$src/video" -B "$src/video/build-azeez" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
    -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="${prefix}g++" \
    -DCMAKE_C_FLAGS="-mcpu=cortex-a55" -DCMAKE_CXX_FLAGS="-mcpu=cortex-a55" \
    -DCONFIG_GUI=OFF
cmake --build "$src/video/build-azeez" --parallel 4
python3 tools/n64-standalone/gl-rgds.py "$src/gliden64"
python3 tools/n64-standalone/gl-edge-pass.py "$src/gliden64"
cmake -S "$src/gliden64/src" -B "$src/gliden64/build-azeez" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
    -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="${prefix}g++" \
    -DCMAKE_FIND_ROOT_PATH="$sysroot" -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \
    -DCMAKE_C_FLAGS="-mcpu=cortex-a55" -DCMAKE_CXX_FLAGS="-mcpu=cortex-a55" \
    -DEGL=ON -DMESA=ON -DMUPENPLUSAPI=ON -DMUPENPLUSAPI_GLIDENUI=OFF \
    -DNO_OSD=ON -DNOHQ=ON -DUSE_IPO=OFF
cmake --build "$src/gliden64/build-azeez" --parallel 4
out="$root/n64-native-output"
mkdir -p "$out/bin" "$out/lib" "$out/share"
install -m755 "$src/console/projects/unix/mupen64plus" "$out/bin/"
install -m755 "$src/mupen64plus-core/projects/unix/libmupen64plus.so.2.0.0" "$out/lib/"
ln -s libmupen64plus.so.2.0.0 "$out/lib/libmupen64plus.so.2"
for item in audio input rsp; do
    find "$src/$item/projects/unix" -maxdepth 1 -type f -name 'mupen64plus-*.so' -exec install -m755 '{}' "$out/lib/" \;
done
install -m755 "$src/video/build-azeez/mupen64plus-video-parallel.so" "$out/lib/"
install -m755 "$src/gliden64/build-azeez/plugin/Release/mupen64plus-video-GLideN64.so" "$out/lib/"
read -r -a shim_deps <<< "$("$pkg" --cflags --libs sdl2 libdrm)"
"$cc" -std=c11 -O2 -mcpu=cortex-a55 -Wall -Wextra -Werror -shared -fPIC \
    -I"$src/video/vulkan-headers/include" tools/n64-ota/vulkan-display.c \
    -o "$out/lib/rgds-vulkan-display.so" "${shim_deps[@]}" -ldl
"$cc" -std=c11 -O2 -mcpu=cortex-a55 -Wall -Wextra -Werror -shared -fPIC -Wl,-z,defs \
    tools/n64-ota/companion-display.c -o "$out/lib/rgds-n64-companion.so" "${shim_deps[@]}" -ldl
nm -D "$out/lib/rgds-n64-companion.so" | grep -F 'SDL_GL_SwapWindow' >/dev/null
nm -D "$out/lib/rgds-vulkan-display.so" | grep -F 'SDL_Vulkan_CreateSurface' >/dev/null
install -m755 tools/n64-standalone/launch "$out/run-n64"
cp "$src/gliden64"/ini/GLideN64*.ini "$out/share/"
cp -r "$src/mupen64plus-core"/data/* "$out/share/"
cp "$src/input/data/InputAutoCfg.ini" "$out/share/"
for f in "$out/bin/"* "$out/lib/"*.so*; do readelf -h "$f" | grep -q AArch64; done
for f in mupen64plus-audio-sdl.so mupen64plus-input-sdl.so mupen64plus-rsp-cxd4.so mupen64plus-video-parallel.so mupen64plus-video-GLideN64.so; do test -f "$out/lib/$f"; done
nm -D "$out/lib/mupen64plus-video-parallel.so" | grep -F 'ProcessRDPList' > /dev/null
nm -D "$out/lib/mupen64plus-video-GLideN64.so" | grep -F 'ProcessDList' > /dev/null
sh -n "$out/run-n64"
nm -D "$out/lib/libmupen64plus.so.2.0.0" | grep -F 'CoreDoCommand' > /dev/null
strings "$out/lib/mupen64plus-video-GLideN64.so" | grep -F "AZN64 OpenGL:" >/dev/null
strings "$out/lib/mupen64plus-video-parallel.so" | grep -F "AZN64 VI" >/dev/null
cp tools/n64-standalone/RENDERING.md "$out/"
git rev-parse HEAD > "$out/SOURCE-COMMIT"
printf 'Standalone AArch64 Vulkan and OpenGL ES component build. Hardware output, game coverage and RG DS performance require device testing.\n' > "$out/STATUS.txt"
(cd "$out"; find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS; sha256sum -c SHA256SUMS)
