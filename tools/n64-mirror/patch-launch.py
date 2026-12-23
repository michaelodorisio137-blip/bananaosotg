#!/usr/bin/env python3
"""Scope the resilient N64 mirror to the stock dual-backend RA binary.

The old reflection binary already captures other cores; do NOT inject a
second capture into it. The stock and reflection RA feature sets match
exact live OTA28.14. Keep banana-leaseshim and existing argument routing.
"""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def rep(p,a,b):
    t=p.read_text()
    assert t.count(a)==1,(p,a,t.count(a))
    p.write_text(t.replace(a,b,1))
p=root/'usr/bin/retroarch'
rep(p,'            nes:/usr/lib/libretro/fceumm_libretro.so|nes:/usr/lib/libretro/banananes_libretro.so|n64:/usr/lib/libretro/mupen64plus_next_libretro.so|n64:/usr/lib/libretro/mikeos_mupen_dd_libretro.so|',
    '''            n64:/usr/lib/libretro/mupen64plus_next_libretro.so|n64:/usr/lib/libretro/mikeos_mupen_dd_libretro.so)
                if [ -r /usr/lib/banana/mikeos-n64-mirror.so ]; then
                    export MIKEOS_N64_GPU_MIRROR=1
                    export LD_PRELOAD="${LD_PRELOAD:+$LD_PRELOAD:}/usr/lib/banana/mikeos-n64-mirror.so"
                    exec /usr/bin/azeez-vulkan run /usr/libexec/banana/retroarch-vulkan-bin "$@"
                fi
                # Validated rescue if component absent, never dual capture.
                exec /usr/bin/azeez-vulkan run /usr/libexec/banana/retroarch-reflection-bin "$@" ;;
            nes:/usr/lib/libretro/fceumm_libretro.so|nes:/usr/lib/libretro/banananes_libretro.so|''')
p=root/'usr/libexec/banana/run-retroarch'
a=r'''printf '%s\n' 'video_max_swapchain_images = "3"' 'video_threaded = "true"' 'crt_switch_resolution = "0"' >> "$BCFG"'''
# The N64-only BCFG already safely backs up/restores video_driver keys.
rep(p,a,'''printf '%s\\n' 'video_driver = "gl"' 'video_context_driver = "kms"' 'video_max_swapchain_images = "3"' 'video_threaded = "true"' 'crt_switch_resolution = "0"' >> "$BCFG"''')
print("PASS N64 scoped stock RA mirror shim + GLES/KMS session; all other routes unchanged")
