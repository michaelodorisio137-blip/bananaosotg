#include <assert.h>
#include <stdio.h>
#include "crash-world.h"
static void w(uint8_t *a,unsigned o,unsigned v){a[o]=v;a[o+1]=v>>8;}
int main(void){
 uint8_t r[512]={0};uint16_t out[128];
 /* 8-byte table, chunk0 at byte8, chunk1 at byte24.
  * RLE 120, delta 4, literals 4; word deltas may be negative. */
 w(r,0,2);w(r,2,6);
 w(r,8,0x8078);w(r,10,0x1234);
 w(r,12,0x4004);w(r,14,100);r[16]=1;r[17]=255;r[18]=3;
 w(r,20,4);w(r,22,77); /* truncated literal: must fail */
 assert(!czChunk(r,sizeof r,0,0,out));
 w(r,2,9);w(r,20,4);w(r,22,77);w(r,24,78);w(r,26,79);w(r,28,80);
 assert(czChunk(r,sizeof r,0,0,out));
 for(unsigned i=0;i<120;i++)assert(out[i]==0x1234);
 assert(out[120]==100&&out[121]==101&&out[122]==100&&out[123]==103);
 for(unsigned i=0;i<4;i++)assert(out[124+i]==77+i);
 w(r,8,0x8081);assert(!czChunk(r,sizeof r,0,0,out));
 w(r,8,0xc080);assert(!czChunk(r,sizeof r,0,0,out));
 assert(!czChunk(r,6,0,0,out));assert(!czChunk(r,sizeof r,0,400,out));
 puts("PASS streamed tile RLE, signed deltas, literal bounds, malformed and truncated chunks");
}
