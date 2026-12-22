#!/usr/bin/env python3
"""MikeOS render-only layer masks on pinned emulator source."""
from pathlib import Path
import sys,re
ROOT=Path(sys.argv[2]);kind=sys.argv[1]
ABI=r"""
#ifndef MIKEOS_LAYER_CONTROL_H
#define MIKEOS_LAYER_CONTROL_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#define ML_MAGIC UINT32_C(0x52594c4d)
#define ML_VERSION 1
#define ML_NES 1
#define ML_SNES 2
#define ML_GENESIS 3
#define ML_SMS 4
#define ML_GG 5
#define ML_OFF 0
#define ML_ON 1
#define ML_EXTEND 2
#define ML_MODE(mask,layer) (((mask) >> (2u*(layer))) & 3u)
struct ml_session { uint32_t magic, version, kind, state; };
static const struct ml_session *ml_control;
static int ml_attempted;
static inline void ml_close(void)
{
    if (ml_control) munmap((void *)ml_control, sizeof(*ml_control));
    ml_control=0; ml_attempted=0;
}
static inline void ml_open(unsigned kind)
{
    if(ml_attempted) return;
    ml_attempted=1;
    const char *path=getenv("MIKEOS_LAYER_CONTROL");
    if(!path||!*path) return;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0) return;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size!=sizeof(struct ml_session)||
       (st.st_mode&077)||st.st_uid!=geteuid()) {close(fd);return;}
    const struct ml_session *m=(const struct ml_session *)mmap(0,sizeof(*m),PROT_READ,MAP_SHARED,fd,0);
    close(fd);
    if(m==MAP_FAILED) return;
    if(m->magic!=ML_MAGIC||m->version!=ML_VERSION||m->kind!=kind) {
        munmap((void *)m,sizeof(*m));return;
    }
    ml_control=m;
    /* A panel only offers controls after the actual patched core acks this
     * unique inherited session. Filename/kernel-route guesses are insufficient. */
    const char *dir=getenv("MIKEOS_LAYER_SESSION_DIR");
    if(dir && *dir) {
        char expected[PATH_MAX],ready[PATH_MAX];
        struct stat ds;
        if(snprintf(expected,sizeof expected,"%s/control",dir)>0 &&
           !strcmp(path,expected) &&
           snprintf(ready,sizeof ready,"%s/ready",dir)>0 &&
           !lstat(dir,&ds) && S_ISDIR(ds.st_mode) && !(ds.st_mode&077) &&
           ds.st_uid==geteuid()) {
            int out=open(ready,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
            if(out>=0) {
                uint32_t ack[2]={ML_MAGIC,kind};
                if(write(out,ack,sizeof ack)!=(ssize_t)sizeof ack)unlink(ready);
                close(out);
            }
        }
    }
}
static inline uint32_t ml_modes(unsigned kind,unsigned count,uint32_t defaults)
{
    ml_open(kind);
    uint32_t value=ml_control?__atomic_load_n(&ml_control->state,__ATOMIC_RELAXED):defaults;
    for(unsigned i=0;i<count;i++) if(ML_MODE(value,i)==3)
        value=(value&~(3u<<(2*i)))|(defaults&(3u<<(2*i)));
    return value;
}
#endif
"""
def rep(p,a,b,count=1):
 p=ROOT/p;s=p.read_text()
 if s.count(a)!=count: raise RuntimeError(f"{p}: expected {count} {a!r}, got {s.count(a)}")
 p.write_text(s.replace(a,b))
def pre(p,s):
 p=ROOT/p;p.write_text(s+p.read_text())
def header(p):
 (ROOT/Path(p).parent/'mikeos-layer-control.h').write_text(ABI)
 if p=='platform/libretro/libretro.c':
  rep(p,'#define _GNU_SOURCE 1 // mremap','#define _GNU_SOURCE 1 // mremap\n#include "mikeos-layer-control.h"')
 else:
  pre(p,'#include "mikeos-layer-control.h"\n')
