#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
fragment=BananaLinux/buildroot/board/rgds/linux-banana.fragment
# Keep the original kernel and all settings; build the USB graphics driver as a module.
printf '\nCONFIG_DRM_UDL=m\n' >> "$fragment"
make -C BananaLinux linux-rgds
target=BananaLinux/output/rgds/target
host=BananaLinux/output/rgds/host
kernel=BananaLinux/output/rgds/build/linux-custom
test -f "$kernel/Makefile" && test -f "$kernel/.config" && test -f "$kernel/include/config/kernel.release"
grep -qx CONFIG_DRM_UDL=m "$kernel/.config"
mod=$(find "$kernel/drivers/gpu/drm/udl" -name udl.ko -print -quit)
test -s "$mod"
make -C BananaLinux libdrm-rgds
out=usb-display-output
mkdir -p "$out/usr/bin" "$out/modules"
cp "$mod" "$out/modules/"
cp "$kernel/include/config/kernel.release" "$out/KERNEL-RELEASE"
modinfo -F vermagic "$mod" > "$out/VERMAGIC"
test "$(cut -d' ' -f1 "$out/VERMAGIC")" = "$(cat "$out/KERNEL-RELEASE")"
cc=$(find "$host/bin" -maxdepth 1 -name 'aarch64*-gcc' ! -name '*-gcc-*' -print -quit)
test -n "$cc"
sysroot=$("$cc" -print-sysroot)
"$cc" -O2 -Wall -Wextra -Werror -I"$sysroot/usr/include/libdrm" tools/usb-display/udl-sink.c -ldrm -o "$out/usr/bin/azeez-usb-vga"
readelf -h "$out/usr/bin/azeez-usb-vga" | grep -q AArch64
readelf -h "$out/modules/udl.ko" | grep -q AArch64
git rev-parse HEAD > "$out/SOURCE-COMMIT"
(cd "$out"; sha256sum modules/udl.ko usr/bin/azeez-usb-vga KERNEL-RELEASE VERMAGIC SOURCE-COMMIT > SHA256SUMS; sha256sum -c SHA256SUMS)
echo "Development only: do not load until running kernel release, config and module ABI match. Requires actual DisplayLink UDL adapter and a 640x480 mode." > "$out/README.txt"
