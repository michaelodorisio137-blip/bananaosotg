#!/usr/bin/env python3
import sys,shutil
from pathlib import Path
root=Path(sys.argv[1]); generated=Path(sys.argv[2]).resolve(); mode=sys.argv[3]
tools=Path(__file__).resolve().parent
br=root/'buildroot'
cfg=br/'configs/banana_rgds_defconfig'
def setconf(p,key,value):
    s=p.read_text().splitlines();s=[l for l in s if not l.startswith(key+'=') and l!='# '+key+' is not set'];p.write_text('\n'.join(s+[key+'='+value])+'\n')
setconf(cfg,'BR2_PACKAGE_VULKAN_LOADER','y')
if mode=='ds':
    pkg=br/'package/bananads'
    for name in ('azeez-ds-gpu-live.h','azeez-ds-vulkan-spv.h','compute.h'):
        shutil.copyfile(generated/name,pkg/name)
    p=pkg/'azeezos-2-ds-expanded.py';s=p.read_text();anchor='for name in ("azeez-ds-gpu-live.h",):'
    assert s.count(anchor)==1
    s=s.replace(anchor,'for name in ("azeez-ds-gpu-live.h","azeez-ds-vulkan-spv.h","compute.h"):')
    s+='\nwith (root/"bananads/CMakeLists.txt").open("a") as f: f.write("\\ntarget_link_libraries(gengis PUBLIC vulkan)\\n")\n'
    p.write_text(s)
    p=pkg/'bananads.mk';s=p.read_text();anchor='$(eval $(cmake-package))';assert s.count(anchor)==1
    p.write_text(s.replace(anchor,'BANANADS_DEPENDENCIES += vulkan-loader\n'+anchor))
elif mode=='gba':
    pkg=br/'package/azeez-mgba-vulkan';pkg.mkdir(exist_ok=True)
    for name in ('compute.h','gba-dispatch.cpp','gba-hook.h','gba-patch.py'):
        shutil.copyfile(tools/name,pkg/name)
    shutil.copyfile(generated/'gba-spv.h',pkg/'gba-spv.h')
    (pkg/'Config.in').write_text('config BR2_PACKAGE_AZEEZ_MGBA_VULKAN\n\tbool "AzeezOS standalone mGBA Vulkan candidate"\n\tselect BR2_PACKAGE_SDL2\n\tselect BR2_PACKAGE_ZLIB\n\tselect BR2_PACKAGE_VULKAN_LOADER\n')
    with (br/'Config.in').open('a') as f:f.write('\nsource "$BR2_EXTERNAL_BANANA_PATH/package/azeez-mgba-vulkan/Config.in"\n')
    setconf(cfg,'BR2_PACKAGE_AZEEZ_MGBA_VULKAN','y')
    (pkg/'azeez-mgba-vulkan.mk').write_text(r'''AZEEZ_MGBA_VULKAN_VERSION = 7a12d6d4b9acb14c0ae62c9166b6a2f3d08007f6
AZEEZ_MGBA_VULKAN_SITE = $(call github,libretro,mgba,$(AZEEZ_MGBA_VULKAN_VERSION))
AZEEZ_MGBA_VULKAN_LICENSE = MPL-2.0
AZEEZ_MGBA_VULKAN_DEPENDENCIES = sdl2 libgles zlib vulkan-loader host-python3
AZEEZ_MGBA_VULKAN_SUPPORTS_IN_SOURCE_BUILD = NO
AZEEZ_MGBA_VULKAN_CONF_OPTS = -DLIBMGBA_ONLY=OFF -DBUILD_LIBRETRO=OFF -DBUILD_SDL=ON -DSDL_VERSION=2 -DBUILD_QT=OFF -DBUILD_STATIC=ON -DBUILD_SHARED=OFF -DBUILD_GL=OFF -DBUILD_GLES2=ON -DBUILD_GLES3=ON -DUSE_EPOXY=OFF -DUSE_ZLIB=ON -DUSE_MINIZIP=OFF -DUSE_LIBZIP=OFF -DUSE_PNG=OFF -DUSE_FFMPEG=OFF -DUSE_LUA=OFF -DUSE_ELF=OFF -DUSE_EDITLINE=OFF -DUSE_SQLITE3=OFF -DUSE_DISCORD_RPC=OFF -DUSE_FREETYPE=OFF -DUSE_JSON_C=OFF -DUSE_LZMA=OFF -DUSE_PIXMAN=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_AR=$(TARGET_CROSS)gcc-ar -DCMAKE_RANLIB=$(TARGET_CROSS)gcc-ranlib
define AZEEZ_MGBA_VULKAN_APPLY_SOURCE
	$(HOST_DIR)/bin/python3 $(AZEEZ_MGBA_VULKAN_PKGDIR)/gba-patch.py $(@D)
endef
AZEEZ_MGBA_VULKAN_POST_PATCH_HOOKS += AZEEZ_MGBA_VULKAN_APPLY_SOURCE
define AZEEZ_MGBA_VULKAN_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/sdl/mgba $(TARGET_DIR)/usr/bin/rgds-mgba-vulkan
endef
$(eval $(cmake-package))
''')
else: raise SystemExit('unknown mode')
