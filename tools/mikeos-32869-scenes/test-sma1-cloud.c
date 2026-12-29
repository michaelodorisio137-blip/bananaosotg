/* Synthetic fixture only. Proof of AMAE BG2 finite authored parallax
 * source, exact hardware scroll, native map and bounds. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mario-world.h"
static struct GBA g;
static uint8_t rom[0x400000],e[0x40000],i[0x8000],v[0x18000];
static void p16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void p32(uint8_t*p,unsigned n){p16(p,n);p16(p+2,n>>16);}
static uint16_t word(int x,int y){return 1+4*e[0x2100+(y/2)*16+x/2]+(y&1)*2+(x&1);}
int main(void){
 g.memory.rom=(void*)rom;g.memory.romSize=sizeof rom;g.memory.wram=(void*)e;g.memory.iwram=(void*)i;g.video.vram=(void*)v;
 maOwner=&g;
 g.memory.io[0]=0x400;g.memory.io[6]=0x5a03;
 p32(rom+0x3bee78,0x083beca0);
 for(unsigned id=0;id<22;id++)for(unsigned q=0;q<4;q++)p16(rom+0x3beca0+8*id+2*q,1+4*id+q);
 for(unsigned y=0;y<96;y++)for(unsigned x=0;x<16;x++)e[0x2100+y*16+x]=(x+3*y)%22;
 memset(v,0x55,0x2000);
 const int cx=0,cy=276;
 p16(i+0x1170,cx);p16(i+0x1172,cy);g.memory.io[12]=cx;g.memory.io[13]=cy&255;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=0;x<30;x++)
  p16(v+0xd000+2*((y&31)*32+x),word(x,y));
 assert(ma1CloudPrepare(&g));
 assert(ma1CloudIndex(-40,0,0,20)==0);
 assert(ma1CloudIndex(255,0,0,20)==5);
 assert(ma1CloudIndex(256,0,0,20)==0);
 assert(ma1CloudIndex(120,-40,0,20)==5);
 assert(ma1CloudIndex(120,199,0,20)==5);
 assert(ma1CloudIndex(120,199,0,21)==-1);
 const unsigned idx=0xd000+2*((cy/8&31)*32);
 v[idx]^=1;assert(!ma1CloudPrepare(&g));v[idx]^=1;
 rom[0x3bee78]^=1;assert(!ma1CloudPrepare(&g));rom[0x3bee78]^=1;
 assert(ma1CloudPrepare(&g));
 /* Invalid extra-source cell (outside original LCD proof) must decline
  * entire candidate rather than showing arbitrary VRAM. */
 e[0x2100+((cy-40)/16)*16]=255;assert(!ma1CloudPrepare(&g));
 puts("SMA1 finite cloud source: exact native map, authored top/bottom, no wrap, bad proof fails");
}
