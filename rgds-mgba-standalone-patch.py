#!/usr/bin/env python3
"""Install an opt-in standalone mGBA performance baseline in BananaLinux.

Independent source tree: never apply the 320x204 hardware-geometry experiment
to this executable. The old cores and default remain untouched.
"""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    sys.exit("Usage: python3 rgds-mgba-standalone-patch.py /path/to/BananaLinux")
root = Path(sys.argv[1]).resolve()

def replace(path, old, new):
    p = root / path
    s = p.read_text()
    if new in s:
        return
    if s.count(old) != 1:
        sys.exit("Standalone mGBA anchor changed: " + path)
    p.write_text(s.replace(old, new, 1))

def add(path, body, mode=0o644):
    p = root / path
    p.parent.mkdir(parents=True, exist_ok=True)
    if p.exists() and p.read_text() != body:
        sys.exit("Refusing to overwrite existing file: " + path)
    p.write_text(body)
    p.chmod(mode)

pkg = "buildroot/package/rgds-mgba-standalone/"
add(pkg + "rgds-mgba-standalone.mk", r'''# Standalone native-timing mGBA, built separately from the experimental core.
RGDS_MGBA_STANDALONE_VERSION = 7a12d6d4b9acb14c0ae62c9166b6a2f3d08007f6
RGDS_MGBA_STANDALONE_SITE = $(call github,libretro,mgba,$(RGDS_MGBA_STANDALONE_VERSION))
RGDS_MGBA_STANDALONE_LICENSE = MPL-2.0
RGDS_MGBA_STANDALONE_LICENSE_FILES = LICENSE
RGDS_MGBA_STANDALONE_DEPENDENCIES = sdl2 libgles zlib host-python3
RGDS_MGBA_STANDALONE_SUPPORTS_IN_SOURCE_BUILD = NO
RGDS_MGBA_STANDALONE_CONF_OPTS = \
	-DLIBMGBA_ONLY=OFF -DBUILD_LIBRETRO=OFF \
	-DBUILD_SDL=ON -DSDL_VERSION=2 -DBUILD_QT=OFF \
	-DBUILD_STATIC=ON -DBUILD_SHARED=OFF \
	-DBUILD_GL=OFF -DBUILD_GLES2=ON -DBUILD_GLES3=ON -DUSE_EPOXY=OFF \
	-DUSE_ZLIB=ON -DUSE_MINIZIP=OFF -DUSE_LIBZIP=OFF -DUSE_PNG=OFF \
	-DUSE_FFMPEG=OFF -DUSE_LUA=OFF -DUSE_ELF=OFF -DUSE_EDITLINE=OFF \
	-DUSE_SQLITE3=OFF -DUSE_DISCORD_RPC=OFF -DUSE_FREETYPE=OFF \
	-DUSE_JSON_C=OFF -DUSE_LZMA=OFF -DUSE_PIXMAN=OFF \
	-DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="$(TARGET_CFLAGS) -mcpu=cortex-a55" \
	-DCMAKE_AR=$(TARGET_CROSS)gcc-ar \
	-DCMAKE_RANLIB=$(TARGET_CROSS)gcc-ranlib

define RGDS_MGBA_STANDALONE_PATCH_GPU
	$(HOST_DIR)/bin/python3 $(RGDS_MGBA_STANDALONE_PKGDIR)/require-gles.py $(@D)
endef
RGDS_MGBA_STANDALONE_POST_PATCH_HOOKS += RGDS_MGBA_STANDALONE_PATCH_GPU

define RGDS_MGBA_STANDALONE_CHECK_GPU
	grep -qx 'BUILD_GLES2:BOOL=ON' $(@D)/buildroot-build/CMakeCache.txt
	grep -qx 'BUILD_GLES3:BOOL=ON' $(@D)/buildroot-build/CMakeCache.txt
endef
RGDS_MGBA_STANDALONE_POST_CONFIGURE_HOOKS += RGDS_MGBA_STANDALONE_CHECK_GPU

define RGDS_MGBA_STANDALONE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/sdl/mgba $(TARGET_DIR)/usr/bin/rgds-mgba
endef

$(eval $(cmake-package))
''')
add(pkg + "require-gles.py", r'''#!/usr/bin/env python3
"""Guard the pinned standalone SDL2 GLES3 frontend against silent CPU fallback."""
from pathlib import Path
import sys
root = Path(sys.argv[1])
def edit(path, before, after):
    p = root / path
    s = p.read_text()
    if after in s:
        return
    if s.count(before) != 1:
        sys.exit("Unexpected pinned mGBA source: " + path)
    p.write_text(s.replace(before, after, 1))

# Request an ES context explicitly before SDL creates the KMS/EGL window.
edit("src/platform/sdl/gl-common.c",
     "bool mSDLGLCommonInit(struct mSDLRenderer* renderer) {\n",
     "bool mSDLGLCommonInit(struct mSDLRenderer* renderer) {\n"
     "#if defined(BUILD_GLES2) && !defined(BUILD_GL)\n"
     "\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);\n"
     "\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);\n"
     "\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);\n"
     "#endif\n")
# If EGL initialization fails, report it instead of running an unvalidated
# fallback or presenting a misleading performance result.
edit("src/platform/sdl/main.c",
     "#ifdef BUILD_GL\n\tif (mSDLGLCommonInit(&renderer)) {\n"
     "\t\tmSDLGLCreate(&renderer);\n\t} else\n"
     "#elif defined(BUILD_GLES2) || defined(USE_EPOXY)\n"
     "\tif (mSDLGLCommonInit(&renderer))\n\t{\n"
     "\t\tmSDLGLES2Create(&renderer);\n\t} else\n#endif\n"
     "\t{\n\t\tmSDLSWCreate(&renderer);\n\t}",
     "#if !defined(BUILD_GLES2) || defined(BUILD_GL)\n"
     "#error RG DS standalone requires GLES2\n#endif\n"
     "\tif (!mSDLGLCommonInit(&renderer)) {\n"
     "\t\tfprintf(stderr, \"RG DS mGBA: GLES initialization failed: %s\\n\", SDL_GetError());\n"
     "\t\tmArgumentsDeinit(&args);\n"
     "\t\tmCoreConfigDeinit(&renderer.core->config);\n"
     "\t\trenderer.core->deinit(renderer.core);\n"
     "\t\tSDL_Quit();\n\t\treturn 1;\n\t}\n"
     "\tmSDLGLES2Create(&renderer);")

# Print the actual GPU driver and reject Mesa's CPU renderers.
edit("src/platform/sdl/gl-common.c",
     '#include "main.h"\n',
     '#include "main.h"\n#include <GLES3/gl3.h>\n#include <string.h>\n#include <stdio.h>\n#include <stdint.h>\n')
edit("src/platform/sdl/gl-common.c",
     "\tSDL_GL_SetSwapInterval(1);\n",
     "\tconst char* gpu = (const char*) glGetString(GL_RENDERER);\n"
     "\tfprintf(stderr, \"RG DS mGBA GPU: %s\\n\", gpu ? gpu : \"unknown\");\n"
     "\tif (!gpu || strstr(gpu, \"llvmpipe\") || strstr(gpu, \"softpipe\") || strstr(gpu, \"swrast\") || strstr(gpu, \"Software Rasterizer\")) {\n"
     "\t\tSDL_GL_DeleteContext(renderer->glCtx);\n"
     "\t\tSDL_DestroyWindow(renderer->window);\n"
     "\t\treturn false;\n\t}\n"
     "\tSDL_GL_SetSwapInterval(1);\n")
# Measure submitted new frames and presentation cadence independently.
edit("src/platform/sdl/gl-common.c",
     "\twhile (mCoreThreadIsActive(context)) {",
     "\tuint64_t start = SDL_GetPerformanceCounter();\n"
     "\tuint64_t frames = 0, swaps = 0;\n"
     "\twhile (mCoreThreadIsActive(context)) {")
edit("src/platform/sdl/gl-common.c",
     "\t\t\tv->setImage(v, VIDEO_LAYER_IMAGE, renderer->outputBuffer);\n",
     "\t\t\tv->setImage(v, VIDEO_LAYER_IMAGE, renderer->outputBuffer);\n"
     "\t\t\t++frames;\n")
edit("src/platform/sdl/gl-common.c",
     "\t\tv->drawFrame(v);\n\t\tv->swap(v);\n",
     "\t\tv->drawFrame(v);\n\t\tv->swap(v);\n"
     "\t\t++swaps;\n"
     "\t\tuint64_t now = SDL_GetPerformanceCounter();\n"
     "\t\tdouble elapsed = (double)(now - start) / SDL_GetPerformanceFrequency();\n"
     "\t\tif (elapsed >= 5.0) {\n"
     "\t\t\tfprintf(stderr, \"RG DS mGBA: %.2f submitted FPS, %.2f presentation FPS\\n\", frames / elapsed, swaps / elapsed);\n"
     "\t\t\tstart = now; frames = swaps = 0;\n\t\t}\n")

# The existing SDL frontend normally uploads CPU-rendered pixels. Wire the
# existing GLES3 GBA renderer to a texture instead. Keep the context on the
# emulation thread throughout reset, rendering, and per-frame GPU presentation.
edit("src/platform/sdl/main.c",
     '#include <SDL.h>\n',
     '#include <SDL.h>\n#include <GLES3/gl3.h>\n#include <stdlib.h>\n')
edit("src/platform/sdl/main.c",
     'static struct VFile* _state = NULL;\n',
     """static struct VFile* _state = NULL;

static GLuint rgdsGpuTexture, rgdsGpuReadFbo;
static uint64_t rgdsGpuStart, rgdsGpuFrames;

static void rgdsGpuStartThread(struct mCoreThread* thread) {
	struct mSDLRenderer* r = thread->userData;
	if (SDL_GL_MakeCurrent(r->window, r->glCtx) != 0) {
		fprintf(stderr, "RG DS mGBA GPU: could not acquire context: %s\\n", SDL_GetError());
		/* Fail closed: continuing would call GL with no context. */
		abort();
	}
	SDL_GL_SetSwapInterval(1);
	glGenTextures(1, &rgdsGpuTexture);
	glGenFramebuffers(1, &rgdsGpuReadFbo);
	thread->core->setVideoGLTex(thread->core, rgdsGpuTexture);
	rgdsGpuStart = SDL_GetPerformanceCounter();
	rgdsGpuFrames = 0;
}

static void rgdsGpuFrame(struct mCoreThread* thread) {
	struct mSDLRenderer* r = thread->userData;
	int w, h;
	SDL_GL_GetDrawableSize(r->window, &w, &h);
	/* GBA GL renderer stores scanline zero at texture y=0. Flip Y once. */
	int scale = w / 240;
	if (h / 160 < scale) scale = h / 160;
	if (scale < 1) scale = 1;
	int x = (w - 240 * scale) / 2;
	int y = (h - 160 * scale) / 2;
	glDisable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glViewport(0, 0, w, h);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, rgdsGpuReadFbo);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rgdsGpuTexture, 0);
	if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		fprintf(stderr, "RG DS mGBA GPU: incomplete render target\\n");
		abort();
	}
	glBlitFramebuffer(0, 0, 240, 160, x, y + 160 * scale, x + 240 * scale, y,
		GL_COLOR_BUFFER_BIT, GL_NEAREST);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	SDL_GL_SwapWindow(r->window);
	++rgdsGpuFrames;
	uint64_t now = SDL_GetPerformanceCounter();
	double elapsed = (double)(now - rgdsGpuStart) / SDL_GetPerformanceFrequency();
	if (elapsed >= 5.0) {
		fprintf(stderr, "RG DS mGBA GLES3: %.2f emulated/presented FPS\\n", rgdsGpuFrames / elapsed);
		rgdsGpuStart = now;
		rgdsGpuFrames = 0;
	}
}

static void rgdsGpuEndThread(struct mCoreThread* thread) {
	struct mSDLRenderer* r = thread->userData;
	glDeleteFramebuffers(1, &rgdsGpuReadFbo);
	/* Core renderer is torn down on the main thread after joining. */
	SDL_GL_MakeCurrent(r->window, NULL);
}

static void rgdsGpuEventLoop(struct mSDLRenderer* r, struct mCoreThread* thread) {
	SDL_Event event;
	while (mCoreThreadIsActive(thread)) {
		while (SDL_PollEvent(&event)) {
			mSDLHandleEvent(thread, &r->player, &event);
		}
		SDL_Delay(1);
	}
}
""")
edit("src/platform/sdl/main.c",
     '\tbool didFail = !mCoreThreadStart(&thread);',
     """	const bool gpu = getenv("RGDS_MGBA_GPU") &&
		renderer->core->platform(renderer->core) == mPLATFORM_GBA;
	if (gpu) {
		mCoreConfigSetOverrideIntValue(&renderer->core->config, "hwaccelVideo", 1);
		mCoreConfigSetOverrideIntValue(&renderer->core->config, "videoScale", 1);
		/* The GPU context belongs to the emulation thread, not the
		 * software renderer proxy. Frame callback presents synchronously. */
		mCoreConfigSetOverrideIntValue(&renderer->core->config, "threadedVideo", 0);
		renderer->core->opts.videoSync = false;
		thread.userData = renderer;
		thread.startCallback = rgdsGpuStartThread;
		thread.frameCallback = rgdsGpuFrame;
		thread.cleanCallback = rgdsGpuEndThread;
		if (SDL_GL_MakeCurrent(renderer->window, NULL) != 0) return 1;
		fprintf(stderr, "RG DS mGBA: hardware GBA GLES3 renderer enabled\\n");
	}
	bool didFail = !mCoreThreadStart(&thread);""")
edit("src/platform/sdl/main.c",
     '\t\trenderer->runloop(renderer, &thread);',
     '\t\tif (gpu) rgdsGpuEventLoop(renderer, &thread);\n\t\telse renderer->runloop(renderer, &thread);')
edit("src/platform/sdl/main.c",
     '\t\t\tprintf("Could not initialize audio.\\n");',
     '\t\t\tprintf("Could not initialize audio.\\n");\n\t\t\tmCoreThreadEnd(&thread);')
edit("src/platform/sdl/main.c",
     '\trenderer->core->unloadROM(renderer->core);',
     """	if (gpu) {
		if (SDL_GL_MakeCurrent(renderer->window, renderer->glCtx) != 0) abort();
	}
	renderer->core->unloadROM(renderer->core);
	if (gpu && rgdsGpuTexture) {
		/* Destroy the GBA hardware renderer while its context is current. */
		mCoreConfigSetOverrideIntValue(&renderer->core->config, "hwaccelVideo", 0);
		renderer->core->reloadConfigOption(renderer->core, "hwaccelVideo", NULL);
		renderer->core->setVideoGLTex(renderer->core, (unsigned) -1);
		glDeleteTextures(1, &rgdsGpuTexture);
	}""")
# Tear down GL resources before destroying the SDL window.
edit("src/platform/sdl/main.c",
     '\tSDL_DestroyWindow(renderer->window);\n#endif\n\n\trenderer->deinit(renderer);',
     '\trenderer->deinit(renderer);\n\tSDL_DestroyWindow(renderer->window);\n#else\n\trenderer->deinit(renderer);\n#endif')
''')
# Buildroot checks that every target package dependency is selected in Kconfig.
# Keep the standalone package private to the existing mGBA selection.
config_path = root / "buildroot/package/retroarch/cores.in"
config_header = "config BR2_PACKAGE_LIBRETRO_MGBA\n\tbool \"libretro-mgba\"\n\tdefault y\n"
config_select = "\tselect BR2_PACKAGE_RGDS_MGBA_STANDALONE\n"
config_definition = ("\nconfig BR2_PACKAGE_RGDS_MGBA_STANDALONE\n"
                     "\tbool\n"
                     "\tselect BR2_PACKAGE_SDL2\n"
                     "\tselect BR2_PACKAGE_ZLIB\n")
