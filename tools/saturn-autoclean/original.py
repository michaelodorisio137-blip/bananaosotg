#!/usr/bin/env python3
"""Add GPU-accelerated Saturn to the AzeezOS shelf and firmware."""
from pathlib import Path
import sys, subprocess
mode, root = sys.argv[1], Path(sys.argv[2])

def patch_source(root):
    p = root / "yabause/src/libretro/libretro.c"
    s = p.read_text()
    if "AZEEZ_SATURN_INIT_GUARD" in s:
        return
    edits = [
    [
        "static int first_ctx_reset = 1;",
        "static int first_ctx_reset = 1;\n/* AZEEZ_SATURN_INIT_GUARD: never run partially initialized Saturn hardware. */\nstatic bool azeez_init_failed = false;"
    ],
    [
        "static void context_reset(void)\n{",
        "static void context_reset(void)\n{\n   if (azeez_init_failed)\n      return;"
    ],
    [
        "      YabauseInit(&yinit);\n      renderer_running = true;",
        "      int init_result = YabauseInit(&yinit);\n      if (init_result != 0)\n      {\n         azeez_init_failed = true;\n         if (log_cb)\n            log_cb(RETRO_LOG_ERROR, \"Azeez Saturn: YabauseInit failed (%d); stopping before frame execution\\n\", init_result);\n         environ_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);\n         return;\n      }\n      if (log_cb)\n         log_cb(RETRO_LOG_INFO, \"Azeez Saturn: hardware initialization succeeded\\n\");\n      renderer_running = true;"
    ],
    [
        "   if (!retro_init_hw_context())\n      return false;",
        "   if (!retro_init_hw_context())\n   {\n      if (log_cb)\n         log_cb(RETRO_LOG_ERROR, \"Azeez Saturn: frontend rejected required hardware context\\n\");\n      return false;\n   }"
    ],
    [
        "void retro_unload_game(void)\n{",
        "void retro_unload_game(void)\n{\n   /* Failed partial initialization cannot safely enter normal teardown. */\n   if (azeez_init_failed)\n      return;"
    ],
    [
        "void retro_reset(void)\n{",
        "void retro_reset(void)\n{\n   if (azeez_init_failed)\n      return;"
    ],
    [
        "   bool updated  = false;\n   rendering_started = true;",
        "   bool updated  = false;\n   if (azeez_init_failed)\n   {\n      environ_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);\n      return;\n   }\n   rendering_started = true;"
    ],
    [
        "void retro_cheat_reset(void)\n{",
        "void retro_cheat_reset(void)\n{\n   if (azeez_init_failed)\n      return;"
    ],
    [
        "void retro_cheat_set(unsigned index, bool enabled, const char *code)\n{",
        "void retro_cheat_set(unsigned index, bool enabled, const char *code)\n{\n   if (azeez_init_failed)\n      return;"
    ]
]
    for old, new in edits:
        if s.count(old) != 1:
            raise SystemExit("Saturn source anchor mismatch: " + repr(old))
        s = s.replace(old, new, 1)
    p.write_text(s)
    # Target the actual RG DS CPU rather than the generic A53 preset.
    mk = root / "yabause/src/libretro/Makefile"
    m = mk.read_text()
    a = "-march=armv8-a+crc+fp+simd -mcpu=cortex-a53 -mtune=cortex-a53"
    b = "-march=armv8-a+crc+fp+simd -mcpu=cortex-a55 -mtune=cortex-a55"
    if b not in m:
        if m.count(a) != 1:
            raise SystemExit("Saturn CPU tuning anchor mismatch")
        mk.write_text(m.replace(a, b, 1))

