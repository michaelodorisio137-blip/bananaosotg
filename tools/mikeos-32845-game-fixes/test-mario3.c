#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "mario-world.h"
static struct GBA g;static uint8_t e[0x40000],i[0x8000],r[0x400000],v[0x18000];
static void p16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}static void p32(uint8_t*p,unsigned v){p16(p,v);p16(p+2,v>>16);}
static unsigned tile(int x,int y){return (unsigned)((x/2*17+y/2*29)%127+1);}
static unsigned word(unsigned bg,int x,int y){unsigned id=tile(x,y),q=(y&1)*2+(x&1),raw=id*4+q+((id&3)<<12)+((id&1)?0x400:0)+((id&2)?0x800:0);return bg||((id>>(3-q))&1)?raw:0x60ff;}
static unsigned color(unsigned bg,int x,int y){unsigned w=word(bg,x/8,y/8);unsigned px=(x&7)^((w&0x400)?7:0),py=(y&7)^((w&0x800)?7:0);unsigned n=v[(w&1023)*32+py*4+px/2]>>(4*(px&1))&15;return n?((w>>12)*16+n):0;}
static void setup(void){g.memory.wram=(uint32_t*)e;g.memory.iwram=(uint32_t*)i;g.memory.rom=(uint32_t*)r;g.memory.romSize=sizeof r;g.video.vram=(uint16_t*)v;memcpy(r+0xac,"A3AE",4);i[0x6b05]=0xd;p32(i+0x7240,0x0300220c);p32(i+0x7010,0x0200000c);p32(r+0x1bad20,0x08010000);p32(r+0x1bc444,0x08011000);
 for(unsigned id=1;id<128;id++){r[0x11000+id]=id;for(unsigned q=0;q<4;q++)p16(r+0x10000+id*8+q*2,id*4+q+((id&3)<<12)+((id&1)?0x400:0)+((id&2)?0x800:0));}
 for(unsigned page=0;page<32;page++){e[0x1b800+page]=page+1;for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++)p16(e+12+(page+1)*512+(y*16+x)*2,tile((page%16)*32+x*2,(page/16)*32+y*2));}
 g.memory.io[0]=0x300;g.memory.io[4]=0x5e41;g.memory.io[5]=0x5442;
 for(unsigned j=0;j<512;j++)for(unsigned k=0;k<32;k++)v[32*j+k]=(uint8_t)((j+k)%239+1);memset(v+0xff*32,0,32);
}
static void frame(int cx,int cy){p16(i+0x69e4,cx);p16(i+0x69ec,cy);for(unsigned bg=0;bg<2;bg++){g.memory.io[8+2*bg]=cx&511;g.memory.io[9+2*bg]=cy&255;unsigned base=bg?0xa000:0xf000;for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){unsigned tx=x&63,ty=y&31;p16(v+base+(tx/32)*0x800+2*(ty*32+(tx&31)),word(bg,x,y));}}}
int main(void){setup();frame(224,80);assert(!maPrepare(&g));frame(232,80);assert(!maPrepare(&g));frame(240,80);assert(maPrepare(&g));unsigned checks=0;for(int y=-40;y<200;y++)for(int x=-40;x<280;x++)for(unsigned bg=0;bg<2;bg++){int n=maIndex(bg,x,y,240,80);if(x>=0&&x<240&&y>=0&&y<160)assert(n==-1);else{assert(n==(int)color(bg,x+240,y+80));checks++;}}
 assert(checks==76800);frame(520,80);assert(maPrepare(&g));assert(maIndex(1,-40,0,8,80)==(int)color(1,480,80));i[0x6b05]=0xb;assert(!maPrepare(&g));puts("SMA3 synthetic dispatcher: 76,800 verified exterior pixels across banked pages + overlay priority; center unchanged; camera wrap and transition rejection");}
