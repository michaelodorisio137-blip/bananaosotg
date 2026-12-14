#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
cfg=BananaLinux/buildroot/configs/banana_rgds_defconfig
python3 - "$cfg" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1])
opts={
 'BR2_PACKAGE_FFMPEG':'y',
 'BR2_PACKAGE_FFMPEG_GPL':'y',
 'BR2_PACKAGE_FFMPEG_FFMPEG':'y',
 'BR2_PACKAGE_FFMPEG_SWSCALE':'y',
 'BR2_PACKAGE_FFMPEG_INDEVS':'y',
 'BR2_PACKAGE_FFMPEG_ENCODERS':'"h264_v4l2m2m libx264 wrapped_avframe"',
 'BR2_PACKAGE_FFMPEG_DECODERS':'"wrapped_avframe"',
 'BR2_PACKAGE_FFMPEG_MUXERS':'"mpegts null"',
 'BR2_PACKAGE_FFMPEG_PROTOCOLS':'"file pipe udp"',
 'BR2_PACKAGE_FFMPEG_FILTERS':'"hwdownload format scale pad transpose hflip vflip null"',
 'BR2_PACKAGE_FFMPEG_EXTRACONF':'"--enable-indev=kmsgrab --enable-v4l2-m2m --disable-doc"',
 'BR2_PACKAGE_LIBDRM':'y',
 'BR2_PACKAGE_X264':'y',
}
lines=[x for x in p.read_text().splitlines() if not any(x.startswith(k+'=') or x=='# '+k+' is not set' for k in opts)]
p.write_text('\n'.join(lines+[k+'='+v for k,v in opts.items()])+'\n')
PY
make -C BananaLinux ffmpeg-rgds
target=BananaLinux/output/rgds/target
host=BananaLinux/output/rgds/host
conf=BananaLinux/output/rgds/.config
for sym in FFMPEG FFMPEG_GPL FFMPEG_FFMPEG FFMPEG_SWSCALE FFMPEG_INDEVS X264 LIBDRM; do
  grep -qx "BR2_PACKAGE_$sym=y" "$conf"
done
ffconf=$(find BananaLinux/output/rgds/build -maxdepth 2 -path '*/ffmpeg-*/config.h' -print -quit)
test -n "$ffconf"
for sym in KMSGRAB_INDEV H264_V4L2M2M_ENCODER LIBX264_ENCODER MPEGTS_MUXER UDP_PROTOCOL HWDOWNLOAD_FILTER; do
  grep -qx "#define CONFIG_$sym 1" "$ffconf" || grep -qx "#define CONFIG_$sym 1" "$(dirname "$ffconf")/config_components.h"
done
out=cast-output
bin="$out/usr/libexec/banana/cast"
mkdir -p "$bin/lib" "$out/usr/bin"
install -m755 "$target/usr/bin/ffmpeg" "$bin/ffmpeg"
install -m755 tools/wireless-display/azeez-cast.sh "$out/usr/bin/azeez-cast"
cc=$(find "$host/bin" -maxdepth 1 -name 'aarch64*-gcc' ! -name '*-gcc-*' -print -quit)
test -n "$cc"
sysroot=$("$cc" -print-sysroot)
"$cc" -Wall -Wextra -Werror -O2 -I"$sysroot/usr/include/libdrm" tools/wireless-display/display-list.c -ldrm -o "$bin/display-list"
pending=("$bin/ffmpeg" "$bin/display-list")
declare -A seen=()
while ((${#pending[@]})); do
  obj=${pending[0]}; pending=("${pending[@]:1}")
  readelf -h "$obj" | grep -q AArch64
  while IFS= read -r lib; do
    case "$lib" in libc.so.6|libm.so.6|libpthread.so.0|libdl.so.2|librt.so.1|ld-linux-aarch64.so.1|libresolv.so.2|libgcc_s.so.1) continue ;; esac
    [[ ${seen[$lib]+yes} ]] && continue
    seen[$lib]=1
    src=
    for candidate in "$target/usr/lib/$lib" "$target/lib/$lib"; do
      if [[ -f "$candidate" ]]; then src=$candidate; break; fi
    done
    [[ -n "$src" ]] || { echo "Missing cast dependency: $lib"; exit 1; }
    cp -L "$src" "$bin/lib/$lib"
    pending+=("$bin/lib/$lib")
  done < <(readelf -d "$obj" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p')
done
sh -n "$out/usr/bin/azeez-cast"
cp "$conf" "$out/BUILDROOT-CONFIG"
git rev-parse HEAD > "$out/SOURCE-COMMIT"
(cd "$out"; find usr -type f -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS; sha256sum -c SHA256SUMS)
echo "Development component only. RG DS capture, encoding, receiver playback and latency must pass before OTA integration." > "$out/README.txt"
