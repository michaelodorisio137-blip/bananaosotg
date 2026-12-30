/* Synthetic test for the target selector; no cartridge or proprietary art. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "Core/dx-blue.h"
GB_gameboy_t *dx_blue_game;
uint32_t dx_blue_rgb;
int main(void){
 GB_gameboy_t g={0}, other={0};
 dx_blue_game=&g;g.cgb_mode=true;
 uint8_t *p=g.object_palettes_data+32;
 const uint8_t normal[]={0,0,0xdf,0x0a,0xae,1,0x1b,0};
 memcpy(p,normal,sizeof normal);
 for(unsigned t=0;t<8;t++)for(unsigned flags=0;flags<256;flags++)
  assert(dx_blue_match(&g,t,flags)==((flags&15)==12));
 assert(!dx_blue_match(&g,8,12));
 assert(!dx_blue_match(&other,0,12));
 for(unsigned i=2;i<8;i++){p[i]^=1;assert(!dx_blue_match(&g,0,12));p[i]^=1;}
 g.cgb_mode=false;assert(!dx_blue_match(&g,0,12));g.cgb_mode=true;
 g.oam[6*4+2]=0;g.oam[6*4+3]=12;assert(dx_blue_oam(&g,6));assert(!dx_blue_oam(&g,40));assert(!dx_blue_oam(&g,5));
 puts("SMBDX player-only palette gate PASS (8 sprite tiles, all 256 attribute flags, non-target and altered palettes refused)");
}
