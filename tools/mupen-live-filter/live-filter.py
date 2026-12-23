#!/usr/bin/env python3
"""Live texture sampling on the exact pinned MikeOS Mupen64Plus-Next.
Atomic frontend request; all shader/sampler changes occur on renderer owner.
Also integrates the scoped, opt-in player-one physical mapping swap.
"""
from pathlib import Path
import sys
root=Path(sys.argv[1]); gl=root/'GLideN64/src'; lib=root/'libretro/libretro.c'
def rep(p,a,b):
    s=p.read_text()
    if s.count(a)!=1:raise SystemExit(f'Pinned source mismatch {p}: {a[:90]!r} ({s.count(a)})')
    p.write_text(s.replace(a,b,1))
# Original nearest/Transfer Pak patch must already be applied; check exact anchors.
rep(lib,'static void update_variables(bool startup)\n{','extern void gln64RequestTextureMode(unsigned mode);\n\nstatic void update_variables(bool startup)\n{')
rep(lib,'''       var.key = CORE_NAME "-BilinearMode";
       var.value = NULL;
       if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
       {
          bilinearMode = !strcmp(var.value, "3point") ? 0 : (!strcmp(var.value, "nearest") ? 4 : 1);
       }

''','')
# Read the current setting after startup plugin selection, on each actual option
# update, not on every frame. Publish atomically to the renderer's owner.
rep(lib,'''    }

#ifdef HAVE_PARALLEL_RDP
    if (current_rdp_type == RDP_PLUGIN_PARALLEL)
    {
        var.key = CORE_NAME "-parallel-rdp-synchronous";''','''    }

    if (current_rdp_type == RDP_PLUGIN_GLIDEN64)
    {
       var.key = CORE_NAME "-BilinearMode";
       var.value = NULL;
       if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
       {
          unsigned mode = !strcmp(var.value, "3point") ? 0 :
                          !strcmp(var.value, "nearest") ? 4 :
                          !strcmp(var.value, "standard") ? 1 : ~0u;
          if (mode != ~0u && (startup || mode != __atomic_load_n(&bilinearMode, __ATOMIC_RELAXED)))
          {
             __atomic_store_n(&bilinearMode, mode, __ATOMIC_RELEASE);
             gln64RequestTextureMode(mode);
          }
       }
    }

#ifdef HAVE_PARALLEL_RDP
    if (current_rdp_type == RDP_PLUGIN_PARALLEL)
    {
        var.key = CORE_NAME "-parallel-rdp-synchronous";''')
