#!/usr/bin/env python3
"""Dedicated PPSSPP RG DS 4:3 direct rendering core, with buffered fallback."""
from pathlib import Path
import re, sys, shutil, subprocess
mode,root=sys.argv[1],Path(sys.argv[2])
def rep(path,old,new):
    p=root/path
    s=p.read_text()
    if new in s:return
    if s.count(old)!=1:raise SystemExit("PSP anchor mismatch: "+str(path)+" "+repr(old[:90]))
    p.write_text(s.replace(old,new,1))

if mode=="--source":
    # Libretro owns the GL context; no X11 surface support on DRM/EGL RG DS.
    rep("libretro/Makefile.common",
        "COREFLAGS += -DVK_USE_PLATFORM_XLIB_KHR",
        "# AzeezOS: no Xlib surface extensions on DRM/EGL")
    # Adreno custom driver loading is Android-only, not generic ARM64 Linux.
    rep("libretro/Makefile.common",
        "ifeq ($(TARGET_ARCH),arm64)\nSOURCES_CXX += \\\n\t  $(EXTDIR)/libadrenotools/src/driver.cpp",
        "ifeq ($(TARGET_ARCH)-$(PLATFORM_EXT),arm64-android)\nSOURCES_CXX += \\\n\t  $(EXTDIR)/libadrenotools/src/driver.cpp")
    # AArch64 libpng enables NEON automatically; compile its matching filter implementations.
    rep("libretro/Makefile.common",
        "\telse ifeq ($(TARGET_ARCH),arm64)\n      DYNAFLAGS += -D_ARCH_64",
        "\telse ifeq ($(TARGET_ARCH),arm64)\n      DYNAFLAGS += -D_ARCH_64\n      SOURCES_C += $(EXTDIR)/libpng17/arm/arm_init.c \\\n                   $(EXTDIR)/libpng17/arm/filter_neon_intrinsics.c")
    p="libretro/libretro.cpp"
    rep(p,'info->library_name     = "PPSSPP";','info->library_name     = "PPSSPP Azeez 4:3";')
    rep(p,'   retro_base_dir /= "PPSSPP";','''   retro_base_dir /= "PPSSPP";
   if (!File::Exists(Path(retro_base_dir / "compat.ini")))
      retro_base_dir = Path("/usr/share/banana/PPSSPP");''')
    # Panel dimensions are independent of guest framebuffer and VRAM stride.
    rep(p,'   info->geometry.aspect_ratio = (float)info->geometry.base_width / (float)info->geometry.base_height;',
        '''   if (backend != RETRO_HW_CONTEXT_NONE) {
      info->geometry.base_width = info->geometry.max_width = 640;
      info->geometry.base_height = info->geometry.max_height = 480;
   }
   info->geometry.aspect_ratio = (float)info->geometry.base_width / (float)info->geometry.base_height;''')
    rep(p,'''   PSP_CoreParameter().pixelWidth  = PSP_CoreParameter().renderWidth  = info->geometry.base_width;
   PSP_CoreParameter().pixelHeight = PSP_CoreParameter().renderHeight = info->geometry.base_height;''',
        '''   PSP_CoreParameter().pixelWidth = info->geometry.base_width;
   PSP_CoreParameter().pixelHeight = info->geometry.base_height;
   PSP_CoreParameter().renderWidth = g_Config.iInternalResolution * NATIVEWIDTH;
   PSP_CoreParameter().renderHeight = g_Config.iInternalResolution * NATIVEHEIGHT;''')
    rep(p,'''      coreParam.pixelWidth  = coreParam.renderWidth  = g_Config.iInternalResolution * NATIVEWIDTH;
      coreParam.pixelHeight = coreParam.renderHeight = g_Config.iInternalResolution * NATIVEHEIGHT;''',
        '''      coreParam.pixelWidth = 640;
      coreParam.pixelHeight = 480;
      coreParam.renderWidth = g_Config.iInternalResolution * NATIVEWIDTH;
      coreParam.renderHeight = g_Config.iInternalResolution * NATIVEHEIGHT;''')
    rep("libretro/libretro_core_options.h",'''   {
      "ppsspp_skip_buffer_effects",''',
        '''   {
      "ppsspp_azeez_4x3",
      "Azeez native 4:3 (experimental)",
      NULL,
      "Direct 640x480 GE rendering with expanded vertical perspective. Disable for games requiring framebuffer effects.",
      NULL,
      "hacks",
      BOOL_OPTIONS,
      "enabled"
   },
   {
      "ppsspp_skip_buffer_effects",''')
    rep(p,'   var.key = "ppsspp_disable_range_culling";',
        '''   var.key = "ppsspp_azeez_4x3";
   if (backend != RETRO_HW_CONTEXT_NONE &&
       (!environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) || !var.value || strcmp(var.value, "disabled"))) {
      g_Config.bSkipBufferEffects = true;
      g_Config.bDisplayCropTo16x9 = false;
      g_Config.iInternalResolution = 1;
   }
   var.key = "ppsspp_disable_range_culling";''')
    # Remove former camera crop; preserve all source pixels in buffered fallback.
    rep("GPU/Common/PresentationCommon.cpp",
        'void CalculateDisplayOutputRect(const DisplayLayoutConfig &config, FRect *rc, float origW, float origH, const FRect &frame, int rotation) {',
        '''void CalculateDisplayOutputRect(const DisplayLayoutConfig &config, FRect *rc, float origW, float origH, const FRect &frame, int rotation) {
    if (frame.w == 640.0f && frame.h == 480.0f && origW == 480.0f && origH == 272.0f &&
        rotation == ROTATION_LOCKED_HORIZONTAL) {
        rc->w=640.0f;
        rc->h=272.0f*(640.0f/480.0f);
        rc->x=frame.x;
        rc->y=frame.y+(frame.h-rc->h)*0.5f;
        return;
    }''')
    p="GPU/Common/GPUStateUtils.cpp"
    rep(p,'#include <algorithm>','#include <algorithm>\n#include <cmath>')
    rep(p,'\t\t// The depth viewport parameters are the same, but we handle it a bit differently.',
        '''        // Expand the vertical clip volume from 272 to 360 guest units.
        // Equal X/Y magnification preserves geometry. HUD and orthographic
        // draws retain their original centered rectangle.
        const bool azFull = !useBufferedRendering &&
            PSP_CoreParameter().pixelWidth==640 && PSP_CoreParameter().pixelHeight==480 &&
            scissorX1==0 && scissorY1==0 && scissorX2==480 && scissorY2==272 &&
            renderX==0 && renderY==0;
        const bool azPerspective = azFull && !gstate.isModeClear() &&
            std::fabs(gstate.projMatrix[15])<0.0001f && std::fabs(gstate.projMatrix[11])>0.0001f &&
            std::fabs(vpWidth-480.0f)<1.0f && std::fabs(vpHeight-272.0f)<1.0f &&
            std::fabs(vpX0)<1.0f && std::fabs(vpY0)<1.0f;
        if (azPerspective) {
            out.viewportX=0; out.viewportY=0;
            out.viewportW=640; out.viewportH=480;
            out.scissorX=0; out.scissorY=0; out.scissorW=640; out.scissorH=480;
            out.widthScale=1.0f; out.xOffset=0.0f;
            out.heightScale=272.0f/360.0f; out.yOffset=0.0f;
        }
\t\t// The depth viewport parameters are the same, but we handle it a bit differently.''')
    rep(p,'\tint curRTWidth = gstate_c.curRTWidth;',
        '''    if (!useBufferedRendering && gstate.isModeClear() &&
        PSP_CoreParameter().pixelWidth==640 && PSP_CoreParameter().pixelHeight==480 &&
        scissorX1==0 && scissorY1==0 && scissorX2==480 && scissorY2==272 &&
        renderX==0 && renderY==0) {
        out.scissorX=0; out.scissorY=0; out.scissorW=640; out.scissorH=480;
    }
\tint curRTWidth = gstate_c.curRTWidth;''')
    for x,y in [(0,0),(-1,-1),(1,1),(0.25,-0.5)]:
        assert abs((240+y*272*2/3)-(240+y*(272/360)*240))<1e-6
    print("PSP: native 640x480 hardware output, experimental direct vertical expansion, uncropped buffered fallback")
    sys.exit(0)

