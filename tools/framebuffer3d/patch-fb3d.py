#!/usr/bin/env python3
"""Apply only framebuffer surface handoff hooks to exact 28.27 sources.
No guest-code changes, no CPU emulation or save changes."""
from pathlib import Path
import shutil,sys
kind=sys.argv[1]; root=Path(sys.argv[2]); header=Path(__file__).with_name("framebuffer-3d.h")
def rep(p,a,b):
    s=p.read_text()
    assert s.count(a)==1,(p,a,s.count(a))
    p.write_text(s.replace(a,b,1))
if kind=="gba":
    # Native standalone 240p software path. The 480p hardware path is unchanged;
    # do not add a slow GLES readback just to validate an optional surface.
    p=root/"t2mgba.c"
    shutil.copyfile(header,root/header.name)
    q=root/"t2mgba-integrate.py"
    rep(q,'    shutil.copyfile(Path(__file__).with_name("t2mgba-polygon-raster.h"),root/"az-polygon-raster.h")',
       '    shutil.copyfile(Path(__file__).with_name("t2mgba-polygon-raster.h"),root/"az-polygon-raster.h")\n    shutil.copyfile(Path(__file__).with_name("framebuffer-3d.h"),root/"framebuffer-3d.h")')
    rep(p,'#include "az-polygon-raster.h"','#include "az-polygon-raster.h"\n#include "framebuffer-3d.h"')
    rep(p,'extern mColor* azGbaSoftwareScene(void);',"""extern mColor* azGbaSoftwareScene(void);
static unsigned mfb3d_gba_compose(struct mCore* c)
{
    mColor* scene=azGbaSoftwareScene();
    for(int y=0;y<160;++y)memcpy(scene+(40+y)*320+40,software_lcd+y*240,240*sizeof(mColor));
    if(sizeof(mColor)==2 && (azGbaExtendedLayers&4) && !(hidden_layers&4)){
        struct GBA *gba=(struct GBA*)c->board;
        const mfb3d_ram mem={(const uint8_t*)gba->memory.wram,GBA_SIZE_EWRAM,0};
        const mfb3d_rect native={40,40,240,160};
        if(mfb3d_has_packet(mem))return mfb3d_apply(mem,(uint16_t*)scene,320,240,320,native);
    }
    return 0;
}""")
    rep(p,'for(int y=0;y<160;++y)memcpy(scene+(40+y)*320+40,software_lcd+y*240,240*sizeof(mColor));\n            glActiveTexture',
        'mfb3d_gba_compose(c);\n            glActiveTexture')
    rep(p,'int main(int argc,char** argv){',"""/* Fixture only: boot a synthetic ROM which publishes its own wider ray-rendered source.
 * Exercise the real GBA CPU/DMA, renderer and production compositor. */
static int mfb3d_gba_test(const char* path,unsigned expected)
{
    struct mCore* c=GBACoreCreate();
    if(!c)return 1;
    if(!c->init(c)){free(c);return 1;}
    mCoreInitConfig(c,"mikeos-fb3d-test");
    struct mCoreOptions opts={0};opts.skipBios=true;opts.useBios=false;
    mCoreConfigLoadDefaults(&c->config,&opts);
    mCoreConfigSetIntValue(&c->config,"hwaccelVideo",0);
    mCoreConfigSetIntValue(&c->config,"threadedVideo",0);
    mCoreLoadForeignConfig(c,&c->config);
    struct VFile* f=VFileOpen(path,O_RDONLY);
    if(!f||!c->loadROM(c,f)){if(f)f->close(f);mCoreConfigDeinit(&c->config);c->deinit(c);return 1;}
    azGbaSoftwareEnable(1,0);
    c->setVideoBuffer(c,software_lcd,240);c->reset(c);
    for(int i=0;i<8;i++)c->runFrame(c);
    unsigned n=mfb3d_gba_compose(c);
    mColor *scene=azGbaSoftwareScene();
    int ok=n==expected && sizeof(mColor)==2;
    for(unsigned y=0;y<160;y++)ok &= !memcmp(scene+(40+y)*320+40,software_lcd+y*240,240*sizeof(mColor));
    if(expected){
        struct GBA* gba=(struct GBA*)c->board;
        const mfb3d_ram mem={(const uint8_t*)gba->memory.wram,GBA_SIZE_EWRAM,0};
        const mfb3d_rect native={40,40,240,160};
        mfb3d_packet p;
        ok &= mfb3d_decode(mem,320,240,native,&p)!=0;
        if(ok)for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++)ok &= scene[y*320+x]==mfb3d_pixel(&p,x,y);
    }
    fprintf(stderr,"GBA framebuffer 3D fixture: native pixels unchanged, rendered exterior %u expected %u: %s\\n",n,expected,ok?"PASS":"FAIL");
    c->unloadROM(c);mCoreConfigDeinit(&c->config);c->deinit(c);
    return !ok;
}
int main(int argc,char** argv){
    if(argc==4&&!strcmp(argv[1],"--fb3d-selftest"))return mfb3d_gba_test(argv[2],(unsigned)atoi(argv[3]));""")
