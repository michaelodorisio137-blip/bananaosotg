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
get mupen64plus/mupen64plus-input-sdl 744d5c02840dbcaad2e8ebbd762409328fc536cd input
api="$src/mupen64plus-core/src/api"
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

python3 tools/n64-standalone/apply-n64-mirror.py "$src/input"
make -C "$src/input/projects/unix" -j4 "${common[@]}" all
install -m755 "$src/input/projects/unix/mupen64plus-input-sdl.so" native/
readelf -h native/mupen64plus-input-sdl.so | grep 'Machine:.*AArch64'
nm -D --defined-only native/mupen64plus-input-sdl.so | grep ' GetKeys$'
tar --exclude=.git --exclude='*.o' --exclude='*.so' -czf native/mupen64plus-input-sdl-corresponding-source.tar.gz -C "$src" input
(cd native; sha256sum *.so > SHA256SUMS)
