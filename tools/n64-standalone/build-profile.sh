#!/bin/bash
set -euo pipefail
repo="$PWD"
glide_commit=a04081ad6a966a9413bea63a55f502e0dc98bb18
git init -q GLideN64
git -C GLideN64 fetch --depth=1 https://github.com/gonetz/GLideN64.git "$glide_commit"
git -C GLideN64 checkout -q --detach FETCH_HEAD
test "$(git -C GLideN64 rev-parse HEAD)" = "$glide_commit"
git -C GLideN64 submodule update --init --recursive
python3 tools/n64-standalone/gl-edge-pass.py GLideN64
python3 tools/n64-standalone/gl-rgds.py GLideN64
python3 tools/n64-standalone/gl-profile-pass.py GLideN64
python3 tools/n64-standalone/gl-live-profile.py GLideN64
python3 tools/n64-standalone/gl-frustum.py GLideN64
g++ -std=c++17 -O2 -Wall -Wextra -Werror -IGLideN64/src tools/n64-standalone/frustum-test.cpp -o /tmp/n64-frustum-test
/tmp/n64-frustum-test
python3 tools/n64-standalone/gl-native-depth.py GLideN64
ulimit -c 0
# Capture a real negative control against the 3.0.9 visibility gate.
if python3 tools/n64-standalone/test-early-visible.py GLideN64 > /tmp/stock-gate.log 2>&1; then
  echo 'Expected the 3.0.9 geometry gate to fail'
  exit 1
fi
grep -F 'Assertion' /tmp/stock-gate.log | grep -F 'gSPCullVertices'
python3 tools/n64-standalone/gl-early-visible.py GLideN64
python3 tools/n64-standalone/test-early-visible.py GLideN64
python3 tools/n64-standalone/gl-extend-sprites.py GLideN64
python3 tools/n64-standalone/gl-extend-backgrounds.py GLideN64
python3 tools/n64-standalone/test-sprite-edge.py GLideN64
g++ -std=c++17 -O2 -Wall -Wextra -Werror -IGLideN64/src tools/n64-standalone/test-centered-coverage.cpp -o /tmp/mike-stock-coverage
ulimit -c 0
if /tmp/mike-stock-coverage >/tmp/mike-stock-coverage.log 2>&1; then
  echo 'Expected smaller centered scene to fail old policy'
  exit 1
fi
grep -E 'Assertion.*edge::outer' /tmp/mike-stock-coverage.log
python3 tools/n64-standalone/gl-centered-coverage.py GLideN64
g++ -std=c++17 -O2 -Wall -Wextra -Werror -IGLideN64/src tools/n64-standalone/test-centered-coverage.cpp -o /tmp/mike-wide-coverage
python3 tools/n64-standalone/gl-edge-raster-test.py /tmp/mike-wide-coverage
python3 tools/n64-standalone/test-early-visible.py GLideN64
python3 tools/n64-standalone/test-sprite-edge.py GLideN64
python3 tools/n64-standalone/split-depth-test.py GLideN64
python3 tools/n64-standalone/gl-native-readback.py GLideN64
python3 tools/n64-standalone/gl-speed-trace.py GLideN64
python3 tools/n64-standalone/gl-native-pack.py GLideN64
python3 tools/n64-standalone/gl-phase-trace.py GLideN64
python3 tools/n64-standalone/native-readback-test.py
python3 tools/n64-standalone/test-draw-reuse.py GLideN64 50000
python3 tools/n64-standalone/gl-runtime-speed.py GLideN64
python3 tools/n64-standalone/test-draw-reuse.py GLideN64
g++ -std=c++17 -Wall -Wextra -Werror -O2 -IGLideN64/src tools/n64-standalone/test-runtime-speed.cpp -o /tmp/mike-runtime-speed
/tmp/mike-runtime-speed
ulimit -c 0
if python3 tools/n64-standalone/test-preserve-native-z.py GLideN64 >/tmp/mike-z-old.log 2>&1; then exit 1; fi
grep -F 'outside-only wrote native depth' /tmp/mike-z-old.log
python3 tools/n64-standalone/gl-preserve-native-z.py GLideN64
python3 tools/n64-standalone/test-preserve-native-z.py GLideN64
python3 tools/n64-standalone/gl-l3-texture-filter.py GLideN64
python3 tools/n64-standalone/test-l3-texture-filter.py GLideN64
git -C GLideN64 diff --check
for f in gSP.cpp FrameBuffer.cpp GraphicsDrawer.cpp SoftwareRender.cpp Graphics/ColorBufferReader.cpp BufferCopy/ColorBufferToRDRAM.cpp Performance.cpp DepthBufferRender/ClipPolygon.cpp uCodes/S2DEX.cpp; do
    g++ -std=c++17 -fsyntax-only -IGLideN64/src -IGLideN64/src/inc -IGLideN64/src/Graphics \
        -D__UNIX__ -DMUPENPLUSAPI "GLideN64/src/$f"
