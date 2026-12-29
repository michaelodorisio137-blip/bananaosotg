/* Synthetic proof that unused BG1 does not leak stale offscreen ring. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mario-world.h"
static struct GBA g;
static uint8_t e[0x40000],i[0x8000],v[0x18000];
static void p16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
int main(void){
 g.memory.wram=(void*)e;g.memory.iwram=(void*)i;g.video.vram=(void*)v;
 g.memory.io[0]=0x200;g.memory.io[5]=0x5c02;
 g.memory.io[10]=8;g.memory.io[11]=204;
 memset(e+0x1600,255,0xb00);
 for(unsigned y=204/8;y<=(204+159)/8;y++)for(unsigned x=8/8;x<=(8+239)/8;x++)
  p16(v+0xe000+((x%64)/32)*0x800+2*((y%32)*32+x%32),0xbf);
 /* Off-native ring can contain unrelated, opaque words. */
 p16(v+0xe000+2*(25*32),0x1234);
 assert(ma1Bg1EmptyProof(&g));
 maOwner=&g;maFamily=1;maActive=true;maLayerMask=15;ma1EmptyBg1=true;
 assert(maIndex(1,-8,0,8,204)==0);assert(maIndex(1,16,0,8,204)==-1);
 e[0x2100-1]=0;assert(!ma1Bg1EmptyProof(&g));e[0x2100-1]=255;
 v[0xbf*32+31]=1;assert(!ma1Bg1EmptyProof(&g));v[0xbf*32+31]=0;
 v[0xe000+2*(25*32+1)]^=1;assert(!ma1Bg1EmptyProof(&g));
 puts("SMA1 proven-empty BG1 rejects source or native transparency changes, ignores only exterior stale tiles");
}