def patch_expanded_raster(root):
    patches = {
    "yabause/src/vidogl.c": [
        [
            "static int vdp2height;",
            "static int vdp2height;\n/* AZEEZ_SATURN_EXPANDED_RASTER: additional native scene rows. */\nint azeez_saturn_extra_rows = 0;\nstatic int azeez_saturn_line(int line) {\n  return azeez_saturn_extra_rows && line >= 224 ? 223 : line;\n}"
        ],
        [
            "static void SetSaturnResolution(int width, int height)\n{",
            "static void SetSaturnResolution(int width, int height)\n{\n  /* Keep guest TVMD timing and VDP1 coordinate ratios unchanged. */\n  if (width == 320 && height == 224 && !vdp2_interlace) {\n    azeez_saturn_extra_rows = 16;\n    height = 240;\n  } else if (!(width == 320 && height == 240 && azeez_saturn_extra_rows)) {\n    azeez_saturn_extra_rows = 0;\n  }"
        ],
        [
            "  SetSaturnResolution(width, height);\n  Vdp1SetTextureRatio(wratio, hratio);",
            "  azeez_saturn_extra_rows = 0;\n  SetSaturnResolution(width, height);\n  Vdp1SetTextureRatio(wratio, hratio);"
        ],
        [
            "Vdp2RestoreRegs(v>>res_shift, Vdp2Lines)",
            "Vdp2RestoreRegs(azeez_saturn_line(v>>res_shift), Vdp2Lines)"
        ],
        [
            "Vdp2Lines[line >> line_shift]",
            "Vdp2Lines[azeez_saturn_line(line >> line_shift)]",
            9
        ],
        [
            "(i / info->lineinc)*bound",
            "(azeez_saturn_line(i) / info->lineinc)*bound",
            4
        ],
        [
            "line = &(info->lineinfo[i*info->lineinc]);",
            "line = &(info->lineinfo[azeez_saturn_extra_rows ? azeez_saturn_line(i)/(info->lineinc ? info->lineinc : 1) : i*info->lineinc]);",
            2
        ],
        [
            "(scrAddr + 2 * i)",
            "(scrAddr + 2 * azeez_saturn_line(i))"
        ]
    ],
    "yabause/src/ygles.c": [
        [
            "      Vdp2 * lVdp2Regs = &Vdp2Lines[line >> line_shift];",
            "      extern int azeez_saturn_extra_rows;\n      int guest_line = line >> line_shift;\n      if (azeez_saturn_extra_rows && guest_line >= 224) guest_line = 223;\n      Vdp2 * lVdp2Regs = &Vdp2Lines[guest_line];"
        ]
    ],
    "yabause/src/libretro/libretro.c": [
        [
            "\"Resolution Mode (restart); original|2x|4x|720p|1080p|4k\"",
            "\"Resolution Mode (restart); 240p|480p\""
        ],
        [
            "if (strcmp(var.value, \"original\") == 0)\n      {\n         g_resolution_mode = RES_ORIGINAL;",
            "if (strcmp(var.value, \"240p\") == 0 || strcmp(var.value, \"original\") == 0)\n      {\n         g_resolution_mode = RES_ORIGINAL;"
        ],
        [
            "else if (strcmp(var.value, \"2x\") == 0)\n      {\n         g_resolution_mode = RES_2x;",
            "else if (strcmp(var.value, \"480p\") == 0 || strcmp(var.value, \"2x\") == 0)\n      {\n         g_resolution_mode = RES_2x;"
        ],
        [
            "   info->geometry.base_width   = game_width;\n   info->geometry.base_height  = game_height;",
            "   info->geometry.base_width   = current_width > 0 ? current_width : game_width;\n   info->geometry.base_height  = current_height > 0 ? current_height : game_height;"
        ],
        [
            "   info->geometry.aspect_ratio = (retro_get_region() == RETRO_REGION_NTSC) ? 4.0 / 3.0 : 5.0 / 4.0;",
            "   info->geometry.aspect_ratio = 4.0 / 3.0;"
        ],
        [
            "   retro_reinit_av_info();\n   VIDCore->SetSettingValue(VDP_SETTING_RESOLUTION_MODE, resolution_mode);",
            "   retro_reinit_av_info();\n   VIDCore->SetSettingValue(VDP_SETTING_RESOLUTION_MODE, resolution_mode);\n   if (log_cb) log_cb(RETRO_LOG_INFO, \"AZEEZ_SATURN_EXPANDED_RASTER: %dx%d output from %dx%d renderer\\n\", current_width, current_height, game_width, game_height);"
        ]
    ]
}
    for relative, edits in patches.items():
        p = root / relative
        s = p.read_text()
        if "AZEEZ_SATURN_EXPANDED_RASTER" in s or "int guest_line = line >> line_shift;" in s:
            continue
        for edit in edits:
            old, new = edit[:2]
            count = edit[2] if len(edit) == 3 else 1
            if s.count(old) != count:
                raise SystemExit("Saturn raster anchor mismatch: " + relative + ": " + repr(old))
            s = s.replace(old, new)
        p.write_text(s)

