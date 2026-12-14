#!/usr/bin/env python3
"""Add an isolated Vulkan ICD to the RG DS without replacing its working EGL/GLES driver."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
br=root/"buildroot"
def replace(path,old,new):
    p=br/path
    s=p.read_text()
    if s.count(old)!=1: raise SystemExit(f"Vulkan integration anchor {p}: {old}")
    p.write_text(s.replace(old,new,1))
pkg=br/"package/azeez-panvk"
pkg.mkdir(exist_ok=True)
(pkg/"Config.in").write_text("""config BR2_PACKAGE_AZEEZ_PANVK
    bool "AzeezOS PanVK (Mali Bifrost)"
    depends on BR2_aarch64
    depends on BR2_INSTALL_LIBSTDCPP
    depends on !BR2_STATIC_LIBS
    depends on BR2_TOOLCHAIN_HAS_THREADS
    select BR2_PACKAGE_LIBDRM
    select BR2_PACKAGE_EXPAT
    select BR2_PACKAGE_ZLIB
    select BR2_PACKAGE_VULKAN_LOADER
    help
      Mesa PanVK, independently installed alongside Panfrost GLES.
""")
(pkg/"azeez-panvk.hash").write_text("""# https://docs.mesa3d.org/relnotes/26.3.0.html
sha256  91d729aa68bb89e4ec857841300bbe922bcb3e52b1f97566ca83930d3b28343a  mesa-26.3.0.tar.xz
""")
# Native host tools generate the target GPU's internal kernels. No target LLVM,
# Clang, OpenCL runtime or replacement GLES stack is needed.
(pkg/"azeez-panvk.mk").write_text("""AZEEZ_PANVK_VERSION = 26.3.0
AZEEZ_PANVK_SOURCE = mesa-$(AZEEZ_PANVK_VERSION).tar.xz
AZEEZ_PANVK_SITE = https://archive.mesa3d.org
AZEEZ_PANVK_LICENSE = MIT, SGI, Khronos
AZEEZ_PANVK_LICENSE_FILES = docs/license.rst licenses/MIT licenses/SGI-B-2.0
AZEEZ_PANVK_INSTALL_STAGING = NO
AZEEZ_PANVK_DEPENDENCIES = host-azeez-panvk host-bison host-flex host-python-mako host-python-pyyaml host-python-packaging host-python-glslang libdrm expat zlib vulkan-loader
AZEEZ_PANVK_CONF_OPTS = \\
    -Dgallium-drivers= -Dvulkan-drivers=panfrost -Dplatforms= \\
    -Dllvm=disabled -Dmesa-clc=system -Dprecomp-compiler=system \\
    -Dpanfrost-rust=false -Dopengl=false -Degl=disabled -Dgbm=disabled \\
    -Dgles1=disabled -Dgles2=disabled -Dglx=disabled -Dglvnd=disabled \\
    -Dgallium-rusticl=false -Dmicrosoft-clc=disabled -Ddisplay-info=disabled \\
    -Dzstd=disabled -Dbuild-tests=false -Dtools=
HOST_AZEEZ_PANVK_DEPENDENCIES = host-bison host-flex host-libclc host-clang host-llvm host-libdrm host-expat host-python-mako host-python-pyyaml host-python-packaging host-spirv-tools host-spirv-llvm-translator
HOST_AZEEZ_PANVK_CONF_ENV = LLVM_CONFIG="$(HOST_DIR)/bin/llvm-config"
HOST_AZEEZ_PANVK_CONF_OPTS = -Dcpp_rtti=false \\
    -Dgallium-drivers= -Dvulkan-drivers= -Dplatforms= -Dtools=panfrost \\
    -Dllvm=enabled -Dmesa-clc=enabled -Dprecomp-compiler=enabled \\
    -Dinstall-mesa-clc=true -Dinstall-precomp-compiler=true \\
    -Dmesa-clc-bundle-headers=enabled -Dpanfrost-rust=false \\
    -Dopengl=false -Degl=disabled -Dgbm=disabled -Dgles1=disabled \\
    -Dgles2=disabled -Dglx=disabled -Dglvnd=disabled -Dbuild-tests=false
define HOST_AZEEZ_PANVK_INSTALL_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/src/compiler/clc/mesa_clc $(HOST_DIR)/bin/mesa_clc
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/src/compiler/spirv/vtn_bindgen2 $(HOST_DIR)/bin/vtn_bindgen2
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/src/panfrost/clc/panfrost_compile $(HOST_DIR)/bin/panfrost_compile
endef
$(eval $(meson-package))
$(eval $(host-meson-package))
""")
replace("Config.in",'source "$BR2_EXTERNAL_BANANA_PATH/package/mesa3d-panfrost/Config.in"',
    'source "$BR2_EXTERNAL_BANANA_PATH/package/mesa3d-panfrost/Config.in"\nsource "$BR2_EXTERNAL_BANANA_PATH/package/azeez-panvk/Config.in"')
replace("configs/banana_rgds_defconfig","BR2_PACKAGE_MESA3D_PANFROST=y",
    "BR2_PACKAGE_MESA3D_PANFROST=y\nBR2_PACKAGE_AZEEZ_PANVK=y\nBR2_PACKAGE_VULKAN_LOADER=y")
replace("package/retroarch/retroarch.mk","--disable-qt --disable-vulkan","--disable-qt --enable-vulkan")
replace("package/retroarch/retroarch.mk","libgbm freetype zlib xz libudev-zero","libgbm freetype zlib xz libudev-zero vulkan-loader")
replace("package/libretro-mupen64plus-next/libretro-mupen64plus-next.mk","HAVE_PARALLEL_RSP=0","HAVE_PARALLEL_RSP=1 HAVE_PARALLEL_RDP=1")
# Package order must include the headers and loader in the existing dependencies.
p=br/"package/libretro-mupen64plus-next/libretro-mupen64plus-next.mk"
s=p.read_text()
anchor="LIBRETRO_MUPEN64PLUS_NEXT_DEPENDENCIES = libegl libgles"
assert s.count(anchor)==1
p.write_text(s.replace(anchor,anchor+" vulkan-loader",1))
# The native Panfrost stack, kernel and existing launch configuration are untouched.
assert "-Dvulkan-drivers=" in (br/"package/mesa3d-panfrost/mesa3d-panfrost.mk").read_text()
assert "BR2_PACKAGE_MESA3D_PANFROST=y" in (br/"configs/banana_rgds_defconfig").read_text()
print("PASS: isolated Mesa 26.3.0 PanVK ICD, Vulkan loader, dual-backend RetroArch and ParaLLEl-RDP build integration")
