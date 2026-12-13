#!/usr/bin/env python3
"""Install renderer patches, add optional wide cores and retain stock cores."""
from pathlib import Path
import sys, shutil
root=Path(sys.argv[1])
def rep(rel,old,new):
    p=root/rel; s=p.read_text()
    if new in s: return
    if s.count(old)!=1: raise SystemExit("viewport integration mismatch: "+rel+" "+repr(old))
    p.write_text(s.replace(old,new,1))
for name,kind,ident in (("fceumm","nes","FCEUMM"),("mupen64plus-next","n64","MUPEN64PLUS_NEXT"),("pcsx-rearmed","psx","PCSX_REARMED")):
    pkg="buildroot/package/libretro-"+name
    shutil.copyfile(Path(__file__).with_name("azeezos-2-expanded-source.py"),root/pkg/"azeezos-2-expanded-source.py")
    anchor="define LIBRETRO_"+ident+"_BUILD_CMDS"
    rep(pkg+"/libretro-"+name+".mk",anchor,anchor+"\n\tpython3 $(BR2_EXTERNAL_BANANA_PATH)/package/libretro-"+name+"/azeezos-2-expanded-source.py "+kind+" $(@D)")
cores=[
 ("genesis-plus-gx-wide","GENESIS_PLUS_GX_WIDE","libretro","Genesis-Plus-GX-Wide","b7ad005431f5f0b55e559f6d598d1ed2479bf13b","genesis_plus_gx_wide","$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) -f Makefile.libretro platform=unix CC=\"$(TARGET_CC)\" CXX=\"$(TARGET_CXX)\"","$(@D)/genesis_plus_gx_wide_libretro.so","Non-commercial"),
 ("bsnes-hd","BSNES_HD","DerKoun","bsnes-hd","fc26b25ea236f0f877f0265d2a2c37dfd93dfde9","bsnes_hd_beta","mkdir -p $(@D)/bsnes/obj $(@D)/bsnes/out\n\t$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/bsnes target=libretro binary=library platform=linux compiler=\"$(TARGET_CXX)\"","$(@D)/bsnes/out/bsnes_hd_beta_libretro.so","GPL-3.0")
]
p=root/"buildroot/package/retroarch/cores.in"
s=p.read_text()
for name,ident,owner,repo,commit,soname,build,so,license in cores:
    pkg=root/("buildroot/package/libretro-"+name)
    pkg.mkdir(exist_ok=True)
    sym="LIBRETRO_"+ident
    kind="genesis" if name=="genesis-plus-gx-wide" else "snes"
    shutil.copyfile(Path(__file__).with_name("azeezos-2-expanded-source.py"),pkg/"azeezos-2-expanded-source.py")
    mk=f"""{sym}_VERSION = {commit}
{sym}_SITE = $(call github,{owner},{repo},$({sym}_VERSION))
{sym}_LICENSE = {license}

define {sym}_BUILD_CMDS
\tpython3 $(BR2_EXTERNAL_BANANA_PATH)/package/libretro-{name}/azeezos-2-expanded-source.py {kind} $(@D)
\t{build}
endef

define {sym}_INSTALL_TARGET_CMDS
\t$(INSTALL) -D -m 0644 {so} $(TARGET_DIR)/usr/lib/libretro/{soname}_libretro.so
endef

$(eval $(generic-package))
"""
    (pkg/("libretro-"+name+".mk")).write_text(mk)
    if "config BR2_PACKAGE_"+sym+"\n" not in s:
        s+="\nconfig BR2_PACKAGE_"+sym+"\n\tbool \"libretro-"+name+"\"\n\tdefault y\n\tdepends on BR2_INSTALL_LIBSTDCPP\n"
p.write_text(s)
rep("ui/src/settings.cpp",'{ "genesis_plus_gx", "Genesis Plus GX" },','{ "genesis_plus_gx", "Genesis Plus GX" }, { "genesis_plus_gx_wide", "Genesis Plus GX Wide" },')
rep("ui/src/settings.cpp",'{ "bsnes", "bsnes" },','{ "bsnes", "bsnes" }, { "bsnes_hd_beta", "bsnes HD Mode 7" },')
# t3melondsgpu: update the pinned upstream core, preserving all existing
# BananaDS patches and our expanded native renderer.
rep("buildroot/package/bananads/bananads.mk",
    "BANANADS_MELONDS_VERSION = 906e9ebb27da8c6a715cd7abab4abfe8a8d29427",
    "BANANADS_MELONDS_VERSION = 068ef39083b4983819ee4ee25c748ff4be59f049")
# Upstream unified macOS JIT allocation in December. Rebase the BananaDS
# huge-page patch's context without removing its Linux huge-page optimization.
rep("buildroot/package/bananads/bananads.mk",
    "BANANADS_POST_EXTRACT_HOOKS += BANANADS_MELONDS_EXTRACT",
    """BANANADS_POST_EXTRACT_HOOKS += BANANADS_MELONDS_EXTRACT
define BANANADS_T3_REBASE_JIT
	sed -i 's@// Apple aarch64 always uses dynamic allocation@// these platforms always use dynamic allocation@; s/!defined(APPLE_AARCH64)/!defined(__APPLE__)/g' $(@D)/bananads/patches/melonds/0085-ARMJIT-the-code-memory-on-2-MB-huge-pages-MELONDS_JI.patch $(@D)/bananads/patches/melonds/0090-ARMJIT-no-zeroing-and-filling-of-memory-a-DS-never-us.patch
endef
BANANADS_POST_EXTRACT_HOOKS += BANANADS_T3_REBASE_JIT""")
pkg=root/"buildroot/package/bananads"
shutil.copyfile(Path(__file__).with_name("azeezos-2-ds-expanded.py"),pkg/"azeezos-2-ds-expanded.py")
shutil.copyfile(Path(__file__).with_name("azeez-ds-gpu-probe.h"),pkg/"azeez-ds-gpu-probe.h")
shutil.copyfile(Path(__file__).with_name("azeez-ds-gles-shaders.h"),pkg/"azeez-ds-gles-shaders.h")
shutil.copyfile(Path(__file__).with_name("azeez-ds-gpu-live.h"),pkg/"azeez-ds-gpu-live.h")
rep("buildroot/package/bananads/bananads.mk","BANANADS_POST_PATCH_HOOKS += BANANADS_MELONDS_PATCH",
    """BANANADS_POST_PATCH_HOOKS += BANANADS_MELONDS_PATCH
define BANANADS_AZEEZ_EXPANDED
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/bananads/azeezos-2-ds-expanded.py $(@D)
endef
BANANADS_POST_PATCH_HOOKS += BANANADS_AZEEZ_EXPANDED""")
print("Expanded NES, N64, PS1 source hooks and optional Genesis GX Wide / bsnes HD packages integrated.")

import subprocess
subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-virtualboy.py')), '--build', str(root)], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-pce.py')), '--build', str(root)], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-ngp.py')), '--build', str(root)], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-saturn.py')), '--build', str(root)], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-max-performance.py')), str(root/'system/rootfs')], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-snes-fast.py')), '--build', str(root)], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-cover-background.py')), str(root)], check=True)

subprocess.run([sys.executable, str(Path(__file__).with_name('azeezos-2-psp.py')), '--build', str(root)], check=True)
