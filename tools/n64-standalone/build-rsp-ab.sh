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
get mupen64plus/mupen64plus-rsp-hle 2798e65d6fc89d89aace0b0d779af6406809b940 rsp-hle
api="$src/mupen64plus-core/src/api"
make -C BananaLinux sdl2-rgds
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
"$pkg" --modversion sdl2
common=(HOST_CPU=aarch64 CROSS_COMPILE="$prefix" PKG_CONFIG="$pkg" OPTFLAGS="-O3 -mcpu=cortex-a55" APIDIR="$api")

make -C "$src/rsp-hle/projects/unix" -j4 "${common[@]}" all
mkdir -p lab-rsp
install -m755 "$src/rsp-hle/projects/unix/mupen64plus-rsp-hle.so" lab-rsp/
install -m755 tools/n64-ota/run-n64-standalone lab-rsp/
readelf -h lab-rsp/mupen64plus-rsp-hle.so | grep 'Machine:.*AArch64'
nm -D --defined-only lab-rsp/mupen64plus-rsp-hle.so > /tmp/lab-rsp-symbols
for sym in PluginGetVersion PluginStartup InitiateRSP DoRspCycles RomClosed; do grep -E " $sym$" /tmp/lab-rsp-symbols; done
tar --exclude=.git --exclude='*.o' --exclude='*.so' -czf lab-rsp/mupen64plus-rsp-hle-source.tar.gz -C "$src" rsp-hle
(cd lab-rsp; sha256sum * > SHA256SUMS)
