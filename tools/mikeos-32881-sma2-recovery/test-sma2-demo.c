#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "sma2-file-menu.h"
uint16_t azSma2TitleWindowRows[160];
static void word(uint8_t*v,unsigned x,unsigned y,unsigned val){
 unsigned at=0xe000+2*((y/8)*32+(x/8));v[at]=val;v[at+1]=val>>8;
}
int main(void){
 struct GBA g={0};uint8_t*r=calloc(1,0x100),*v=calloc(1,0x18000);
 assert(r&&v);g.memory.rom=(void*)r;g.memory.romSize=0x100;g.video.vram=(void*)v;
 memcpy(r+0xac,"AA2E",4);uint16_t*i=g.memory.io;i[0]=0x3f00;i[4]=0xd041;i[5]=0xd442;i[6]=0xd843;i[7]=0xdc44;
 word(v,0,0,0x58);word(v,16,0,0x55);word(v,224,0,0x38);word(v,224,16,0x456);
 word(v,0,144,0x867);word(v,224,152,0x859);
 word(v,80,24,0x1098);word(v,88,24,0x10a9);word(v,96,24,0x102f);word(v,104,24,0xae);
 i[0x50/2]=0xe0;i[0x4a/2]=0x28;
 for(int y=0;y<160;y++)azSma2TitleWindowRows[y]=(48<<8)|192;
 assert(sma2FileReady(&g)&&sma2DemoReady(&g));
 assert(!sma2DemoVisible(i,16,100)&&sma2DemoVisible(i,160,100)&&!sma2DemoVisible(i,303,100));
 i[0x4a/2]=0x1f;assert(sma2DemoVisible(i,16,16)&&sma2DemoVisible(i,303,223)&&!sma2DemoVisible(i,304,223));
 word(v,88,24,0);assert(!sma2DemoReady(&g)&&sma2FileReady(&g));
 word(v,88,24,0x10a9);i[0x50/2]=0x03c0;assert(!sma2DemoReady(&g));
 free(r);free(v);puts("PASS original title/file signature distinction and expanded live iris/frame clipping");
}
