#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mario-world.h"
static struct GBA g;
static uint8_t rom[0x400000],e[0x40000],i[0x8000],v[0x18000];
static void u16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void u32(uint8_t*p,unsigned n){u16(p,n);u16(p+2,n>>16);}
static unsigned id(int x,int y){return (x*7+y*13)%111;}
static uint16_t word(int x,int y){return 1+id(x/2,y/2)*4+(y&1)*2+(x&1);}
static void prepare(int cx,int cy,int delta){
 u16(i+0x1168,cx+delta);u16(i+0x116a,cy+512+delta);
 g.memory.io[8]=cx;g.memory.io[9]=cy&511;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
  unsigned xx=x&63,yy=y&31;
  u16(v+0xf000+((xx/32)*0x800)+2*((yy&31)*32+(xx&31)),word(x,y));
 }
}
int main(void){
 memset(&g,0,sizeof g);g.memory.rom=(void*)rom;g.memory.romSize=sizeof rom;g.memory.wram=(void*)e;g.memory.iwram=(void*)i;g.video.vram=(void*)v;
 memcpy(rom+0xac,"AMAE",4);u32(rom+0x3400e0,0x083bbd94);u32(rom+0x3400e4,0x083bc28c);
 for(unsigned j=0;j<111;j++)for(unsigned q=0;q<4;q++)u16(rom+0x3bbd94+8*j+2*q,1+j*4+q);
 for(int y=0;y<32;y++)for(int x=0;x<16;x++)u16(e+0x400+2*(y*16+x),id(x,y));
 memset(v,0x11,0x8000);g.memory.io[0]=0x1f00;g.memory.io[4]=0x5e01;u16(i+0x1160,1280);
 prepare(4,80,2);assert(!maPrepare(&g));prepare(5,81,2);assert(!maPrepare(&g));prepare(6,82,2);assert(maPrepare(&g));assert(maActive&&maCamX==6&&maCamY==82&&maLayerMask==15);
 assert(maIndex(0,12,12,6,82)==-1);assert(maIndex(0,-40,0,6,82)==0);assert(maIndex(0,-4,0,6,82)==1);assert(maIndex(1,-40,0,0,0)==0);assert(maIndex(2,245,0,0,0)==-1);assert(maIndex(3,-1,0,0,0)==0);
 prepare(6,82,12);assert(!maPrepare(&g));prepare(6,82,2);assert(!maPrepare(&g));prepare(6,82,2);assert(!maPrepare(&g));prepare(6,82,2);assert(maPrepare(&g));
 unsigned x=8,y=16;u16(v+0xf000+2*(y*32+x),0x7777);assert(!maPrepare(&g));
 puts("SMA1 verified room map, camera latch, bounds, native center, HUD mask, invalid map rejection");
}
