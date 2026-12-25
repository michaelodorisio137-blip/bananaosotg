#!/usr/bin/env python3
"""Apply to the original 28.12 MichaelDS recipe, after all existing UI/rendering overlays."""
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1]); src=root/'bananads/src'
shutil.copyfile(Path(__file__).with_name('az-l3-live.h'),src/'az-l3-live.h')
def edit(file, old, new):
    p=src/file; s=p.read_text()
    assert s.count(old)==1,(file,old,s.count(old))
    p.write_text(s.replace(old,new,1))
edit("gengis_renderer.h",'#include "GPU3D.h"','#include "GPU3D.h"\n#include "az-l3-live.h"')
edit("gengis_renderer.h","    int Scale() const { return Scale_; }", """    static void SetAzTextureFilter(int mode) { AzTextureFilter.store(az_texture_mode(mode),std::memory_order_release); }
    static int GetAzTextureFilter() { return AzTextureFilter.load(std::memory_order_acquire); }

    int Scale() const { return Scale_; }""")
edit("gengis_renderer.h","    inline static std::atomic<int> AzMaliMode{0};","    inline static std::atomic<int> AzMaliMode{0};\n    inline static std::atomic<int> AzTextureFilter{0};")
edit("emu.cpp","        gx_texture_filter = tf == 1 || tf == 3 ? (int)tf : 0;","        gx_texture_filter = az_texture_mode((int)tf);\n        GengisRenderer3D::SetAzTextureFilter(gx_texture_filter);")
# Use the same frame boundary as the shipped Mali selector. It waits for
# all CPU bins to finish (which also drains the submitted GPU job) first.
edit("gengis_renderer.cpp","    const int azRequested=AzMaliMode.load(std::memory_order_acquire);","""    // All old bins have completed and no new bins can be queued yet.
    // The CPU and GPU use one sampling mode for every new frame; cached
    // output from the prior mode must not be reused even for identical geometry.
    const int azTexture=GetAzTextureFilter();
    const bool azTextureChanged=azTexture!=gx_texture_filter;
    if(azTextureChanged){
        gx_texture_filter=azTexture;
        rast_texfilter=azTexture==1?1:0;
        AzGpuCompareFrames=0;
        AzGpuCooldown=0;
        AzGpuReady=false;AzGpuCompare=false;
        for(auto& key:BinKey)key.clear();
        for(auto& key:NewKey)key.clear();
        for(auto& reuse:BinReuse)reuse=false;
        Platform::Log(Platform::LogLevel::Info,"[mikeos] DS 3D filter applied: %s\\n",az_texture_label(azTexture));
    }
    const int azRequested=AzMaliMode.load(std::memory_order_acquire);""")
edit("gengis_renderer.cpp","    if (!azModeChanged && !(textureChanged || texPalChanged) && GPU3D.RenderFrameIdentical) return;","    if (!azModeChanged && !azTextureChanged && !(textureChanged || texPalChanged) && GPU3D.RenderFrameIdentical) return;")
edit("frontend_kms.cpp",'#include "cheats.h"','#include "cheats.h"\n#include "az-l3-live.h"')
# Keep the existing remap table; every configured L3 job remains accessible
# with F+L3. The ordinary gesture is always the new texture cycle and does
# not get overridden by a persisted legacy 'blow' setting or launcher env.
edit("frontend_kms.cpp",'{"F / HOME", "This menu"}, {"F + R",','{"F / HOME", "This menu"}, {"L3", "Cycle 3D texture filter"}, {"F + R",')
edit("frontend_kms.cpp",'"RIGHT", "L2", "R2", "L3", "R3"};','"RIGHT", "L2", "R2", "F + L3", "R3"};')
# Add the native menu option without removing any existing option (3 base,
# Cheats, Layers, and 7 emulator-specific rows).
edit("frontend_kms.cpp","static int mh_opt_count(void*) { return 6; }","""static int mh_opt_count(void*) {
#ifdef BANANADS_GENGIS
    return 7;
#else
    return 6;
#endif
}""")
edit("frontend_kms.cpp",'static const char* const l[6] = {"Display style (System Settings)", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)", "3D Renderer"};\n    return i >= 0 && i < 6 ? l[i] : "?";',
    'static const char* const l[7] = {"Display style (System Settings)", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)", "3D Renderer", "3D texture filter"};\n    return i >= 0 && i < mh_opt_count(nullptr) ? l[i] : "?";')
edit("frontend_kms.cpp","static int mh_opt_values(void*, int i) {","static int mh_opt_values(void*, int i) { if(i==6)return 3;")
edit("frontend_kms.cpp","static const char* mh_opt_value_name(void*, int i, int v) {","static const char* mh_opt_value_name(void*, int i, int v) {\n    if(i==6)return az_texture_label(az_texture_value(v));")
edit("frontend_kms.cpp","static int mh_opt_get(void*, int i) {","""static int mh_opt_get(void*, int i) {
#ifdef BANANADS_GENGIS
    if(i==6)return az_texture_index(GengisRenderer3D::GetAzTextureFilter());
#endif""")
# The menu already promises changes stay for the next game. Persist only
# explicit menu changes; gameplay L3 is instant and session-only (no I/O).
edit("frontend_kms.cpp","static void mh_opt_set(void* c, int i, int v) {","""static void mh_opt_set(void* c, int i, int v) {
#ifdef BANANADS_GENGIS
    if(i==6){
        if(v<0||v>2)return;
        int mode=az_texture_value(v);
        GengisRenderer3D::SetAzTextureFilter(mode);
        save_opt("render.texfilter",std::to_string(mode));
        return;
    }
#endif""")
edit("frontend_kms.cpp","    uint32_t pad_down = 0;", "    AzL3Gesture az_l3;\n    uint32_t pad_down = 0;")
edit("frontend_kms.cpp","        pad_down = 0;","        az_l3.reset();\n        pad_down = 0;")
edit("frontend_kms.cpp","                    if (p < 0) continue;","""                    if (p < 0) continue;
#ifdef BANANADS_GENGIS
                    if(p==P_R3) az_l3.right(x.value!=0);
                    if(p==P_L3){
                        switch(az_l3.left(x.value!=0,hot)){
                        case AzL3Action::LegacyDown: pad_set(p,true); break;
                        case AzL3Action::LegacyUp: pad_set(p,false); break;
                        case AzL3Action::Cycle: {
                            const int mode=az_texture_next(GengisRenderer3D::GetAzTextureFilter());
                            GengisRenderer3D::SetAzTextureFilter(mode);
                            bmenu_popup("3D Texture Filter",az_texture_label(mode),1500);
                            break;
                        }
                        case AzL3Action::Ignore: break;
                        }
                        continue;
                    }
#endif""")
edit("menu.c","#define QUICK_ROWS 11","#define QUICK_ROWS 12")
edit("menu.c","if (nrows > 8) { rh = nrows > 10 ? S(27) : S(30); gap = S(3); }","if (nrows > 8) { rh = nrows > 11 ? S(25) : nrows > 10 ? S(27) : S(30); gap = S(3); }")
print("PASS: MichaelDS L3 filtering (F+L3 remap preserved, R3+L3 suppresses cycle); atomic frame latch and visible Quick settings")
