#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "sma2-title.h"
#include "sma2-file-menu.h"
uint16_t azSma2TitleWindowRows[160];
static void word(uint8_t*v,unsigned sc,unsigned width,unsigned x,unsigned y,unsigned val){
 unsigned tx=x/8,ty=y/8,at=sc+2048*((ty/32)*(width/256)+tx/32)+2*((ty%32)*32+tx%32);
 v[at]=val;v[at+1]=val>>8;
}
int main(void){
 struct GBA g={0};uint8_t*r=calloc(1,0x100),*v=calloc(1,0x18000),*iw=calloc(1,0x8000);
 assert(r&&v&&iw);g.memory.rom=(void*)r;g.memory.romSize=0x100;g.video.vram=(void*)v;g.memory.iwram=(void*)iw;
 memcpy(r+0xac,"AA2E",4);uint16_t*i=g.memory.io;iw[0x2bc6]=5;
 i[0]=0x3300;i[4]=0x5c02;i[5]=0x5e01;i[6]=0x5c88;i[8]=i[10]=200;i[9]=i[11]=8;
 word(v,0xe000,512,0,0,0xf075);word(v,0xe000,512,344,24,0xc021);word(v,0xe000,512,360,40,0xc843);
 assert(sma2StoryKind(&g)==1);iw[0x2bc6]=0x23;assert(!sma2StoryKind(&g));iw[0x2bc6]=5;
 word(v,0xe000,512,344,24,0);assert(!sma2StoryKind(&g));
 i[0]=0x3f00;i[4]=0xd041;i[5]=0xd442;i[6]=0xd843;i[7]=0xdc44;i[9]=i[11]=240;i[13]=224;i[15]=104;
 word(v,0xe000,512,0,256,0x117d);word(v,0xe000,512,8,256,0x117e);word(v,0xe000,512,0,264,0x118e);word(v,0xc000,512,128,152,0x106);
 assert(sma2StoryKind(&g)==2);i[9]=248;assert(!sma2StoryKind(&g));i[9]=240;
 i[0]=0x1300;i[4]=0x5c02;i[5]=0x0e00;i[0x50/2]=0x1142;
 for(unsigned t=0;t<640;t++){v[0x7000+t*2]=0;v[0x7001+t*2]=0x80;}
 word(v,0x7000,256,0,0,0x8100);word(v,0x7000,256,128,0,0x8200);word(v,0x7000,256,0,152,0x8330);word(v,0x7000,256,0,160,0x022f);
 assert(sma2StoryKind(&g)==3);i[0x50/2]=0;assert(!sma2StoryKind(&g));
 i[0]=0x1600;i[5]=0x0e01;i[6]=0x5c88;i[10]=i[11]=i[12]=i[13]=0;i[8]=i[9]=0;
 assert(sma2TitleReady(&g));i[8]=264;i[9]=8;assert(sma2TitleReady(&g));i[0x50/2]=0x1244;assert(sma2TitleReady(&g));
 i[0x50/2]=0x1142;assert(!sma2TitleReady(&g));i[0x50/2]=0;word(v,0x7000,256,0,0,0);assert(!sma2TitleReady(&g));
 free(r);free(v);free(iw);puts("PASS exact aerial, film, dissolve and natural versus skipped title guards");
}