if kind=='nes':
 p='src/drivers/libretro/libretro.c'
 header(p)
 rep(p,'void retro_run(void)\n{','''extern unsigned mikeos_nes_layers;
void retro_run(void)
{''')
 rep(p,'   FCEUD_UpdateInput();\n   FCEUI_Emulate','''   mikeos_nes_layers=ml_modes(ML_NES,2,0xA);
   FCEUD_UpdateInput();
   FCEUI_Emulate''')
 rep(p,'void retro_unload_game(void)\n{','void retro_unload_game(void)\n{\n   ml_close();')
 p='src/ppu.c'
 rep(p,'static int rendis = 0;','''static int rendis = 0;
unsigned mikeos_nes_layers=0xA;
static uint8_t mikeos_nes_edge_opaque[240][64];
#define M_NES_BG ((mikeos_nes_layers)&3)
#define M_NES_OBJ (((mikeos_nes_layers)>>2)&3)
''')
 rep(p,'unsigned pen=PALRAM[0]&63;','unsigned pen=PALRAM[0]&63;\n        unsigned opaque=0;')
 rep(p,'if (visible && ScreenON && !(rendis&2) && cy<30','if (visible && ScreenON && !(rendis&2) && M_NES_BG==2 && cy<30')
 rep(p,'if(n) pen=PALRAM[(((attr>>shift)&3)*4)+n]&63;','if(n) { pen=PALRAM[(((attr>>shift)&3)*4)+n]&63; opaque=1; }')
 rep(p,'azeez_nes_sides[scanline][right*32+i]=pen;','azeez_nes_sides[scanline][right*32+i]=pen;\n        mikeos_nes_edge_opaque[scanline][right*32+i]=opaque;')
 rep(p,'if (rendis & 2) {/* User asked to not display background data. */','if ((rendis & 2) || M_NES_BG==0) {/* Presentation only. */')
 rep(p,'HDNes_RecordLine(scanline, target, rendis);','HDNes_RecordLine(scanline, target, rendis | (M_NES_BG==0?2:0) | (M_NES_OBJ==0?1:0));')
 rep(p,'FCEU_dwmemset(sprlinebuf, 0x80808080, 256);','FCEU_dwmemset(sprlinebuf, 0x80808080, 264);')
 rep(p,'if (rendis & 1) return;\t/* User asked to not display sprites. */','''if ((rendis & 1) || M_NES_OBJ==0) return;
    if (M_NES_OBJ==2 && getenv("AZEEZ_EXPANDED_VIEWPORT") &&
        scanline>=0 && scanline<240) {
        unsigned x;
        for(x=0;x<7;x++) {
            unsigned pixel=sprlinebuf[256+x];
            if (!(pixel&0x80) && (!(pixel&0x40) ||
                                    !mikeos_nes_edge_opaque[scanline][32+x])) {
                unsigned pen=pixel&0x3f;
                if (PPU[1]&1) pen&=0x30;
                azeez_nes_sides[scanline][32+x]=pen;
            }
        }
    }''')
elif kind=='snes':
 p='libretro/libretro.cpp'
 header(p)
 pre(p,'unsigned mikeos_snes_layers=0x2AA;\nstatic unsigned mikeos_snes_core_mask=0;\n')
 rep(p,'Settings.BG_Forced=disabled_layers;','Settings.BG_Forced=disabled_layers;\n    mikeos_snes_core_mask=disabled_layers;')
 rep(p,'    S9xMainLoop();','''    mikeos_snes_layers=ml_modes(ML_SNES,5,0x2AA);
    unsigned disabled=mikeos_snes_core_mask;
    for (unsigned i=0;i<5;i++) if (ML_MODE(mikeos_snes_layers,i)==ML_OFF) disabled |= 1u<<i;
    Settings.BG_Forced=disabled;
    S9xMainLoop();''')
 rep(p,'void retro_unload_game(void)\n{','void retro_unload_game(void)\n{\n    ml_close();')
 p='gfx.cpp'
 if 'az_snes_bg' in (ROOT/p).read_text():
  rep(p,'uint16 az_snes_canvas[320*240];','extern unsigned mikeos_snes_layers;\nuint16 az_snes_canvas[320*240];')
  rep(p,'if (!(active & (1u<<bg))) continue;', 'if (!(active & (1u<<bg)) || ((mikeos_snes_layers>>(bg*2))&3)!=2) continue;')
