#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#include "auto-scene.h"
#include "dkc-world.h"
static void u16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void u32(uint8_t*p,unsigned n){u16(p,n);u16(p+2,n>>16);}
static unsigned hash(const uint8_t*p,size_t n){unsigned h=2166136261;while(n--)h=(h^*p++)*16777619u;return h;}
static unsigned oracleId(unsigned x,unsigned y){return (x*7+y*11+x*y)%127+1;}
static unsigned oracleWord(unsigned tx,unsigned ty){
 unsigned id=oracleId(tx/2,ty/2),q=(ty%2)*2+tx%2;
 return 4*id+q+((id%4)<<10)+((id%15)<<12);
}
static struct GBA g;
static void run(int cameraX,int cameraY,int shakeX,int shakeY,bool relocated){
 g.memory.romSize=0x500000;g.memory.rom=calloc(1,g.memory.romSize);g.memory.wram=calloc(1,0x40000);g.memory.iwram=calloc(1,0x8000);g.video.vram=calloc(1,0x18000);
 uint8_t*r=(uint8_t*)g.memory.rom,*e=(uint8_t*)g.memory.wram,*i=(uint8_t*)g.memory.iwram,*v=(uint8_t*)g.video.vram;
 assert(r&&e&&i&&v);
 memcpy(r+0xac,relocated?"AWAJ":"AWAE",4);i[0x74]=1;i[0x76]=0x10;i[0x24]=7;
 const unsigned table=relocated?0x210000:0x410000,w=50,h=35,map=0x10004;
 // No US tileset table or ROM room header; live pointers are authoritative.
 u32(i+0x31f4,0x08000000+table);u32(e+4*7,0x02000000+map-4);
 u16(e+map-4,w);u16(e+map-2,h);
 u32(i+0x5c,0x02000000+map);u16(i+0x60,w);u16(i+0x62,h);
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)u16(e+map+2*(y*w+x),oracleId(x,y)|((x%4)<<14));
 for(unsigned t=0;t<128;t++)for(unsigned q=0;q<4;q++){
 unsigned word=(t*4+q)|((t%4)<<10)|((t%15)<<12);u16(r+table+8*t+2*q,word);
 for(unsigned p=0;p<32;p++)v[(t*4+q)*32+p]=(p%15+1)*0x11;
 }
 g.memory.io[0]=0x0200;g.memory.io[5]=0x5000; // screenbase16, 512x256
 unsigned bc=g.memory.io[5];
 int cx=cameraX+shakeX,cy=cameraY+shakeY;
 // quarter-pixel (nonzero fractional part) actual camera and masked shadow
 u16(i+0x187a,4*cameraX+3);u16(i+0x187c,4*cameraY+1);
 u16(i+0xac,cx&511);u16(i+0xae,cy&511);
 g.memory.io[10]=cx&511;g.memory.io[11]=cy&511;
 int left=cx<0?0:cx,top=cy<0?0:cy,right=cx+239,bottom=cy+159;
 if(right>=16*(int)w)right=16*w-1;if(bottom>=16*(int)h)bottom=16*h-1;
 for(int y=top/8;y<=bottom/8;y++)for(int x=left/8;x<=right/8;x++){
  unsigned qx=x&63,qy=y&31,a=((bc>>8)&31)*2048+((qx/32)+(qy/32)*2)*2048+2*((qy&31)*32+(qx&31));
  u16(v+a,oracleWord(x,y));
 }
 unsigned hr=hash(r,g.memory.romSize),he=hash(e,0x40000),hi=hash(i,0x8000),hv=hash(v,0x18000);
 azAutoSceneInit(&g);azAutoSceneEnable(false);assert(!azDkcWorldPrepare());
 azAutoSceneEnable(true);assert(azDkcWorldPrepare());assert(azDkcWorldActive());assert(azWario4Active());
 unsigned tested=0,edges=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  if(x>=0&&x<240&&y>=0&&y<160)continue;
  int wx=cx+x,wy=cy+y;
  if(wx<0||wy<0||wx>=16*(int)w||wy>=16*(int)h){assert(azWario4Index(1,x,y,cx&511,cy&511)==0);edges++;continue;}
  unsigned tx=wx/8,ty=wy/8,id=oracleId(tx/2,ty/2);
  unsigned px=(wx&7)^((id&1)?7:0),py=(wy&7)^((id&2)?7:0),expected=((py*4+px/2)%15+1)+16*(id%15);
  assert(azWario4Index(1,x,y,cx&511,cy&511)==(int)expected);tested++;
 }
 assert(azWario4Index(0,0,0,cx&511,cy&511)==-1);
 assert(azWario4Index(1,0,0,(cx+1)&511,cy&511)==-1);
 assert(hr==hash(r,g.memory.romSize)&&he==hash(e,0x40000)&&hi==hash(i,0x8000)&&hv==hash(v,0x18000));
 azAutoSceneEnable(false);assert(!azDkcWorldPrepare());assert(!azWario4Active());azAutoSceneEnable(true);assert(azDkcWorldPrepare());
 // Native tile mismatch rejects the title-specific adapter. Don't rely on generic fallback.
 u16(e+map+2*((top/16)*w+left/16),0x300);
 assert(!azWario4Prepare(&g));assert(azWario4Index(1,0,0,cx&511,cy&511)==-1);
 i[0x76]=0x20;assert(!azWario4Prepare(&g));
 i[0x76]=0x10;u32(i+0x5c,0x0203ffff);assert(!azWario4Prepare(&g));
 memcpy(r+0xac,"AW4E",4);assert(!azWario4Prepare(&g));
 azDkcWorldClose();azAutoSceneInit(NULL);
 free(g.memory.rom);free(g.memory.wram);free(g.memory.iwram);free(g.video.vram);
 printf("Wario4 v2 %s (%d,%d): %u exact exterior pixels, %u real out-of-room blanks, read-only, opt-out/mismatch/revision proof\n",relocated?"relocated AWAJ":"AWAE",cx,cy,tested,edges);
}
int main(void){run(524,189,2,1,false);run(0,400,-3,4,true);return 0;}
