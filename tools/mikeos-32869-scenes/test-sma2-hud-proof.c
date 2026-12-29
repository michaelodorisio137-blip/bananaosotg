/* Synthetic-only regression: per-pass HUD ink cache reads real tile bytes.
 * A reused tile number cannot carry stale transparency across calls. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mario-world.h"
static struct GBA g;
static uint8_t v[0x18000];
static void put16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
int main(void){
 ((uint16_t*)&g.video.oam)[0]=0x00a0;g.video.vram=(void*)v;g.memory.io[0]=0x800;g.memory.io[7]=0xdc44;
 /* Four separated groups of 3 opaque tiles on the top row, each using
  * different palette/flips but sharing one tile index, and all other rows
  * referencing transparent tile 0. */
 MA_BG b;assert(maGeometry(&g,3,&b));assert(b.sc==0xe000&&b.ch==0x4000);
 v[b.ch+32]=1;
 for(unsigned j=0;j<4;j++)for(unsigned k=0;k<3;k++)
  put16(v+b.sc+2*(2+j*7+k),1|(j<<12)|(k<<10));
 assert(ma2HudProof(&g));
 /* Formerly transparent tile now has ink: rows 2..19 must reject. */
 v[b.ch+31]=0x10;assert(!ma2HudProof(&g));v[b.ch+31]=0;
 assert(ma2HudProof(&g));
 v[b.ch+32]=0;assert(!ma2HudProof(&g));
 v[b.ch+32]=0x80;assert(ma2HudProof(&g));
 /* Invalid art range must fail before touching VRAM. */
 g.memory.io[7]=0xdc4c;assert(!ma2HudProof(&g));
 puts("SMA2 current-frame tile-ink proof rejects live transparency and register changes");
}
