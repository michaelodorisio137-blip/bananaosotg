#!/usr/bin/env python3
"""Extend only Genesis Plus GX Wide's actual Sega 8-bit draw surface. Apply to
the corresponding source tar from verified MikeOS 28.9; leave MD unchanged."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def read(p): return (root/p).read_bytes().decode()
def write(p,s): (root/p).write_bytes(s.encode())
def edit(p,a,b,n=1):
 s=read(p)
 # Preserve CRLF in the upstream VDP control header/source.
 if '\r\n' in s: a=a.replace('\n','\r\n'); b=b.replace('\n','\r\n')
 if s.count(a)!=n: raise SystemExit(f'{p}: expected {n} occurrences of {a[:85]!r}, got {s.count(a)}')
 write(p,s.replace(a,b))
p='libretro/libretro.c'
edit(p,'unsigned mikeos_gx_layers=0xAA;','unsigned mikeos_gx_layers=0xAA;\nunsigned mikeos_gx_s8_expanded;')
edit(p,'   if ((system_hw == SYSTEM_GG) && !config.gg_extra)\n      bitmap.viewport.x', '''   if (mikeos_gx_s8_expanded)
   {
      /* 256 hardware pixels centered in 320; LCD is centered within them. */
      bitmap.viewport.x = 32;
      bitmap.viewport.y = (240 - bitmap.viewport.h) / 2;
      bmdoffset = vwoffset = 0;
      vwidth = 320;
      vheight = 240;
      vaspect_ratio = 4.0 / 3.0;
      return ((ow != vwidth) || (oh != vheight) || (oar != vaspect_ratio));
   }
   if ((system_hw == SYSTEM_GG) && !config.gg_extra)
      bitmap.viewport.x''')
edit(p,'   info->geometry.aspect_ratio  = vaspect_ratio;', '''   if (mikeos_gx_s8_expanded) {
      info->geometry.base_width = info->geometry.max_width = 320;
      info->geometry.base_height = info->geometry.max_height = 240;
   }
   info->geometry.aspect_ratio  = vaspect_ratio;''')
edit(p,'   system_hw       = 0;\n   g_rom_data', '   system_hw       = 0;\n   mikeos_gx_s8_expanded = 0;\n   g_rom_data')
edit(p,'   audio_init(sound_frequency, 0);\n   system_init();\n   system_reset();', '''   /* Negotiate fixed geometry before the frontend's first AV query. A missing
    * optional menu layer session must not turn off the native canvas. */
   {
      const char *expanded=getenv("AZEEZ_EXPANDED_VIEWPORT");
      mikeos_gx_s8_expanded=(expanded && !strcmp(expanded,"1") &&
         (system_hw==SYSTEM_SMS || system_hw==SYSTEM_SMS2 || system_hw==SYSTEM_MARKIII ||
          system_hw==SYSTEM_GG || system_hw==SYSTEM_GGMS));
   }
   audio_init(sound_frequency, 0);
   system_init();
   system_reset();''')
edit(p,'   ml_close();\n\t/* Clear disk interface */','   ml_close();\n   mikeos_gx_s8_expanded=0;\n\t/* Clear disk interface */')
edit(p,'mikeos_gx_layers=ml_modes(system_hw==SYSTEM_GG?ML_GG:ML_SMS,2,0xA);','mikeos_gx_layers=ml_modes((system_hw==SYSTEM_GG || system_hw==SYSTEM_GGMS)?ML_GG:ML_SMS,2,0xA);')
# The new flag is declared in individual units, not a cross-project/global
# define; this preserves standalone upstream's other targets.
p='core/vdp_ctrl.c'
s=read(p)
# Add extern after shared.h, the existing C file may use CRLF.
assert s.count('#include "shared.h"')==1
edit(p,'#include "shared.h"','#include "shared.h"\nextern unsigned mikeos_gx_s8_expanded;')
edit(p,'  /* default overscan area */\n  if ((system_hw == SYSTEM_GG) && !config.gg_extra)', '''  /* default overscan area */
  if (mikeos_gx_s8_expanded)
  {
    bitmap.viewport.x = 32;
    bitmap.viewport.y = (240-bitmap.viewport.h)/2;
  }
  else if ((system_hw == SYSTEM_GG) && !config.gg_extra)''')
p='core/system.c'
edit(p,'#include "shared.h"','#include "shared.h"\nextern unsigned mikeos_gx_s8_expanded;')
edit(p,'      /* update vertical overscan */\n      if (config.overscan & 1)', '''      /* Keep the active rows fixed and centered in 240p for Sega 8-bit.
       * Physical TV overscan remains the VDP backdrop, not synthetic imagery. */
      if (mikeos_gx_s8_expanded)
      {
        bitmap.viewport.y = (240 - bitmap.viewport.h) / 2;
        bitmap.viewport.x = 32;
      }
      else if (config.overscan & 1)''')
p='core/vdp_render.c'
edit(p,'extern unsigned mikeos_gx_layers;','extern unsigned mikeos_gx_layers, mikeos_gx_s8_expanded;')
edit(p,'  if ((system_hw == SYSTEM_GG) && !config.gg_extra && (v_counter < bitmap.viewport.h))','  if ((system_hw == SYSTEM_GG) && !config.gg_extra && !mikeos_gx_s8_expanded && (v_counter < bitmap.viewport.h))',2)
# Mode 4 genuine name-table extension. Read the same row and cache as
# render_bg_m4, but only the side pixels; do not change center/collision.
edit(p,'static void mikeos_gx_clip(uint8 *buf', '''static void mikeos_s8_bg_edges(int line)
{
    uint16 nt_mask = ~0x3C00 ^ (reg[2] << 10);
    const int wide=bitmap.viewport.h>192;
    const int scroll=((reg[0]&0x40)&&line<16)?0:reg[8];
    if(system_hw>SYSTEM_SMS) nt_mask|=0x400;
    for(int side=0;side<2;side++) {
        const int x0=side?256:-32, x1=side?288:0;
        for(int x=x0;x<x1;) {
            int yy=(line+((side && (reg[0]&0x80))?0:vscroll))%(wide?256:224);
            if(yy<0)yy+=wide?256:224;
            uint16 *nt=(uint16 *)&vram[wide?((0x3700&nt_mask)+((yy>>3)<<6)):
                                    ((0x3800+((yy>>3)<<6))&nt_mask)];
            unsigned tx=(x-scroll)&255;
            unsigned attr=nt[tx>>3];
#ifdef MSB_FIRST
            attr=((attr&255)<<8)|((attr>>8)&255);
#endif
            const uint8 *src=&bg_pattern_cache[((attr&0x7ff)<<6)|((yy&7)<<3)];
            unsigned pal=(attr>>6)&0x30;
            /* atex_table's two bits are priority+palette in the cached format. */
            pal=atex_table[(attr>>11)&3]&255;
            int n=8-(tx&7);if(x+n>x1)n=x1-x;
            for(int i=0;i<n;i++)
                linebuf[0][0x20+x+i]=src[(tx&7)+i]|pal;
            x+=n;
        }
    }
}

static void mikeos_s8_clip_lcd(uint8 *out,const uint8 *src,int line)
{
    if(system_hw!=SYSTEM_GG)return;
    int y=line-(bitmap.viewport.h-144)/2;
    if(y<0||y>=144) {
        if(src)memcpy(out,src,256);else memset(out,0x40,256);
    } else {
        if(src) {memcpy(out,src,48);memcpy(out+208,src+208,48);}
        else {memset(out,0x40,48);memset(out+208,0x40,48);}
    }
}

static void mikeos_gx_clip(uint8 *buf''')
# Draw only genuinely representable sprite fragments beyond x=0..255;
# retain the exact original sprite loop and status latch untouched.
edit(p,'    /* X position shift */\n    xpos -= (reg[0] & 0x08);\n\n    if (xpos < 0)', '''    /* X position shift */
    xpos -= (reg[0] & 0x08);

    /* Read cached real sprite bits beyond physical SMS VDP width, without
     * altering collision flags, sprite limits or the native raster. */
    if(mikeos_gx_s8_expanded && ML_GX(1)==2 && (xpos<0 || xpos+width>256)) {
      for(int px=0;px<width;px++) {
        int x=xpos+px;
        if(x>=0 && x<256)continue;
        if(x< -32 || x>=288)continue;
        uint8 ink=src[width>8?px/2:px]&15;
        uint8 *d=&linebuf[0][0x20+x];
        if(ink)*d=lut[5][((*d)<<8)|ink];
      }
    }

    if (xpos < 0)''')
# Keep original MD branch and original no-expanded 8-bit branch unchanged.
edit(p,'    int hide_obj=(sm==0)||(sm==1 && edge>0);\n    if (!mode5 && ML_GX(0)==0 && size>0 && size<=sizeof(saved_bg))', '''    int s8=(mikeos_gx_s8_expanded && !mode5 && size==256);
    int hide_obj=(sm==0)||(sm==1 && (edge>0 || (s8 && system_hw==SYSTEM_GG)));
    if(s8) {
        memset(linebuf[0],0x40,32);
        memset(&linebuf[0][0x120],0x40,32);
        if(ML_GX(0)==2 && render_bg==render_bg_m4)
            mikeos_s8_bg_edges(line);
        if(ML_GX(0)==1) mikeos_s8_clip_lcd(&linebuf[0][0x20],0,line);
    }
    if (!mode5 && ML_GX(0)==0 && size>0 && size<=sizeof(saved_bg))''')
edit(p,'        else if (edge>0 && 2*edge<=size) {\n            memcpy(&linebuf[0][0x20],saved_bg,edge);','''        else if (s8) mikeos_s8_clip_lcd(&linebuf[0][0x20],saved_bg,line);
        else if (edge>0 && 2*edge<=size) {
            memcpy(&linebuf[0][0x20],saved_bg,edge);''')
edit(p,'    /* Horizontal borders */\n    if (bitmap.viewport.x > 0)','    /* Horizontal borders */\n    if (bitmap.viewport.x > 0 && !s8)')
edit(p,'  if (config.ntsc)\n  {\n    if (reg[12] & 0x01)','  if (config.ntsc && !mikeos_gx_s8_expanded)\n  {\n    if (reg[12] & 0x01)')
edit(p,'    else if (config.h40_extra_columns && (config.h40_extra_columns_alpha < 100))','    else if (!mikeos_gx_s8_expanded && config.h40_extra_columns && (config.h40_extra_columns_alpha < 100))')
print("GX Wide: fixed 320x240 Sega 8-bit preview, exact center, real Mode 4 side fragments; Genesis unchanged.")
