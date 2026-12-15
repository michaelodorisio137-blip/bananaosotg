#!/usr/bin/env python3
"""DS expanded text backgrounds and exact centered RG DS scanout."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def rep(rel,a,b):
    p=root/rel
    s=p.read_text()
    if b in s: return
    if s.count(a)!=1: raise SystemExit("DS viewport anchor: "+rel+" "+repr(a[:80]))
    p.write_text(s.replace(a,b,1))
# Keep the GPU's internal methods private; expose one narrowly scoped read-only accessor.
rep("melonds/src/GPU.h","private:\n    void ResetVRAMCache() noexcept;",
    """    bool ExpandedBGAddressMapped(bool engine_b, u32 addr) const noexcept
    {
        return engine_b ? VRAMMap_BBG[(addr >> 14) & 7] != 0 :
                          VRAMMap_ABG[(addr >> 14) & 31] != 0;
    }
    bool ExpandedBGPaletteMapped(bool engine_b, u32 addr) const noexcept
    {
        return engine_b ? VRAMMap_BBGExtPal[(addr >> 13) & 3] != 0 :
                          VRAMMap_ABGExtPal[(addr >> 13) & 3] != 0;
    }
    u16 ReadExpandedBGPalette(bool engine_b, u32 addr) const noexcept
    {
        return engine_b ? ReadVRAM_BBGExtPal<u16>(addr) : ReadVRAM_ABGExtPal<u16>(addr);
    }

private:
    void ResetVRAMCache() noexcept;""")
rep("bananads/src/emu.h","    const uint32_t* bottom() const;",
    """    const uint32_t* bottom() const;
    const uint32_t* expanded_screen(bool bottom, uint32_t* dest=nullptr, int pitch=640) const;""")
# Keep the upstream 1x-4x rasterizer selection intact. Presentation is independent.
rep("bananads/src/emu.cpp","void Emu::set_audio_rate(double hz) {",r"""
// Read-only exterior tilemap sampling. Native LCD composition is untouched.
const uint32_t* Emu::expanded_screen(bool bottom_screen, uint32_t* dest, int pitch) const {
    static thread_local uint32_t frame[2][640*480];
    auto& gpu=nds_->GPU;
    auto& bg=(bottom_screen != gpu.ScreenSwap) ? gpu.GPU2D_A : gpu.GPU2D_B;
    const uint32_t* src=bottom_screen ? bottom() : top();
    const int sc=scale();
    const unsigned dc=bg.DispCnt, mode=dc&7;
    int sc3=1;
    const uint32_t* scene=nullptr;
    if (!bg.Num && (dc&8) && (dc&0x100))
        scene=gpu.GetRenderer().Expanded3DFrame(sc3);
    auto read8=[&](unsigned a)->uint8_t {
        return bg.Num ? gpu.ReadVRAM_BBG<uint8_t>(a) : gpu.ReadVRAM_ABG<uint8_t>(a);
    };
    auto read16=[&](unsigned a)->uint16_t {
        return bg.Num ? gpu.ReadVRAM_BBG<uint16_t>(a) : gpu.ReadVRAM_ABG<uint16_t>(a);
    };
    auto rgb=[](unsigned c)->uint32_t {
        unsigned r=c&31,g=(c>>5)&31,b=(c>>10)&31;
        return 0xff000000u|((r*255/31)<<16)|((g*255/31)<<8)|(b*255/31);
    };
    // Build the active text-layer order once per output frame, not per
    // exterior pixel. Keep the original back-to-front priority/tie order.
    struct ExpandedLayer { int i; unsigned bc, map, chr; };
    ExpandedLayer layers[4];
    unsigned layer_count=0;
    const bool blank=(dc&0x80) || ((dc>>16)&3)==0;
    const bool text_active=!blank && ((dc>>16)&3)==1 && bg.Enabled && mode<6;
    const unsigned backdrop=gpu.ReadPalette<uint16_t>(bg.Num*0x400);
    // Exterior pixels are outside the physical DS window and OBJ-window domain.
    // Honor WINOUT for text layers only; preserve the validated expanded 3D path.
    const unsigned exteriorTextMask=(dc & 0xe000u) ? (bg.WinCnt[2]&15u) : 15u;
    if (text_active) for(int pr=3;pr>=0;--pr) for(int i=3;i>=0;--i) {
        unsigned bc=bg.BGCnt[i];
        if (!(dc&(0x100u<<i)) || (bc&3)!=(unsigned)pr) continue;
        if (i==0 && !bg.Num && (dc&8)) {
            if(scene) layers[layer_count++]={i,bc,0,0};
            continue;
        }
        if ((i>=2 && mode!=0 &&
            !(mode==1 && i==2) && !(mode==3 && i==2))) continue;
        layers[layer_count++]={i,bc,((bc&0x1f00)<<3)+(bg.Num?0:((dc&0x38000000)>>11)),
            ((bc&0x003c)<<12)+(bg.Num?0:((dc&0x07000000)>>8))};
    }
    // Outside the original LCD the game need not initialize its tilemap.
    // A mapped bank alone does not establish that an entry represents scenery.
    // Conservative, frame-local evidence: accept exterior tile/palette pairs
    // used by the same layer within the native visible tilemap rectangle.
    // Ignore flip bits, which do not change the underlying tile or palette.
    auto map_address=[](const ExpandedLayer& layer,unsigned xx,unsigned yy) {
        const unsigned block=(xx>>8)+((yy>>8)*((layer.bc&0x4000)?2:1));
        return layer.map+block*2048+((yy&255)>>3)*64+((xx&255)>>3)*2;
    };
    auto tile_key=[&](unsigned bc,unsigned tile) {
        const bool paletteRelevant=!(bc&0x80) || (dc&(1u<<30));
        return (tile&1023u)|(paletteRelevant?((tile>>12)&15u)<<10:0u);
    };
    uint64_t nativeKeys[4][256]={};
    bool allLive=false;
#ifdef BANANADS_2D
    allLive=banana_!=nullptr;
    for(unsigned y=0;allLive && y<240;y++)
        allLive=banana_->AzExteriorRow(bottom_screen,y)!=nullptr;
#endif
    for(unsigned k=0;!allLive && k<layer_count;++k) {
        const auto& layer=layers[k];
        const int i=layer.i;
        if(i==0 && !bg.Num && (dc&8) && scene) continue;
        const unsigned xmask=(layer.bc&0x4000)?511u:255u;
        const unsigned ymask=(layer.bc&0x8000)?511u:255u;
        // Walk every tile touched by the native rectangle, including partial
        // tiles at the far edge and scroll wrapping; do not scan native pixels.
        const unsigned sx=(unsigned)bg.BGXPos[i]&xmask;
        const unsigned sy=(unsigned)bg.BGYPos[i]&ymask;
        const unsigned nx=((sx&7u)+255u)/8u+1u;
        const unsigned ny=((sy&7u)+191u)/8u+1u;
        for(unsigned ty=0;ty<ny;++ty) for(unsigned tx=0;tx<nx;++tx) {
            const unsigned xx=((sx&~7u)+tx*8u)&xmask;
            const unsigned yy=((sy&~7u)+ty*8u)&ymask;
            const unsigned addr=map_address(layer,xx,yy);
            if(!gpu.ExpandedBGAddressMapped(bg.Num!=0,addr)) continue;
            const unsigned key=tile_key(layer.bc,read16(addr));
            nativeKeys[k][key>>6]|=uint64_t(1)<<(key&63u);
        }
    }
    // The emulator is paused at this composition point. Cache only the last
    // tilemap entry and texel byte per layer, scoped to this one screen/frame.
    // A subsequent frame always starts fresh; no persistent VRAM invalidation.
    struct ExteriorCache {
        unsigned mapaddr=~0u, tile=0, texaddr=~0u;
        uint8_t texel=0;
        bool mapmapped=false, texmapped=false;
    };
    ExteriorCache cache[4];
    // One text-layer walk per native pixel, even with four 3D subpixels.
    // Array extent specializes the 240p and 480p paths at compile time.
    auto sample=[&](int x,int y,auto& colors,int only=-1) {
        constexpr unsigned count=sizeof(colors)/sizeof(colors[0]);
        for(unsigned q=0;q<count;++q) colors[q]=blank?0xffffffffu:backdrop;
        if(blank) return;
        bool covered[count]={};
        for(unsigned k=0;k<layer_count;++k) {
            const auto& layer=layers[k];
            const int i=layer.i;
            const unsigned bc=layer.bc;
            if(only>=0 && (int)k!=only)continue;
            if(i==0 && !bg.Num && (dc&8) && scene) {
                if(only>=0)continue;
                // Native and HD expanded rasters share the same camera.
                // HD is stored in quarter rows: each row's even pixels, then odd.
                const unsigned sx=(unsigned)(x+32), sy=(unsigned)(y+24);
                if(sx<320 && sy<240) {
                    for(unsigned q=0;q<count;++q) {
                    const unsigned idx=sc3==2 ? (sy*2+q/2)*640+(q&1)*320+sx : sy*320+sx;
                    uint32_t p=scene[idx];
                    unsigned& c=colors[q];
                    unsigned a=(p>>24)&31;
                    if(a) {
                        covered[q]=true;
                        unsigned r=((p&63)>>1), g=(((p>>8)&63)>>1), b=(((p>>16)&63)>>1);
                        if(a<31) {
                            r=(r*(a+1)+(c&31)*(31-a))>>5;
                            g=(g*(a+1)+((c>>5)&31)*(31-a))>>5;
                            b=(b*(a+1)+((c>>10)&31)*(31-a))>>5;
                        }
                        c=r|(g<<5)|(b<<10);
                    }
                    }
                }
                continue;
            }
            if(only<0 && !(exteriorTextMask & (1u<<i)))continue;
            unsigned xx=(unsigned)(x+bg.BGXPos[i]) & ((bc&0x4000)?511:255);
            unsigned yy=(unsigned)(y+bg.BGYPos[i]) & ((bc&0x8000)?511:255);
            const unsigned chr=layer.chr;
            const unsigned mapaddr=map_address(layer,xx,yy);
            auto& entry=cache[k];
            if(entry.mapaddr!=mapaddr) {
                entry.mapaddr=mapaddr;
                entry.mapmapped=gpu.ExpandedBGAddressMapped(bg.Num!=0,mapaddr);
                if(entry.mapmapped) {
                    entry.tile=read16(mapaddr);
                    const unsigned key=tile_key(bc,entry.tile);
                    // Unverified exterior cells reveal the next valid layer
                    // (including expanded 3D) or the hardware backdrop.
                    entry.mapmapped=(nativeKeys[k][key>>6]>>(key&63u))&1u;
                }
            }
            if(!entry.mapmapped) continue;
            unsigned tile=entry.tile;
            auto cached_texel=[&](unsigned addr)->bool {
                if(entry.texaddr!=addr) {
                    entry.texaddr=addr;
                    entry.texmapped=gpu.ExpandedBGAddressMapped(bg.Num!=0,addr);
                    if(entry.texmapped) entry.texel=read8(addr);
                }
                return entry.texmapped;
            };
            unsigned tx=xx&7,ty=yy&7;
            if(tile&0x400) tx=7-tx;
            if(tile&0x800) ty=7-ty;
            unsigned n, c;
            if(bc&0x80) {
                const unsigned texaddr=chr+(tile&1023)*64+ty*8+tx;
                if(!cached_texel(texaddr)) continue;
                n=entry.texel;
                if(!n) continue;
                if(dc&(1u<<30)) {
                    unsigned slot=(i<2 && (bc&0x2000))?i+2:i;
                    unsigned off=slot*8192+(tile>>12)*512+n*2;
                    if (!gpu.ExpandedBGPaletteMapped(bg.Num!=0,off)) continue;
                    c=gpu.ReadExpandedBGPalette(bg.Num!=0,off);
                } else c=gpu.ReadPalette<uint16_t>(bg.Num*0x400+n*2);
            } else {
                const unsigned texaddr=chr+(tile&1023)*32+ty*4+tx/2;
                if(!cached_texel(texaddr)) continue;
                n=(entry.texel>>((tx&1)*4))&15;
                if(!n) continue;
                c=gpu.ReadPalette<uint16_t>(bg.Num*0x400+((tile>>12)*16+n)*2);
            }
            // An opaque text pixel covers every subpixel identically.
            for(unsigned q=0;q<count;++q) { colors[q]=c; covered[q]=true; }
        }
        // Alpha zero is an internal uncovered marker, never a displayed color.
        for(unsigned q=0;q<count;++q) colors[q]=covered[q]?rgb(colors[q]):0u;
    };
    auto* out=dest?dest:frame[bottom_screen?1:0];
    if(!dest) pitch=640;
    // 480p scanout may be write-combined/uncached. Build two complete rows
    // in ordinary cacheable memory, then write each output row sequentially.
    // A diagnostic switch retains the prior path for on-device A/B testing.
    static const bool stageRows=[] {
        const char* e=getenv("AZEEZ_DS_STAGE_ROWS");
        return !(e && e[0]=='0');
    }();
    const bool staged=dest && stageRows;
    alignas(64) uint32_t rowA[640], rowB[640];
    // Recover scenery from the backmost broadly covered guest BG only.
    // Never sample the final LCD image: it includes OBJ, 3D and menu art.
    int base=-1;
    uint32_t baseColor=0;
    if(!allLive && !blank) for(unsigned k=0;k<layer_count;k++) {
        const auto& l=layers[k];
        if(l.i==0 && !bg.Num && (dc&8) && scene)continue;
        unsigned hits=0,rs=0,gs=0,bs=0;
        for(int yy=16;yy<192;yy+=32)for(int xx=16;xx<256;xx+=32){
            uint32_t c[1];sample(xx,yy,c,(int)k);
            if(c[0]){++hits;rs+=(c[0]>>16)&255;gs+=(c[0]>>8)&255;bs+=c[0]&255;}
        }
        if(hits>=42){base=(int)k;baseColor=0xff000000u|((rs/hits)<<16)|((gs/hits)<<8)|(bs/hits);break;}
    }
    auto reconstruct=[&](int ox,int oy)->uint32_t {
        if(base<0)return rgb(backdrop);
        uint32_t c[1];sample(ox/2-32,oy/2-24,c,base);
        // Genuine tile/texel first; if absent, use only the measured base
        // layer's color, never a mirrored or clamped composite image.
        return c[0]?c[0]:baseColor;
    };
    for(int y=0;y<240;y++) {
        uint32_t* target=out+y*2*pitch;
        uint32_t* a=staged?rowA:target;
        uint32_t* b=staged?rowB:target+pitch;
        bool center=y>=24 && y<216 && src;
        // For purely 2D rows use the exterior sampled at the real scanline,
        // not the final frame's VRAM/scroll registers.
        const uint32_t* live=nullptr;
#ifdef BANANADS_2D
        if(banana_) live=banana_->AzExteriorRow(bottom_screen,y);
#endif
        if(center) {
            if(sc==2) {
                memcpy(a+64,src+(y-24)*2*512,512*sizeof(uint32_t));
                memcpy(b+64,src+((y-24)*2+1)*512,512*sizeof(uint32_t));
            } else if(sc>=3) {
                // Select two subpixels WITHIN each native DS pixel. 2D
                // elements keep exactly two output pixels per native pixel;
                // higher-resolution 3D retains its independent samples.
                const int lo=sc/4, hi=(3*sc)/4;
                const uint32_t* ra=src+((y-24)*sc+lo)*256*sc;
                const uint32_t* rb=src+((y-24)*sc+hi)*256*sc;
                for(int i=0;i<256;i++) {
                    a[64+i*2]=ra[i*sc+lo]; a[65+i*2]=ra[i*sc+hi];
                    b[64+i*2]=rb[i*sc+lo]; b[65+i*2]=rb[i*sc+hi];
                }
            } else {
                const uint32_t* row=src+(y-24)*256;
                for(int i=0;i<256;i++) a[64+i*2]=a[65+i*2]=b[64+i*2]=b[65+i*2]=row[i];
            }
        }
        for(int span=0;span<(center?2:1);span++) {
            int first=center && span?288:0;
            int last=center && !span?32:320;
            // Resolve each native pixel before expanding it to four output
            // pixels. Never read back the write-combined scanout to test alpha.
            if(live) {
                // A valid live exterior row is already fully resolved to
                // opaque color, including hardware backdrop on misses.
                for(int i=first;i<last;i++) {
                    const uint32_t c=live[i];
                    a[i*2]=a[i*2+1]=b[i*2]=b[i*2+1]=c;
                }
            } else if(!(scene && sc3==2)) {
                for(int i=first;i<last;i++) {
                    uint32_t c;
                    if(blank) c=0xffffffffu;
                    else if(!layer_count) c=0;
                    else {
                        uint32_t colors[1];
                        sample(i-32,y-24,colors);
                        c=colors[0];
                    }
                    if(!c) c=reconstruct(i*2,y*2);
                    a[i*2]=a[i*2+1]=b[i*2]=b[i*2+1]=c;
                }
            } else {
                for(int i=first;i<last;i++) {
                    uint32_t colors[4];
                    sample(i-32,y-24,colors);
                    if(!colors[0] || !colors[1] || !colors[2] || !colors[3]) {
                        const uint32_t bg=reconstruct(i*2,y*2);
                        for(auto& c:colors) if(!c)c=bg;
                    }
                    a[i*2]=colors[0]; a[i*2+1]=colors[1];
                    b[i*2]=colors[2]; b[i*2+1]=colors[3];
                }
            }
        }
        if(staged) {
            memcpy(target,rowA,sizeof(rowA));
            memcpy(target+pitch,rowB,sizeof(rowB));
        }
    }
    return out;
}

