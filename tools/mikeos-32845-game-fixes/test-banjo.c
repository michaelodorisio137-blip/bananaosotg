#include <assert.h>
#include <stdio.h>
#include "banjo-world.h"
#define W 40
#define H 24
#define NT 128
#define NM 64
static uint8_t rom[131072],wram[262144],vram[98304],snapshot[98304];
static struct GBA g;
static unsigned rnd=0x4a27f1,raw;
static unsigned rand32(void){rnd^=rnd<<13;rnd^=rnd>>17;rnd^=rnd<<5;return rnd;}
static void w16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void w32(uint8_t*p,unsigned n){w16(p,n);w16(p+2,n>>16);}
static void ptr(uint8_t*p,unsigned n){w32(p,0x08000000+n);}
static unsigned word(int x,int y){
 unsigned id=bj16(rom+0x8000+2*(y/4*W+x/4));
 return bj16(rom+0x4000+2*(id*16+(y%4)*4+x%4));
}
static void scene(int x,int y){
 w16(wram+0x1468,x);w16(wram+0x146a,y);
 g.memory.io[8]=x&255;g.memory.io[9]=y&255;
 for(int ty=y/8;ty<=(y+159)/8;ty++)for(int tx=x/8;tx<=(x+239)/8;tx++)w16(vram+0xc000+2*((ty&31)*32+(tx&31)),word(tx,ty));
}
static int expected(int wx,int wy){
 if(wx<0||wy<0||wx>=W*32||wy>=H*32)return 0;
 unsigned raw=word(wx/8,wy/8),tile=raw&1023,px=(wx&7)^((raw&1024)?7:0),py=(wy&7)^((raw&2048)?7:0);
 unsigned n=(vram[tile*32+py*4+px/2]>>(4*(px&1)))&15;return n?((raw>>12)*16+n):0;
}
static void fixture(unsigned z){
 memset(&g,0,sizeof g);memset(rom,0,sizeof rom);memset(wram,0,sizeof wram);memset(vram,0,sizeof vram);
 g.memory.rom=(uint32_t*)rom;g.memory.romSize=sizeof rom;g.memory.wram=(uint32_t*)wram;g.video.vram=(uint16_t*)vram;
 memcpy(rom+0xa0,"BANJOTEST",9);g.memory.io[0]=0x100;g.memory.io[4]=0x1800;
 uint8_t*h=wram+0x2000;w16(h,NT);w16(h+2,NM);w16(h+8,1);w16(h+10,W);w16(h+12,H);h[15]=z==2?2:z==1?1:0;ptr(h+24,0x100);ptr(h+28,0x1000);ptr(h+32,0x4000);ptr(h+76,0x8000);
 for(unsigned i=0;i<NT*32;i++)vram[i]=rand32();
 if(z==2){
  unsigned p=0x1000;w32(rom+p,0x28|(NT*32<<8));rom[p+4]=1;rom[p+5]=0xc0;rom[p+6]=0x12;rom[p+7]=0x34;p+=8;
  for(unsigned i=0;i<NT*32;i+=32){uint32_t word=rand32();w32(rom+p,word);p+=4;for(unsigned k=0;k<32;k++)vram[i+k]=(word>>(31-k)&1)?0x34:0x12;}
 }else if(z==3){
  w16(h,NT-1);ptr(h+44,0xa000);w32(rom+0xa000,1);w16(rom+0xa004,2);w16(rom+0xa006,4);ptr(rom+0xa008,0xa100);
  memset(rom+0xa100,0x12,32);memcpy(rom+0xa120,vram,32);
  memcpy(rom+0x1000,vram+32,(NT-1)*32);
 }else if(!z)memcpy(rom+0x1000,vram,NT*32);
 else{unsigned p=0x1000;w32(rom+p,0x10|(NT*32<<8));p+=4;for(unsigned i=0;i<NT*32;i+=8){rom[p++]=0;memcpy(rom+p,vram+i,8);p+=8;}}
 for(unsigned i=0;i<NM*16;i++)w16(rom+0x4000+2*i,(rand32()%NT)|((rand32()&63)<<10));
 for(unsigned i=0;i<W*H;i++)w16(rom+0x8000+2*i,rand32()%NM);
 bjReset();
}
int main(void){
 unsigned n=0;
 for(unsigned z=0;z<4;z++){
 fixture(z);int x=248,y=264;
 scene(x,y);assert(!bjPrepare(&g));scene(x+=8,y);assert(!bjPrepare(&g));scene(x+=8,y+=8);assert(bjPrepare(&g));
 assert(azBanjoWorldActive());int cx,cy;assert(azBanjoWorldCamera(0,&cx,&cy)&&cx==x&&cy==y);
 memcpy(snapshot,vram,sizeof vram);
 for(int yy=-40;yy<200;yy++)for(int xx=-40;xx<280;xx++)if(xx<0||xx>=240||yy<0||yy>=160){assert(azBanjoWorldIndex(0,xx,yy,x,y)==expected(x+xx,y+yy));n++;}
 assert(!memcmp(snapshot,vram,sizeof vram));assert(azBanjoWorldIndex(0,-1,-1,x+1,y)==-1);
 unsigned off=0xc000+2*((y/8&31)*32+(x/8&31));vram[off]^=1;assert(!bjPrepare(&g));
 fixture(z);wram[0x2000+92]=1;scene(248,264);assert(!bjPrepare(&g));assert(!azBanjoWorldActive());
 }
 printf("%u exterior pixels match independent room map oracle, raw/LZ77/Huffman/animation, camera wrap, non-mutating, malformed map and static HUD rejection\n",n);
}