elif kind=='pico':
 p='platform/libretro/libretro.c'
 header(p)
 rep(p,'   PicoFrame();','''   unsigned ml_kind = (PicoIn.AHW & PAHW_GG) ? ML_GG :
                         (PicoIn.AHW & PAHW_SMS) ? ML_SMS : ML_GENESIS;
   unsigned ml_state=ml_modes(ml_kind,ml_kind==ML_GENESIS?4:2,ml_kind==ML_GENESIS?0x55:0xA);
   extern unsigned mikeos_sms_layers, mikeos_sms_ext;
   unsigned next_ext=(ml_kind!=ML_GENESIS && ml_control!=0);
   if (mikeos_sms_ext!=next_ext) libretro_update_geometry=true;
   mikeos_sms_ext=next_ext;
   mikeos_sms_layers=ml_state;
   extern unsigned mikeos_pico_kill;
   mikeos_pico_kill=0;
   if (ml_kind==ML_GENESIS) {
       if (ML_MODE(ml_state,0)==ML_OFF) mikeos_pico_kill|=PVD_KILL_A;
       if (ML_MODE(ml_state,1)==ML_OFF) mikeos_pico_kill|=PVD_KILL_B;
       if (ML_MODE(ml_state,2)==ML_OFF) mikeos_pico_kill|=0x10000;
       if (ML_MODE(ml_state,3)==ML_OFF) mikeos_pico_kill|=PVD_KILL_S_LO|PVD_KILL_S_HI;
   } else {
       if (ML_MODE(ml_state,0)==ML_OFF) mikeos_pico_kill|=PVD_KILL_B;
       if (ML_MODE(ml_state,1)==ML_OFF) mikeos_pico_kill|=PVD_KILL_S_LO|PVD_KILL_S_HI;
   }
   PicoFrame();''')
 rep(p,'void retro_unload_game(void)\n{','void retro_unload_game(void)\n{\n   ml_close();')
 for p in ['pico/draw.c','pico/draw2.c','pico/mode4.c']:
  f=ROOT/p;s=f.read_text()
  define='unsigned mikeos_pico_kill;' if p=='pico/draw.c' else 'extern unsigned mikeos_pico_kill;'
  s=define+'\n'+s
  s=re.sub(r'((?:pvid|pv)->debug_p) & (PVD_KILL_[A-Z_]+)',r'(\1 | mikeos_pico_kill) & \2',s)
  f.write_text(s)
 p='pico/draw.c';f=ROOT/p;s=f.read_text()
 s=s.replace('if ((pvid->debug_p | mikeos_pico_kill) & PVD_KILL_A)','if (pvid->debug_p & PVD_KILL_A)')
 start=s.index('static int DrawDisplay(int sh)')
 end=s.index('#ifdef FORCE',start)
 lines=s[start:end].splitlines()
 for i,line in enumerate(lines):
  if line.lstrip().startswith('DrawWindow('): lines[i]=line[:len(line)-len(line.lstrip())]+'if (!(mikeos_pico_kill & 0x10000)) '+line.lstrip()
  elif line.lstrip().startswith('DrawLayer(lflags') and any('layer A low' in x for x in lines[:i]):
    lines[i]=line[:len(line)-len(line.lstrip())]+'if (!(mikeos_pico_kill & PVD_KILL_A)) '+line.lstrip()
  elif line.lstrip().startswith('DrawTilesFromCache(HighCacheA,'):
    lines[i]=line[:len(line)-len(line.lstrip())]+'if (!(mikeos_pico_kill & PVD_KILL_A)) '+line.lstrip()
 panel='\n'.join(lines)+'\n'
 panel=re.sub(r'(if \(!\(mikeos_pico_kill & (?:PVD_KILL_A|0x10000)\)\) )([^;]+;)',r'{ \1\2 }',panel)
 s=s[:start]+panel+s[end:];f.write_text(s)
 p='pico/draw2.c';f=ROOT/p;s=f.read_text()
 s=s.replace('if (!((pvid->debug_p | mikeos_pico_kill) & PVD_KILL_A)) switch','if (!(pvid->debug_p & PVD_KILL_A)) switch')
 s=re.sub(r'(?m)^([ \t]*)(DrawWindowFull\([^;\n]*;)([^\n]*)$',r'\1if (!(mikeos_pico_kill & 0x10000)) { \2 }\3',s)
 s=re.sub(r'(?m)^(\s*)(DrawLayerFull\(0,.*;)$',r'\1if (!(mikeos_pico_kill & PVD_KILL_A)) { \2 }',s)
 s=s.replace('if (HighCache2A[0]) DrawTilesFromCacheF','if (!(mikeos_pico_kill & PVD_KILL_A) && HighCache2A[0]) DrawTilesFromCacheF')
 f.write_text(s)

 p='platform/libretro/libretro.c'
 rep(p,'   ml_close();','   ml_close();\n   mikeos_sms_ext=0;')
 rep(p,'void retro_get_system_av_info(struct retro_system_av_info *info)\n{','''extern unsigned mikeos_sms_ext;
extern unsigned short mikeos_sms_canvas[320*240];
void retro_get_system_av_info(struct retro_system_av_info *info)
{''')
 rep(p,'   info->geometry.aspect_ratio = common_width / vout_height;','''   info->geometry.aspect_ratio = common_width / vout_height;
   if (mikeos_sms_ext) {
       info->geometry.base_width=info->geometry.max_width=320;
       info->geometry.base_height=info->geometry.max_height=240;
       info->geometry.aspect_ratio=4.0f/3.0f;
   }''')
 rep(p,'      video_cb(NULL, vout_width, vout_height, vout_width * 2);','''      if (mikeos_sms_ext) video_cb(NULL,320,240,640);
      else video_cb(NULL, vout_width, vout_height, vout_width * 2);''')
 rep(p,'   video_cb((short *)buff, vout_width, vout_height, vout_width * 2);','''   if (mikeos_sms_ext && vout_width<=320 && vout_height<=240) {
       unsigned y;
       /* Keep original native raster, masks, palette and LCD ghosting exactly.
        * Exterior pixels were captured scanline-by-scanline from VDP data. */
       for(y=0;y<vout_height;y++)
           memcpy(mikeos_sms_canvas+((240-vout_height)/2+y)*320+(320-vout_width)/2,
                  (unsigned short *)buff+y*vout_width,vout_width*2);
       video_cb(mikeos_sms_canvas,320,240,640);
   } else video_cb((short *)buff, vout_width, vout_height, vout_width * 2);''')
 p='pico/mode4.c'
 rep(p,'/* TMS Modes */','''/* MikeOS exterior presentation. Real VDP cells and SAT data only.
 * No changes to VRAM, scroll, sprite collision/overflow or emulation clocks. */
unsigned mikeos_sms_layers=0xA, mikeos_sms_ext;
unsigned short mikeos_sms_canvas[320*240];
static inline unsigned ms_pixel(unsigned pack,int px)
{
    return (((pack>>(7-px))&0x01010101u)*0x10204080u)>>28;
}
static inline unsigned short ms_rgb(unsigned pen)
{
    unsigned t=PicoMem.cram[pen&31];
#if defined(USE_BGR555)
    t=((t&15)<<1)|((t&0xf0)<<2)|((t&0xf00)<<3);
    t|=(t>>4)&0x0421;
#elif defined(USE_BGR565)
    t=((t&15)<<1)|((t&0xf0)<<3)|((t&0xf00)<<4);
    t|=(t>>4)&0x0861;
#else
    t=((t&15)<<12)|((t&0xf0)<<3)|((t&0xf00)>>7);
    t|=(t>>4)&0x0861;
#endif
    return t;
}
static void ms_outer(int y,int raster)
{
    struct PicoVideo *pv=&Pico.video;
    int gg=!!(Pico.m.hardware&PMS_HW_LCD), cy=y+screen_offset;
    int left=gg?80:32,right=gg?240:288,top=gg?48:screen_offset;
    int bottom=gg?192:240-screen_offset;
    unsigned bg=mikeos_sms_layers&3, obj=(mikeos_sms_layers>>2)&3;
    unsigned backdrop=(pv->reg[7]&15)|16;
    unsigned char line[320];
    int x;
    if(cy<0||cy>=240) return;
    if(!(pv->reg[0]&4)) return; /* TMS has no mode-4 exterior. */
    if(!(pv->reg[1]&0x40)) return;
    memset(line,backdrop,sizeof line);
    if(bg==2 && !(pv->debug_p&PVD_KILL_B)) {
        int wide=((pv->reg[0]&6)==6 && (pv->reg[1]&0x18));
        int wrap=wide?256:224, base=wide?((pv->reg[2]&0x0c)<<9)+(0x700>>1):(pv->reg[2]&0x0e)<<9;
        int scroll=(y<16&&(pv->reg[0]&0x40))?0:xscroll;
        int sy=(pv->reg[9]+y)%wrap, sy2=y%wrap;
        int last=-1,lastsy=-1; unsigned code=0,pack=0;
        if(sy<0)sy+=wrap; if(sy2<0)sy2+=wrap;
        /* Native center is copied at presentation; avoid extra decode there. */
        for(x=0;x<320;x++) {
            int sx=x-32, tx=(sx-scroll)&255;
            int yy=(!gg && (pv->reg[0]&0x80) && sx>=192 && sx<256)?sy2:sy;
            if(cy>=top&&cy<bottom&&x>=left&&x<right)continue;
            if((tx>>3)!=last||yy!=lastsy) {
                last=tx>>3;lastsy=yy;
                code=PicoMem.vram[(base+((yy>>3)<<5)+last)&0x1fff];
                unsigned a=((code&0x1ff)<<4)+((yy&7)<<1);
                if(code&0x400)a^=0xe;
                pack=CPU_LE2(*(u32 *)(PicoMem.vram+a));
            }
            int px=tx&7;if(code&0x200)px=7-px;
            line[x]=((code>>7)&0x30)|ms_pixel(pack,px);
        }
    }
    /* Outside the physical framebuffer only use representable hardware sprites,
     * respecting hardware evaluation order, zoom, transparency and BG priority.
     * Never alter the emulated sprite status/collision latch. */
    if(raster && obj==2 && !(pv->debug_p&PVD_KILL_S_LO)) {
        const u8 *sat=(const u8 *)PicoMem.vram+((pv->reg[5]&0x7e)<<7);
        int zoom=sprites_zoom&1, size=(sprites_zoom&2)?16:8;
        int mask=(sprites_zoom&2)?0xfe:0xff;
        int tilebase=(pv->reg[6]&4)<<(13-2-1);
        int count=0, limit=(PicoIn.opt&POPT_DIS_SPRITE_LIM)?32:8;
        unsigned char occupied[320]={0};
        for(int i=0;i<64;i++) {
            int yy=sat[MEM_LE2(i)];
            if(yy==0xd0 && !((pv->reg[0]&6)==6&&(pv->reg[1]&0x18)))break;
            if(yy>=0xe0)yy-=256; yy&=~zoom;
            if(y<yy||y>=yy+(size<<zoom))continue;
            if(count++>=limit)break;
            int sx=32+sat[MEM_LE2(0x80+i*2)]-((pv->reg[0]&8)?8:0);
            unsigned a=tilebase+((sat[MEM_LE2(0x81+i*2)]&mask)<<4)+(((y-yy)>>zoom)<<1);
            unsigned pack=CPU_LE2(*(u32 *)(PicoMem.vram+a));
            for(int px=0;px<(8<<zoom);px++) {
                x=sx+px;
                if(x<0||x>=320||(cy>=top&&cy<bottom&&x>=left&&x<right))continue;
                unsigned pen=ms_pixel(pack,px>>zoom);
                if(pen&&!occupied[x]) {
                    occupied[x]=1;
                    if((line[x]&0x2f)<=0x20)line[x]=16|pen;
                }
            }
        }
    }
    unsigned short *dst=mikeos_sms_canvas+cy*320;
    unsigned short pal[32];
    for(x=0;x<32;x++)pal[x]=ms_rgb(x);
    for(x=0;x<320;x++)
        if(cy<top||cy>=bottom||x<left||x>=right)dst[x]=pal[line[x]&31];
}
static void ms_outer_scanline(int line)
{
    if(!mikeos_sms_ext)return;
    /* Use valid nametable rows in overscan without inventing sprite state. */
    if(line==0) {
        memset(mikeos_sms_canvas,0,sizeof mikeos_sms_canvas);
        int extra=screen_offset>16?16:screen_offset;
        for(int y=-extra;y<0;y++)ms_outer(y,0);
    }
    ms_outer(line,1);
    if(line==239-2*screen_offset) {
        int extra=screen_offset>16?16:screen_offset;
        for(int y=line+1;y<=line+extra;y++)ms_outer(y,0);
    }
}

/* TMS Modes */''')
 rep(p,'  // GG LCD, render only visible part of screen','''  /* Capture actual Mode 4 exterior even when LCD skips the native row. */
  ms_outer_scanline(line);

  // GG LCD, render only visible part of screen''')

