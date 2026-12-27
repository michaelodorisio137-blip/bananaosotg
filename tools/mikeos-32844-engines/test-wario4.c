#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#include "wario4-world.h"
static void u16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void u32(uint8_t*p,unsigned n){u16(p,n);u16(p+2,n>>16);}
static unsigned hash(const uint8_t*p,size_t n){unsigned h=2166136261;while(n--)h=(h^*p++)*16777619u;return h;}
static struct GBA g;
int main(void){
 g.memory.romSize=0x500000;g.memory.rom=calloc(1,g.memory.romSize);g.memory.wram=calloc(1,0x40000);g.memory.iwram=calloc(1,0x8000);g.video.vram=calloc(1,0x18000);
 uint8_t*r=(uint8_t*)g.memory.rom,*e=(uint8_t*)g.memory.wram,*i=(uint8_t*)g.memory.iwram,*v=(uint8_t*)g.video.vram;
 assert(r&&e&&i&&v);
 memcpy(r+0xac,"AWAE",4);i[0x74]=1;i[0x76]=0x10;
 const unsigned room=0x400000,table=0x410000,w=50,h=35,map=0x10000;
 u32(r+0x3f2298+36+0x14,0x08000000+table);u32(i+0x80,0x08000000+room);r[room]=w;r[room+1]=h;
 u32(i+0x5c,0x02000000+map);u16(i+0x60,w);u16(i+0x62,h);
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)u16(e+map+2*(y*w+x),(x*7+y*11+x*y)%127+1);
 for(unsigned t=0;t<128;t++)for(unsigned q=0;q<4;q++){
 unsigned word=(t*4+q)|((t%4)<<10)|((t%15)<<12);u16(r+table+8*t+2*q,word);
 for(unsigned p=0;p<32;p++)v[(t*4+q)*32+p]=(p%15+1)*0x11;
 }
 g.memory.io[0]=0x0200;g.memory.io[5]=0xe000|0x1100; // screenbase17, 64x64
 unsigned bc=g.memory.io[5]; // 0xf100 -> screenbase17
 // world camera offset beyond one hardware wrap, and vertical nonzero
 int cx=526,cy=190;g.memory.io[10]=cx&511;g.memory.io[11]=cy&511;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
  unsigned id=(x/2*7+y/2*11+x/2*(y/2))%127+1,q=(y%2)*2+x%2,word=4*id+q+((id%4)<<10)+((id%15)<<12);
  unsigned qx=x&63,qy=y&63,a=((bc>>8)&31)*2048+((qx/32)+(qy/32)*2)*2048+2*((qy&31)*32+(qx&31));
  u16(v+a,word);
 }
 unsigned hr=hash(r,g.memory.romSize),he=hash(e,0x40000),hi=hash(i,0x8000),hv=hash(v,0x18000);
 assert(azWario4Prepare(&g));assert(azWario4Active());
 unsigned tested=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  if(x>=0&&x<240&&y>=0&&y<160)continue;
  unsigned wx=cx+x,wy=cy+y;
  if(wx>=16*w||wy>=16*h){assert(azWario4Index(1,x,y,14,190)==0);continue;}
  unsigned tx=wx/8,ty=wy/8,id=(tx/2*7+ty/2*11+tx/2*(ty/2))%127+1,q=(ty%2)*2+tx%2;
  unsigned px=(wx&7)^((id&1)?7:0),py=(wy&7)^((id&2)?7:0),expected=((py*4+px/2)%15+1)+16*(id%15);
  assert(azWario4Index(1,x,y,14,190)==(int)expected);tested++;
 }
 assert(azWario4Index(0,0,0,14,190)==-1);
 assert(azWario4Index(1,0,0,15,190)==-1);
 assert(hr==hash(r,g.memory.romSize)&&he==hash(e,0x40000)&&hi==hash(i,0x8000)&&hv==hash(v,0x18000));
 // Live destructible-room update in a proven exterior cell, not ROM fallback.
 unsigned tx=(cx-24)/8,ty=cy/8,cell=map+2*((ty/2)*w+tx/2);
 u16(e+cell,0x300);assert(azWario4Index(1,-24,0,14,190)==-1);
 // Corrupt visible tile or map; no qualification.
 u16(e+map+2*((cy/16)*w+cx/16),0x300);
 assert(!azWario4Prepare(&g));assert(azWario4Index(1,0,0,14,190)==-1);
 i[0x76]=0x20;assert(!azWario4Prepare(&g));
 i[0x76]=0x10;u32(i+0x5c,0x0203ffff);assert(!azWario4Prepare(&g));
 memcpy(r+0xac,"AW4E",4);assert(!azWario4Prepare(&g));
 free(g.memory.rom);free(g.memory.wram);free(g.memory.iwram);free(g.video.vram);
 printf("Wario4 synthetic: %u oracle-exact exterior pixels, read-only memory, bounds/unsupported/wrong-title/native mismatch rejected\n",tested);
}
