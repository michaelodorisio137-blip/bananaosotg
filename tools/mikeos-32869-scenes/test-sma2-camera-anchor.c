#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mario-world.h>
static struct GBA g;
static uint8_t e[0x40000],i[0x8000],r[0x400000],v[0x18000];
static void put16(uint8_t*p,unsigned val){p[0]=val;p[1]=val>>8;}
static void put32(uint8_t*p,unsigned val){put16(p,val);put16(p+2,val>>16);}
static unsigned raw(int x,int y){unsigned id=(x*17+y*23+3)%63+1;return id;}
static unsigned oracle(int x,int y){unsigned id=raw(x/2,y/2),q=(x&1)*2+(y&1);return 4*id+q+((id&3)<<12)+((id&1)?0x400:0)+((id&2)?0x800:0);}
static unsigned priority(int x,int y){unsigned id=raw(x/2,y/2),q=(x&1)*2+(y&1);return (id>>(3-q))&1;}
static void setup(void){
 memset(&g,0,sizeof g);g.memory.wram=(uint32_t*)e;g.memory.iwram=(uint32_t*)i;g.memory.rom=(uint32_t*)r;g.memory.romSize=sizeof r;g.video.vram=(uint16_t*)v;
 memcpy(r+0xac,"AA2E",4);i[0x2bc6]=0x24;put32(i+0x3f98,0x03004378);uint8_t*s=i+0x4378;
 s[0x1175]=4;s[0x1176]=1;
 for(unsigned id=1;id<64;id++){
  put32(s+0xe8+id*4,0x08010000+id*8);put32(s+0x8f0+id*4,0x08011000+id);r[0x11000+id]=id;
  for(unsigned q=0;q<4;q++)put16(r+0x10000+id*8+q*2,4*id+q+((id&3)<<12)+((id&1)?0x400:0)+((id&2)?0x800:0));
 }
 for(unsigned y=0;y<27;y++)for(unsigned x=0;x<64;x++)e[0x2800+(x/16)*432+y*16+x%16]=raw(x,y);
 /* Two 512×512, 4bpp BGs; 0x8000 and 0xa000 screen bases. */
 g.memory.io[0]=0x300;g.memory.io[4]=0xd041;g.memory.io[5]=0xd442;
 for(unsigned j=0;j<256;j++)for(unsigned k=0;k<32;k++)v[j*32+k]=(uint8_t)((j+k)%239+1);
 memset(v+0xf8*32,0,32);
}
static void frame(int cx,int cy){
 put16(i+0x2c04,cx);put16(i+0x2c08,cy);for(unsigned bg=0;bg<2;bg++){
  g.memory.io[8+bg*2]=cx&511;g.memory.io[9+bg*2]=cy&511;
  unsigned base=bg?0xa000:0x8000;
  for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
   unsigned tx=x&63,ty=y&63,o=base+((ty/32)*2+tx/32)*0x800+2*((ty&31)*32+(tx&31));
   put16(v+o,(unsigned)bg==priority(x,y)?oracle(x,y):0xf8);
  }
 }
}
static int expected(unsigned bg,int wx,int wy){unsigned w=bg==priority(wx/8,wy/8)?oracle(wx/8,wy/8):0xf8;unsigned px=(wx&7)^((w&0x400)?7:0),py=(wy&7)^((w&0x800)?7:0),n=v[(w&1023)*32+py*4+px/2]>>(4*(px&1))&15;return n?((w>>12)*16+n):0;}
int main(void){
 setup();frame(224,80);assert(!maPrepare(&g));frame(232,80);assert(!maPrepare(&g));frame(240,80);assert(maPrepare(&g));unsigned checked=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++)for(unsigned bg=0;bg<2;bg++){
  int got=maIndex(bg,x,y,240,80);if(x>=0&&x<240&&y>=0&&y<160){assert(got==-1);continue;}
  assert(got==expected(bg,x+240,y+80));checked++;
 }
 assert(checked==76800);assert(maIndex(0,-20,0,241,80)==-1);frame(520,80);assert(maPrepare(&g));assert(maIndex(0,-40,0,8,80)==expected(0,480,80));
 /* Validate clamped canvas over every legal near-bottom camera and
  * every exterior sample. All 240 output rows remain within authored
  * 432px height without borrowing fabricated ground. */
 unsigned edgeChecked=0;
 for(int cy=230;cy<=272;cy++){
  frame(240,cy);assert(maPrepare(&g));
  int oy=maNativeY();
  assert(oy==(cy>232?cy-192:40));
  assert(cy-oy>=0 && cy+239-oy<432);
  for(int y=-oy;y<240-oy;y++)for(int x=-40;x<280;x++)for(unsigned bg=0;bg<2;bg++){
   int got=maIndex(bg,x,y,240&511,cy&511);
   if(x>=0&&x<240&&y>=0&&y<160){assert(got==-1);continue;}
   assert(got==expected(bg,x+240,y+cy));edgeChecked++;
  }
 }
 assert(edgeChecked==43*76800);
 puts("SMA2 near-bottom vertical clamp: 3,302,400 authored exterior pixels, all 43 camera positions, native center fallback");
 /* Unmapped revision, non-gameplay state, changed native data, invalid pointer,
  * and camera disagreement all reject instead of rendering stale data. */
 i[0x2bc6]=0x23;assert(!maPrepare(&g));i[0x2bc6]=0x24;
 frame(520,88);assert(!maPrepare(&g));frame(528,88);assert(!maPrepare(&g));frame(536,88);assert(maPrepare(&g));
 unsigned o=0x8000+((11/32)*2+((536/8)&63)/32)*0x800+2*((11&31)*32+((536/8)&31));v[o]^=1;assert(!maPrepare(&g));v[o]^=1;
 r[0xbc]=1;assert(!maPrepare(&g));r[0xbc]=0;g.memory.io[8]^=1;assert(!maPrepare(&g));
 puts("SMA2 synthetic actual provider entry: 76,800 genuine exterior samples and native-center fallback; movement, wrap, invalid revision/state/native map/camera reject");
 return 0;
}