def install_menu(r):
    p=r/"etc/banana/systems.conf"
    s=p.read_text()
    if "[psp]" not in s:
        anchor="[gameandwatch]"
        assert s.count(anchor)==1
        p.write_text(s.replace(anchor,"""[psp]
name = PlayStation Portable
maker = Sony
ext = iso cso chd pbp elf prx
run = /usr/libexec/banana/run-retroarch ppsspp_azeez %ROM%
perf = performance
always = yes
aliases = psp, playstation portable

"""+anchor,1))
    else:
        p.write_text(re.sub(r"(?ms)(^\[psp\]\n(?:(?!^\[).)*?^run\s*=\s*).*$",r"\g<1>/usr/libexec/banana/run-retroarch ppsspp_azeez %ROM%",s,count=1))
    p=r/"usr/libexec/banana/run-retroarch"
    s=p.read_text()
    if "# Azeez PSP GPU core" not in s:
        # Never route a hardware core into the software-only frontend.
        s,num=re.subn(r'(?m)^n64\|psx(?:\|saturn)?\|""\) ;;$', 'n64|psx|saturn|psp|"") ;;',s,count=1)
        assert num==1,"PSP hardware frontend anchor"
        anchor='[ -f "$CORE" ] || { echo "no core $1" >&2; exit 1; }'
        assert s.count(anchor)==1
        s=s.replace(anchor,'''# Azeez PSP GPU core
if [ "$BANANA_SYSTEM" = psp ]; then
    [ -s /usr/lib/libretro/ppsspp_azeez_libretro.so ] && CORE=/usr/lib/libretro/ppsspp_azeez_libretro.so
fi
'''+anchor,1)
        p.write_text(s)
    subprocess.run(["sh","-n",str(p)],check=True)

