#include <assert.h>
#include <stdio.h>
#include "auto-scene.h"
#include "kirby-gba-world.h"
static struct GBA g;
static uint32_t rom[0x800000/4],wram[0x40000/4],iwram[0x8000/4];
static uint16_t vram[0x10000/2];
static unsigned write16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;return n;}
static void write32(uint8_t*p,unsigned n){write16(p,n);write16(p+2,n>>16);}
static void fixtureLZ(uint8_t*out,const uint8_t*in,unsigned n){
 write32(out,(n<<8)|0x10);unsigned pos=4;
 for(unsigned i=0;i<n;){out[pos++]=0;for(unsigned j=0;j<8&&i<n;j++)out[pos++]=in[i++];}
}
static void literal(unsigned slot,unsigned addr){
 uint8_t*r=(uint8_t*)rom;unsigned pc=0x2a9cc+2*slot,at=0x2aa10+4*slot;
 write16(r+pc,0x4800|((at-((pc+4)&~3u))/4));write32(r+at,addr);
}
static unsigned oracleWord(int x,int y){
 unsigned mid=(((y>>4)*40+(x>>4))*19)%256;
 unsigned q=((y>>3)&1)*2+((x>>3)&1);
 return 1+(mid*4+q)%196+((mid&7)<<12)+((mid&3)<<10);
}
static void setpos(int x,int y){
 g.memory.io[12]=x&511;g.memory.io[13]=y&255;
 for(int yy=y&~7;yy<y+160;yy+=8)for(int xx=x&~7;xx<x+240;xx+=8){
  unsigned tx=(xx&511)>>3,ty=(yy&255)>>3;
  unsigned block=tx/32;
  vram[(0x2000+0x800*block)/2+(ty&31)*32+(tx&31)]=oracleWord(xx,yy);
 }
}
int main(void){
 uint8_t*r=(uint8_t*)rom,*e=(uint8_t*)wram,*i=(uint8_t*)iwram,*v=(uint8_t*)vram;
 g.memory.rom=rom;g.memory.romSize=sizeof rom;g.memory.wram=wram;g.memory.iwram=iwram;g.video.vram=vram;
 memcpy(r+0xac,"A7KE",4);g.memory.io[0]=0x400;g.memory.io[6]=0x4400;
 write32(i+0x20,0x02001000);write32(i+0x40,0x08040000);literal(0,0x03000020);literal(1,0x03000040);literal(2,0x02008000);
 uint8_t*h=r+0x40000;h[5]=1;write32(h+8,0x08041000);write16(h+0x14,40);write16(h+0x16,16);write32(h+0x1c,0x08045000);write32(h+0x20,0x08042000);
 for(unsigned c=0;c<40*16;c++){write16(e+0x1000+4*c,c*19%256);e[0x1000+4*c+2]=c%8;e[0x1000+4*c+3]=c%4;}
 for(unsigned id=0;id<256;id++)for(unsigned q=0;q<4;q++)write16(e+0x8000+8*id+2*q,1+(id*4+q)%196+((id&7)<<12)+((id&3)<<10));
 fixtureLZ(r+0x41000,e+0x1000,40*16*4);fixtureLZ(r+0x42000,e+0x8000,256*8);
 for(unsigned j=0;j<0x2000;j++)v[j]=j*17+j/5;
 unsigned compared=0,foreign=0;
 for(int f=0;f<8;f++){
  int x=160+f*2,y=32;setpos(x,y);
  assert(kgaPrepare(&g)==(f>=3));
  if(f<3)continue;
  for(int yy=-40;yy<200;yy++)for(int xx=-40;xx<280;xx++){
   int wx=x+xx,wy=y+yy;
   if(wx<0||wx>=640||wy<0||wy>=256){assert(kgaIndex(&g,xx,yy)==0);foreign++;continue;}
   unsigned word=oracleWord(wx,wy),px=(wx&7)^((word&0x400)?7:0),py=(wy&7)^((word&0x800)?7:0);
   unsigned n=(v[(word&1023)*32+py*4+px/2]>>(4*(px&1)))&15;
   assert(kgaIndex(&g,xx,yy)==(int)(n?16*(word>>12)+n:0));compared++;
  }
 }
 /* Stationary can qualify with structural provenance; mismatch or room
  * pointer movement revokes immediately, and no unverified candidate wins. */
 kgaReset();for(int f=0;f<4;f++){setpos(160,32);assert(kgaPrepare(&g)==(f==3));}
 write32(i+0x20,0x02003000);assert(!kgaPrepare(&g));
 write32(i+0x20,0x02001000);
 kgaReset();memcpy(e+0x3000,e+0x1000,40*16*4);write32(i+0x60,0x02003000);literal(3,0x03000060);assert(!kgaPrepare(&g)&&!kgaConfirm);
 write32(i+0x60,0);
 kgaReset();e[0x8000]^=1;assert(!kgaPrepare(&g)&&!kgaConfirm);e[0x8000]^=1;
 kgaReset();r[0xac]='B';assert(!kgaPrepare(&g)&&!kgaConfirm);r[0xac]='A';
 kgaReset();r[0x42000]=0x11;assert(!kgaPrepare(&g)&&!kgaConfirm);r[0x42000]=0x10;
 printf("Kirby GBA %u exact synthetic pixel samples, %u authored-bound rejections, pointer/ambiguity/table/header/malformed-LZ gates passed\n",compared,foreign);
}
