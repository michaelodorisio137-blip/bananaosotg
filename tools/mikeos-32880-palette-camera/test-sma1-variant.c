/* Synthetic-only actual horizontal paged-room provider tests. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mario-world.h"
static struct GBA g;
static uint8_t rom[0x400000],e[0x40000],i[0x8000],v[0x18000];
static void p16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void p32(uint8_t*p,unsigned n){p16(p,n);p16(p+2,n>>16);}
static const unsigned pages[3]={11,6,4},bases[3]={0x3bbd94,0x3bca74,0x3beca0},offset[3]={0xf000,0xe000,0xd000};
static unsigned id(unsigned bg,int x,int y){return (x/2+(y/2)*3+bg*5)%20;}
static unsigned word(unsigned bg,int x,int y){return 1+4*id(bg,x,y)+(y&1)*2+(x&1);}
static void layer(unsigned bg,int cx,int cy){
 p16(i+0x1168+4*bg,cx);p16(i+0x116a+4*bg,cy);g.memory.io[8+2*bg]=cx&511;g.memory.io[9+2*bg]=cy&255;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++)
  p16(v+offset[bg]+((x%64)/32)*0x800+2*((y%32)*32+x%32),word(bg,x,y));
}
int main(void){
 g.memory.rom=(void*)rom;g.memory.romSize=sizeof rom;g.memory.wram=(void*)e;g.memory.iwram=(void*)i;g.video.vram=(void*)v;
 memcpy(rom+0xac,"AMAE",4);p32(rom+0x3400e0,0x083bbd94);p32(rom+0x3400e4,0x083bc28c);p32(rom+0x3400e8,0x083bc404);
 p32(rom+0x3bec64,0x083bca74);p32(rom+0x3bee78,0x083beca0);
 g.memory.io[0]=0x700;g.memory.io[4]=0x5e01;g.memory.io[5]=0x5c02;g.memory.io[6]=0x5a03;
 for(unsigned bg=0;bg<3;bg++){
  for(unsigned k=0;k<20;k++)for(unsigned q=0;q<4;q++)p16(rom+bases[bg]+k*8+2*q,1+k*4+q);
  for(int y=0;y<30;y+=2)for(int x=0;x<(int)pages[bg]*32;x+=2){
   unsigned idx=(x/32)*240+(y/2)*16+(x/2%16);
   if(bg==0)p16(e+2*idx,id(bg,x,y));else e[(bg==1?0x1600:0x2100)+idx]=id(bg,x,y);
  }
 }
 memset(v,0x55,0x2000);
 p16(i+0x19ec,1);p16(i+0x1160,5*256);
 layer(0,264,64);layer(1,132,64);layer(2,66,64);
 assert(maPrepare(&g));assert(ma1Horizontal&&maNativeY()==64&&ma1PlaneMask==7);
 for(unsigned bg=0;bg<3;bg++){
  assert(maIndex(bg,120,0,ma1Room[bg].cx,64)==-1);
  assert(maIndex(bg,-40,0,ma1Room[bg].cx,64)==5);
  assert(maIndex(bg,279,0,ma1Room[bg].cx,64)==5);
  assert(maIndex(bg,120,-64,ma1Room[bg].cx,64)==5);
  assert(maIndex(bg,120,175,ma1Room[bg].cx,64)==5);
  assert(maIndex(bg,120,176,ma1Room[bg].cx,64)==0);
 }
 /* Losing a life must not disable expansion. */
 p16(i+0x1160,4*256);rom[0xaf]='P';rom[0xbc]=1;assert(maPrepare(&g));assert(maNativeY()==64);
 /* Move across native hardware scroll wrap, retain distinct authored pages. */
 layer(0,520,64);layer(1,260,64);layer(2,130,64);assert(maPrepare(&g));assert(maNativeY()==64);
 /* Both heart variants are actually observed; unsupported sprite rejected. */
 maHudSma1=true;maPresentationMask=31;int dx,dy;
 assert(maSma1HudShift(0,8,0x4000,0x1082,&dx,&dy)&&dx==0&&dy==-64);
 assert(maSma1HudShift(0,8,0x4000,0x2080,&dx,&dy)&&dy==-64);
 assert(!maSma1HudShift(0,8,0x4000,0x3080,&dx,&dy));
 v[0xd000+2*((64/8)*32+(130/8))]^=1;assert(maPrepare(&g)&&maActive&&maNativeY()==64&&ma1PlaneMask==7);
 puts("SMA1 horizontal actual paged maps: all layers, lives, authored frame origin, camera wrap, HUD variants, stream-delay stability");
}
