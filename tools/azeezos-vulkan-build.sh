#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 tools/azeezos-vulkan-integrate.py BananaLinux
make -C BananaLinux azeez-panvk-rgds vulkan-loader-rgds
make -C BananaLinux retroarch-rgds libretro-mupen64plus-next-rgds
target=BananaLinux/output/rgds/target
host=BananaLinux/output/rgds/host
ra=$(find BananaLinux/output/rgds/build -maxdepth 1 -type d -name 'retroarch-*' -print -quit)
grep -Eq '^#define HAVE_VULKAN 1|^#define HAVE_VULKAN$' "$ra/config.h"
# Core exposes actual compiled Vulkan RDP option. Existing GLideN64 remains default.
strings "$target/usr/lib/libretro/mupen64plus_next_libretro.so" | grep -Fx 'ParaLLEl-RDP' > /tmp/parallel-check
test -s /tmp/parallel-check
mkdir -p overlay/usr/libexec/banana overlay/usr/bin overlay/usr/lib overlay/usr/lib/libretro overlay/usr/share/vulkan/icd.d overlay/usr/share/azeez-vulkan
# Do not include any old or newly built EGL, GLES, GBM, Gallium or kernel binaries.
cp -a "$target"/usr/lib/libvulkan.so* overlay/usr/lib/
cp -a "$target/usr/lib/libvulkan_panfrost.so" overlay/usr/lib/
cp -a "$target"/usr/share/vulkan/icd.d/panfrost_icd*.json overlay/usr/share/vulkan/icd.d/
install -m755 "$target/usr/bin/retroarch" overlay/usr/libexec/banana/retroarch-vulkan-bin
install -m644 "$target/usr/lib/libretro/mupen64plus_next_libretro.so" overlay/usr/lib/libretro/
install -m755 tools/azeez-vulkan-launch.sh overlay/usr/bin/azeez-vulkan
cat > overlay/usr/bin/retroarch <<'EOF'
#!/bin/sh
# Enable PanVK only as a capability; RetroArch chooses its configured backend.
exec /usr/bin/azeez-vulkan run /usr/libexec/banana/retroarch-vulkan-bin "$@"
EOF
chmod 755 overlay/usr/bin/retroarch
# Compile the same real compute verification kernel for host CI and ARM64.
glslangValidator -V --target-env vulkan1.1 tools/azeez-vulkan-probe.comp -o /tmp/azeez-vulkan.spv
python3 - <<'PY'
import struct
from pathlib import Path
s=Path('/tmp/azeez-vulkan.spv').read_bytes()
assert len(s)%4==0
Path('/tmp/azeez-vulkan-spv.h').write_text('static const uint32_t azeez_spv[]={'+','.join(hex(x) for x in struct.unpack('<'+'I'*(len(s)//4),s))+'};\n')
PY
cc -O2 -I/tmp tools/azeez-vulkan-probe.c -lvulkan -o /tmp/azeez-vulkan-host
/tmp/azeez-vulkan-host --allow-software
ccross=$(find "$host/bin" -maxdepth 1 -name 'aarch64*-gcc' ! -name '*-gcc-*' -print -quit)
test -n "$ccross"
"$ccross" -O2 -I/tmp tools/azeez-vulkan-probe.c -lvulkan -o overlay/usr/libexec/banana/azeez-vulkan-probe
stripcross=$(find "$host/bin" -maxdepth 1 -name 'aarch64*-strip' -print -quit)
test -n "$stripcross"
find overlay -type f -print0 | while IFS= read -r -d '' f; do
  if readelf -h "$f" >/tmp/az-vk-elf 2>/dev/null; then
    grep -q AArch64 /tmp/az-vk-elf
    "$stripcross" --strip-unneeded "$f"
  fi
done
sh -n overlay/usr/bin/retroarch
sh -n overlay/usr/bin/azeez-vulkan
python3 - <<'PY'
import json
from pathlib import Path
files=list(Path('overlay/usr/share/vulkan/icd.d').glob('panfrost_icd*.json'))
assert files
for p in files:
    x=json.loads(p.read_text())
    assert x['ICD']['library_path'].endswith('libvulkan_panfrost.so'), x
    # Explicit absolute path, independent of loader architecture search conventions.
    x['ICD']['library_path']='/usr/lib/libvulkan_panfrost.so'
    p.write_text(json.dumps(x,indent=2)+'\n')
PY
printf 'Mesa PanVK 26.3.0: https://archive.mesa3d.org/mesa-26.3.0.tar.xz\nVulkan-Loader: https://github.com/KhronosGroup/Vulkan-Loader\nBuildroot: 2026.02.3\nPanVK G52 is non-conformant; runtime test required.\n' > overlay/usr/share/azeez-vulkan/NOTICE
mkdir -p vk-component
git rev-parse HEAD > vk-component/SOURCE-COMMIT
tar -C overlay -cf vk-component/vulkan-overlay.tar .
(cd vk-component; sha256sum SOURCE-COMMIT vulkan-overlay.tar > SHA256SUMS)
