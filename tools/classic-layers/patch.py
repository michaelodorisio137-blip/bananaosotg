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
   unsigned ml_state=ml_modes(ml_kind,ml_kind==ML_GENESIS?4:2,0x55);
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
 s=re.sub(r'(?m)^([ \t]*)(DrawWindowFull\([^;\n]*;)([^\n]*)
 s=re.sub(r'(?m)^(\s*)(DrawLayerFull\(0,.*;)$',r'\1if (!(mikeos_pico_kill & PVD_KILL_A)) { \2 }',s)
 s=s.replace('if (HighCache2A[0]) DrawTilesFromCacheF','if (!(mikeos_pico_kill & PVD_KILL_A) && HighCache2A[0]) DrawTilesFromCacheF')
 f.write_text(s)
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
,r'\1if (!(mikeos_pico_kill & 0x10000)) { \2 }\3',s)
 s=re.sub(r'(?m)^(\s*)(DrawLayerFull\(0,.*;)$',r'\1if (!(mikeos_pico_kill & PVD_KILL_A)) { \2 }',s)
 s=s.replace('if (HighCache2A[0]) DrawTilesFromCacheF','if (!(mikeos_pico_kill & PVD_KILL_A) && HighCache2A[0]) DrawTilesFromCacheF')
 f.write_text(s)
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
