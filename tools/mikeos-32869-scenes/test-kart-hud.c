#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "kart-hud.h"
static struct GBA g;
static uint8_t r[0xc0],v[0x18000];
static void put(unsigned x,unsigned y,unsigned t){v[0x3800+2*(y*32+x)]=t;v[0x3801+2*(y*32+x)]=t>>8;}
static void setup(void){
 memset(&g,0,sizeof g);memset(v,0,sizeof v);
 g.memory.rom=(uint32_t*)r;g.memory.romSize=sizeof r;g.video.vram=(uint16_t*)v;
 memcpy(r+0xac,"AMKE",4);g.memory.io[0]=0x1f40;
 g.memory.io[4]=0x0700;g.memory.io[5]=0x0f07;g.memory.io[6]=0x4d07;g.memory.io[7]=0x0c07;
 for(unsigned i=0;i<3;i++){put(4+i,0,0x3044+i);put(18+i,0,0x504a+i);}
 put(0,2,0x107d);put(3,2,0x107d);put(0,14,0x107d);put(3,14,0x107d);put(13,0,0x2074);put(16,0,0x2074);
 memset(v+0x44*32,0x11,32);memset(v+0x7d*32,0x22,32);
}
int main(void){
 setup();kartPrepare(&g,true);assert(kartRace&&kartHud);
 assert(kartExterior(32,-32,true)==0x31);assert(kartExterior(-32,16,true)==0x12);
 assert(kartExterior(256,20,true)==0&&kartExterior(32,-32,false)==0);
 /* Live recolor via altered palette bank and changed index, another
  * region/revision with same runtime structure. No CRC dependence. */
 memcpy(r+0xac,"AMKJ",4);r[0xbc]=7;put(4,0,0x8044);memset(v+0x44*32,0x99,32);
 kartPrepare(&g,true);assert(kartHud&&kartExterior(32,-32,true)==0x89);
 put(4,2,0x8044);kartPrepare(&g,true);assert(kartRace&&!kartHud&&kartExterior(32,-32,true)==0);
 setup();g.memory.io[0]=0x1f41;g.memory.io[5]=0x0f05;g.memory.io[6]=0xf889;g.memory.io[0x50/2]=0x2c42;
 kartPrepare(&g,true);assert(kartHud);g.memory.io[8]=1;kartPrepare(&g,true);assert(!kartRace);
 setup();kartPrepare(&g,false);assert(kartExterior(32,-32,true)==-1);
 g.memory.io[0]=0x1741;g.memory.io[4]=0x4684;g.memory.io[5]=0x020b;g.memory.io[6]=0x448e;
 assert(kartMenuMask(&g)==34);r[0xad]='Z';assert(kartMenuMask(&g)==-1);
 puts("Kart HUD geometry, raster phases, translated/recolored live tiles, fail-closed state and masks PASS");
}