# Respect the selected filter even when a late game ini has its own historical
# bilinear setting. No other config or game-specific hack is modified.
cfg=root/'custom/GLideN64/mupenplus/Config_mupenplus.cpp'
rep(cfg,'config.texture.bilinearMode = bilinearMode;','config.texture.bilinearMode = __atomic_load_n(&bilinearMode, __ATOMIC_ACQUIRE);')
rep(cfg,'\tconfig.validate();\n}', '\tconfig.texture.bilinearMode = __atomic_load_n(&bilinearMode, __ATOMIC_ACQUIRE);\n\tconfig.validate();\n}')
# Correct the previous nearest=4 collision in the shader-storage option bits.
# Keep other bits in their original positions; append a dedicated nearest bit.
p=gl/'Graphics/CombinerProgram.cpp'
rep(p,'vecOptions.push_back(config.texture.bilinearMode);','vecOptions.push_back(config.texture.bilinearMode == BILINEAR_STANDARD ? 1 : 0);')
rep(p,'vecOptions.push_back(config.generalEmulation.enableInaccurateTextureCoordinates);','vecOptions.push_back(config.generalEmulation.enableInaccurateTextureCoordinates);\n\t\tvecOptions.push_back(config.texture.bilinearMode == BILINEAR_NEAREST ? 1 : 0);')
rep(gl/'Graphics/OpenGLContext/GLSL/glsl_ShaderStorage.h','m_formatVersion = 0x3BU;','m_formatVersion = 0x3CU;')
# Rebuild only shader programs, never framebuffer/texture data, VI, guest registers,
# or renderer context. Do not save/reload shader storage in the middle of a game.
rep(gl/'Combiner.h','\tvoid update();','\tvoid update();\n\tvoid reloadTextureMode(u32 mode);')
rep(gl/'Combiner.cpp','void CombinerInfo::destroy()','''void CombinerInfo::reloadTextureMode(u32 mode)
{
    gfxContext.resetShaderProgram();
    m_pCurrent = nullptr;
    m_bChanged = true;
    for (auto cur = m_combiners.begin(); cur != m_combiners.end(); ++cur)
        delete cur->second;
    m_combiners.clear();
    m_shadersLoaded = 0;
    m_shadowmapProgram.reset();
    m_texrectUpscaleCopyProgram.reset();
    m_texrectColorAndDepthUpscaleCopyProgram.reset();
    m_texrectDownscaleCopyProgram.reset();
    m_texrectColorAndDepthDownscaleCopyProgram.reset();
    config.texture.bilinearMode = mode;
    gfxContext.resetCombinerProgramBuilder();
    m_shadowmapProgram.reset(gfxContext.createDepthFogShader());
    m_texrectUpscaleCopyProgram.reset(gfxContext.createTexrectUpscaleCopyShader());
    m_texrectColorAndDepthUpscaleCopyProgram.reset(gfxContext.createTexrectColorAndDepthUpscaleCopyShader());
    m_texrectDownscaleCopyProgram.reset(gfxContext.createTexrectDownscaleCopyShader());
    m_texrectColorAndDepthDownscaleCopyProgram.reset(gfxContext.createTexrectColorAndDepthDownscaleCopyShader());
}

void CombinerInfo::destroy()''')
# Native resolution 2D texture rectangle composite shader also uses mode at
# construction. Replace its shader without reallocating or destroying its FBO.
rep(gl/'TexrectDrawer.h','\tvoid destroy();','\tvoid destroy();\n\tvoid reloadFilter();')
rep(gl/'TexrectDrawer.cpp','void TexrectDrawer::destroy()','''void TexrectDrawer::reloadFilter()
{
    assert(isEmpty());
    if (!m_pTexture) return;
    m_programTex.reset(gfxContext.createTexrectDrawerDrawShader());
    m_programTex->setTextureSize(m_pTexture->width, m_pTexture->height);
}

void TexrectDrawer::destroy()''')
rep(gl/'GraphicsDrawer.h','\tvoid flush() { m_texrectDrawer.draw(); }','\tvoid flush() { m_texrectDrawer.draw(); }\n\tvoid applyTextureModeRequest(bool lle);')
rep(gl/'GraphicsDrawer.cpp','#include <algorithm>','#include <algorithm>\n#include <atomic>')
rep(gl/'GraphicsDrawer.cpp','GraphicsDrawer::GraphicsDrawer()','''// Only the frontend writes requests; only the existing graphics owner consumes
// them. Untouched frames use a relaxed atomic load and a predictable branch.
static std::atomic<unsigned> mikeTextureRequest{~0u};
extern "C" void gln64RequestTextureMode(unsigned mode)
{
    mikeTextureRequest.store(mode, std::memory_order_release);
}

void GraphicsDrawer::applyTextureModeRequest(bool lle)
{
    if (mikeTextureRequest.load(std::memory_order_relaxed) == ~0u)
        return;
    const unsigned mode = mikeTextureRequest.exchange(~0u, std::memory_order_acquire);
    if (mode == ~0u || mode == config.texture.bilinearMode)
        return;

    // Retire pending GLES commands under the old sampling mode, including a
    // pending LLE triangle/texrect batch. Threaded GL wrappers maintain ordering.
    if (lle && getDMAVerticesCount() > 0)
        LLETriangle::get().flush(0);
    drawTriangles();
    flush();
    CombinerInfo::get().reloadTextureMode(mode);
    m_texrectDrawer.reloadFilter();
    gfxContext.resetShaderProgram();
    gDP.changed |= CHANGED_COMBINE | CHANGED_TILE | CHANGED_TMEM;
    gSP.changed |= CHANGED_TEXTURE;
    dropRenderState();
}

GraphicsDrawer::GraphicsDrawer()''')
# These functions execute on the real GLideN64 owner (including the RSPTHREAD
# build); no shared config or GL mutation from RetroArch's menu thread.
rep(gl/'RSP.cpp','\tif (RSP.infloop) {','\tdwnd().getDrawer().applyTextureModeRequest(false);\n\n\tif (RSP.infloop) {')
rep(gl/'RDP.cpp','\tRSP.LLE = true;\n\n\t// load command data','\tRSP.LLE = true;\n\tdwnd().getDrawer().applyTextureModeRequest(true);\n\n\t// load command data')
# Make the existing option's live meaning explicit. Keys and enum names unchanged.
p=root/'libretro/libretro_core_options.h'
rep(p,'"(GLN64) Select a Bilinear filtering method, 3point is the original system specific way."','"(GLideN64) Live texture filtering: nearest point, four-point bilinear, or original N64 three-point. No restart."')
rep(p,'"Select a Bilinear filtering method, 3point is the original system specific way."','"Changes live in gameplay; 3point matches original N64 texture sampling."')
# User-requested optional P1-only swap, preserving original C-button mapping,
# deadzone, sensitivity and right-stick behavior. Enabled only by N64 launcher.
p=root/'custom/mupen64plus-core/plugin/emulate_game_controller_via_libretro.c'
rep(p,'static bool libretro_supports_bitmasks = false;','static bool libretro_supports_bitmasks = false;\nstatic bool mike_swap_left = false;')
rep(p,'EXPORT void CALL inputInitiateControllers(CONTROL_INFO ControlInfo)\n{\n    int i;','''EXPORT void CALL inputInitiateControllers(CONTROL_INFO ControlInfo)
{
    int i;
    const char *mike_swap = getenv("MIKEOS_N64_SWAP");
    mike_swap_left = mike_swap && strcmp(mike_swap,"1")==0;''')
rep(p,'   // Convert cartesian coordinate analog stick to polar coordinates','''   if (Control == 0 && mike_swap_left) {
      int x = (int)Keys->R_DPAD - (int)Keys->L_DPAD;
      int y = (int)Keys->D_DPAD - (int)Keys->U_DPAD;
      Keys->R_DPAD = analogX > 0x4000;
      Keys->L_DPAD = analogX < -0x4000;
      Keys->D_DPAD = analogY > 0x4000;
      Keys->U_DPAD = analogY < -0x4000;
      analogX = (int16_t)(x * 32767);
      analogY = (int16_t)(y * 32767);
   }

   // Convert cartesian coordinate analog stick to polar coordinates''')
print('PASS: live GLideN64 renderer-bound filter, cache/sampler invalidation, exact P1 mapping swap')
