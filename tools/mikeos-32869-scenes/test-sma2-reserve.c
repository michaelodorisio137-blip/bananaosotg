#include <assert.h>
#include <stdio.h>
#include <mario-world.h>
static struct GBA g;
static uint8_t vram[0x18000];
static void put16(uint8_t*p,unsigned x){p[0]=x;p[1]=x>>8;}
static void word(int x,int y,unsigned w){put16(vram+0xe000+2*(y*32+x),w);}
int main(void){
 g.video.vram=(uint16_t*)vram;MA_BG b={0xe000,0x4000,512,512,0,-1};
 word(13,0,0x1037);word(16,0,0x1437);word(13,1,0x1047);word(16,1,0x1447);
 uint16_t*o=(uint16_t*)&g.video.oam;maOwner=&g;maActive=true;maFamily=2;ma2Hud=true;
 o[0]=0x1000;o[1]=0x4070;o[2]=0x5016;
 int x,y;
 assert(ma2ReserveProof(&g,b));
 for(int z=40;z<=80;z++){
  ma2Origin=z;assert(azMario2ReserveShift(0,o[0],o[1],o[2],&x,&y));
  assert(x==0&&z+y==8);assert(!azMario2ReserveShift(1,o[0],o[1],o[2],&x,&y));
 }
 /* A different item palette/tile remains guest-owned; geometry/priority fixed. */
 o[2]=0x6014;assert(ma2ReserveProof(&g,b));assert(azMario2ReserveShift(0,o[0],o[1],o[2],&x,&y));
 assert(!azMario2ReserveShift(0,o[0],o[1],0x5016,&x,&y));
 /* Disabled/missing layers or unknown sprite must not separate group. */
 maPresentationMask=15;assert(!ma2ReserveProof(&g,b));assert(!azMario2ReserveReady());
 maPresentationMask=23;assert(!ma2ReserveProof(&g,b));
 maPresentationMask=31;o[1]^=1;assert(!ma2ReserveProof(&g,b));o[1]^=1;
 o[2]|=0x400;assert(!ma2ReserveProof(&g,b));o[2]&=~0x400;
 word(13,0,0x1036);assert(!ma2ReserveProof(&g,b));word(13,0,0x1037);
 assert(ma2ReserveProof(&g,b));ma2Hud=false;assert(!azMario2ReserveReady());ma2Hud=true;
 o[0]=0x00a0;assert(ma2ReserveProof(&g,b));assert(!azMario2ReserveReady());
 puts("SMA2 reserve item: all 41 viewport origins, live attributes, unknown geometry, bracket/layer mismatch, empty item guarded");
}