done
# Use the pinned published board libraries rather than rebuilding Mesa/SDL.
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v3.0.14/banana-rgds-3.0.14.update.tar" -o renderer-baseline.tar
echo '2a0f927dd72e4e5a36f2e41a4f4407ddafad8268805b0183008e548c1a8c557b  renderer-baseline.tar' | sha256sum -c -
mkdir renderer-baseline
sudo tar --numeric-owner -xf renderer-baseline.tar -C renderer-baseline
root=$(find renderer-baseline -name rootfs.squashfs -print -quit)
(cd "$(dirname "$root")"; sha256sum -c sha256sums)
sudo unsquashfs -d renderer-rootfs "$root"
sysroot="$repo/renderer-rootfs"
links="$repo/renderer-links"
mkdir "$links"
for pair in EGL:libEGL.so.1 GLESv2:libGLESv2.so.2 drm:libdrm.so.2 z:libz.so.1 png:libpng16.so.16 freetype:libfreetype.so.6; do
    name=${pair%:*}; so=${pair#*:}
    f=$(find "$sysroot/usr/lib" -name "$so" -print -quit)
    test -n "$f"
    [[ "$(realpath "$f")" == "$sysroot/"* ]]
    ln -s "$(realpath "$f")" "$links/lib$name.so"
done
cc=aarch64-linux-gnu-gcc
prefix=aarch64-linux-gnu-
CXX="${prefix}g++" python3 tools/n64-standalone/test-native-pack.py
mkdir -p native
git -C GLideN64 diff -- src > native/gliden64-azeezos.patch
tar --exclude=.git -czf native/gliden64-corresponding-source.tar.gz GLideN64
cmake -S GLideN64/src -B GLideN64/build-azeez -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
    -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="${prefix}g++" \
    -DCMAKE_FIND_ROOT_PATH="$sysroot" -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH \
    -DCMAKE_C_FLAGS="-mcpu=cortex-a55 -idirafter /usr/include -I/usr/include/libdrm" -DCMAKE_CXX_FLAGS="-mcpu=cortex-a55 -idirafter /usr/include -I/usr/include/libdrm" \
    -DCMAKE_SHARED_LINKER_FLAGS="-L$links -Wl,-rpath-link,$sysroot/usr/lib -Wl,-rpath-link,$sysroot/lib" \
    -DEGL=ON -DMESA=ON -DMUPENPLUSAPI=ON -DMUPENPLUSAPI_GLIDENUI=OFF \
    -DNO_OSD=ON -DNOHQ=ON -DUSE_IPO=OFF
cmake --build GLideN64/build-azeez --parallel 4
install -m755 GLideN64/build-azeez/plugin/Release/mupen64plus-video-GLideN64.so native/
p=native/mupen64plus-video-GLideN64.so
readelf -h "$p" | grep 'Machine:.*AArch64'
nm -D "$p" | grep -F ProcessDList >/dev/null
strings "$p" | grep -Fx AZEEZ_N64_PROFILE_RECT >/dev/null
strings "$p" | grep -Fx AZEEZ_N64_LIVE_GEOMETRY >/dev/null


