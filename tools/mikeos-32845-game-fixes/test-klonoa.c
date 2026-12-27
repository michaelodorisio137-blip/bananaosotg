#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#include "klonoa-world.h"
static void w16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void w32(uint8_t*p,unsigned n){w16(p,n);w16(p+2,n>>16);}
static unsigned hash(const uint8_t*p,size_t n){unsigned h=2166136261;while(n--)h=(h^*p++)*16777619u;return h;}
static uint8_t tile(unsigned x,unsigned y){return (x*7+y*11+x*y)%251+1;}
static uint8_t color(unsigned id,unsigned x,unsigned y){return (id*3+x*13+y*7)&255;}
static void run(int cx,int cy,int l,int t,int r,int b){
 struct GBA*g=calloc(1,sizeof(*g));g->memory.romSize=0x1000;g->memory.rom=calloc(1,0x1000);g->memory.iwram=calloc(1,0x8000);g->memory.wram=calloc(1,0x40000);g->video.vram=calloc(1,0x18000);
 uint8_t*rom=(uint8_t*)g->memory.rom,*i=(uint8_t*)g->memory.iwram,*e=(uint8_t*)g->memory.wram,*v=(uint8_t*)g->video.vram;
 assert(g&&rom&&i&&e&&v);memcpy(rom+0xac,"AKLE",4);
 const unsigned w=128,h=80,map=0x10004,ch=0x8000,sc=0xf000,tiles=256;
 w32(i+0x3430+2*0x1c,0x06000000+ch);w32(i+0x3434+2*0x1c,0x06000000+sc);
 w16(i+0x3438+2*0x1c,cx);w16(i+0x343a+2*0x1c,cy);
 w16(i+0x3440+2*0x1c,w);w16(i+0x3442+2*0x1c,h);w16(i+0x3446+2*0x1c,tiles);i[0x3448+2*0x1c]=64;
 w32(i+0x4790+2*8,0x02004004);w32(i+0x4790+2*8+4,0x02000000+map);
 i[0x4c2c]=1;i[0x4c2d]=1;i[0x4c2e]=1;
 w16(i+0x5468,l);w16(i+0x546a,t);w16(i+0x546c,r);w16(i+0x546e,b);
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)e[map+y*w+x]=tile(x,y);
 for(unsigned q=0;q<tiles;q++)for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)v[ch+64*q+8*y+x]=color(q,x,y);
 g->memory.io[0]=0x4741;g->memory.io[6]=0x7e49;g->memory.io[0x10]=g->memory.io[0x13]=0x100;
 g->memory.io[0x14]=(cx*256)&0xffff;g->memory.io[0x15]=(cx*256)>>16;g->memory.io[0x16]=(cy*256)&0xffff;g->memory.io[0x17]=(cy*256)>>16;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++)v[sc+(y&31)*32+(x&31)]=tile(x,y);
 unsigned hi=hash(i,0x8000),he=hash(e,0x40000),hv=hash(v,0x18000);
 assert(azKlonoaPrepare(g));assert(azKlonoaActive());unsigned exact=0,clipped=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  if(x>=0&&x<240&&y>=0&&y<160)continue;
  int wx=cx+x,wy=cy+y;
  if(wx<l||wy<t||wx>=r||wy>=b){assert(azKlonoaAffineIndex(x,y,wx*256,wy*256)==0);clipped++;continue;}
  assert(azKlonoaAffineIndex(x,y,wx*256,wy*256)==color(tile(wx/8,wy/8),wx&7,wy&7));exact++;
 }
 assert(azKlonoaAffineIndex(-10,0,(cx-10)*256+1,cy*256)==-1);
 assert(hi==hash(i,0x8000)&&he==hash(e,0x40000)&&hv==hash(v,0x18000));
 v[sc+((cy/8)&31)*32+((cx/8)&31)]^=1;assert(!azKlonoaPrepare(g));
 v[sc+((cy/8)&31)*32+((cx/8)&31)]^=1;
 g->memory.io[0x11]=1;assert(!azKlonoaPrepare(g));g->memory.io[0x11]=0;
 g->memory.io[0x26]=1;assert(!azKlonoaPrepare(g));g->memory.io[0x26]=0;
 w32(i+0x4790+2*8+4,0x0203ffff);assert(!azKlonoaPrepare(g));w32(i+0x4790+2*8+4,0x02000000+map);
 memcpy(rom+0xac,"BKLJ",4);assert(!azKlonoaPrepare(g));
 free(g->memory.rom);free(g->memory.iwram);free(g->memory.wram);free(g->video.vram);free(g);
 printf("Klonoa engine fixture: %u oracle exact exterior; %u active-room clipped; affine shift, mismatch, mosaic, bad pointer and other title rejected\n",exact,clipped);
}
int main(){run(525,282,0,0,1000,630);run(256,320,256,128,496,480);return 0;}
