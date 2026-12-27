#ifndef MIKEOS_KLONOA_WORLD_H
#define MIKEOS_KLONOA_WORLD_H
/* Klonoa Empire of Dreams read-only foreground (BG2) adapter.
 * Matching decomp: Dream-Atelier/kl-eod-decomp src/engine.c,
 * InitLevelBG, ScrollBGLayer, ScrollBGColumnLoad; variables.h and
 * ldscript.in.txt. Independent testyourmine/kleod src/vision.c confirms
 * 32x32 streamed 8-bit affine map, state/room bounds/live pointers.
 * No retail assets included, no guest writes. DCT is a different
 * descriptor format; do not apply EOD runtime assumptions to it. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef struct {struct GBA*g;unsigned map,w,h,tiles,ch,sc;int cx,cy,left,top,right,bottom;} AZKlWorld;
static AZKlWorld azKl;
static uint16_t kl16(const uint8_t*p){return p[0]|(unsigned)p[1]<<8;}
static uint32_t kl32(const uint8_t*p){return kl16(p)|(uint32_t)kl16(p+2)<<16;}
static bool klBound(size_t n,unsigned o,size_t z){return o<=n&&z<=n-o;}
static bool klPtr(unsigned a,unsigned base,size_t n,size_t z,unsigned*out){
 if(a<base||!klBound(n,a-base,z))return false;*out=a-base;return true;
}
static int klQ8(unsigned low,unsigned high){unsigned u=low|((high&0xfff)<<16);return (int32_t)(u<<4)>>4;}
void azKlonoaReset(void){memset(&azKl,0,sizeof azKl);}
bool azKlonoaActive(void){return azKl.g!=NULL;}
bool azKlonoaPrepare(struct GBA*g){
 azKlonoaReset();
 if(!g||!g->memory.rom||g->memory.romSize<0xc0||!g->memory.iwram||!g->memory.wram||!g->video.vram)return false;
 const uint8_t*r=(const uint8_t*)g->memory.rom,*i=(const uint8_t*)g->memory.iwram,*e=(const uint8_t*)g->memory.wram,*v=(const uint8_t*)g->video.vram;
 /* AKL is the original EOD header family; sequel is not accepted. */
 if(memcmp(r+0xac,"AKL",3))return false;
 const uint16_t*io=g->memory.io;unsigned bc=io[6];
 /* Ordinary modes 1/identity-affine BG2. Size=1: 256x256 ring,
  * affine map wrap enabled. Mosaic bit is normally on, but decline
  * periods of nontrivial mosaic (game transitions). */
 if((io[0]&0x487)!=0x401||(bc&0xe000)!=0x6000||(bc&0x40&&io[0x26]&0xff))return false;
 if(io[0x10]!=0x100||io[0x11]||io[0x12]||io[0x13]!=0x100)return false;
 unsigned level=i[0x4c2c],world=i[0x4c2d],room=i[0x4c2e];
 if(level<1||level>7||world<1||world>6||room<1||room>5)return false;
 const uint8_t*b=i+0x3430+2*0x1c;
 unsigned w=kl16(b+0x10),h=kl16(b+0x12),tiles=kl16(b+0x16),map,src;
 unsigned ch=((bc>>2)&3)*0x4000,sc=((bc>>8)&31)*2048;
 if(w<30||h<20||w>2048||h>2048||!tiles||tiles>256||b[0x18]!=64||
    kl32(b)!=0x06000000+ch||kl32(b+4)!=0x06000000+sc||
    !klBound(0x10000,ch,64u*tiles)||!klBound(0x10000,sc,1024)||
    !klPtr(kl32(i+0x4790+2*8+4),0x02000000,0x40000,w*h,&map)||
    !klPtr(kl32(i+0x4790+2*8),0x02000000,0x40000,64u*tiles,&src))return false;
 /* Active room geometry from gScrollBounds; maps can contain multiple
  * independent rooms/sections. Do not expose a different room from the
  * atlas just because it resides in adjacent memory. */
 int cx=kl16(b+8),cy=kl16(b+10);
 int left=kl16(i+0x5468),top=kl16(i+0x546a),right=kl16(i+0x546c),bottom=kl16(i+0x546e);
 if(left>=right||top>=bottom||right>(int)w*8||bottom>(int)h*8||
    cx<left||cy<top||cx+240>right||cy+160>bottom)return false;
 if(klQ8(io[0x14],io[0x15])!=cx*256||klQ8(io[0x16],io[0x17])!=cy*256)return false;
 unsigned distinct=0;uint8_t first=e[map+(cy/8)*w+cx/8];
 /* Compare every visible native map byte against the streamed ring. */
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
  unsigned t=e[map+y*w+x];
  if(t>=tiles||t!=v[sc+(y&31)*32+(x&31)])return false;
  distinct+=t!=first;
 }
 if(distinct<16)return false;
 azKl=(AZKlWorld){g,map,w,h,tiles,ch,sc,cx,cy,left,top,right,bottom};return true;
}
/* u, vcoord are the compositor's unwrapped Q8 affine coordinates.
 * Only use provider when live affine state agrees with the actual
 * world camera: per-line effects automatically decline. */
int azKlonoaAffineIndex(int x,int y,int u,int vcoord){
 if(!azKl.g)return -1;
 int wx=azKl.cx+x,wy=azKl.cy+y;
 if(u!=wx*256||vcoord!=wy*256)return -1;
 if(wx<azKl.left||wy<azKl.top||wx>=azKl.right||wy>=azKl.bottom)return 0;
 const uint8_t*e=(const uint8_t*)azKl.g->memory.wram,*v=(const uint8_t*)azKl.g->video.vram;
 unsigned t=e[azKl.map+wy/8*azKl.w+wx/8];
 if(t>=azKl.tiles)return -1;
 return v[azKl.ch+64*t+(wy&7)*8+(wx&7)];
}
#endif