if mode=="--rootfs":
    install_menu(root)
    assert (root/"usr/lib/libretro/ppsspp_azeez_libretro.so").stat().st_size>0
    assert (root/"usr/share/banana/PPSSPP/compat.ini").is_file()
    sys.exit(0)
if mode!="--build":raise SystemExit("PSP mode")
install_menu(root/"system/rootfs")
pkg=root/"buildroot/package/libretro-ppsspp-azeez"
pkg.mkdir(exist_ok=True)
shutil.copyfile(__file__,pkg/"azeezos-2-psp.py")
(pkg/"libretro-ppsspp-azeez.mk").write_text("""LIBRETRO_PPSSPP_AZEEZ_VERSION = fa50bb1976065c4f8b1b47af227d367fe9771555
LIBRETRO_PPSSPP_AZEEZ_SITE = https://github.com/hrydgard/ppsspp.git
LIBRETRO_PPSSPP_AZEEZ_SITE_METHOD = git
LIBRETRO_PPSSPP_AZEEZ_GIT_SUBMODULES = YES
LIBRETRO_PPSSPP_AZEEZ_LICENSE = GPL-2.0+
LIBRETRO_PPSSPP_AZEEZ_DEPENDENCIES = host-pkgconf libegl libgles

define LIBRETRO_PPSSPP_AZEEZ_BUILD_CMDS
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/libretro-ppsspp-azeez/azeezos-2-psp.py --source $(@D)
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/libretro platform=arm64-gles CC="$(TARGET_CC)" CXX="$(TARGET_CXX)" AR="$(TARGET_AR)"
endef

define LIBRETRO_PPSSPP_AZEEZ_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/libretro/ppsspp_libretro.so $(TARGET_DIR)/usr/lib/libretro/ppsspp_azeez_libretro.so
	mkdir -p $(TARGET_DIR)/usr/share/banana/PPSSPP
	cp -a $(@D)/assets/. $(TARGET_DIR)/usr/share/banana/PPSSPP/
endef

$(eval $(generic-package))
""")
p=root/"buildroot/package/retroarch/cores.in"
s=p.read_text()
if "config BR2_PACKAGE_LIBRETRO_PPSSPP_AZEEZ\n" not in s:
    p.write_text(s+'\nconfig BR2_PACKAGE_LIBRETRO_PPSSPP_AZEEZ\n\tbool "libretro-ppsspp-azeez"\n\tdefault y\n\tdepends on BR2_INSTALL_LIBSTDCPP\n')
print("PSP dedicated 4:3 core and assets integrated")
