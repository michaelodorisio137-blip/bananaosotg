#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mode=$1
mkdir -p generated component-output/usr/bin
if [ "$mode" = ds ]; then
  c++ -std=c++17 -O2 -Itools -Iupstream-melonds/src tools/azeez-ds-gles-dump.cpp -o /tmp/dump-shaders
  /tmp/dump-shaders shader-output
  python3 tools/native-vulkan/ds-port.py generated shader-output
  cp tools/azeez-ds-gpu-live-test.cpp generated/
  c++ -std=c++17 -O2 -Igenerated -Iupstream-melonds/src generated/azeez-ds-gpu-live-test.cpp -lvulkan -ldl -o /tmp/ds-vulkan-test
  /tmp/ds-vulkan-test
  bash tools/azeezos-2-integrate-build.sh
  python3 tools/native-vulkan/integrate.py BananaLinux generated ds
  make -C BananaLinux bananads-rgds
  install -m755 BananaLinux/output/rgds/target/usr/bin/bananads component-output/usr/bin/bananads-vulkan
elif [ "$mode" = gba ]; then
  glslangValidator -V --target-env vulkan1.1 tools/native-vulkan/gba-bitmap.comp -o generated/gba.spv
  spirv-val --target-env vulkan1.1 generated/gba.spv
  python3 - <<'PY'
import struct
from pathlib import Path
p=Path('generated/gba.spv').read_bytes()
Path('generated/gba-spv.h').write_text('#pragma once\n#include <cstdint>\ninline constexpr uint32_t gba_spv[]={'+','.join(hex(x) for x in struct.unpack('<'+'I'*(len(p)//4),p))+'};\n')
PY
  c++ -std=c++17 -O2 -Igenerated tools/native-vulkan/gba-dispatch.cpp tools/native-vulkan/gba-test.cpp -lvulkan -o /tmp/gba-vulkan-test
  /tmp/gba-vulkan-test
  python3 tools/native-vulkan/integrate.py BananaLinux generated gba
  make -C BananaLinux azeez-mgba-vulkan-rgds
  install -m755 BananaLinux/output/rgds/target/usr/bin/rgds-mgba-vulkan component-output/usr/bin/
else
  exit 2
fi
for bin in component-output/usr/bin/*; do
  readelf -h "$bin" | grep -q AArch64
  readelf -d "$bin" | grep -q 'libvulkan.so'
done
git rev-parse HEAD > component-output/SOURCE-COMMIT
(cd component-output; find usr -type f -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS; sha256sum -c SHA256SUMS)