elif kind=='gxwide':
 p='libretro/libretro.c'
 header(p)
 pre(p,'unsigned mikeos_gx_layers=0xAA;\n')
 rep(p,'   if (system_hw == SYSTEM_MCD)\n   {\n      system_frame_scd(do_skip);',"""   if ((system_hw & SYSTEM_PBC) == SYSTEM_MD)
      mikeos_gx_layers=ml_modes(ML_GENESIS,4,0xAA);
   else
      mikeos_gx_layers=ml_modes(system_hw==SYSTEM_GG?ML_GG:ML_SMS,2,0xA);
   if (system_hw == SYSTEM_MCD)
   {
      system_frame_scd(do_skip);""")
 rep(p,'void retro_unload_game(void) \n{','void retro_unload_game(void) \n{\n   ml_close();')
 p='core/vdp_render.c'
 rep(p,'static uint8 linebuf[2][0x280];',"""static uint8 linebuf[2][0x280];
extern unsigned mikeos_gx_layers;
#define ML_GX(i) ((mikeos_gx_layers>>(2u*(i)))&3)
#ifdef ALT_RENDERER
#error MikeOS GX layer mask requires the audited two-buffer renderer
#endif
static void mikeos_gx_clip(uint8 *buf, int left, int right, unsigned mode, int edge, int size)
{
    if (left<0) left=0;
    if (right>size) right=size;
    if (left>=right || mode==2) return;
    if (mode==0) { memset(buf+left,0,right-left); return; }
    if (left<edge) {
        int end=right<edge?right:edge;
        if (end>left) memset(buf+left,0,end-left);
    }
    if (right>size-edge) {
        int start=left>size-edge?left:size-edge;
        if (right>start) memset(buf+start,0,right-start);
    }
}
static void mikeos_gx_bg_masks(int a,int w)
{
    const int size=bitmap.viewport.w, edge=config.h40_extra_columns*4;
    if ((mikeos_gx_layers&0xff)==0xAA) return;
    if (size<=0 || size>0x240 || edge<0 || 2*edge>size) return;
    mikeos_gx_clip(&linebuf[0][0x20],0,size,ML_GX(1),edge,size);
    if (a)
        mikeos_gx_clip(&linebuf[1][0x20],clip[0].left*16,clip[0].right*16,ML_GX(0),edge,size);
    if (w)
        mikeos_gx_clip(&linebuf[1][0x20],a?clip[1].left*16:0,a?clip[1].right*16:size,ML_GX(2),edge,size);
}
""")
 f=ROOT/p;s=f.read_text()
 a=s.index('static void mikeos_gx_clip(');b=s.index('/* Sprite limit flag */',a)
 helpers=s[a:b];s=s[:a]+s[b:];i=s.index('/* Mode 5 */\n#ifndef ALT_RENDERER')
 s=s[:i]+helpers+s[i:];f.write_text(s)
 target='  /* Merge background layers */\n  merge(&linebuf[1][0x20], &linebuf[0][0x20], &linebuf[0][0x20], lut[(reg[12] & 0x08) >> 2], bitmap.viewport.w);'
 rep(p,target,'  mikeos_gx_bg_masks(a,w);\n'+target,5)
 rep(p,'    /* Render sprite layer */\n    render_obj(line & 1);',"""    int mode5=(reg[1]&4) && ((system_hw & SYSTEM_PBC)==SYSTEM_MD);
    unsigned sm=ML_GX(mode5?3:1);
    int size=bitmap.viewport.w;
    int edge=mode5?config.h40_extra_columns*4:0;
    uint8 saved_bg[0x240];
    int hide_obj=(sm==0)||(sm==1 && edge>0);
    if (!mode5 && ML_GX(0)==0 && size>0 && size<=sizeof(saved_bg))
        memset(&linebuf[0][0x20],0,size);
    if (hide_obj && size>0 && size<=sizeof(saved_bg))
        memcpy(saved_bg,&linebuf[0][0x20],size);
    else
        hide_obj=0;
    render_obj(line & 1);
    if (hide_obj) {
        if (mode5 && (reg[12]&0x08)) {
            for(int x=0;x<size;x++) saved_bg[x]=lut[4][saved_bg[x]<<8];
        }
        if (sm==0)
            memcpy(&linebuf[0][0x20],saved_bg,size);
        else if (edge>0 && 2*edge<=size) {
            memcpy(&linebuf[0][0x20],saved_bg,edge);
            memcpy(&linebuf[0][0x20+size-edge],saved_bg+size-edge,edge);
        }
    }""")
else:raise RuntimeError(kind)
