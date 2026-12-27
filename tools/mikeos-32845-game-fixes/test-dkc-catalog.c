#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <mgba/internal/gba/gba.h>
#include "dkc-catalog-world.h"
static void put16(uint8_t*p,unsigned w){p[0]=w;p[1]=w>>8;}
static void lz(uint8_t*r,unsigned pos,const uint8_t*v,unsigned len){r[pos]=0x10;r[pos+1]=len;r[pos+2]=len>>8;r[pos+3]=len>>16;pos+=4;for(unsigned n=0;n<len;){r[pos++]=0;for(unsigned x=0;x<8&&n<len;x++)r[pos++]=v[n++];}}
static unsigned cell(unsigned x,unsigned y){return (x*7+y*13+x*y*3+(x*x+y*y)*11)%23+1;}
static unsigned tword(unsigned x,unsigned y){unsigned id=cell(x/3,y/3);return id*9+(y%3)*3+x%3;}
static unsigned attr(unsigned t){return ((t%11)<<4)|((t&1)?4:0)|((t&2)?8:0);}
static unsigned texel(unsigned t,unsigned px,unsigned py){return ((t+px*3+py*5)%15)+1;}
static void run(const char*title){
 struct GBA g={0};uint8_t*r=calloc(1,0x800000),*v=calloc(1,0x18000);assert(r&&v);g.memory.rom=(void*)r;g.memory.romSize=0x800000;g.video.vram=(void*)v;g.memory.wram=calloc(1,0x40000);g.memory.iwram=calloc(1,0x8000);
 memcpy(r+0xac,title,4);dkCatalogInit(&g);assert(dkOwner==&g);
 const DKArc*a=&dkArcs[dkRooms[0].arc];const DKRoom*rm=&dkRooms[0];const unsigned groups=24,w=25,h=21,n=groups*9;
 uint8_t*chr=calloc(n,32),*raw=calloc(1,2+groups*27),*map=calloc(1,4+w*h*2);assert(chr&&raw&&map);
 put16(raw,groups);put16(map,w);put16(map+2,h);
 for(unsigned t=0;t<n;t++){
  put16(raw+2+2*t,t);raw[2+groups*18+t]=attr(t);
  for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)chr[32*t+4*y+x/2]|=texel(t,x,y)<<(4*(x&1));
 }
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)put16(map+4+2*(y*w+x),cell(x,y));
 assert(!a->rawSplit&&!a->laySplit);
 lz(r,a->bp,chr,n*32);lz(r,a->raw,raw,2+groups*27);lz(r,rm->lay,map,4+w*h*2);
 memcpy(v,chr,n*32);
 g.memory.io[0]=0x100;g.memory.io[4]=0x1f00;
 while(dkWarm<dkNRoom)dkLoadRoom(dkWarm++);
 // All real title fixtures have a moving camera and exact native VRAM matches.
 for(unsigned frame=0;frame<4;frame++){
  unsigned cx=72+frame*8,cy=48;
  g.memory.io[8]=cx;g.memory.io[9]=cy;g.memory.iwram[0x1a8/4]=cx<<8;g.memory.iwram[0x1ac/4]=cy<<8;
  for(unsigned y=cy/8;y<=(cy+159)/8;y++)for(unsigned x=cx/8;x<=(cx+239)/8;x++){
   unsigned t=tword(x,y);put16(v+0xf800+2*((y&31)*32+(x&31)),t|(attr(t)<<8));
  }
  assert(dkCatalogPrepare()==(frame>=2));
  if(frame>=2){unsigned compared=0;
   for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
    if(x>=0&&x<240&&y>=0&&y<160)continue;
    int wx=(int)cx+x,wy=(int)cy+y;unsigned got=dkCatalogIndex(0,x,y,cx,cy);
    if(wx<0||wy<0||wx>=24*(int)w||wy>=24*(int)h){assert(got==0);continue;}
    unsigned t=tword(wx/8,wy/8),at=attr(t),px=(wx&7)^((at&4)?7:0),py=(wy&7)^((at&8)?7:0);
    assert(got==(at>>4)*16+texel(t,px,py));compared++;
   }
   assert(compared>36000);
  }
 }
 // Corrupt visible map data => revoke provider. Bounds and wrong-layer return fallback.
 v[0xf800+2*(6*32+12)]^=1;assert(!dkCatalogPrepare());
 assert(dkCatalogIndex(1,0,0,96,48)==-1);
 printf("%s synthetic exact per-layer room proof, 76,800 exterior checks\n",title);
 dkCatalogClose();free(chr);free(raw);free(map);free(r);free(v);free(g.memory.wram);free(g.memory.iwram);
}
int main(void){run("A5NE");run("BD2E");run("BDQE");}
