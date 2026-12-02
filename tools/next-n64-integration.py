#!/usr/bin/env python3
"""Real GLideN64 point sampling as a third N64 texture-filter choice."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def rep(rel,old,new):
 p=root/rel;s=p.read_text()
 if new in s:return
 if s.count(old)!=1:raise SystemExit("N64 source mismatch "+rel+": "+old[:80])
 p.write_text(s.replace(old,new,1))
pkg="buildroot/package/libretro-mupen64plus-next/"
script=Path(__file__).with_name("next-n64-source.py")
dest=root/pkg/"next-n64-source.py"
dest.write_text(script.read_text())
mk=pkg+"libretro-mupen64plus-next.mk"
# Target EGL/GLES headers and libraries must be staged even in a component-only build.
rep(mk, "LIBRETRO_MUPEN64PLUS_NEXT_LICENSE_FILES = LICENSE",
    "LIBRETRO_MUPEN64PLUS_NEXT_LICENSE_FILES = LICENSE\nLIBRETRO_MUPEN64PLUS_NEXT_DEPENDENCIES = libegl libgles")
rep(mk,"define LIBRETRO_MUPEN64PLUS_NEXT_BUILD_CMDS",
"""define LIBRETRO_MUPEN64PLUS_NEXT_BUILD_CMDS
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/libretro-mupen64plus-next/next-n64-source.py $(@D)""")
rep("ui/src/settings.cpp",'{ "N64 3-point", "Bilinear" }, { "3point", "standard" }',
    '{ "N64 3-point", "Bilinear", "Nearest neighbor (NEW)" }, { "3point", "standard", "nearest" }')
rep("ui/src/settings_defaults.cpp",
    'const char* const N64_TEXTURE_FILTER[] = { "3point", "standard", nullptr };',
    'const char* const N64_TEXTURE_FILTER[] = { "3point", "standard", "nearest", nullptr };')
rep("ui/src/settings.cpp",
    'items.back().hints = { "Original N64-style three-point texture sampling.", "Four-point PC-style bilinear sampling." };',
    'items.back().hints = { "Original N64-style three-point texture sampling.", "Four-point PC-style bilinear sampling.", "Nearest-neighbor: one texture texel per sample without blending." };')
rep("system/rootfs/usr/libexec/banana/run-retroarch",
    'case $(setting rgds_n64_texfilter) in standard) t=standard ;; *) t=3point ;; esac',
    'case $(setting rgds_n64_texfilter) in standard) t=standard ;; nearest) t=nearest ;; *) t=3point ;; esac')
# No separate N64 resolution or border-fill selectors. The core owns live VI geometry.
rep("system/rootfs/usr/libexec/banana/run-retroarch",
    '# RG DS native N64 core texturing',
    '''# Fixed N64 native game raster and 640x480 panel presentation.
if [ "$BANANA_SYSTEM" = n64 ]; then
    export AZEEZ_N64_MODE=240p
    unset AZEEZ_N64_FILL
fi
# RG DS native N64 core texturing''')
print("GLideN64 native scene geometry and texture filter integration installed.")

rep("ui/src/settings.cpp",
    'add(BD, "nds", "Microphone", "Whether games hear the real microphone.",',
    '''add(BD, "nds", "Slot-2 accessory", "Select the virtual DS accessory or a real GBA game cartridge in GBFlash.",
                bds, "slot2.device", { "None", "Auto", "Rumble Pak", "Memory Expansion", "Taito Paddle (right stick)", "Guitar Grip (ABXY)", "Easy Piano (keyboard)", "Motion Pak (right stick)", "Physical GBA cartridge" },
                { "none", "auto", "rumble", "ram", "paddle", "guitar", "piano", "motion", "physical" });
            add(BD, "nds", "Microphone", "Whether games hear the real microphone.",''')
