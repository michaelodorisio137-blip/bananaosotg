#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#include "wario4-world.h"
static struct GBA g;
static void u16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}
static void u32(uint8_t*p,unsigned v){u16(p,v);u16(p+2,v>>16);}
static uint8_t *r,*i,*v;
static void set(unsigned bg,unsigned bc,unsigned pos,unsigned n,unsigned word){
 g.memory.io[4+bg]=bc;
 unsigned dst=((bc>>8)&31)*2048;
 for(unsigned q=0;q<n;q++){u16(r+pos+2*q,word);u16(v+dst+2*q,word);}
 memset(v+((bc>>2)&3)*0x4000+(word&1023)*32,0x33,32);
}
static void titleRun(unsigned pos,unsigned count,unsigned word,unsigned dst){
 for(unsigned q=0;q<count/32;q++){u16(r+pos+4*q,0x8000|((q*32)<<5)|31);u16(r+pos+4*q+2,word);}
 u16(r+pos+4*(count/32),0);
 for(unsigned q=0;q<count;q++)u16(v+dst+2*q,word);
 memset(v+(word&1023)*32,0x44,32);
}
static void rle(unsigned pos,unsigned value,unsigned dest){
 r[pos++]=0; // 1024 words, high/low RLE byte planes
 for(unsigned k=0;k<2;k++){
  r[pos++]=0;r[pos++]=0x84;r[pos++]=0;r[pos++]=(value>>(8*k))&255;r[pos++]=0;r[pos++]=0;
 }
 for(unsigned k=0;k<1024;k++)u16(v+dest+2*k,value);
 memset(v+0x4000+(value&1023)*32,0x55,32);
}
static unsigned hash(const uint8_t*p,size_t n){unsigned h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
int main(){
 g.memory.romSize=0x800000;
 g.memory.rom=calloc(1,g.memory.romSize);g.memory.iwram=calloc(1,0x8000);
 g.memory.wram=calloc(1,0x40000);g.video.vram=calloc(1,0x18000);
 r=(uint8_t*)g.memory.rom;i=(uint8_t*)g.memory.iwram;v=(uint8_t*)g.video.vram;
 memcpy(r+0xac,"AWAE",4);
 u16(i+0xc3a,1);g.memory.io[0]=0xf00;
 unsigned bcs[]={0x1801,0x1a02,0x1c03,0x1e00},pos[]={0x64a558,0x64ad58,0x64b558,0x64bf58};
 for(unsigned b=0;b<4;b++)set(b,bcs[b],pos[b],1024,0x1001+b);
 assert(azWario4Prepare(&g)&&azW4PanelKind==1);
 unsigned n=0;for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  int c=azWario4Index(3,x,y,0,0);
  if(x>=0&&x<240&&y>=0&&y<160)assert(c==-1);else {assert(c==((x>=0&&x<256&&y>=0&&y<256)?19:0));n++;}
 }
 v[0xf000]^=1;assert(azWario4Prepare(&g)&&!azW4Panel[3].valid&&azWario4Index(3,-1,0,0,0)==0);v[0xf000]^=1;
 /* Finite edge: a different adjacent tile defeats the repeat proof. */
 u16(r+pos[0]+2,0x1009);u16(v+0xc000+2,0x1009);assert(azWario4Prepare(&g));assert(azWario4Index(0,-1,1,0,0)==0);
 /* Passage selection, 512-wide BG2 and source-pointer table. */
 i[2]=1;for(unsigned b=0;b<4;b++){unsigned p=0x700000+b*0x2000;u32(r+0x63c434+16+4*b,0x08000000+p);set(b,(unsigned[]){0x1800,0x1a01,0x5c02,0x1e03}[b],p,b==2?2048:1024,0x2005+b);}
 assert(azWario4Prepare(&g)&&azW4PanelKind==2&&azW4Panel[2].valid);
 assert(azWario4Index(2,279,199,0,0)==35);
 /* Title sparse commands; do not fill unseen cell with stale video memory. */
 u16(i+0xc3a,0);memset(v,0,0x18000);g.memory.io[0]=0xe00;
 g.memory.io[4]=0x5000;g.memory.io[5]=0x1201;g.memory.io[6]=0x5402;g.memory.io[7]=0x5603;
 titleRun(0x2955a6,64,0x3001,0x9000);
 titleRun(0x295604,64,0x3002,0xa000);titleRun(0x29571e,64,0x3002,0xa800);
 titleRun(0x295864,64,0x3003,0xb000);titleRun(0x2958f2,64,0x3003,0xb800);
 assert(azWario4Prepare(&g)&&azW4PanelKind==4);
 assert(azWario4Index(2,250,1,0,0)==52);
 assert(azWario4Index(2,250,25,0,0)==0);assert(azWario4Index(2,250,200,0,0)==0);
 assert(azWario4Index(0,250,0,0,0)==0);
 u16(r+0x295604,0x8000|(1023<<5)|31);assert(azWario4Prepare(&g)&&!azW4Panel[2].valid);
 /* File menu: RLE originals, artwork styles and immutable guest state. */
 u16(i+0xc3a,9);memset(v,0,0x18000);g.memory.io[0]=0x700;
 g.memory.io[4]=0x7801;g.memory.io[5]=0x3a06;g.memory.io[6]=0x3c07;
 rle(0x7429ec,0x2005,0xd000);rle(0x742b2c,0x2006,0xe000);
 unsigned hr=hash(r,g.memory.romSize),hi=hash(i,0x8000),hv=hash(v,0x18000);
 assert(azWario4Prepare(&g)&&azW4PanelKind==3);
 assert(azWario4Index(1,-40,200,0,0)==37&&azWario4Index(0,-1,0,0,0)==0);
 assert(hr==hash(r,g.memory.romSize)&&hi==hash(i,0x8000)&&hv==hash(v,0x18000));
 i[0x15]=1;rle(0x742e00,0x2007,0xe000);assert(azWario4Prepare(&g));
 assert(azWario4Index(2,279,199,0,0)==37);
 u16(i+0xc3a,4);g.memory.io[0]=0x700;set(0,0x1800,0x6dce38,1024,0x100a);
 g.memory.io[5]=0x1a01;set(2,0x1c02,0x6de638,1024,0x100b);
 assert(azWario4Prepare(&g)&&azW4PanelKind==5&&azWario4Index(2,279,199,0,0)==19);
 memcpy(r+0xac,"AWAJ",4);assert(!azWario4Prepare(&g));
 printf("Panel candidate: %u full-canvas border samples, source-proven pyramid/passage/title/file/pause, native untouched, clipped unknown cells and wrong ROM rejected.\n",n);
 free(g.memory.rom);free(g.memory.iwram);free(g.memory.wram);free(g.video.vram);
}