elif kind=="snes":
    p=root/"libretro/libretro.cpp"
    shutil.copyfile(header,p.parent/header.name)
    rep(p,'#include "mikeos-layer-control.h"','#include "mikeos-layer-control.h"\n#include "framebuffer-3d.h"')
    rep(p,'extern bool az_snes_integer(void);\nbool8 S9xDeinitUpdate',
    '''extern bool az_snes_integer(void);
static void mfb3d_snes_surface(uint16_t *frame,unsigned w,unsigned h,mfb3d_rect native)
{
    if ((mikeos_snes_layers&0x3ff)!=0x2aa) return; // preserve manual layer settings
    const mfb3d_ram wram={Memory.RAM,sizeof(Memory.RAM),0};
    if(mfb3d_has_packet(wram)&&mfb3d_apply(wram,frame,w,h,w,native))return;
    // The GSU's real RAM is a separate renderer data source; restrict to an
    // actual SuperFX cartridge with the emulator's declared RAM banks.
    if(Settings.SuperFX && SuperFX.pvRam && SuperFX.nRamBanks>0 && SuperFX.nRamBanks<=2){
        const mfb3d_ram gsu={SuperFX.pvRam,(size_t)SuperFX.nRamBanks*65536,0};
        if(mfb3d_has_packet(gsu))mfb3d_apply(gsu,frame,w,h,w,native);
    }
}
bool8 S9xDeinitUpdate''')
    rep(p,'        video_cb(az_snes_canvas,320,240,320*sizeof(uint16));',
          '        mfb3d_snes_surface(az_snes_canvas,320,240,{32,(unsigned)top,256,(unsigned)height});\n        video_cb(az_snes_canvas,320,240,320*sizeof(uint16));')
    rep(p,'        video_cb(frame,640,480,640*sizeof(uint16));',
          '        mfb3d_snes_surface(frame,640,480,{64,(unsigned)top,512,(unsigned)(height*sy)});\n        video_cb(frame,640,480,640*sizeof(uint16));')
elif kind=="gx":
    p=root/"libretro/libretro.c"
    shutil.copyfile(header,p.parent/header.name)
    rep(p,'#include "mikeos-layer-control.h"','#include "mikeos-layer-control.h"\n#include "framebuffer-3d.h"')
    rep(p,'void retro_run(void) ','''/* Only a renderer-published packet can switch to its 4:3 canvas. Ordinary
 * games never enter this path. Preserve actual source core framebuffer pixels. */
static bool mfb3d_gx_active;
static bool mfb3d_gx_surface(const uint16_t *src,unsigned out_w,unsigned out_h)
{
    if((mikeos_gx_layers&0xff)!=0xaa)return false; // preserve manual layer settings
    if((system_hw & SYSTEM_PBC)!=SYSTEM_MD || system_hw==SYSTEM_MCD || config.ntsc ||
       !out_w || !out_h || out_w>320 || out_h>240 || (config.render && interlaced))return false;
#ifdef MSB_FIRST
    const unsigned swap=0;
#else
    const unsigned swap=1;
#endif
    mfb3d_ram mems[2]={{work_ram,sizeof(work_ram),swap},
                        {svp?svp->dram:NULL,svp?sizeof(svp->dram):0,swap}};
    if(!mfb3d_has_packet(mems[0])&&!mfb3d_has_packet(mems[1]))return false;
    const char *enabled=getenv("AZEEZ_EXPANDED_VIEWPORT");
    if(!enabled || strcmp(enabled,"1"))return false;
    const unsigned nw=reg[12]&1?320:256,nh=bitmap.viewport.h;
    if(!nh || nw>out_w || nh>out_h || nh>240)return false;
    static uint16_t canvas[320*240];
    memset(canvas,0,sizeof(canvas));
    for(unsigned y=0;y<out_h;y++)
        memcpy(canvas+((240-out_h)/2+y)*320+(320-out_w)/2,src+y*720,out_w*sizeof(uint16_t));
    mfb3d_rect native={(320-nw)/2,(240-nh)/2,nw,nh};
    if(!mfb3d_apply(mems[0],canvas,320,240,320,native)&&
       !mfb3d_apply(mems[1],canvas,320,240,320,native))return false;
    if(!mfb3d_gx_active){
        struct retro_game_geometry geometry={320,240,(unsigned)max_width,(unsigned)max_height,4.0f/3.0f};
        if(geometry.max_width<320 || geometry.max_height<240)return false;
        if(!environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY,&geometry))return false;
        mfb3d_gx_active=true;
    }
    video_cb(canvas,320,240,320*sizeof(uint16_t));
    return true;
}
void retro_run(void) ''')
    # Call after native VDP has fully rendered and before normal libretro output.
    rep(p,'      /* Software framebuffer fast path:', '''      if(mfb3d_gx_surface(src,out_w,out_h)) {
         audio_cb(soundbuffer,soundbuffer_size);
         return;
      }
      if(mfb3d_gx_active){
         mfb3d_gx_active=false;
         update_geometry();
      }
      /* Software framebuffer fast path:''')
    # Clear the optional presentation state when real content unloads.
    # Declaration must precede use in retro_unload_game; move it up.
    rep(p,'static bool mfb3d_gx_active;\nstatic bool mfb3d_gx_surface','static bool mfb3d_gx_surface')
    rep(p,'unsigned mikeos_gx_s8_expanded;','unsigned mikeos_gx_s8_expanded;\nstatic bool mfb3d_gx_active;')
    # bool may already be introduced by mikeos-layer-control.h only later.
    rep(p,'static bool mfb3d_gx_active;','static int mfb3d_gx_active;')
    rep(p,'void retro_unload_game(void) \n{','void retro_unload_game(void) \n{\n   mfb3d_gx_active=0;')
    rep(p,'      if (geometry_updated)\n         update_geometry();','      if (geometry_updated) {\n         mfb3d_gx_active=0;\n         update_geometry();\n      }')
    rep(p,'      video_cb(NULL, vwidth - vwoffset, vheight, 720 * 2);','      video_cb(NULL, mfb3d_gx_active?320:vwidth-vwoffset, mfb3d_gx_active?240:vheight, mfb3d_gx_active?640:720*2);')
else:raise SystemExit("unknown core")
