#include <assert.h>
#include <stdio.h>
#include "mario-world.h"
static struct GBA g;static uint8_t e[0x40000],i[0x8000],r[0x800000],v[0x18000];static uint8_t*s=i+0x2240;
static void p16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}static void p32(uint8_t*p,unsigned v){p16(p,v);p16(p+2,v>>16);}
static unsigned tile(int x,int y){return (unsigned)((x/2*17+y/2*29)%127+1);}
static unsigned word(int x,int y){unsigned id=tile(x,y),q=(x&1)*2+(y&1);return id*4+q+((id&3)<<12)+((id&1)?0x400:0)+((id&2)?0x800:0);}
static unsigned color(int x,int y){unsigned w=word(x/8,y/8);unsigned px=(x&7)^((w&0x400)?7:0),py=(y&7)^((w&0x800)?7:0);unsigned n=v[(w&1023)*32+py*4+px/2]>>(4*(px&1))&15;return n?((w>>12)*16+n):0;}
static void setup(void){g.memory.wram=(uint32_t*)e;g.memory.iwram=(uint32_t*)i;g.memory.rom=(uint32_t*)r;g.memory.romSize=sizeof r;g.video.vram=(uint16_t*)v;memcpy(r+0xac,"AX4E",4);r[0xbc]=1;s[0x1534]=0x1a;s[0x18a6]=4;p16(s+0xb66,0xd442);p32(r+0x124c64,0x08140000);
 for(unsigned id=1;id<128;id++)for(unsigned q=0;q<4;q++)p16(r+0x140000+id*8+q*2,id*4+q+((id&3)<<12)+((id&1)?0x400:0)+((id&2)?0x800:0));
 for(unsigned page=0;page<4;page++){p32(r+0x1250d0+page*4,0x0202e000+page*0x400);for(unsigned y=0;y<64;y++)for(unsigned x=0;x<16;x++)e[0x2e000+page*0x400+y*16+x]=tile(page*32+x*2,y*2);}
 g.memory.io[0]=0x200;g.memory.io[5]=0xd442;
 for(unsigned j=0;j<512;j++)for(unsigned k=0;k<32;k++)v[32*j+k]=(uint8_t)((j+k)%239+1);
}
static void frame(int cx,int cy){p16(s+0x1510,cx);p16(s+0x1514,cy);g.memory.io[10]=cx&511;g.memory.io[11]=cy&511;for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){unsigned tx=x&63,ty=y&63;p16(v+0xa000+((ty/32)*2+tx/32)*0x800+2*((ty&31)*32+(tx&31)),word(x,y));}}
static void testMap(void){
 memset(i,0,sizeof i);memset(v,0,sizeof v);memset(g.memory.io,0,sizeof g.memory.io);maReset();
 s[0x1534]=0x11;p16(s+0x1510,8);p16(s+0x1514,265);
 g.memory.io[4]=0xd600;g.memory.io[5]=0xda03;g.memory.io[9]=392;g.memory.io[10]=8;g.memory.io[11]=265;
 /* BG1 character block 0, map at 0xd000, tile page y32..55. */
 memset(v+32,0x11,32);memset(v+64,0x22,32);
 /* Current map loader authenticates live WRAM metatiles against native
  * words; independently provide known authored grass and exterior table. */
 memset(e+0x2e000,0x42,0x400);
 memset(e+0x32000,0,0x400);
 for(unsigned q=0;q<4;q++){p16(r+0x140000+0x42*8+q*2,1);p16(r+0x138510+0x42*8+q*2,2);}
 MA_BG b={0xd000,0,512,512,0,0};
 for(unsigned y=32;y<56;y++)for(unsigned x=0;x<32;x++)p16(v+b.sc+((y/32)*2+x/32)*0x800+2*((y&31)*32+(x&31)),1);
 g.memory.io[0]=0x1300;assert(maPrepare(&g)&&ma4Map&&ma4Origin==33);
 g.memory.io[0]=0x1b00;assert(maPrepare(&g)&&ma4Map&&ma4Origin==33);
 assert(maIndex(1,0,0,8,265)==-1);
 assert(maIndex(1,-8,-9,8,265)==1&&maIndex(1,-9,-9,8,265)==2);
 assert(maIndex(1,239,-10,8,265)==2);
 assert(maIndex(0,-8,-9,0,392)==0);
 /* Before status-pane scroll completes, centered map origin remains stable. */
 g.memory.io[9]=386;assert(maPrepare(&g)&&ma4Map&&!ma4MapStatus&&ma4Origin==33);
 g.memory.io[9]=392;assert(maPrepare(&g)&&ma4Map&&ma4Origin==33);
 g.memory.io[0]=0x3b00;assert(maPrepare(&g)&&ma4Map&&maIndex(1,0,0,8,265)==-1);
 /* Wrong native tile proves source is stale: no exterior or copied map. */
 p16(v+b.sc+((33/32)*2)*0x800+2*((33&31)*32+1),3);
 assert(maPrepare(&g)&&ma4FrameOnly&&!ma4Map&&ma4Origin==33);
 p16(v+b.sc+((33/32)*2)*0x800+2*((33&31)*32+1),1);
 g.memory.io[0]=0x1b00;s[0x1a73]=1;assert(!maPrepare(&g));
 puts("SMA4 exact map words, native protection, authentic exterior, stable origin, status loading and stale source fallback");
}
int main(void){setup();frame(224,280);assert(maPrepare(&g));frame(232,280);assert(maPrepare(&g));frame(240,280);assert(maPrepare(&g));unsigned checks=0;for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){int n=maIndex(1,x,y,240,280);if(x>=0&&x<240&&y>=0&&y<160)assert(n==-1);else{assert(n==(int)color(x+240,y+280));checks++;}assert(maIndex(0,x,y,240,280)==-1);}
 assert(checks==38400);
 /* Equal live BG map, distinct guest transition state, no camera reset. */
 g.memory.io[4]=0x9400; s[0x1534]=0x1b; assert(maPrepare(&g)&&ma4FrameLevel&&ma4Origin==40);
 s[0x1534]=0x1a;frame(520,280);assert(maPrepare(&g));assert(maIndex(1,-40,0,8,280)==(int)color(480,280));s[0x1a73]=1;assert(!maPrepare(&g));testMap();puts("SMA4 synthetic dispatcher: 38,400 actual exterior samples, screen-page wrap, native-center fallback, vertical room rejection");}