config_text = config_path.read_text()
if config_text.count(config_header) != 1:
    sys.exit("Standalone mGBA Kconfig anchor changed")
if config_select not in config_text:
    if "config BR2_PACKAGE_RGDS_MGBA_STANDALONE\n" in config_text:
        sys.exit("Standalone mGBA Kconfig symbol already defined unexpectedly")
    config_path.write_text(config_text.replace(config_header, config_header + config_select, 1) + config_definition)
elif not config_text.endswith(config_definition):
    sys.exit("Standalone mGBA Kconfig definition mismatch")

# The pinned source's post-patch hook has a host-python3 dependency.
replace("buildroot/package/libretro-mgba/libretro-mgba.mk",
        "$(eval $(cmake-package))",
        "# Independent standalone executable; never reuse expanded source.\n"
        "LIBRETRO_MGBA_DEPENDENCIES += rgds-mgba-standalone\n\n"
        "$(eval $(cmake-package))")

add("system/rootfs/usr/libexec/banana/run-rgds-mgba", r'''#!/bin/sh
# Experimental native-timing performance baseline. No RetroArch or Libretro.
set -eu
rom=$1
if [ "${2:-}" = gpu ]; then export RGDS_MGBA_GPU=1; fi
[ -f "$rom" ] || { echo "mGBA: ROM not found" >&2; exit 1; }
[ -x /usr/bin/rgds-mgba ] || { echo "mGBA: standalone binary missing" >&2; exit 1; }
# Independent saves/states for the first hardware test; never overwrite shared
# .srm saves or assume that a standalone state is Libretro-compatible.
base=/data/banana/mgba-standalone
mkdir -p "$base/config" "$base/saves" "$base/states"
export HOME="$base" XDG_CONFIG_HOME="$base/config"
export SDL_VIDEODRIVER=kmsdrm SDL_AUDIODRIVER=alsa
if [ -n "${BANANA_DRM_LEASE_FD:-}" ]; then
    export LD_PRELOAD=/usr/lib/banana/banana-leaseshim.so
else
    . /usr/libexec/banana/one-panel
    one_panel_dark top
    trap 'one_panel_restore' EXIT
fi
# Emulation uses 240x160, centered at 2x in a fullscreen 640x480 panel.
# No extra geometry, rewind work, CPU scaling, or frameskip.
echo "RG DS mGBA: standalone; native 240x160; fullscreen integer 2x; GPU core mode ${RGDS_MGBA_GPU:-0}" >&2
/usr/bin/rgds-mgba -f -2 -s 0 \
    -C "savegamePath=$base/saves" -C "savestatePath=$base/states" \
    -C lockAspectRatio=1 -C lockIntegerScaling=1 -C resampleVideo=0 \
    -C interframeBlending=0 -C rewindEnable=0 -C audioSync=1 -C videoSync=1 \
    "$rom" &
pid=$!
trap 'kill -TERM "$pid" 2>/dev/null || true' TERM INT HUP
status=0
wait "$pid" || status=$?
while kill -0 "$pid" 2>/dev/null; do wait "$pid" || status=$?; done
exit "$status"
''', 0o755)

