#include "dkc-world.h"
#include <assert.h>
#include <stdio.h>
static void wr16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}
int main(void){
 static const uint8_t lz[]={0x10,6,0,0,0x10,'a','b','c',0,2};
 uint8_t*d=azDkcLz(lz,sizeof lz,0,6);assert(d&&!memcmp(d,"abcabc",6));free(d);
 assert(!azDkcLz(lz,sizeof lz-1,0,6));assert(!azDkcLz(lz,sizeof lz,0,7));
 struct GBA g={0};g.video.vram=calloc(1,0x18000);g.memory.iwram=calloc(1,0x8000);
 assert(g.video.vram&&g.memory.iwram);azDkcWorldInit(&g);assert(!azDkcWorldPrepare());
 azDkcTiles=calloc(2,32);azDkcRaw=calloc(1,2+27);azDkcLayout=calloc(1,4+2*168*16);
 assert(azDkcTiles&&azDkcRaw&&azDkcLayout);azDkcG=&g;azDkcW=168;azDkcH=16;azDkcN=1;azDkcTileCount=2;
 memset(azDkcTiles+32,0x21,32);for(unsigned i=0;i<9;i++){wr16(azDkcRaw+2+2*i,1);azDkcRaw[2+18+i]=0x10;}
 uint8_t*v=(uint8_t*)g.video.vram;memcpy(v+32,azDkcTiles+32,32);
 for(unsigned i=0;i<1024;i++)wr16(v+0xf800+i*2,0x1001);
 g.memory.io[0]=0x100;g.memory.io[4]=0x1f01;g.memory.io[8]=130;g.memory.io[9]=144;
 g.memory.iwram[0x1a8/4]=130<<8;g.memory.iwram[0x1ac/4]=144<<8;
 assert(azDkcWorldPrepare());assert(!azDkcWorldSideObj(0,1,240,10,8,8));
 assert(azDkcWorldSideObj(0,1,241,10,8,8)&&azDkcWorldSideObj(0,1,-16,10,8,8));
 assert(!azDkcWorldSideObj(1,1,241,10,8,8)&&!azDkcWorldSideObj(0,0,241,10,8,8)&&!azDkcWorldSideObj(0,1,241,-20,8,8));
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++)assert(azDkcWorldIndex(x,y)==(((x+130)&1)?18:17));
 const uint8_t*pic=azDkcWorldImage();assert(pic);for(int y=0;y<240;y++)for(int x=0;x<320;x++)assert(pic[y*320+x]==azDkcWorldIndex(x-40,y-40));
 memset(v+32,0,32);assert(!azDkcWorldPrepare()&&!azDkcWorldSideObj(0,1,241,10,8,8));assert(azDkcWorldIndex(0,0)==-1);
 azDkcWorldClose();free(g.video.vram);free(g.memory.iwram);puts("PASS bounded decoder, exact map validation, native/exterior sampler, genuine side OAM and unknown-scene fallback");}