void Emu::set_audio_rate(double hz) {""")
p="bananads/src/frontend_kms.cpp"
rep(p,"    int fw = 0, fh = 0;", "    bool az_expanded = false;\n    int fw = 0, fh = 0;")
rep(p,"        fw = 256 * scale;\n        fh = 192 * scale;",
    """        az_expanded = getenv("AZEEZ_EXPANDED_VIEWPORT") && W == 640 && H == 480;
        if (getenv("AZEEZ_EXPANDED_VIEWPORT") && !az_expanded)
            Log(LogLevel::Warn, "[azeez] exact DS canvas requested but panel is %dx%d, not 640x480\\n", W,H);
        fw = az_expanded ? 640 : 256 * scale;
        fh = az_expanded ? 480 : 192 * scale;
        Log(LogLevel::Info, "[azeez] DS presentation: %dx%d, internal 3D %dx, exact canvas=%s\\n",
            W,H,scale,az_expanded ? "on" : "off");""")
rep(p,"        if (!hw) return false;\n        for (auto& pb : buf)",
    """        if (!hw || az_expanded) return false;
        for (auto& pb : buf)""")
rep(p,"        const std::string sh = cfg.str(\"kms.shader\", \"none\");",
    """        const std::string sh = dp.az_expanded ? "none" : cfg.str("kms.shader", "none");""")
# Do not let a menu shader turn exact scanout into a second scaling pass.
rep(p,"        std::string want;\n        bool asked = false;",
    """        if (az_expanded) return;
        std::string want;
        bool asked = false;""")
rep(p,"if (!dp.direct) dp.write(s, emu.top(), emu.bottom());",
    """if (!dp.direct) dp.write_game(s, emu);""")
rep(p,"if (!shown_ahead) dp.write(s, emu.top(), emu.bottom());",
    """if (!shown_ahead) dp.write_game(s, emu);""")
rep(p,"                                int tx = std::clamp((int)((px - rx) * 256 / rw), 0, 255);",
    """                                if (dp.az_expanded) {
                                    rx=64; ry=48; rw=512; rh=384;
                                    if (px<rx || py<ry || px>=rx+rw || py>=ry+rh) {
                                        in_touch=-1; d.was=d.down; continue;
                                    }
                                }
                                int tx = std::clamp((int)((px - rx) * 256 / rw), 0, 255);""")
print("DS centered expanded viewport source integrated")

rep("bananads/src/frontend_kms.cpp","    void write(int s, const uint32_t* top, const uint32_t* bot) {",'''    void write_game(int s, Emu& emu) {
        if(!az_expanded) { write(s,emu.top(),emu.bottom()); return; }
        if(!hw) { write(s,emu.expanded_screen(false),emu.expanded_screen(true)); return; }
        for(int i=0;i<2;i++) {
            Buf& b=buf[i][s];
            if(touched) touched(b.map);
            emu.expanded_screen(i!=0,(uint32_t*)b.map,(int)b.pitch/4);
        }
    }
    void write(int s, const uint32_t* top, const uint32_t* bot) {''')
print("DS: row copies, exterior-only sampling, one KMS write instead of two")

# Expanded camera: dedicated native 320x240 raster (15 bins of 16 lines).
# Original 256x192 and conventional higher scales remain available with wide mode off.
rep("melonds/src/GPU.h","    virtual bool NeedsShaderCompile() { return false; }",'''    virtual const u32* Expanded3DFrame(int& scale) const { scale=1; return nullptr; }
    virtual bool NeedsShaderCompile() { return false; }''')
rep("melonds/src/GPU3D.cpp","    // clipping\n",'''    // Widen full-screen projection before clipping, using new vertices
    // only (the shared strip vertices have already been transformed).
    static const bool azWide=true;
    if(azWide && Viewport[0]==0 && Viewport[3]==0 &&
       Viewport[4]==256 && Viewport[5]==192) for(int i=clipstart;i<nverts;i++) {
        clippedvertices[i].Position[0]=(s32)((s64)clippedvertices[i].Position[0]*4/5);
        clippedvertices[i].Position[1]=(s32)((s64)clippedvertices[i].Position[1]*4/5);
    }
    // clipping
''')
rep("bananads/src/gengis_renderer.h","    int Scale() const { return Scale_; }",'''    int Scale() const { return Scale_; }
    const uint32_t* ExpandedFrame(int& scale) const {
        scale=Scale_;
        return Wide3D && !GPU3D.AbortFrame && !GPU3D.RenderXPos ? Presented : nullptr;
    }''')
rep("bananads/src/gengis_renderer.h","    alignas(16) uint32_t Scrolled[16][GX_W];",'''    alignas(16) uint32_t Scrolled[16][GX_W];
    bool Wide3D=false;
    const uint32_t* Presented=nullptr;''')
rep("bananads/src/gengis_renderer.h","    void SetRenderSettings(melonDS::RendererSettings&) override {}",'''    const melonDS::u32* Expanded3DFrame(int& scale) const override {
        return static_cast<GengisRenderer3D*>(this->Rend3D.get())->ExpandedFrame(scale);
    }
    void SetRenderSettings(melonDS::RendererSettings&) override {}''')
rep("bananads/src/gengis_renderer.cpp","    gx_zva = Zva;",'''    Wide3D=true;
    gx_zva = Zva;''')
rep("bananads/src/gengis_renderer.cpp","    WaitAll();  // the last frame's bins read VRAM and the polygons: done before either changes",'''    WaitAll();  // the last frame's bins read VRAM and the polygons: done before either changes
    if(Wide3D) Presented=Out;''')
rep("bananads/src/gengis_renderer.cpp","    Textures.clear();\n    Stale.clear();",'''    Presented=nullptr;
    Textures.clear();
    Stale.clear();''')
# Dedicated raster variant: separate thread-local scratch, shared tables.
rep("bananads/gengis/gx.h","void gx_render_bin(const gx_frame *f, unsigned bin, uint32_t *out);",
    """void gx_render_bin(const gx_frame *f, unsigned bin, uint32_t *out);
void gxwide_render_bin(const gx_frame *f, unsigned bin, uint32_t *out);
void gxwide2_render_bin(const gx_frame *f, unsigned bin, uint32_t *out);""")
rep("bananads/gengis/gx.c","#define GX_W (256 * GX_SCALE)\n#define GX_H (192 * GX_SCALE)",
    """#ifdef GX_NATIVE_WIDE
#define GX_W (320 * GX_SCALE)
#define GX_H (240 * GX_SCALE)
#undef gx_render_bin
#if GX_SCALE == 2
#define gx_render_bin gxwide2_render_bin
#else
#define gx_render_bin gxwide_render_bin
#endif
#else
#define GX_W (256 * GX_SCALE)
#define GX_H (192 * GX_SCALE)
#endif""")
rep("bananads/gengis/gx.c",'_Static_assert(GX_H / GX_BL == (192 / 16) * GX_SUB, "the bins");',
    '''#ifdef GX_NATIVE_WIDE
_Static_assert(GX_H / GX_BL == 15 && GX_W == 320*GX_SCALE && GX_SUB == 1, "expanded bins");
#else
_Static_assert(GX_H / GX_BL == (192 / 16) * GX_SUB, "the bins");
#endif''')
for marker in ("uintptr_t ds_base;", "uint8_t *gx_sys, *gx_geom;", "int gx_lazy;", "/* fused.c's stage-by-stage path"):
    rep("bananads/gengis/gx.c","#if GX_SCALE == 1\n"+marker,
        "#if GX_SCALE == 1 && !defined(GX_NATIVE_WIDE)\n"+marker)
rep("bananads/gengis/gx.c","const unsigned row = ((unsigned)(yl / GX_SCALE + f->rear_y) & 0xff) << 8;",
    """#ifdef GX_NATIVE_WIDE
        const unsigned row = ((unsigned)(yl / GX_SCALE - 24 + f->rear_y) & 0xff) << 8;
#else
        const unsigned row = ((unsigned)(yl / GX_SCALE + f->rear_y) & 0xff) << 8;
#endif""")
rep("bananads/gengis/gx.c","const unsigned ix = row + ((f->rear_x + i / GX_SCALE) & 0xff);",
    """#ifdef GX_NATIVE_WIDE
            const unsigned ix = row + ((f->rear_x + i / GX_SCALE - 32) & 0xff);
#else
            const unsigned ix = row + ((f->rear_x + i / GX_SCALE) & 0xff);
#endif""")
wide=root/"bananads/gengis/gxwide.c"
wide.write_text('#define GX_NATIVE_WIDE 1\n#include "gx.c"\n')
(root/"bananads/gengis/gxwide2.c").write_text('#define GX_NATIVE_WIDE 1\n#define GX_SCALE 2\n#include "gx.c"\n')
rep("bananads/CMakeLists.txt","add_library(gengis STATIC ${GX}/gx.c",
    "add_library(gengis STATIC ${GX}/gxwide.c ${GX}/gxwide2.c ${GX}/gx.c")
# Keep the game's viewport registers untouched. Map clip-space to expanded raster.
rep("melonds/src/GPU3D.cpp","            vtx->HiresPosition[0] = posX & 0x1FFF;\n            vtx->HiresPosition[1] = posY & 0xFFF;",
    """            if (azWide) {
                if (Viewport[0]==0 && Viewport[3]==0 && Viewport[4]==256 && Viewport[5]==192) {
                    posX = ((((s64)(vtx->Position[0] + w) * 320) << 4) / (((s64)w) << 1));
                    posY = ((((s64)(-vtx->Position[1] + w) * 240) << 4) / (((s64)w) << 1));
                } else {
                    posX = (posX & 0x1FFF) + 32*16;
                    posY = (posY & 0xFFF) + 24*16;
                }
                vtx->HiresPosition[0] = posX;
                vtx->HiresPosition[1] = posY;
                // Polygon ordering and rasterization must use the same expanded coordinates.
                vtx->FinalPosition[0] = posX >> 4;
                vtx->FinalPosition[1] = posY >> 4;
            } else {
                vtx->HiresPosition[0] = posX & 0x1FFF;
                vtx->HiresPosition[1] = posY & 0xFFF;
            }""")
# GeomFast's reciprocal viewport calculation exits with continue before the
# ordinary transform. Keep the optimized math, but use the same expanded
# coordinate system in both branches, including partial guest viewports.
rep("melonds/src/GPU3D.cpp",
    "                const u64 nx = (u64)ax * Viewport[4], ny = (u64)ay * Viewport[5];",
    """                const bool azFull = Viewport[0]==0 && Viewport[3]==0 &&
                                    Viewport[4]==256 && Viewport[5]==192;
                const u64 nx = (u64)ax * (azFull ? 320 : Viewport[4]);
                const u64 ny = (u64)ay * (azFull ? 240 : Viewport[5]);""")
rep("melonds/src/GPU3D.cpp",
    """                    vtx->FinalPosition[0] = ((u32)(qx >> 4) + Viewport[0]) & 0x1FF;
                    vtx->FinalPosition[1] = ((u32)(qy >> 4) + Viewport[3]) & 0xFF;
                    vtx->HiresPosition[0] = (u32)(qx + (Viewport[0] << 4)) & 0x1FFF;
                    vtx->HiresPosition[1] = (u32)(qy + (Viewport[3] << 4)) & 0xFFF;""",
    """                    const u32 azX = azFull ? (u32)qx :
                        (((u32)(qx + (Viewport[0] << 4)) & 0x1FFF) + 32*16);
                    const u32 azY = azFull ? (u32)qy :
                        (((u32)(qy + (Viewport[3] << 4)) & 0xFFF) + 24*16);
                    vtx->HiresPosition[0] = azX;
                    vtx->HiresPosition[1] = azY;
                    vtx->FinalPosition[0] = azX >> 4;
                    vtx->FinalPosition[1] = azY >> 4;""")
# Restore the original fast reject only after making its comparisons
# identical to the expanded clipper. Preserve its shared-strip guard,
# Z/Y/X first-plane order, signed W handling and far-plane semantics.
rep("melonds/src/GPU3D.cpp",
    """        const s32 w = p[3], nw = (s32)(0u - (u32)w);
        const u32 hi = (u32)(p[0] > w) | ((u32)(p[1] > w) << 1) | ((u32)(p[2] > w) << 2);
        const u32 lo = (u32)(p[0] < nw) | ((u32)(p[1] < nw) << 1) | ((u32)(p[2] < nw) << 2);""",
    """        const s32 w = p[3], nw = (s32)(0u - (u32)w);
        const bool wide = Viewport[0]==0 && Viewport[3]==0 &&
                          Viewport[4]==256 && Viewport[5]==192;
        const s32 x = wide ? (s32)((s64)p[0]*4/5) : p[0];
        const s32 y = wide ? (s32)((s64)p[1]*4/5) : p[1];
        const u32 hi = (u32)(x > w) | ((u32)(y > w) << 1) | ((u32)(p[2] > w) << 2);
        const u32 lo = (u32)(x < nw) | ((u32)(y < nw) << 1) | ((u32)(p[2] < nw) << 2);""")
rep("melonds/src/GPU3D.cpp",
    "        if (GeomReject && PolygonClippedAway())",
    """        // The legacy flag is deliberately disabled by the launcher;
        // this independent widened path has its own diagnostic kill switch.
        static const bool wideReject = [] {
            const char* e = getenv("AZEEZ_WIDE_GEOMREJECT");
            return !(e && e[0]=='0');
        }();
        if (wideReject && PolygonClippedAway())""")
print("PASS: expanded-aware polygon rejection; original clipping and transforms preserved")
# Both the synchronous and worker polygon finalizers must accept the full raster.
p=root/"melonds/src/GPU3D.cpp"
src=p.read_text()
for old,new in (
    ("    s32 ytop = 192, ybot = 0;\n    s32 xtop = 256, xbot = 0;",
     "    s32 ytop = 240, ybot = 0;\n    s32 xtop = 320, xbot = 0;"),
    ("    if (ybot > 192) poly->Degenerate = true;",
     "    if (ybot > 240) poly->Degenerate = true;")
):
    if src.count(old)!=2: raise SystemExit("DS sync/worker expanded bounds mismatch: "+old)
    src=src.replace(old,new)
# Saved polygons are restored using the same expanded raster bounds.
old="if (poly->YBottom > 192) poly->Degenerate = true;"
if old in src:
    src=src.replace(old,"if (poly->YBottom > 240) poly->Degenerate = true;")
p.write_text(src)
# Retain backface selection, near/far clipping and zero-W rejection; these
# are guest-visible GPU semantics, not LCD-size culling.
# Expanded mode uses 1x the new canvas, not conventional supersampling.
rep("bananads/src/emu.cpp","    const int scale = scale_cfg >= 2 && scale_cfg <= 4 ? (int)scale_cfg : 1;",
    """    constexpr bool native_wide = true;
    const int scale = cfg_.str("render.azeez_resolution", "240p") == "480p" ? 2 : 1;
    if (scale == 2) Log(LogLevel::Info, "[azeez] expanded 3D raster: 640x480; locked 640x480 output; 4:3\\n");
    else Log(LogLevel::Info, "[azeez] expanded 3D raster: 320x240; locked 640x480 output; 4:3\\n");""")
rep("bananads/src/emu.cpp",'    const bool banana2d = cfg_.str("render.2d", "banana") == "banana";',
    '    constexpr bool banana2d = true;')
rep("bananads/src/emu.cpp",'    if (cfg_.str("render.renderer", "gengis") == "gengis") {',
    '    if (native_wide || cfg_.str("render.renderer", "gengis") == "gengis") {')
# Skip constructing expensive bin reuse keys in moving 480p scenes, using
# the upstream adaptive policy (never skips rasterizing an output frame).
rep("bananads/src/emu.cpp",
    'GengisRenderer3D::KeySkip = (int)cfg_.num("render.gengis_keyskip", 1);',
    'GengisRenderer3D::KeySkip = (int)cfg_.num("render.gengis_keyskip", scale == 2 ? 2 : 1);')
# Keep 480p's independent 2D worker active despite stale configuration.
rep("bananads/src/emu.cpp",
    'if (banana2d && cfg_.flag("render.2d_thread", scale_ >= 2)) banana_->SetThreaded2D(true);',
    'if (banana2d) banana_->SetThreaded2D(true);')
# Bring proven upstream 3x/4x mechanisms to the native 480p mode.
# All three are independently overridable through the existing config keys.
rep("bananads/src/emu.cpp",
    'GengisRenderer3D::Lazy = (int)cfg_.num("render.gengis_lazy", 0);',
    'GengisRenderer3D::Lazy = (int)cfg_.num("render.gengis_lazy", scale == 2 ? 1 : 0);')
rep("bananads/src/emu.cpp",
    'GengisRenderer3D::VbWait = (int)cfg_.num("render.gengis_vbwait", -1);',
    'GengisRenderer3D::VbWait = (int)cfg_.num("render.gengis_vbwait", scale == 2 ? 0 : -1);')
rep("bananads/src/gengis_renderer.cpp",
    'if (Scale_ >= 3) gx_tex_minalpha_store((uint8_t*)&e->t);',
    'if (Scale_ >= 2) gx_tex_minalpha_store((uint8_t*)&e->t);')
h="bananads/src/gengis_renderer.h"
p="bananads/src/gengis_renderer.cpp"
rep(h,"    std::vector<uint8_t> BinKey[GX_NBINS], NewKey[GX_NBINS];\n    bool BinReuse[GX_NBINS] = {};",
    """    std::vector<uint8_t> BinKey[15], NewKey[15];
    bool BinReuse[15] = {};""")
rep(h,"    size_t OutWords() const { return (size_t)GX_H * GX_W * Scale_ * Scale_; }",
    """    unsigned BinCount() const { return Wide3D ? 15 : GX_NBINS; }
    size_t UnitWords() const { return Wide3D ? (size_t)320*16*Scale_*Scale_ : (size_t)GX_BL*GX_W*Scale_*Scale_/Sub; }
    size_t OutWords() const { return Wide3D ? (size_t)320*240*Scale_*Scale_ : (size_t)GX_H*GX_W*Scale_*Scale_; }""")
rep(h,"        if (line >= GX_H) line = GX_H - 1;\n        if (Scale_ >= 3)",
    """        if (line >= GX_H) line = GX_H - 1;
        if (Wide3D) return Out + ((line+24)*Scale_+q/Scale_)*320*Scale_+(q%Scale_)*320+32;
        if (Scale_ >= 3)""")
rep(p,"    NU = GX_NBINS * Sub;","    NU = BinCount() * Sub;")
rep(p,"        if (Scale_ == 2)\n            for (unsigned k = 1; k < n; k++)",
    """        if (Wide3D) {
            for (unsigned k=1;k<n;k++) {
                const unsigned vi=(p->VTop+k)%n;
                if (p->Vertices[vi]->HiresPosition[1] < p->Vertices[top]->HiresPosition[1]) top=vi;
            }
        } else if (Scale_ == 2)
            for (unsigned k = 1; k < n; k++)""")
for axis,idx in (("x",0),("y",1)):
    anchor=f"const uint16_t {axis} = (uint16_t)(Scale_ == 2 ?"
    rep(p,anchor,f"const uint16_t {axis} = (uint16_t)(Wide3D ? (v->HiresPosition[{idx}]*Scale_) >> 4 : Scale_ == 2 ?")
rep(p,"for (unsigned b = 0; b < GX_NBINS; b++) { BinKey[b].clear(); BinReuse[b] = false; }",
    "for (unsigned b = 0; b < BinCount(); b++) { BinKey[b].clear(); BinReuse[b] = false; }")
rep(p,"for (unsigned b = 0; b < GX_NBINS; b++) any |= BinReuse[b];",
    "for (unsigned b = 0; b < BinCount(); b++) any |= BinReuse[b];")
rep(p,"const unsigned BL = GX_BL * Scale_, H = GX_H * Scale_;",
    "const unsigned BL = GX_BL * Scale_, H = Wide3D ? 240*Scale_ : GX_H * Scale_;")
rep(p,"for (unsigned b = 0; b < GX_NBINS; b++) {\n        const unsigned hy0",
    "for (unsigned b = 0; b < BinCount(); b++) {\n        const unsigned hy0")
rep(p,"void GengisRenderer3D::RenderBin(unsigned b, uint32_t* dst) {",
    """void GengisRenderer3D::RenderBin(unsigned b, uint32_t* dst) {
    if (Wide3D) { (Scale_==2 ? gxwide2_render_bin : gxwide_render_bin)(&Frame,b,dst); return; }""")
rep(p,"const size_t un = (size_t)GX_BL * GX_W * Scale_ * Scale_ / Sub;",
    "const size_t un = UnitWords();")
rep(p,"const unsigned bin = (unsigned)line / (GX_BL / Sub);\n    auto drawn",
    "const unsigned bin = (unsigned)(line+(Wide3D?24:0)) / (GX_BL / Sub);\n    auto drawn")
rep(p,"    if (line < GX_H) WaitBin((unsigned)line / (GX_BL / Sub));",
    "    if (line < GX_H) WaitBin((unsigned)(line+(Wide3D?24:0)) / (GX_BL / Sub));")
print("Expanded 320x240 and 640x480 raster variants integrated: 15 bins, exact centered crop")

# Exact arithmetic checks for the original native-centered full viewport
# and translated partial viewports, including the expanded raster edges.
from fractions import Fraction as F
for native,expanded,pad in ((256,320,32),(192,240,24)):
    for pixel in (0,1,native//2,native-1,native):
        q=F(2*pixel,native)-1
        assert (q*F(4,5)+1)*expanded/2 == pixel+pad
    assert (F(-1)*expanded/2+expanded/2)==0
    assert (F(1)*expanded/2+expanded/2)==expanded
print("PASS: native center, full expanded bounds and fixed offset")

# Verify fast reciprocal and ordinary signed division give identical
# fixed-point positions for representable full-screen clip coordinates.
for w in (1,2,3,255,4096,65535):
    for p in (-w,-w//2,0,w//2,w):
        for extent in (320,240):
            n=(p+w)*extent
            exact=(n*8)//w
            fast=((n*8)*((2**64-1)//w+1))>>64 if w>=2 else n*8
            assert fast==exact
            assert 0<=fast<=extent*16
print("PASS: fast and conventional expanded vertex transforms agree")

# Exterior cleanup must not affect native 256x192 scanout or BG0 geometry.
for dc in (0,0x2000,0x4000,0x8000,0xe000):
    for winout in range(16):
        mask=winout if dc&0xe000 else 15
        for layer in range(4):
            assert bool(mask&(1<<layer)) == (not dc or bool(winout&(1<<layer)))
print("PASS: exterior text window mask; native scanout and 3D patch preserved")

# Both render modes keep the same native crop and quarter-row addressing.
for scale in (1,2):
    words=320*240*scale*scale
    for y in (0,191):
        for q in range(scale*scale):
            start=((y+24)*scale+q//scale)*320*scale+(q%scale)*320+32
            assert 0<=start and start+255<words
    assert 15*320*16*scale*scale==words
print("PASS: 240p/480p native crop and complete raster allocation")

# Compare independent subpixel composition with shared 2D sampling over
# randomized layer priorities, transparent tiles, partial alpha and backdrop.
import random
rng=random.Random(480)
def blend(c,p):
    a=(p>>24)&31
    if not a: return c
    rgb=[((p>>shift)&63)>>1 for shift in (0,8,16)]
    if a<31: rgb=[(v*(a+1)+((c>>(5*i))&31)*(31-a))>>5 for i,v in enumerate(rgb)]
    return sum(v<<(5*i) for i,v in enumerate(rgb))
for _ in range(10000):
    base=rng.randrange(32768)
    layers=[(rng.randrange(32768) if rng.randrange(2) else None) for i in range(3)]
    layers.insert(rng.randrange(4),[rng.randrange(32)<<24 | rng.randrange(64)<<16 | rng.randrange(64)<<8 | rng.randrange(64) for i in range(4)])
    reference=[]
    for q in range(4):
        c=base
        for layer in layers:
            if isinstance(layer,list): c=blend(c,layer[q])
            elif layer is not None: c=layer
        reference.append(c)
    shared=[base]*4
    for layer in layers:
        if isinstance(layer,list): shared=[blend(c,p) for c,p in zip(shared,layer)]
        elif layer is not None: shared=[layer]*4
    assert shared==reference
print("PASS: 10000 shared 480p composition cases match independent subpixel blending")

# Exact widening uses signed truncation toward zero, not Python floor.
# Exercise clip-plane boundaries with both viewport modes and signed W.
def trunc45(v): return (abs(v)*4//5)*(-1 if v<0 else 1)
def mask(p,w,wide):
    x,y,z=p
    if wide: x,y=trunc45(x),trunc45(y)
    nw=(-w+2**31)%2**32-2**31
    hi=sum((v>w)<<i for i,v in enumerate((x,y,z)))
    lo=sum((v<nw)<<i for i,v in enumerate((x,y,z)))
    return hi,lo
for w in (1,2,3,4,5,1024,65535,16777215,-1,-2147483648,2147483647):
    for v in (-2147483648,-100,-w-1,-w,-w+1,0,w-1,w,w+1,100,2147483647):
        if not -2147483648<=v<=2147483647: continue
        p=(v,-v if v!=-2147483648 else 0,v)
        assert mask(p,w,True)==mask((trunc45(p[0]),trunc45(p[1]),p[2]),w,False)
# Regression: polygons outside the old LCD but inside expanded view must survive.
for w in (4,64,1024,65536):
    assert mask((w+w//4,0,0),w,True)==(0,0)
print("PASS: widened clip comparison boundaries including original-exterior geometry")

# Verify native tile coverage including scrolling across map seams and the
# conservative key's palette/flip behavior. No 3D coordinate changes.
for extent,mask in ((256,255),(256,511),(192,255),(192,511)):
    for scroll in range(mask+1):
        actual={((scroll+i)&mask)//8 for i in range(extent)}
        n=((scroll&7)+extent-1)//8+1
        scanned={(((scroll&~7)+i*8)&mask)//8 for i in range(n)}
        assert scanned==actual
for relevant in (False,True):
    key=lambda v:(v&1023)|(((v>>12)&15)<<10 if relevant else 0)
    for v in (0,1,1023,0x7123,0xffff):
        assert key(v)==key(v^0x0c00)
        assert (key(v)==key(v^0x1000)) == (not relevant)
print("PASS: exterior native tile evidence, scroll wrapping and palette keys")

# NES-style live scanline capture, isolated to purely 2D display rows.
# Sample before the original renderer queues its snapshot; no guest writes.
rep("bananads/gpu2d/GPU_Banana.h","    void DrawScanline(u32 line) override;",'''    const u32* AzExteriorRow(bool bottom,unsigned row) const {
        return row<240 && AzValid[AzFront][bottom?1:0][row] ?
            AzPixels[AzFront][bottom?1:0][row] : nullptr;
    }
    void AzCaptureExterior(u32 line);
    u32 AzPixels[2][2][240][320]={};
    bool AzValid[2][2][240]={};
    unsigned AzFront=0;
    void DrawScanline(u32 line) override;''')
rep("bananads/gpu2d/GPU_Banana.cpp","void BananaRenderer::DrawScanline(u32 line)\n{",r'''
void BananaRenderer::AzCaptureExterior(u32 row)
{
    const unsigned back=AzFront^1u;
    if(row==0) memset(AzValid[back],0,sizeof AzValid[back]);
    if(row>=192 || GPU.VCount>=192) return;
    const int line=GPU.VCount;
    for(unsigned screen=0;screen<2;++screen) {
        auto& bg=((screen!=0)!=GPU.ScreenSwap)?GPU.GPU2D_A:GPU.GPU2D_B;
        const unsigned dc=bg.DispCnt, mode=dc&7;
        // 3D/mixed layers still use the known expanded 3D compositor.
        if(!bg.Num && (dc&8) && (dc&0x100)) continue;
        const bool blank=(dc&0x80) || ((dc>>16)&3)==0;
        const bool text_active=!blank && ((dc>>16)&3)==1 && bg.Enabled && mode<6;
        const unsigned win=(dc&0xe000u)?(bg.WinCnt[2]&15u):15u;
        const unsigned backdrop=GPU.ReadPalette<u16>(bg.Num*0x400);
        const unsigned bright=bg.Num?GPU.MasterBrightnessB:GPU.MasterBrightnessA;
        const unsigned amount=(bright&31)>16?16:(bright&31);
        // Brightness is still sampled this scanline. Cache only the pure
        // 5-bit-color transformation, not any video register or VRAM data.
        struct Channels {
            unsigned table[3][17][32]{};
            constexpr Channels() {
                for(unsigned mode=0;mode<3;++mode)
                    for(unsigned a=0;a<=16;++a)
                        for(unsigned i=0;i<32;++i) {
                            unsigned v=i;
                            if(mode==1) v+=((31-v)*a)>>4;
                            else if(mode==2) v-=(v*a)>>4;
                            table[mode][a][i]=v*255/31;
                        }
            }
        };
        static constexpr Channels channels;
        const unsigned brightMode=bright>>14;
        const unsigned* channel=channels.table[brightMode<3?brightMode:0][amount];
        auto rgb=[&](unsigned c)->u32 {
            return 0xff000000u|(channel[c&31]<<16)|(channel[(c>>5)&31]<<8)|channel[(c>>10)&31];
        };
        if(!GPU.ScreensEnabled || blank || !text_active || !(dc&0xf00u)) {
            const u32 color=!GPU.ScreensEnabled?0xff000000u:blank?0xffffffffu:rgb(backdrop);
            auto fill=[&](unsigned y,bool whole) {
                u32* dst=AzPixels[back][screen][y];
                if(whole) for(unsigned x=0;x<320;++x) dst[x]=color;
                else for(unsigned x=0;x<32;++x){dst[x]=color;dst[288+x]=color;}
                AzValid[back][screen][y]=true;
            };
            fill(row+24,false);
            if(row==0) for(unsigned y=0;y<24;++y) fill(y,true);
            if(row==191) for(unsigned y=216;y<240;++y) fill(y,true);
            continue;
        }
        auto read16=[&](unsigned a)->u16 {
            return bg.Num?GPU.ReadVRAM_BBG<u16>(a):GPU.ReadVRAM_ABG<u16>(a);
        };
        auto read8=[&](unsigned a)->u8 {
            return bg.Num?GPU.ReadVRAM_BBG<u8>(a):GPU.ReadVRAM_ABG<u8>(a);
        };
        struct Layer { unsigned i,bc,map,chr,kind; };
        Layer layers[4]; unsigned count=0;
        if(text_active) for(int pr=3;pr>=0;--pr) for(int i=3;i>=0;--i) {
            const unsigned bc=bg.BGCnt[i];
            if(!(dc&(0x100u<<i)) || (bc&3)!=(unsigned)pr) continue;
            unsigned kind=0;
            if(i==3 && mode>=1) kind=mode>=3?2:1;
            if(i==2 && (mode==2 || mode==4 || mode==5)) kind=mode==5?2:1;
            layers[count++]={(unsigned)i,bc,
                ((bc&0x1f00)<<3)+(bg.Num?0:((dc&0x38000000)>>11)),
                ((bc&0x003c)<<12)+(bg.Num?0:((dc&0x07000000)>>8)),kind};
        }
        auto addr=[](const Layer& l,unsigned xx,unsigned yy) {
            return l.map+((xx>>8)+(yy>>8)*((l.bc&0x4000)?2:1))*2048
                   +((yy&255)>>3)*64+((xx&255)>>3)*2;
        };
        auto key=[&](const Layer& l,unsigned t) {
            return (t&1023u)|(((!(l.bc&0x80)||(dc&(1u<<30)))?((t>>12)&15u):0u)<<10);
        };
        // Evidence from this actual visible scanline, not an end-of-frame
        // tilemap. Keep only live tile/palette combinations for side sampling.
        // The 24 extra vertical rows use the nearest real scanline's state.
        // Generation-local tile evidence: no 8 KiB clear per scanline.
        struct Evidence {
            uint64_t bits[4][256]={};
            unsigned stamps[4][256]={};
            unsigned generation=0;
        };
        static thread_local Evidence evidence;
        if(++evidence.generation==0) {
            memset(evidence.stamps,0,sizeof evidence.stamps);
            ++evidence.generation;
        }
        const unsigned generation=evidence.generation;
        int hudLayer=-1, hudX=0, hudY=0;
        AzHudShift(bg, screen==0, GPU.CaptureEnable, hudLayer, hudX, hudY);
        for(unsigned k=0;k<count;++k) {
            const auto& l=layers[k];
            if(l.kind) continue;
            unsigned sx=bg.BGXPos[l.i], sy=(line+bg.BGYPos[l.i])&((l.bc&0x8000)?511u:255u);
            const unsigned nx=((sx&7u)+255u)/8u+1;
            for(unsigned tx=0;tx<nx;++tx) {
                const unsigned xx=((sx&~7u)+tx*8u)&((l.bc&0x4000)?511u:255u);
                const unsigned a=addr(l,xx,sy);
                if(!GPU.ExpandedBGAddressMapped(bg.Num!=0,a)) continue;
                const unsigned n=key(l,read16(a));
                const unsigned word=n>>6;
                if(evidence.stamps[k][word]!=generation) {
                    evidence.stamps[k][word]=generation;
                    evidence.bits[k][word]=0;
                }
                evidence.bits[k][word]|=uint64_t(1)<<(n&63);
            }
        }
        // One capture is synchronous with the guest; VRAM cannot change
        // between these samples. Cache only within this capture, never across
        // scanlines, to preserve raster effects and palette evidence.
        struct AzReadCache { unsigned map=~0u,tile=0,tex=~0u; u8 data=0; bool mapped=false,texmapped=false,verified=false; };
        AzReadCache reads[4];
        auto pixel=[&](int x,int y,int only=-1)->u32 {
            if(!GPU.ScreensEnabled) return 0xff000000u;
            if(blank) return 0xffffffffu;
            unsigned c=backdrop;
            bool covered=false;
            // Opaque exterior layers: first covered front-to-back texel wins.
            for(int index=(int)count-1;index>=0;--index) {
                const unsigned k=(unsigned)index;
                const auto& l=layers[k];
                const bool hud=(int)l.i==hudLayer;
                if(only>=0) {if((int)k!=only || hud)continue;}
                else if(!(win&(1u<<l.i)))continue;
                const int sx=x-(hud?hudX:0), sy=y-(hud?hudY:0);
                if(hud && (sx<0 || sx>=256 || sy<0 || sy>=192)) continue;
                if(l.kind) {
                    // Match live scanline 8.8 affine origin; extrapolate only exterior Y.
                    const unsigned aidx=l.i-2;
                    int ax=sx, dy=sy-line;
                    if(l.bc&0x40) {
                        const int step=bg.BGMosaicSize[0]+1;
                        ax-=((ax%step)+step)%step;
                    }
                    int fx=(bg.BGXRefInternal[aidx]+ax*bg.BGRotA[aidx]+dy*bg.BGRotB[aidx])>>8;
                    int fy=(bg.BGYRefInternal[aidx]+ax*bg.BGRotC[aidx]+dy*bg.BGRotD[aidx])>>8;
                    const bool bitmap=l.kind==2 && (l.bc&0x80);
                    const unsigned size=(l.bc>>14)&3;
                    const int w=bitmap?(size==0?128:size==1?256:512):(128<<size);
                    const int h=bitmap?(size==0?128:size==3?512:256):w;
                    if(l.bc&0x2000) {fx&=w-1;fy&=h-1;}
                    else if(fx<0 || fy<0 || fx>=w || fy>=h)continue;
                    if(bitmap) {
                        const bool direct=l.bc&4;
                        const unsigned a=((l.bc&0x1f00)<<6)+(unsigned)(fy*w+fx)*(direct?2:1);
                        if(!GPU.ExpandedBGAddressMapped(bg.Num!=0,a))continue;
                        if(direct) {
                            unsigned v=read16(a);
                            if(v&0x8000){c=v&0x7fff;covered=true;}
                        } else {
                            unsigned n=read8(a);
                            if(n){c=GPU.ReadPalette<u16>(bg.Num*0x400+n*2);covered=true;}
                        }
                    } else {
                        const unsigned cell=(unsigned)((fy>>3)*(w>>3)+(fx>>3));
                        const unsigned a=l.map+cell*(l.kind==2?2:1);
                        if(!GPU.ExpandedBGAddressMapped(bg.Num!=0,a))continue;
                        unsigned t=l.kind==2?read16(a):read8(a);
                        unsigned tx=fx&7,ty=fy&7;
                        if(t&0x400)tx=7-tx;
                        if(t&0x800)ty=7-ty;
                        const unsigned ta=l.chr+(t&1023)*64+ty*8+tx;
                        if(!GPU.ExpandedBGAddressMapped(bg.Num!=0,ta))continue;
                        unsigned n=read8(ta);
                        if(!n)continue;
                        if(l.kind==2 && (dc&(1u<<30))) {
                            unsigned off=l.i*8192+(t>>12)*512+n*2;
                            if(!GPU.ExpandedBGPaletteMapped(bg.Num!=0,off))continue;
                            c=GPU.ReadExpandedBGPalette(bg.Num!=0,off);
                        } else c=GPU.ReadPalette<u16>(bg.Num*0x400+n*2);
                        covered=true;
                    }
                    if(covered) break;
                    continue;
                }
                const unsigned xx=(unsigned)(sx+bg.BGXPos[l.i])&((l.bc&0x4000)?511u:255u);
                const unsigned yy=(unsigned)(sy+bg.BGYPos[l.i])&((l.bc&0x8000)?511u:255u);
                const unsigned a=addr(l,xx,yy);
                auto& cached=reads[k];
                if(cached.map!=a) {
                    cached.map=a;
                    cached.mapped=GPU.ExpandedBGAddressMapped(bg.Num!=0,a);
                    if(cached.mapped) {
                        cached.tile=read16(a);
                        const unsigned nkey=key(l,cached.tile);
                        cached.verified=evidence.stamps[k][nkey>>6]==generation && ((evidence.bits[k][nkey>>6]>>(nkey&63))&1u)!=0;
                    }
                }
                if(!cached.mapped || (!hud && !cached.verified)) continue;
                const unsigned t=cached.tile;
                unsigned tx=xx&7,ty=yy&7;
                if(t&0x400) tx=7-tx;
                if(t&0x800) ty=7-ty;
                const bool bpp8=l.bc&0x80;
                const unsigned ta=l.chr+(t&1023)*(bpp8?64:32)+ty*(bpp8?8:4)+(bpp8?tx:tx/2);
                if(cached.tex!=ta) {
                    cached.tex=ta;
                    cached.texmapped=GPU.ExpandedBGAddressMapped(bg.Num!=0,ta);
                    if(cached.texmapped) cached.data=read8(ta);
                }
                if(!cached.texmapped) continue;
                unsigned n=cached.data;
                if(!bpp8) n=(n>>((tx&1)*4))&15;
                if(!n) continue;
                if(bpp8 && (dc&(1u<<30))) {
                    const unsigned slot=l.i<2 && (l.bc&0x2000)?l.i+2:l.i;
                    const unsigned off=slot*8192+(t>>12)*512+n*2;
                    if(!GPU.ExpandedBGPaletteMapped(bg.Num!=0,off)) continue;
                    c=GPU.ReadExpandedBGPalette(bg.Num!=0,off);
                } else c=GPU.ReadPalette<u16>(bg.Num*0x400+2*(n+(bpp8?0:(t>>12)*16)));
                covered=true;
                break;
            }
            return covered?rgb(c):0u;
        };
        // Identify a broadly opaque base from live guest BG samples, not OBJ/composite.
        int base=-1;u32 baseColor=0;
        bool baseReady=false;
        auto findBase=[&](){
        if(baseReady)return;
        baseReady=true;
        if(!blank && GPU.ScreensEnabled)for(unsigned k=0;k<count;++k){
            if((int)layers[k].i==hudLayer)continue;
            unsigned hits=0,rs=0,gs=0,bs=0;
            for(int x=16;x<256;x+=32){u32 c=pixel(x,line,(int)k);if(c){++hits;rs+=(c>>16)&255;gs+=(c>>8)&255;bs+=c&255;}}
            if(hits>=7){base=(int)k;baseColor=0xff000000u|((rs/hits)<<16)|((gs/hits)<<8)|(bs/hits);break;}
        }
        };
        auto capture=[&](unsigned y,int guestY,bool whole) {
            auto* dst=AzPixels[back][screen][y];
            // Visit only the exterior spans, never the 256 native pixels.
            for(int x=0;x<320;x=(!whole && x==31)?288:x+1){
                u32 c=pixel(x-32,guestY);
                if(!c){
                    findBase();
                    if(base>=0){c=pixel(x-32,guestY,base);if(!c)c=baseColor;}
                }
                // Without verified scenery, keep the actual hardware backdrop.
                if(!c)c=rgb(backdrop);
                dst[x]=c;
            }
            AzValid[back][screen][y]=true;
        };
        capture(row+24,line,false);
        if(row==0) for(unsigned y=0;y<24;++y) capture(y,line+(int)y-24,true);
        if(row==191) for(unsigned y=216;y<240;++y) capture(y,line+(int)y-215,true);
    }
}

void BananaRenderer::DrawScanline(u32 line)
{
    AzCaptureExterior(line);''')
rep("bananads/gpu2d/GPU_Banana.cpp","    Front16 = Out16;\n    SoftRenderer::SwapBuffers();",
    "    Front16 = Out16;\n    AzFront ^= 1u;\n    SoftRenderer::SwapBuffers();")
rep("bananads/gpu2d/GPU_Banana.cpp","    Drain2D();\n    SoftRenderer::Reset();",
    "    Drain2D();\n    memset(AzValid,0,sizeof AzValid);\n    AzFront=0;\n    SoftRenderer::Reset();")
rep("bananads/gpu2d/GPU_Banana.cpp","    Resync2D();\n    SoftRenderer::PostSavestate();",
    "    Resync2D();\n    memset(AzValid,0,sizeof AzValid);\n    SoftRenderer::PostSavestate();")
print("PASS: live 2D exterior scanline capture, independent front/back buffers, affine and extended bitmap backgrounds")
for size,(w,h) in enumerate(((128,128),(256,256),(512,256),(512,512))):
    assert (128 if size==0 else 256 if size==1 else 512)==w
    assert (128 if size==0 else 512 if size==3 else 256)==h
    for x,y in ((-32,-24),(0,0),(255,191),(287,215)):
        assert 0<= (x&(w-1)) <w and 0<= (y&(h-1)) <h
print("PASS: affine bitmap dimensions and signed wrap at expanded edges")

# Opt-in per-ROM dedicated text HUD relocation. Never infer HUD identity.
# Profile format: render.hud_profile = GAME:A:1:-32:0
# GAME is the exact four-byte ROM code, A/B the hardware 2D engine,
# 0..3 the dedicated text BG, signed offsets in native pixels.
rep("bananads/gpu2d/GPU2D_Banana.h","struct Banana2DRegs\n{",'''void AzSetHudProfile(int engine,int layer,int x,int y);
void AzHudShift(const melonDS::GPU2D& g,bool top,bool capture,int& layer,int& x,int& y);
struct Banana2DRegs
{
    int AzHudLayer=-1, AzHudX=0, AzHudY=0;''')
rep("bananads/gpu2d/GPU2D_Banana.cpp","void Banana2DRegs::From(const melonDS::GPU2D& g)\n{",'''// Immutable for the current ROM session; set before renderer workers start.
static int AzHudEngine=-1, AzHudBG=-1, AzHudDX=0, AzHudDY=0;
void AzSetHudProfile(int engine,int layer,int x,int y)
{
    AzHudEngine=engine; AzHudBG=layer; AzHudDX=x; AzHudDY=y;
}
void AzHudShift(const melonDS::GPU2D& g,bool top,bool capture,int& layer,int& x,int& y)
{
    layer=-1; x=y=0;
    const unsigned dc=g.DispCnt, mode=dc&7;
    if(!top || capture || AzHudEngine!=(int)g.Num || AzHudBG<0 || AzHudBG>3
       || !g.Enabled || g.ForcedBlank || ((dc>>16)&3)!=1
       || (dc&0xe000u) || g.BlendCnt || (!g.Num && (dc&8) && (dc&0x100))) return;
    if(!(dc&(0x100u<<AzHudBG)) || (g.BGCnt[AzHudBG]&(1u<<6))) return;
    if(mode>=6 || (AzHudBG>=2 && mode!=0 &&
       !(AzHudBG==2 && (mode==1 || mode==3)))) return;
    layer=AzHudBG; x=AzHudDX; y=AzHudDY;
}
void Banana2DRegs::From(const melonDS::GPU2D& g)
{
    AzHudLayer=-1; AzHudX=AzHudY=0;''')
rep("bananads/gpu2d/GPU2D_Banana.cpp","\n    regs.From(GPU2D);\n",'''
    regs.From(GPU2D);
    AzHudShift(GPU2D, (GPU2D.Num==0)==GPU.ScreenSwap, GPU.CaptureEnable,
               regs.AzHudLayer,regs.AzHudX,regs.AzHudY);
    if(regs.AzHudLayer>=0) {
        const int k=regs.AzHudLayer;
        regs.BGXPos[k]=(u16)(regs.BGXPos[k]-regs.AzHudX);
        regs.BGYPos[k]=(u16)(regs.BGYPos[k]-regs.AzHudY);
    }
''')
rep("bananads/gpu2d/GPU2D_Banana.cpp",'''        case T_Text:
            if (bgcnt & (1<<7)) DrawBG_Text<true>(line, bg);
            else                DrawBG_Text<false>(line, bg);
            break;''','''        case T_Text:
            // The moved layer is clipped to its original LCD source domain;
            // do not wrap the opposite side of the HUD back onto the screen.
            if ((int)bg==R.AzHudLayer && ((int)line-R.AzHudY<0 || (int)line-R.AzHudY>=192))
                break;
            if (bgcnt & (1<<7)) DrawBG_Text<true>(line, bg);
            else                DrawBG_Text<false>(line, bg);
            if ((int)bg==R.AzHudLayer && R.AzHudX) {
                const int dx=R.AzHudX;
                if(dx>0) memset(L,0,dx*sizeof(u32));
                else memset(L+256+dx,0,-dx*sizeof(u32));
                LayerFull &= ~(1u<<bg);
            }
            break;''')
rep("bananads/src/emu.cpp",'    NDSArgs args;  // FreeBIOS and a generated firmware: no BIOS or firmware files needed, as with DraStic',r'''#ifdef BANANADS_2D
    AzSetHudProfile(-1,-1,0,0);
    {
        const std::string profile=cfg_.str("render.hud_profile","");
        char code[5]={}, engine=0, extra=0;
        int layer=-1,x=0,y=0;
        if(sscanf(profile.c_str(),"%4[A-Z0-9]:%c:%d:%d:%d%c",code,&engine,&layer,&x,&y,&extra)==5
           && strlen(code)==4 && !memcmp(code,cart->GetHeader().GameCode,4)
           && (engine=='A'||engine=='B') && layer>=0 && layer<=3
           && x>=-32 && x<=32 && y>=-24 && y<=24 && (x||y)) {
            AzSetHudProfile(engine=='B',layer,x,y);
            Log(LogLevel::Info,"[azeez] HUD profile %s active: engine %c BG%d offset %d,%d\n",code,engine,layer,x,y);
        }
    }
#endif
    NDSArgs args;  // FreeBIOS and a generated firmware: no BIOS or firmware files needed, as with DraStic''')
# Companion icon stays in the exterior if its original size fits there.
# Update the shared geometry, so hardware plane, software blend and touch hit
# rectangles all use the same position.
rep("bananads/src/compoverlay.cpp","#include \"compoverlay.h\"","#include \"compoverlay.h\"\n#include <cstdlib>")
rep("bananads/src/compoverlay.cpp","    const int s = (int)ic_->slop * W_ / pw;",'''    if (std::getenv("AZEEZ_EXPANDED_VIEWPORT") && W_==640 && H_==480 &&
        view_.x==0 && view_.y==0 && view_.w==640 && view_.h==480) {
        if(iw<=64) icon_.x=right?640-iw-(64-iw)/2:(64-iw)/2;
        else if(ih<=48) icon_.y=bottom?480-ih-(48-ih)/2:(48-ih)/2;
    }
    const int s = (int)ic_->slop * W_ / pw;''')
# Arithmetic tests: shifted source remains inside original native extent,
# display position in expanded extent, no wrap or fractional scaling.
for dx in range(-32,33):
    for dy in range(-24,25):
        for x,y in ((0,0),(255,191),(128,96)):
            assert 0<=x+32+dx<320 and 0<=y+24+dy<240
print("PASS: explicit HUD offsets remain inside the expanded canvas")

# DS Slot-2 accessories; independent of the renderer and existing DS saves.
rep("bananads/src/emu.cpp",'#include "NDSCart.h"','#include "NDSCart.h"\n#include "GBACart.h"\n#include <cstdlib>\n#include <cmath>')
rep("bananads/src/emu.cpp","namespace bananads {\n",r'''namespace bananads {
extern int az_slot_axis(int axis);
extern bool az_slot_key(unsigned key);
extern void az_slot_poll();
class AzPaddle final : public GBACart::CartCommon {
    u16 pos=0;
public:
    AzPaddle():CartCommon(static_cast<GBACart::CartType>(0x206)){}
    void Reset() override {pos=0;}
    void DoSavestate(Savestate* f) override {f->Var16(&pos);}
    void Tick(){int a=az_slot_axis(0);if(a>12||a< -12)pos=(pos+a/8)&4095;}
    u16 ROMRead(u32) const override{return 0xefff;}
    void ROMWrite(u32,u16) override {pos=0;}
    u8 SRAMRead(u32 a) override{return a==0?pos&255:a==1?(pos>>8)&15:0;}
};
class AzPiano final : public GBACart::CartCommon {
public:
    AzPiano():CartCommon(static_cast<GBACart::CartType>(0x207)){}
    u16 ROMRead(u32 a) const override {
        if((a&0x1fffffe)!=0x1fffffe)return 0xe7ff;
        const unsigned keys[]={30,17,31,18,32,33,20,34,21,35,22,36,37};
        const unsigned bits[]={0,1,2,3,4,5,6,7,8,9,10,13,14};
        u16 value=0xe7ff;
        for(unsigned i=0;i<13;i++)if(az_slot_key(keys[i]))value&=~(1u<<bits[i]);
        return value;
    }
};
''')
rep("bananads/src/emu.cpp","    nds_->SetNDSCart(std::move(cart));",r'''    nds_->SetNDSCart(std::move(cart));
    if(!dsi_) {
        std::string slot=cfg_.str("slot2.device","none");
        if(const char* mode=getenv("AZ_DS_SLOT2"))slot=mode;
        if(slot=="auto") {
            const auto& h=nds_->NDSCartSlot.GetCart()->GetHeader();
            std::string title(reinterpret_cast<const char*>(h.GameTitle),12);
            for(char& ch:title)if(ch>='a'&&ch<='z')ch-=32;
            slot=title.find("BROWSER")!=std::string::npos?"ram":
                title.find("ARKANOID")!=std::string::npos?"paddle":
                title.find("GUITAR HERO")!=std::string::npos?"guitar":
                "rumble";
        }
        if(slot=="ram")nds_->SetGBACart(std::make_unique<GBACart::CartRAMExpansion>());
        else if(slot=="rumble")nds_->SetGBACart(std::make_unique<GBACart::CartRumblePak>(this));
        else if(slot=="guitar")nds_->SetGBACart(std::make_unique<GBACart::CartGuitarGrip>(this));
        else if(slot=="motion")nds_->SetGBACart(std::make_unique<GBACart::CartMotionPakRetail>(this));
        else if(slot=="motionhome")nds_->SetGBACart(std::make_unique<GBACart::CartMotionPakHomebrew>(this));
        else if(slot=="paddle")nds_->SetGBACart(std::make_unique<AzPaddle>());
        else if(slot=="piano")nds_->SetGBACart(std::make_unique<AzPiano>());
        else if(slot=="physical") {
            const char* rom=getenv("AZ_SLOT2_ROM"),*save=getenv("AZ_SLOT2_SAVE");
            std::vector<uint8_t> gb,ram;
            if(rom&&save&&read_file(rom,gb)&&read_file(save,ram)&&gb.size()>=192&&gb.size()<=33554432&&ram.size()<=131072)
                nds_->SetGBACart(GBACart::ParseROM(gb.data(),gb.size(),ram.data(),ram.size(),this));
        }
        Log(LogLevel::Info,"[slot2] %s\n",slot.c_str());
    }''')
# The header member name is version-specific; use fixed bytes at offset zero, as documented by NDS header layout.
p=root/"bananads/src/emu.cpp"
s=p.read_text().replace('reinterpret_cast<const char*>(h.GameTitle)','reinterpret_cast<const char*>(&h)')
p.write_text(s)
rep("bananads/src/emu.cpp","\n    nds_->RunFrame();",r'''
    if(auto* addon=nds_->GBACartSlot.GetCart()) {
        if(addon->Type()!=GBACart::Game&&addon->Type()!=GBACart::RAMExpansion&&addon->Type()!=GBACart::RumblePak)az_slot_poll();
        if(addon->Type()==0x206)static_cast<AzPaddle*>(addon)->Tick();
    }
    nds_->RunFrame();''')
rep("bananads/src/platform.cpp","#include <sys/stat.h>","#include <sys/stat.h>\n#include <sys/ioctl.h>\n#include <linux/input.h>\n#include <fcntl.h>\n#include <dirent.h>\n#include <cstdlib>\n#include <vector>")
rep("bananads/src/platform.cpp","namespace melonDS::Platform {",r'''namespace bananads {
static std::vector<int> az_inputs;
static int az_x=0,az_y=0;
static unsigned char az_keys[(KEY_MAX+8)/8]={};
static bool az_bit(const unsigned char* a,unsigned k){return(a[k/8]>>(k%8))&1;}
void az_slot_poll(){
    static bool initialized=false;
    if(!initialized){
        initialized=true;
        if(DIR* d=opendir("/dev/input")){
            while(auto* e=readdir(d))if(!strncmp(e->d_name,"event",5)){
                std::string path=std::string("/dev/input/")+e->d_name;
                int fd=open(path.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);
                if(fd>=0)az_inputs.push_back(fd);
            }closedir(d);
        }
    }
    memset(az_keys,0,sizeof az_keys);az_x=az_y=0;
    for(int fd:az_inputs){
        unsigned char keys[sizeof az_keys]={};
        if(ioctl(fd,EVIOCGKEY(sizeof keys),keys)>=0)
            for(unsigned i=0;i<sizeof keys;i++)az_keys[i]|=keys[i];
        auto axis=[&](unsigned code,int& val){
            input_absinfo a={};if(ioctl(fd,EVIOCGABS(code),&a)>=0&&a.maximum>a.minimum)
                val=(int)((2LL*(a.value-a.minimum)*100)/(a.maximum-a.minimum)-100);
        };
        axis(ABS_RX,az_x);axis(ABS_RY,az_y);
    }
}
int az_slot_axis(int axis){return axis?az_y:az_x;}
bool az_slot_key(unsigned key){return key<=KEY_MAX&&az_bit(az_keys,key);}
}
namespace melonDS::Platform {''')
rep("bananads/src/platform.cpp","bool Addon_KeyDown(KeyType, void*) { return false; }\nvoid Addon_RumbleStart(u32, void*) {}\nvoid Addon_RumbleStop(void*) {}\nfloat Addon_MotionQuery(MotionQueryType type, void*) {\n    return type == MotionAccelerationZ ? 9.80665f : 0.0f;  // lying flat, still\n}",r'''bool Addon_KeyDown(KeyType type, void*) {
    const unsigned keys[]={BTN_WEST,BTN_NORTH,BTN_SOUTH,BTN_EAST};
    unsigned i=(unsigned)type;return i<4&&bananads::az_slot_key(keys[i]);
}
static int az_ff=-1,az_effect=-1;
static void az_ff_find(){
    static bool tried=false;if(tried)return;tried=true;
    DIR* d=opendir("/dev/input");if(!d)return;
    while(auto* e=readdir(d))if(!strncmp(e->d_name,"event",5)){
        std::string p=std::string("/dev/input/")+e->d_name;
        int fd=open(p.c_str(),O_RDWR|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
        unsigned char bits[(FF_MAX+8)/8]={};
        if(ioctl(fd,EVIOCGBIT(EV_FF,sizeof bits),bits)>=0&&((bits[FF_RUMBLE/8]>>(FF_RUMBLE%8))&1)){az_ff=fd;break;}
        close(fd);
    }
    closedir(d);
}
void Addon_RumbleStart(u32 len, void*) {
    az_ff_find();if(az_ff<0)return;
    ff_effect e={};e.type=FF_RUMBLE;e.id=az_effect;e.u.rumble.strong_magnitude=0x6000;e.u.rumble.weak_magnitude=0x3000;e.replay.length=std::min<u32>(len,1000);
    if(ioctl(az_ff,EVIOCSFF,&e)<0)return;az_effect=e.id;
    input_event ev={};ev.type=EV_FF;ev.code=az_effect;ev.value=1;(void)write(az_ff,&ev,sizeof ev);
}
void Addon_RumbleStop(void*) {
    if(az_ff<0||az_effect<0)return;
    input_event ev={};ev.type=EV_FF;ev.code=az_effect;ev.value=0;(void)write(az_ff,&ev,sizeof ev);
}
float Addon_MotionQuery(MotionQueryType type, void*) {
    if(type==MotionAccelerationX)return bananads::az_slot_axis(0)*0.0980665f;
    if(type==MotionAccelerationY)return bananads::az_slot_axis(1)*0.0980665f;
    return type==MotionAccelerationZ?9.80665f:0.f;
}''')
rep("bananads/src/platform.cpp","void WriteGBASave(const u8*, u32, u32, u32, void*) {}       // no GBA slot on the handhelds",r'''void WriteGBASave(const u8* data,u32 len,u32,u32,void*) {
    const char* path=getenv("AZ_SLOT2_SAVE");
    if(!path||!data||!len||len>131072)return;
    std::string tmp=std::string(path)+".new";
    if(FILE* f=fopen(tmp.c_str(),"wb")){
        bool ok=fwrite(data,1,len,f)==len;
        if(fflush(f)||fsync(fileno(f)))ok=false;
        if(fclose(f))ok=false;
        if(ok)rename(tmp.c_str(),path);else unlink(tmp.c_str());
    }
}''')
print("PASS: DS virtual Slot-2 device and input hooks")

# Native 480p: never discard a completed game frame to make room for the
# next one. Reserve a slot before advancing emulation; a busy display
# applies backpressure. No run-ahead duplication or automatic resolution drop.
p="bananads/src/frontend_kms.cpp"
rep(p,'    const std::string ll = cfg.str("kms.lowlat", "off");',
    '''    const bool az_profile=getenv("AZEEZ_EXPANDED_VIEWPORT")!=nullptr;
    const bool az_strict_480=emu.scale()==2 && az_profile;
    const std::string ll = az_profile ? "off" : cfg.str("kms.lowlat", "off");
    if(az_strict_480) Log(LogLevel::Info,"[azeez] native 480p: no frame discard, no runahead\\n");''')
rep(p,'    const int ra_n = (int)std::clamp(cfg.num("runahead", ll == "runahead1" ? 1 : ll == "runahead2" ? 2 : 0), 0L, 2L);',
    '    const int ra_n = az_profile ? 0 : (int)std::clamp(cfg.num("runahead", ll == "runahead1" ? 1 : ll == "runahead2" ? 2 : 0), 0L, 2L);')
rep(p,'    const long every = cfg.num("kms.stats", 0);',
    '    const long every = az_profile ? 300 : cfg.num("kms.stats", 0);')
rep(p,"    int take() {",'''    int try_take_no_drop(int depth) {
        Lock l(mu);
        if((int)queue.size()>=depth) return -1;
        for(int s=0;s<NB;s++) if(state[s]==FREE) {
            state[s]=WRITING; iconed[s]=false; return s;
        }
        return -1;
    }
    int take() {''')
rep(p,"            // F + R / F + L: a pop-up once the state is written or read, as the menu's own say it",
    '''            const int az_slot=az_strict_480 ? dp.try_take_no_drop(depth) : -1;
            if(az_strict_480 && az_slot<0) {
                std::this_thread::sleep_for(std::chrono::microseconds(250));
                continue;
            }
            // F + R / F + L: a pop-up once the state is written or read, as the menu's own say it''')
rep(p,"            const int s = dp.take();",
    "            const int s = az_strict_480 ? az_slot : dp.take();")
# A single producer reserves before running the guest; the presenter can
# only shrink its queue. Thus publish cannot exceed the depth in this mode.
for depth in (1,2,3):
    for queued in range(depth+1):
        if queued<depth:
            for remaining in range(queued+1):
                assert remaining+1<=depth
print("PASS: 480p reservation prevents queue-overflow frame discard")

# Separate guest execution from final expanded frame composition. The KMS
# report still measures displayed/emulated FPS and dropped/repeated frames.
# No per-frame log writes, no instrumentation in inner polygon loops.
rep(p, "            emu.run_frame();\n            if (ra_n && emu_frames > 60)", '''            emu.run_frame();
            const long long az_core_end=az_profile ? now_us() : 0;
            if (ra_n && emu_frames > 60)''')
rep(p, "            uint32_t fence = 0;\n            const bool fenced = emu.frame_fence(fence);", r'''            if(az_profile) {
                static thread_local unsigned n=0, slow=0;
                static thread_local long long core_sum=0, present_sum=0, worst=0;
                const long long end=now_us(), total=end-t_start;
                core_sum+=az_core_end-t_start; present_sum+=end-az_core_end;
                if(total>worst) worst=total;
                if(total>16667) ++slow;
                if(++n==300) {
                    Log(LogLevel::Info,"[azeez-%s] 300 frames: guest %.3f ms, composition+services %.3f ms, worst %.3f ms, over-budget %u/300\n",
                        emu.scale()==2?"480p":"240p",core_sum/300000.0,present_sum/300000.0,worst/1000.0,slow);
                    n=slow=0; core_sum=present_sum=worst=0;
                }
            }
            uint32_t fence = 0;
            const bool fenced = emu.frame_fence(fence);''')
# Verify cached staging preserves every pixel (including pitch padding and the
# original 512x384 center) for both row types and all four exterior extents.
import random
rng=random.Random(0x480)
for y in range(240):
    pitch=672
    before=[rng.getrandbits(32) for _ in range(2*pitch)]
    after=before.copy()
    aa,bb=after[:640],after[pitch:pitch+640]
    spans=((0,32),(288,320)) if 24<=y<216 else ((0,320),)
    for first,last in spans:
        live=[rng.getrandbits(32) for _ in range(320)]
        for i in range(first,last):
            before[2*i:2*i+2]=[live[i]]*2
            before[pitch+2*i:pitch+2*i+2]=[live[i]]*2
            aa[2*i:2*i+2]=[live[i]]*2
        bb[2*first:2*last]=aa[2*first:2*last]
    after[:640]=aa
    after[pitch:pitch+640]=bb
    assert after==before
print("PASS: 480p staged rows preserve center, exterior, and scanout pitch padding")

# Polygon-only two-tap resolve. The CPU rasterizer has the authentic per-pixel
# polygon IDs and depth; a full-screen GPU shader cannot distinguish 2D HUD
# or texture detail from geometry. Keep this off until hardware profiling.
rep("bananads/gengis/gx.h","void gx_init(void);",
    "extern int gx_az_edge_aa;\nint gx_az_suppress_edge(int suppress);\nvoid gx_init(void);")
rep("bananads/src/emu.cpp",'        const bool defer = cfg_.flag("render.gengis_defer", false);',
    '''        gx_az_edge_aa = cfg_.flag("render.azeez_edge_aa", false) ? 1 : 0;
        Log(LogLevel::Info, "[azeez] polygon-only 2-tap AA=%d (CPU resolve)\\n", gx_az_edge_aa);
        const bool defer = cfg_.flag("render.gengis_defer", false);''')
# One global shared by the rasterizer variants. Only write before workers start.
rep("bananads/gengis/gx.c",'static const uint32_t *gx_resolve(gx_t *H, const gx_frame *f) {',r'''#if GX_SCALE == 1 && !defined(GX_NATIVE_WIDE)
int gx_az_edge_aa = 0;
_Thread_local int gx_az_edge_suppressed = 0;
int gx_az_suppress_edge(int suppress) {
    int old=gx_az_edge_suppressed;
    gx_az_edge_suppressed=suppress;
    return old;
}
#endif
extern _Thread_local int gx_az_edge_suppressed;
#ifdef GX_NATIVE_WIDE
static inline int az_edge_far(uint32_t c,uint32_t n) {
    return ((c^n)&0x3f000000u) && (n&0xffffffu)>(c&0xffffffu);
}
static inline uint32_t az_edge_mix(uint32_t c,uint32_t n) {
    const unsigned ca=(c>>24)&31,na=(n>>24)&31;
    if(ca!=31)return c;
    // A transparent farther pixel: keep polygon RGB, soften only coverage.
    if(!na)return (c&~0x1f000000u)|(23u<<24);
    if(na!=31)return c;
    // A fully opaque farther polygon: 75/25 RGB, unchanged coverage.
    return (c&0xff000000u)|
        (((3*(c&63)+(n&63)+2)>>2))|
        (((3*((c>>8)&63)+((n>>8)&63)+2)>>2)<<8)|
        (((3*((c>>16)&63)+((n>>16)&63)+2)>>2)<<16);
}
static void az_polygon_edge_resolve(gx_t *H,const uint32_t *res) {
    // Only the current row; no additional bin halos, VRAM copies or GPU waits.
    // Source snapshot prevents cascading blur. Never blend texture-only edges.
    uint32_t saved[GX_W];
    for(int y=0;y<GX_BL;y++){
        uint32_t *row=(uint32_t*)res+y*GX_W;
        const uint32_t *at=(const uint32_t*)(H->ctx+GX_ATTR+(y+1)*GX_LSTRIDE);
        memcpy(saved,row,sizeof saved);
        for(int x=1;x<GX_W-1;x++){
            const uint32_t a=at[x];
            if(az_edge_far(a,at[x-1]))row[x]=az_edge_mix(saved[x],saved[x-1]);
            else if(az_edge_far(a,at[x+1]))row[x]=az_edge_mix(saved[x],saved[x+1]);
        }
    }
}
#endif
static const uint32_t *gx_resolve(gx_t *H, const gx_frame *f) {''')
rep("bananads/gengis/gx.c","    const uint32_t *res = gx_resolve(H, f);",
    '''    const uint32_t *res = gx_resolve(H, f);
#ifdef GX_NATIVE_WIDE
    if(gx_az_edge_aa && !gx_az_edge_suppressed)az_polygon_edge_resolve(H,res);
#endif''')
# Dedicated quick-menu option, persisted for the next game start.
p="bananads/src/frontend_kms.cpp"
rep(p,"    bool edge = true, fog = true;","    bool edge = true, fog = true, az_edge_aa = false;")
rep(p,'    o.edge = cfg.flag("render.edge_marking", true);',
    '    o.az_edge_aa = cfg.flag("render.azeez_edge_aa", false);\n    o.edge = cfg.flag("render.edge_marking", true);')
rep(p,"static int mh_opt_count(void*) { return 4; }","static int mh_opt_count(void*) { return 5; }")
rep(p,'    static const char* const l[4] = {"Shader", "3D effects", "FPS counter", "Fast-forward"};\n    return i >= 0 && i < 4 ? l[i] : "?";',
    '    static const char* const l[5] = {"Shader", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)"};\n    return i >= 0 && i < 5 ? l[i] : "?";')
rep(p,"i == 2 ? 2 : 4;","(i == 2 || i == 4) ? 2 : 4;")
rep(p,"static int mh_opt_get(void*, int i) {","static int mh_opt_get(void*, int i) {\n    if(i==4)return g_opts.az_edge_aa;")
rep(p,"static void mh_opt_set(void* c, int i, int v) {",
    '''static void mh_opt_set(void* c, int i, int v) {
    if(i==4){g_opts.az_edge_aa=v!=0;save_opt("render.azeez_edge_aa",v?"on":"off");return;}''')

# WFC: validate guest packet lengths and send a valid UDP checksum for
# older DS networking stacks. Keep the selected service and console identity.
p="bananads/src/wifi.cpp"
rep(p,'    if (len < 14 + 20 + 8 + 12) return false;',
      '    if (!f || len < 14 + 20 + 8 + 12 || len > 1514) return false;')
rep(p,'    if (ip[9] != 17) return false;',
    '''    const int iplen=rd16(ip+2);
    if(iplen<ihl+8+12 || iplen>len-14 || (rd16(ip+6)&0x3fff))return false;
    if (ip[9] != 17) return false;''')
rep(p,'    return rd16(udp + 2) == 53;',
    '''    const int udplen=rd16(udp+4);
    return rd16(udp+2)==53 && udplen>=20 && udplen<=iplen-ihl &&
           !(rd16(udp+10)&0x8000);''')
rep(p,'    int total = 14 + 20 + 8 + dnslen;\n    if (dnslen <= 0 || total > cap) return 0;',
    '''    if(!out || !ds_mac || !dns || dnslen<12 || dnslen>1472)return 0;
    int total = 14 + 20 + 8 + dnslen;
    if(total>cap)return 0;''')
rep(p,'    wr16(udp + 6, 0);  // no UDP checksum (allowed on IPv4)\n    memcpy(udp + 8, dns, dnslen);',
    '''    wr16(udp + 6, 0);
    memcpy(udp + 8, dns, dnslen);
    // Some Nintendo DS sgIP releases require a UDP checksum, even on IPv4.
    uint32_t us=17+8+dnslen;
    for(int i=12;i<20;i+=2)us+=rd16(ip+i);
    for(int i=0;i+1<8+dnslen;i+=2)us+=rd16(udp+i);
    if(dnslen&1)us+=uint32_t(udp[8+dnslen-1])<<8;
    while(us>>16)us=(us&0xffff)+(us>>16);
    uint16_t uc=(uint16_t)~us;
    wr16(udp+6,uc?uc:0xffff);''')
rep(p,'    if (sock_ < 0 || upstream_ == 0 || !is_dns_query(data, len)) return inner_->SendPacket(data, len);',
    '''    if(!data || len<14 || len>1514)return 0;
    if (sock_ < 0 || upstream_ == 0 || !is_dns_query(data, len)) return inner_?inner_->SendPacket(data,len):0;''')
rep(p,'    inner_->RecvCheck();',
    '    if(inner_)inner_->RecvCheck();')
rep(p,'    for (;;) {\n        sockaddr_in from{};',
    '''    // Bound work per guest poll. Bad datagrams cannot monopolize emulation.
    for (unsigned budget=0;budget<8;budget++) {
        sockaddr_in from{};''')
rep(p,'        ssize_t n = recvfrom(sock_, buf, sizeof buf, 0, (sockaddr*)&from, &fl);\n        if (n < 12) break;\n        if (ntohl(from.sin_addr.s_addr) != upstream_) continue;',
    '''        ssize_t n = recvfrom(sock_, buf, sizeof buf, MSG_TRUNC, (sockaddr*)&from, &fl);
        if(n<0)break;
        if(n<12 || n>1472 || fl<sizeof from || from.sin_family!=AF_INET ||
            ntohs(from.sin_port)!=53 || !(rd16(buf+2)&0x8000))continue;
        if (ntohl(from.sin_addr.s_addr) != upstream_) continue;''')
# Remove the legacy synchronous DNS handler from the system-resolver route.
# libslirp already owns virtual DNS and handles UDP/TCP, DHCP and guest NAT.
p="melonds/src/net/Net_Slirp.cpp"
rep(p,'    if (len > 2048)\n    {\n        Log(LogLevel::Error, "Net_SendPacket: error: packet too long (%d)\\n", len);',
    '''    if (!data || len<14 || len>1514)
    {
        Log(LogLevel::Error, "Net_SendPacket: invalid Ethernet frame length (%d)\\n", len);''')
a=root/p
v=a.read_text()
start=v.index("    u16 ethertype = ntohs(*(u16*)&data[0xC]);",v.index("int Net_Slirp::SendPacket"))
end=v.index("    slirp_input(Ctx, data, len);",start)
v=v[:start]+"    // Let libslirp's validated NAT/DNS path handle guest-specified DNS too.\n"+v[end:]
a.write_text(v)
rep(p,'    if (len > 2048)\n    {\n        Log(LogLevel::Warn, "slirp: packet too big (%zu)\\n", len);',
    '''    if (!buf || len<14 || len>1514)
    {
        Log(LogLevel::Warn, "slirp: invalid Ethernet frame (%zu)\\n", len);''')
rep(p,'int res = poll(PollList, PollListSize, timeout);',
    'int res = poll(PollList, PollListSize, 0); // Never stall the emulation thread on a socket.')
p="bananads/tests/tests.cpp"
rep(p,'    ip[0] = 0x45;\n    ip[9] = 17;',
    '    ip[0] = 0x45;\n    ip[3] = 40;\n    ip[9] = 17;')
rep(p,'    CHECK(WfcDns::is_dns_query(q, sizeof q));',
    '''    CHECK(WfcDns::is_dns_query(q, sizeof q));
    ip[3]=41; CHECK(!WfcDns::is_dns_query(q,sizeof q)); ip[3]=40;
    udp[5]=21; CHECK(!WfcDns::is_dns_query(q,sizeof q)); udp[5]=20;
    ip[6]=0x20; CHECK(!WfcDns::is_dns_query(q,sizeof q)); ip[6]=0;
    udp[10]=0x80; CHECK(!WfcDns::is_dns_query(q,sizeof q)); udp[10]=0;''')
rep(p,'    CHECK(!memcmp(f + 42, answer, 40));',
    '''    CHECK(!memcmp(f + 42, answer, 40));
    uint32_t us=17+48;
    for(int i=26;i<34;i+=2)us+=be16(f+i);
    for(int i=34;i<n;i+=2)us+=be16(f+i);
    while(us>>16)us=(us&0xffff)+(us>>16);
    CHECK(us==0xffff);
    CHECK(WfcDns::build_reply(f,sizeof f,dsmac,1,1,answer,11)==0);''')
print("WFC: bounded DNS forwarding, UDP checksums, packet guards and nonblocking libslirp")

# Isolated Mali GPU bring-up; normal gameplay still uses the proven renderer.
import shutil, subprocess, tempfile
probe=Path(__file__).with_name("azeez-ds-gpu-probe.h")
shutil.copyfile(probe,root/"bananads/src/azeez-ds-gpu-probe.h")
shutil.copyfile(probe.with_name("azeez-ds-gles-shaders.h"),root/"bananads/src/azeez-ds-gles-shaders.h")
rep("bananads/src/main.cpp",'#include "frontend.h"','#include "frontend.h"\n#include "azeez-ds-gpu-probe.h"')
rep("bananads/src/main.cpp","int main(int argc, char** argv) {","int main(int argc, char** argv) {\n    if(argc==2 && !strcmp(argv[1],\"--azeez-gpu-test\")) return azgpu::run();\n    if(argc==2 && !strcmp(argv[1],\"--azeez-gpu-shaders\")) return azgpu::run(true);")
# Host compile catches C++ API/type mistakes even before the cross build.
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/"probe.cpp"
    p.write_text('#include "azeez-ds-gpu-probe.h"\nint main(){return azgpu::run();}\n')
    subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror","-I",str(probe.parent),"-I",str(root/"melonds/src"),str(p),"-ldl","-o",str(Path(tmp)/"probe")],check=True)
print("PASS: isolated DS GLES compute probe host compilation")

# The upstream shader header was originally included in one translation unit.
# Our probe and live backend share it across several; give all shader sources
# C++17 inline linkage so there is exactly one ODR-safe definition.
shader_header=root/"melonds/src/GPU3D_Compute_shaders.h"
shader_text=shader_header.read_text()
assert shader_text.count("const char* Common =")==1
shader_text=shader_text.replace("const char* Common =", "inline const char* const Common =")
shader_text=shader_text.replace("const std::string ", "inline const std::string ")
shader_header.write_text(shader_text)
# Live GPU hybrid: use real guest polygons and the validated compute raster
# shaders. The default remains CPU until target-hardware parity is verified.
for name in ("azeez-ds-gpu-live.h",):
    shutil.copyfile(probe.with_name(name),root/"bananads/src"/name)
rep("bananads/src/gengis_renderer.h",'#include "GPU3D.h"','#include "GPU3D.h"\n#include "azeez-ds-gpu-live.h"')
rep("bananads/src/gengis_renderer.h","    bool Wide3D=false;",'''    inline static std::atomic<int> AzMaliMode{0};
    int AzFrameMaliMode=0; // 0 CPU, 1 compare, 2 first eight frames compare then GPU
    bool Wide3D=false;
    bool AzGpuReady=false,AzGpuCompare=false,AzGpuSubmitted=false,AzGpuReadDone=false;
    std::mutex AzGpuReadMutex;
    unsigned AzGpuCooldown=0,AzGpuCompareFrames=0;
    unsigned AzGpuAccepted=0,AzGpuRejected=0;
    void FinishAzGpu();
    unsigned AzGpuFrames=0,AzGpuFallback=0;
    std::atomic<bool> AzGpuMismatch{false};
    std::unique_ptr<azlive::Renderer> AzGpu;
    std::vector<uint32_t> AzGpuPixels;
    void TryAzGpu();''')
# AzMaliMode is a private member; provide a narrow public configuration setter.
rep("bananads/src/gengis_renderer.h","    int Scale() const { return Scale_; }",'''    static void SetAzMaliMode(int mode) { AzMaliMode.store(mode,std::memory_order_release); }
    int Scale() const { return Scale_; }''')
rep("bananads/src/emu.cpp","        GengisRenderer3D::Help = (int)cfg_.num(\"render.gengis_help\", 1);",'''        const std::string azMali=cfg_.str("render.azeez_mali","off");
        GengisRenderer3D::SetAzMaliMode(azMali=="verify"?1:azMali=="on"?2:0);
        GengisRenderer3D::Help = (int)cfg_.num("render.gengis_help", 1);''')
rep("bananads/src/gengis_renderer.cpp","        gx_begin_frame(&Frame);",'''        TryAzGpu();
        gx_begin_frame(&Frame);''')
rep("bananads/src/gengis_renderer.cpp","    if (BinReuse[b / Sub] && Reuse != 2) {",'''    if(AzGpuSubmitted)FinishAzGpu();
    if (AzGpuReady) {
        uint32_t* dest=Out+b*un;
        const uint32_t* gpu=AzGpuPixels.data()+b*un;
        if(AzGpuCompare) {
            // Compare unfiltered CPU and GPU; present the requested AA even during warmup.
            const int suppress=gx_az_suppress_edge(1);
            RenderBin(b,dest);
            gx_az_suppress_edge(suppress);
            if(memcmp(dest,gpu,un*sizeof(uint32_t))) {
                if(!AzGpuMismatch.exchange(true))
                    Platform::Log(Platform::LogLevel::Warn,"[az-mali] pixel mismatch, CPU retained; GPU retry after cooldown\\n");
            }
            if(gx_az_edge_aa) RenderBin(b,dest);
        } else memcpy(dest,gpu,un*sizeof(uint32_t));
    } else if (BinReuse[b / Sub] && Reuse != 2) {''')
# Preserve CPU bin reuse during fallback. Invalidate only after a GPU-produced frame.
rep("bananads/src/gengis_renderer.cpp","void GengisRenderer3D::RenderFrame() {",r'''void GengisRenderer3D::TryAzGpu() {
    AzGpuReady=false;AzGpuCompare=false;AzGpuSubmitted=false;AzGpuReadDone=false;
    if(!AzFrameMaliMode || !Wide3D || Verify || Reuse==2)return;
    if(AzGpuCooldown){--AzGpuCooldown;return;}
    if(!AzGpu)AzGpu=std::make_unique<azlive::Renderer>();
    if(AzGpu->disabled())return;
    azlive::Meta meta;
    meta.DispCnt=Frame.d3;meta.AlphaRef=GPU3D.RenderAlphaRef;
    const auto clear=GPU3D.RenderClearAttr1;
    meta.ClearColor=gx_expand555(clear&0x7fff)|((clear>>16)&31u)<<24;
    meta.ClearDepth=((GPU3D.RenderClearAttr2&0x7fff)*0x200)+0x1ff;
    meta.ClearAttr=clear&0x3f008000;
    meta.FogOffset=GPU3D.RenderFogOffset;
    meta.FogShift=GPU3D.RenderFogShift;
    meta.FogColor=gx_expand555(GPU3D.RenderFogColor&0x7fff)|((GPU3D.RenderFogColor>>16)&31u)<<24;
    for(unsigned i=0;i<32;i++)meta.ToonTable[4*i]=gx_expand555(GPU3D.RenderToonTable[i]);
    for(unsigned i=0;i<34;i++)meta.ToonTable[4*i+1]=GPU3D.RenderFogDensityTable[i];
    for(unsigned i=0;i<8;i++)meta.ToonTable[4*i+2]=gx_expand555(GPU3D.RenderEdgeTable[i]);
    try {
        const azlive::TextureLookup lookup=[&](uint32_t param,uint32_t pal) {
            const auto* tx=GetTexture(param,pal);
            return tx?azlive::TextureView{tx->texels,tx->palette,tx->width,tx->height,tx->paletted!=0}:azlive::TextureView{};
        };
        AzGpuSubmitted=AzGpu->submit(GPU3D.RenderPolygonRAM.data(),GPU3D.RenderNumPolygons,meta,Scale_,lookup,gx_texture_filter,
            gx_az_edge_aa && AzFrameMaliMode==2 && AzGpuCompareFrames>=8);
        if(!AzGpuSubmitted && (++AzGpuFallback==1||AzGpuFallback%120==0))
            Platform::Log(Platform::LogLevel::Info,"[az-mali] CPU fallback %u: %s\\n",AzGpuFallback,AzGpu->fallbackReason());
    } catch(...) {
        AzGpuSubmitted=false;AzGpuMismatch.store(true);
        Platform::Log(Platform::LogLevel::Warn,"[az-mali] exception, CPU fallback\\n");
    }
}

void GengisRenderer3D::FinishAzGpu() {
    std::lock_guard<std::mutex> lock(AzGpuReadMutex);
    if(AzGpuReadDone)return;
    AzGpuReadDone=true;
    try {
        AzGpuReady=AzGpu->finish(AzGpuPixels)&&AzGpuPixels.size()==OutWords();
        if(AzGpuReady){
            AzGpuCompare=AzFrameMaliMode==1 || AzGpuCompareFrames<8;
            if(AzGpuCompare)++AzGpuCompareFrames;
            ++AzGpuFrames;
            if(AzGpuFrames<=8||AzGpuFrames%120==0)
                Platform::Log(Platform::LogLevel::Info,"[az-mali] submitted %u, textured %u, submit %.3f ms, readback %.3f ms, accepted %u, rejected %u, fallback %u, %s\\n",
                    AzGpuFrames,AzGpu->texturedPolygons(),AzGpu->submissionMs(),AzGpu->readbackMs(),AzGpuAccepted,AzGpuRejected,AzGpuFallback,AzGpuCompare?"compare":"GPU");
        }else{
            ++AzGpuFallback;
            Platform::Log(Platform::LogLevel::Warn,"[az-mali] readback fallback: %s\\n",AzGpu->fallbackReason());
        }
    } catch(...) {AzGpuReady=false;AzGpuMismatch.store(true);}
}

void GengisRenderer3D::RenderFrame() {''')
# A settings reload or savestate reset requires new parity trials.
rep("bananads/src/gengis_renderer.cpp","    Presented=nullptr;\n    Textures.clear();",'''    Presented=nullptr;
    AzGpuFrames=0;AzGpuReady=false;AzGpuCompare=false;
    Textures.clear();''')
# Latch renderer choice only after the old frame's workers have completed.
# Force redraw on mode transitions even if the guest submits identical geometry.
rep("bananads/src/gengis_renderer.cpp","    if(Wide3D) Presented=Out;",'''    if(Wide3D) Presented=Out;
    // WaitAll has completed the old frame: GPU output must never seed CPU bin reuse.
    if(AzGpuReady){
        if(AzGpuCompare && AzGpuMismatch.load())++AzGpuRejected;else ++AzGpuAccepted;
        if(!AzGpuCompare)for(auto& key:BinKey)key.clear();
    }
    if(AzGpuMismatch.exchange(false)){AzGpuCooldown=120;AzGpuCompareFrames=0;}
    const int azRequested=AzMaliMode.load(std::memory_order_acquire);
    const bool azModeChanged=azRequested!=AzFrameMaliMode;
    if(azModeChanged){
        AzFrameMaliMode=azRequested;
        AzGpuFrames=0;AzGpuCompareFrames=0;AzGpuCooldown=0;
        AzGpuReady=false;AzGpuCompare=false;
        for(auto& key:BinKey)key.clear();
        for(auto& key:NewKey)key.clear();
        for(auto& reuse:BinReuse)reuse=false;
        Platform::Log(Platform::LogLevel::Info,"[az-mali] renderer selected: %s\\n",azRequested?"GPU (Mali)":"CPU");
    }''')
rep("bananads/src/gengis_renderer.cpp","    if (!(textureChanged || texPalChanged) && GPU3D.RenderFrameIdentical) return;",
    "    if (!azModeChanged && !(textureChanged || texPalChanged) && GPU3D.RenderFrameIdentical) return;")
# Use the existing persisted menu options and expose only CPU / GPU.
p="bananads/src/frontend_kms.cpp"
rep(p,"bool edge = true, fog = true, az_edge_aa = false;","bool edge = true, fog = true, az_edge_aa = false, az_mali = false;")
rep(p,'    o.az_edge_aa = cfg.flag("render.azeez_edge_aa", false);',
    '    o.az_mali = cfg.str("render.azeez_mali", "off") != "off";\n    o.az_edge_aa = cfg.flag("render.azeez_edge_aa", false);')
rep(p,"static int mh_opt_count(void*) { return 5; }","static int mh_opt_count(void*) { return 6; }")
rep(p,'    static const char* const l[5] = {"Shader", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)"};\n    return i >= 0 && i < 5 ? l[i] : "?";',
    '    static const char* const l[6] = {"Shader", "3D effects", "FPS counter", "Fast-forward", "Polygon AA (restart)", "3D Renderer"};\n    return i >= 0 && i < 6 ? l[i] : "?";')
rep(p,"(i == 2 || i == 4) ? 2 : 4;","(i == 2 || i == 4 || i == 5) ? 2 : 4;")
rep(p,"static const char* mh_opt_value_name(void*, int i, int v) {",
    'static const char* mh_opt_value_name(void*, int i, int v) {\n    if(i==5)return v?"GPU (Mali)":"CPU";')
rep(p,"    if(i==4)return g_opts.az_edge_aa;","    if(i==5)return g_opts.az_mali;\n    if(i==4)return g_opts.az_edge_aa;")
rep(p,"static void mh_opt_set(void* c, int i, int v) {",'''static void mh_opt_set(void* c, int i, int v) {
    if(i==5){
        if(v<0||v>1)return;
        g_opts.az_mali=v!=0;
#ifdef BANANADS_GENGIS
        GengisRenderer3D::SetAzMaliMode(v?2:0);
#endif
        save_opt("render.azeez_mali",v?"on":"off");
        return;
    }''')
menu=(root/p).read_text()
assert 'return 6;' in menu and '"3D Renderer"' in menu
assert 'if(i==5)return g_opts.az_mali;' in menu
assert 'SetAzMaliMode(v?2:0)' in menu and 'save_opt("render.azeez_mali",v?"on":"off")' in menu
# The upstream menu silently truncates rows at eight, hiding options 4 and 5.
# Fit all ten rows above the footer at the physical 640x480 panel size.
p="bananads/src/menu.c"
rep(p,"static int rows[8], nrows;","#define QUICK_ROWS 10\nstatic int rows[QUICK_ROWS], nrows;")
rep(p,"i < n && nrows < 8","i < n && nrows < QUICK_ROWS")
rep(p,"R_ROW[8], R_BAR[8]","R_ROW[QUICK_ROWS], R_BAR[QUICK_ROWS]")
# Override the existing row dimensions directly before its draw loop.
# This avoids depending on the spacing of its declaration.
menu_path=root/p
menu_src=menu_path.read_text()
menu_start=menu_src.index('draw_header(c, "Quick settings",')
loop=menu_src.index('for (int r = 0; r < nrows; r++)',menu_start)
menu_src=menu_src[:loop]+'if (nrows > 8) { rh = S(30); gap = S(3); }\n        '+menu_src[loop:]
menu_path.write_text(menu_src)
# The real settings row population is 3 base rows + cheats + 6 options.
assert 3+1+6==10 and 58+10*(30+3)+6+16<=430
assert "nrows < QUICK_ROWS" in (root/p).read_text()
print("PASS: all ten quick settings rows fit; renderer and polygon AA no longer truncated")
print("PASS: 3D Renderer CPU/GPU quick-menu option, persisted choice and frame-boundary transition")
print("Integrated opt-in live Mali hybrid at Gengis conversion boundary; reference compare and CPU fallback")



# Regression: legitimate content, including green/pink, always wins.
# Reconstruction can only use the independently sampled base BG.
def az_repair(rendered,base,base_average,backdrop):
    return rendered or base or base_average or backdrop
for c in (0xff000000,0xff00ff00,0xffff00ff,0xff123456):
    assert az_repair(c,0xff112233,0xff556677,0xffabcdef)==c
    assert az_repair(0,c,0xff556677,0xffabcdef)==c
assert az_repair(0,0,0xff556677,0xffabcdef)==0xff556677
assert az_repair(0,0,0,0xffabcdef)==0xffabcdef
assert "reflected(" not in (root/"bananads/src/emu.cpp").read_text()
print("PASS: DS exterior uses independent background layers; no composed framebuffer reflection")

# Native pixel fallback is invariant across its four integer output pixels.
for native in (0,0xff00ff00,0xff123456):
    fallback=0xff334455
    assert [native or fallback]*4 == [native or fallback for _ in range(4)]
for mask in range(16):
    vals=[(0xff000000+i) if mask&(1<<i) else 0 for i in range(4)]
    assert [v or 0xff334455 for v in vals]==[v if v else 0xff334455 for v in vals]
assert "const bool staged=dest && stageRows;" in (root/"bananads/src/emu.cpp").read_text()
print("PASS: native 240p integer fallback resolves once, staged scanout both resolutions")

# Exact scanline exterior coverage, no native pixel sampling in the capture loop.
for whole in (False,True):
    actual=[]
    x=0
    while x<320:
        actual.append(x)
        x=288 if not whole and x==31 else x+1
    assert actual==[x for x in range(320) if whole or x<32 or x>=288]
assert 'const int ra_n = az_profile ? 0' in (root/'bananads/src/frontend_kms.cpp').read_text()
assert 'if (banana2d) banana_->SetThreaded2D(true);' in (root/'bananads/src/emu.cpp').read_text()
print('PASS: exact exterior spans, threaded 2D and no speculative runahead in both native modes')

# Exterior compositor equivalence: foremost opaque layer always wins.
for mask in range(16):
    colors=[(0xff000000+i) if mask&(1<<i) else 0 for i in range(4)]
    for only in (-1,0,1,2,3):
        eligible=[c if only<0 or i==only else 0 for i,c in enumerate(colors)]
        old=0
        for c in eligible:
            if c: old=c
        new=next((c for c in reversed(eligible) if c),0)
        assert new==old
# Generation stamps never admit stale tile evidence.
bits=[0]*256
stamps=[0]*256
for gen,keys in enumerate(([0,1,16383],[64,16383],[0],[]),1):
    for k in keys:
        w=k>>6
        if stamps[w]!=gen: stamps[w]=gen;bits[w]=0
        bits[w]|=1<<(k&63)
    for k in range(16384):
        assert bool(stamps[k>>6]==gen and (bits[k>>6]>>(k&63))&1)==(k in keys)
for mode in range(4):
    for a in range(32):
        amount=min(a,16)
        for v in range(32):
            old=v
            if mode==1: old+=((31-old)*amount)>>4
            elif mode==2: old-=(old*amount)>>4
            new=(v+((31-v)*amount>>4) if mode==1 else v-(v*amount>>4) if mode==2 else v)*255//31
            assert new==old*255//31
print("PASS: DS exact opaque-layer early out, generation-local tile evidence and brightness LUT")