if mode == "--source":
    patch_source(root)
    patch_expanded_raster(root)
    sys.exit(0)

def install_menu(root):
    p=root/"etc/banana/systems.conf"
    s=p.read_text()
    if "[saturn]" not in s:
        anchor="[gameandwatch]"
        if s.count(anchor)!=1: raise SystemExit("Saturn shelf anchor mismatch")
        p.write_text(s.replace(anchor,"""[saturn]
name = Sega Saturn
maker = Sega
ext = cue iso mds ccd chd
run = /usr/libexec/banana/run-retroarch yabasanshiro %ROM%
perf = performance
always = yes
aliases = sega saturn, saturn

"""+anchor,1))
    p=root/"usr/libexec/banana/run-retroarch"
    s=p.read_text()
    old='n64|psx|"") ;;'
    new='n64|psx|saturn|"") ;;'
    if new not in s:
        if s.count(old)!=1: raise SystemExit("Saturn GPU frontend anchor mismatch")
        p.write_text(s.replace(old,new,1))
    subprocess.run(["sh","-n",str(p)],check=True)

if mode=="--rootfs":
    install_menu(root)
    assert (root/"usr/lib/libretro/yabasanshiro_libretro.so").stat().st_size>0
    sys.exit(0)
if mode!="--build": raise SystemExit("unknown Saturn integration mode")
install_menu(root/"system/rootfs")
pkg=root/"buildroot/package/libretro-yabasanshiro"
pkg.mkdir(exist_ok=True)
(pkg/"azeezos-2-saturn.py").write_text(Path(__file__).read_text())
(pkg/"libretro-yabasanshiro.mk").write_text("""LIBRETRO_YABASANSHIRO_VERSION = 10f50efbbfed745757ce20d34ced7c80f06c68dd
LIBRETRO_YABASANSHIRO_SITE = $(call github,libretro,yabause,$(LIBRETRO_YABASANSHIRO_VERSION))
LIBRETRO_YABASANSHIRO_LICENSE = GPL-2.0
LIBRETRO_YABASANSHIRO_DEPENDENCIES = host-pkgconf libegl libgles

define LIBRETRO_YABASANSHIRO_BUILD_CMDS
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/libretro-yabasanshiro/azeezos-2-saturn.py --source $(@D)
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/yabause/src/libretro platform=arm64_cortex_a53_gles3 CC="$(TARGET_CC)" CXX="$(TARGET_CXX)" CC_AS="$(TARGET_CC)" AR="$(TARGET_AR)"
endef

define LIBRETRO_YABASANSHIRO_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/yabause/src/libretro/yabasanshiro_libretro.so $(TARGET_DIR)/usr/lib/libretro/yabasanshiro_libretro.so
endef

$(eval $(generic-package))
""")
p=root/"buildroot/package/retroarch/cores.in"
s=p.read_text()
if "config BR2_PACKAGE_LIBRETRO_YABASANSHIRO\n" not in s:
    p.write_text(s+'\nconfig BR2_PACKAGE_LIBRETRO_YABASANSHIRO\n\tbool "libretro-yabasanshiro"\n\tdefault y\n\tdepends on BR2_INSTALL_LIBSTDCPP\n')
print("Saturn shelf, ARM64 SH2 dynarec, GLES3 core and RetroArch launch path integrated")

