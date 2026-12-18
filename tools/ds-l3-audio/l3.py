#!/usr/bin/env python3
"""Apply after BananaDS renderer/filter and RG DS pad remap overlays."""
import sys
from pathlib import Path
src=Path(sys.argv[1])/"bananads/src"
def edit(file, old, new):
    p=src/file
    s=p.read_text()
    assert s.count(old)==1,(file,old,s.count(old))
    p.write_text(s.replace(old,new,1))
edit("gengis_renderer.h","    int Scale() const { return Scale_; }", """    static void SetAzTextureFilter(int mode) { AzTextureFilter.store(mode,std::memory_order_release); }
    static int CycleAzTextureFilter() {
        int mode=AzTextureFilter.load(std::memory_order_relaxed);
        int next;
        do { next=mode==0?1:mode==1?3:0; }
        while(!AzTextureFilter.compare_exchange_weak(mode,next,std::memory_order_acq_rel));
        return next;
    }
    int Scale() const { return Scale_; }""")
edit("gengis_renderer.h","    inline static std::atomic<int> AzMaliMode{0};","    inline static std::atomic<int> AzMaliMode{0};\n    inline static std::atomic<int> AzTextureFilter{0};")
edit("emu.cpp","        gx_texture_filter = tf == 1 || tf == 3 ? (int)tf : 0;","        gx_texture_filter = tf == 1 || tf == 3 ? (int)tf : 0;\n        GengisRenderer3D::SetAzTextureFilter(gx_texture_filter);")
edit("gengis_renderer.cpp","    const int azRequested=AzMaliMode.load(std::memory_order_acquire);","""    // All bins are finished, and new bins have not been queued. CPU and GPU
    // must use the same filter for this frame; never recycle bins across modes.
    const int azTexture=AzTextureFilter.load(std::memory_order_acquire);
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
    }
    const int azRequested=AzMaliMode.load(std::memory_order_acquire);""")
edit("gengis_renderer.cpp","    if (!azModeChanged && !(textureChanged || texPalChanged) && GPU3D.RenderFrameIdentical) return;","    if (!azModeChanged && !azTextureChanged && !(textureChanged || texPalChanged) && GPU3D.RenderFrameIdentical) return;")
edit("frontend_kms.cpp","PAD_SHOT, PAD_BLOW, PAD_NONE","PAD_SHOT, PAD_BLOW, PAD_TEXFILTER, PAD_NONE")
edit("frontend_kms.cpp",'"screenshot", "blow", "none"','"screenshot", "blow", "3d-filter", "none"')
edit("frontend_kms.cpp",'{"l3", BTN_THUMBL, 0, PAD_BLOW}', '{"l3", BTN_THUMBL, 0, PAD_TEXFILTER}')
edit("frontend_kms.cpp", "            case PAD_SHOT: if (down) dp.shot = true; break;", """            case PAD_SHOT: if (down) dp.shot = true; break;
            case PAD_TEXFILTER:
#ifdef BANANADS_GENGIS
                if(down){
                    const int filter=GengisRenderer3D::CycleAzTextureFilter();
                    bmenu_popup("3D Texture Filter",filter==1?"Bilinear":filter==3?"Three-point":"Point",1500);
                }
#endif
                break;""")
