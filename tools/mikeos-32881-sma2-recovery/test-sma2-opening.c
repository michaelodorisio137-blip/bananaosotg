#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "sma2-file-menu.h"
uint16_t azSma2TitleWindowRows[160];
static void word(uint8_t*v,unsigned sc,unsigned x,unsigned y,unsigned val){
 unsigned tx=x/8,ty=y/8,at=sc+2048*((ty/32)*2+tx/32)+2*((ty%32)*32+tx%32);
 v[at]=val;v[at+1]=val>>8;
}
int main(void){
 struct GBA g={0};uint8_t*r=calloc(1,0x100),*v=calloc(1,0x18000),*iw=calloc(1,0x8000);
 assert(r&&v&&iw);g.memory.rom=(void*)r;g.memory.romSize=0x100;g.video.vram=(void*)v;g.memory.iwram=(void*)iw;
 memcpy(r+0xac,"AA2E",4);uint16_t*i=g.memory.io;i[0]=0x3f00;i[4]=0xd041;i[5]=0xd442;i[6]=0xd843;i[7]=0xdc44;
 i[9]=i[11]=248;i[13]=200;i[0x50/2]=0xe0;i[0x4a/2]=0x1f;
 iw[0x2bc6]=0x24;
 word(v,0xa000,0,376,0x50b4);word(v,0xa000,0,384,0x2182);word(v,0xa000,8,384,0x2183);
 word(v,0xa000,240,384,0x2182);word(v,0xa000,248,384,0x2183);
 word(v,0xa000,0,400,0x2194);word(v,0xa000,8,400,0x2195);
 assert(sma2OpeningReady(&g));iw[0x2bc6]=0x23;assert(sma2OpeningReady(&g));iw[0x2bc6]=0x1b;assert(sma2OpeningReady(&g));
 iw[0x2bc6]=0x1d;assert(!sma2OpeningReady(&g));iw[0x2bc6]=0x24;
 i[13]=201;assert(!sma2OpeningReady(&g));i[13]=200;
 word(v,0xa000,240,384,0);assert(!sma2OpeningReady(&g));
 free(r);free(v);free(iw);puts("PASS opening cutscene accepts exact scene, iris/fade states and rejects unrelated overworld/scroll/tile data");
}