# Existing core menu lists the executable as an explicit opt-in. No defaults
# are changed, nor is a fake Libretro .so installed to satisfy the UI.
replace("ui/src/settings.cpp",
        '{ "mgba_expanded", "mGBA Expanded 320x204 (experimental)" },',
        '{ "mgba_expanded", "mGBA Expanded 320x204 (experimental)" }, '
        '{ "mgba_standalone", "mGBA Standalone 480p (test)" }, '
        '{ "mgba_gpu", "mGBA Standalone GPU 480p (test)" },')
replace("ui/src/settings.cpp",
        'static bool coreInstalled(const std::string& core)\n\t{',
        'static bool coreInstalled(const std::string& core)\n\t{\n'
        '\t\tif (core == "mgba_standalone" || core == "mgba_gpu") return access("/usr/bin/rgds-mgba", X_OK) == 0;')

# Route before either legacy frontend can load a core.
replace("system/rootfs/usr/libexec/banana/run-retroarch",
        'BF_SYSTEMS="gb gbc gba megadrive pico-8 nes snes"',
        '# RG DS standalone mGBA: explicit core selection only.\n'
        'if [ "$BANANA_SYSTEM" = gba ]; then\n'
        '    case "$(setting core.gba)" in\n'
        '        mgba_standalone) exec /usr/libexec/banana/run-rgds-mgba "$2" ;;\n'
        '        mgba_gpu) exec /usr/libexec/banana/run-rgds-mgba "$2" gpu ;;\n'
        '    esac\n'
        'fi\n'
        'BF_SYSTEMS="gb gbc gba megadrive pico-8 nes snes"')

print("Installed standalone mGBA opt-in, separate native-timing build and GPU launcher.")
