/* Synthetic fixtures only: no ROM/game graphics. */
#define GB_INTERNAL 1
#include "Core/gb.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "dkc-world.h"
static uint8_t m[8192];
static void block(unsigned x,unsigned y,unsigned a,unsigned b){m[y*256+x]=a;m[4096+y*256+x]=b;}
int main(void){
 struct dkc_meta meta={0,0,0,128,128};
 for(unsigned y=0;y<4;y++)for(unsigned x=0;x<4;x++)block(x,y,0x42,3);
 int x,y;assert(!dkc_boundary_material(&meta,m,0,0,&x,&y));
 for(int i=0;i<32;i++){
  assert(dkc_boundary_material(&meta,m,64+i,128+i,&x,&y));assert(x==64+i&&y==96+i);
  assert(dkc_boundary_material(&meta,m,64+i,-32+i,&x,&y));assert(x==64+i&&y==i);
 }
 assert(dkc_boundary_material(&meta,m,-8,64,&x,&y)&&x==24&&y==64);
 assert(dkc_boundary_material(&meta,m,128,128,&x,&y));
 block(2,3,0x58,0);assert(!dkc_boundary_material(&meta,m,64,128,&x,&y));
 assert(!dkc_boundary_material(&meta,m,64,176,&x,&y));
 /* A corner needs independently proven material along both axes. */
 memset(m,0,sizeof m);
 for(unsigned x=0;x<4;x++)block(x,3,0x42,3);
 assert(dkc_boundary_material(&meta,m,64,128,&x,&y));
 assert(!dkc_boundary_material(&meta,m,128,128,&x,&y));
 for(unsigned y0=0;y0<4;y0++)block(3,y0,0x42,3);
 assert(dkc_boundary_material(&meta,m,128,128,&x,&y));
 assert(x==96&&y==96);
 /* Partial final cell cannot supply a nonexistent pixel. */
 struct dkc_meta partial={0,0,0,125,125};
 assert(!dkc_boundary_material(&partial,m,127,128,&x,&y));
 /* The second map bank is not contiguous with primary WRAM. */
 static uint8_t both[16384],live[0x7000],rom[0x4000];
 struct dkc_meta dual={0,0,0,128,2176,3,4096,256};
 both[8192]=5;both[12288]=2;
 memcpy(live,both,8192);memcpy(live+0x4000,both+8192,256);
 memcpy(live+0x5000,both+12288,256);
 assert(dkc_map_equal(&dual,both,live));live[0x4000]^=1;
 assert(!dkc_map_equal(&dual,both,live));live[0x4000]^=1;
 rom[0x205]=0x42;rom[0x206]=0x61;uint8_t t,a;
 assert(dkc_tile(&dual,both,rom,sizeof rom,0,2048,&t,&a)&&t==0x42&&a==0x61);
 assert(!dkc_tile(&dual,both,rom,sizeof rom,0,2176,&t,&a));
 puts("PASS source-backed repeat proof, world phase, dual-map WRAM and edge/corner rejection.");
 return 0;
}
