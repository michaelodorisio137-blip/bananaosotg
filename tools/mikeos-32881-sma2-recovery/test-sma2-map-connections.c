#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "sma2-overworld.h"
static void word(uint8_t*v,unsigned sc,unsigned x,unsigned y,unsigned val){
 unsigned tx=x/8,ty=y/8,at=sc+2048*((ty/32)*2+tx/32)+2*((ty%32)*32+tx%32);
 v[at]=val;v[at+1]=val>>8;
}
int main(void){
 uint8_t*v=calloc(1,0x18000);assert(v);
 word(v,0xc000,32,0,0x4420);word(v,0xc000,56,0,0x40b8);word(v,0xc000,64,0,0x40b9);
 word(v,0xc000,72,0,0x44b9);word(v,0xc000,80,0,0x44b8);word(v,0xc000,104,0,0x4020);
 assert(azSM2YoshiNorth(v)&&!azSM2YoshiDonut(v));assert(azSM2YoshiExterior(v,56,-8,false,false)==0x40b8);
 assert(azSM2YoshiExterior(v,144,-8,true,false)==0);
 word(v,0xa000,144,0,0x41a6);word(v,0xa000,152,0,0x41a7);word(v,0xa000,144,8,0x41b6);word(v,0xa000,152,8,0x41b7);
 assert(azSM2YoshiDonut(v));assert(azSM2YoshiExterior(v,144,-8,true,true)==0x41b6);
 assert(azSM2YoshiExterior(v,152,-16,true,true)==0x41a7);
 word(v,0xa000,152,8,0);assert(!azSM2YoshiDonut(v));
 word(v,0xc000,64,0,0);assert(!azSM2YoshiNorth(v));
 free(v);puts("PASS native tile-phase Yellow Switch and Donut ladder witness; locked route preserved");
}
