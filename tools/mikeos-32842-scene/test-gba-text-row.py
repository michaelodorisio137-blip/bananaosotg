#!/usr/bin/env python3
"""Build an exact scalar-vs-cached exterior sampler fixture from production code.
Usage: test-gba-text-row.py BEFORE_VIDEO_SOFTWARE_C AFTER_VIDEO_SOFTWARE_C OUT_C"""
from pathlib import Path
import sys
old,new=map(lambda p:Path(p).read_text(),sys.argv[1:3])
helpers=old[old.index('static inline int azMin('):old.index('static void azAffineEdgeRise(')]
def sample(s,begin):
    return s[s.index(begin):s.index('unsigned azGbaExtendedLayers=31u;')]
scalar=sample(old,'static inline bool azSampleBg(').replace('azSampleBg(', 'azScalarBg(',1)
fast=sample(new,'struct azTextRowCache {').replace('azSampleBg(', 'azCachedBg(',1)
h=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <mgba/internal/gba/renderers/video-software.h>
static int azGbaAffineFilter;
static int azSwAffineRise[4][4];
static int provider;
static unsigned mask;
static int azDkcWorldLayer(void){return provider;}
static unsigned azSceneHudMask(void){return mask;}
static int azDkcWorldIndex(int x,int y){
   /* Include transparent, indexed, and unavailable provider locations. */
   unsigned n=(unsigned)(x*7+y*11);
   return n%9==0?-1:n%256;
}
'''
f=r'''
static uint32_t seed=0x23741;
static unsigned rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
 static struct GBAVideoSoftwareRenderer r;
 static uint16_t vram[0x18000/2];
 r.d.vram=vram;
 for(unsigned i=0;i<512;i++)r.normalPalette[i]=(mColor)(rnd()&M_COLOR_WHITE);
 uint64_t checks=0,visible=0;
 for(int it=0;it<1600;it++){
  for(unsigned i=0;i<sizeof(vram)/2;i++)vram[i]=(uint16_t)rnd();
  const int mode=it%6;
  unsigned i=(mode==1)?it%3:mode>=2?2:it%4;
  struct GBAVideoSoftwareBackground*b=&r.bg[i];memset(b,0,sizeof *b);
  b->index=i;b->charBase=(rnd()%4)*16384;b->screenBase=(rnd()%32)*2048;
  b->mosaic=it&1;b->multipalette=(it>>1)&1;b->size=(it>>2)&3;
  b->x=(it%5==0)?0:rnd()&511;b->y=(it%5==0)?0:rnd()&511;
  b->offsetX=(it%7==0)?0:(int)(rnd()%171)-85;b->offsetY=(it%7==0)?0:(int)(rnd()%171)-85;
  b->overflow=it&1;b->sx=(int)(rnd()%65536)-32768;b->sy=(int)(rnd()%65536)-32768;
  b->dx=(int)(rnd()%512)-128;b->dy=(int)(rnd()%512)-128;b->dmx=(int)(rnd()%32)-16;b->dmy=(int)(rnd()%512)-128;
  memset(azSwAffineRise,0,sizeof azSwAffineRise);if(it%4==0)azSwAffineRise[i][it%4]=3;
  r.mosaic=(GBAMosaicControl)rnd();r.dispcnt=(GBARegisterDISPCNT)rnd();
  provider=(it%3==0)?i:-1;mask=(it%3==1)?1u<<i:0;
  azGbaAffineFilter=(it>>4)&1;
  for(int y=-40;y<200;y+=17){
   struct azTextRowCache cache={-1,0,0};
   int live=y<0?0:y>=160?159:y;
   for(int x=-40;x<280;x++){
    mColor a=0,bv=0;
    bool p=azScalarBg(&r,b,mode,x,y,live,&a);
    bool q=azCachedBg(&r,b,mode,x,y,live,&bv,&cache,provider,mask);
    assert(p==q);if(p){assert(a==bv);visible++;}
    checks++;
   }
  }
 }
 printf("PASS %llu 4/8bpp, size, mosaic, flip, HUD, provider and affine/bitmap sampler comparisons (%llu visible)\n",(unsigned long long)checks,(unsigned long long)visible);
}
'''
Path(sys.argv[3]).write_text(h+helpers+scalar+fast+f)
