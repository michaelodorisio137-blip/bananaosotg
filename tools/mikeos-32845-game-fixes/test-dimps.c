#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "dimps-world.h"
#define N 1048576
#define TW 12
#define TH 12
#define W 10
#define H 6
#define NT 128
#define NM 80
static uint8_t rom[N],vram[98304],vsave[98304];
static struct GBA gba;
static unsigned mt,fg,bg,tile,p;
static void wr16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}
static void wr32(uint8_t*p,unsigned v){wr16(p,v);wr16(p+2,v>>16);}
static void ptr(uint8_t*p,unsigned v){wr32(p,0x08000000+v);}
static unsigned rng=0x74321157;
static unsigned rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static unsigned bpp;
static void fixture(unsigned b){
 memset(rom,0,sizeof rom);memset(vram,0,sizeof vram);memset(&gba,0,sizeof gba);memcpy(rom+0xa0,"SONIC TEST",10);bpp=b;
 unsigned pal=0x100,tileend;
 tile=pal+512;tileend=tile+NT*32;unsigned hm=tileend,ang=hm+NT*8,flags=0;
 mt=ang+NT;
 if(b==2){flags=mt;mt+=NT*2;}
 fg=mt+NM*TW*TH*2;bg=fg+W*H*b;p=bg+W*H*b;
 if(b==1){flags=p;p+=NT*2;}
 for(unsigned i=0;i<NT*32;i++)rom[tile+i]=rnd();
 for(unsigned i=0;i<NM*TW*TH;i++)wr16(rom+mt+i*2,(rnd()%NT)|((rnd()&63)<<10));
 for(unsigned l=0;l<2;l++)for(unsigned i=0;i<W*H;i++){unsigned v=rnd()%NM;unsigned off=(l?bg:fg)+i*b;if(b==2)wr16(rom+off,v);else rom[off]=v;}
 for(unsigned l=0;l<2;l++){uint8_t*d=rom+p+l*36;wr16(d,TW);wr16(d+2,TH);ptr(d+8,tile);wr32(d+12,NT*32);ptr(d+16,pal);wr16(d+22,256);ptr(d+24,mt);ptr(d+28,l?bg:fg);wr16(d+32,W);wr16(d+34,H);}
 uint8_t*c=rom+p+72;ptr(c,hm);ptr(c+4,ang);ptr(c+8,mt);ptr(c+12,fg);ptr(c+16,bg);ptr(c+20,flags);wr16(c+24,W);wr16(c+26,H);
 gba.memory.rom=(uint32_t*)rom;gba.memory.romSize=262144;gba.video.vram=(uint16_t*)vram;
 gba.memory.io[0]=0x100;gba.memory.io[4]=0x0800;memcpy(vram,rom+tile,NT*32);
 dmReset();
}
static unsigned oracle(unsigned l,int wx,int wy){
 unsigned x=wx/8,y=wy/8,cell=(y/TH)*W+x/TW,off=(l?bg:fg)+cell*bpp;
 unsigned id=rom[off];if(bpp==2)id|=rom[off+1]<<8;
 return dm16(rom+mt+2*(id*TW*TH+(y%TH)*TW+x%TW));
}
static void native(int x,int y){
 gba.memory.io[8]=x%256;gba.memory.io[9]=y%256;
 for(int ty=y/8;ty<=(y+159)/8;ty++)for(int tx=x/8;tx<=(x+239)/8;tx++)
 wr16(vram+16384+2*((ty%32)*32+tx%32),oracle(0,tx*8,ty*8));
}
static int expected(int wx,int wy){
 if(wx<0||wy<0||wx>=W*TW*8||wy>=H*TH*8)return 0;
 unsigned raw=oracle(0,wx,wy);
 unsigned px=wx&7,py=wy&7;
 if(raw&1024)px=7-px;if(raw&2048)py=7-py;
 unsigned v=rom[tile+32*(raw&1023)+py*4+px/2];v=(px&1?v>>4:v&15);return v?v+(raw>>12)*16:0;
}
int main(void){
 unsigned count=0;
 for(unsigned b=1;b<=2;b++){
 fixture(b);int x=248,y=264;
 native(x,y);assert(!dmPrepare(&gba));assert(!dmPrepare(&gba)); // scan+first proof
 native(x+=8,y);assert(!dmPrepare(&gba));native(x+=8,y+=8);assert(dmPrepare(&gba));
 assert(azDimpsWorldActive());int cx,cy;assert(azDimpsWorldCamera(0,&cx,&cy)&&cx==x&&cy==y);assert(!azDimpsWorldCamera(1,&cx,&cy));
 memcpy(vsave,vram,sizeof vram);
 for(int yy=-40;yy<200;yy++)for(int xx=-40;xx<280;xx++)if(xx<0||xx>=240||yy<0||yy>=160){
  assert(azDimpsWorldIndex(0,xx,yy,x%256,y%256)==expected(x+xx,y+yy));count++;
 }
 assert(!memcmp(vsave,vram,sizeof vram));
 assert(azDimpsWorldIndex(0,-1,-1,(x+1)%256,y%256)==-1);
 // Invalid visible map must immediately revoke.
 unsigned off=16384+2*(((y/8)%32)*32+(x/8)%32);vram[off]^=1;assert(!dmPrepare(&gba));assert(azDimpsWorldIndex(0,-1,-1,x%256,y%256)==-1);
 fixture(b);rom[p+36+32]^=1;native(248,264);for(int i=0;i<4;i++)assert(!dmPrepare(&gba));assert(dmCount==0);
 }
 /* Noncontiguous map descriptors from the independently documented
  * stage pointer table, with inherited second-plane art and a relocated
  * animated-character set. The old contiguous triad path cannot accept it. */
 fixture(2);
 memcpy(rom+0xac,"A2NE",4);gba.memory.romSize=sizeof rom;
 unsigned d=0x81000,e=0x82000,anim=0x90000;
 memcpy(rom+d,rom+p,36);memcpy(rom+e,rom+p+36,36);memset(rom+p,0,0x64);
 wr16(rom+d+4,32);rom[d+6]=2;rom[d+7]=4;
 memcpy(rom+anim,rom+tile,NT*32);
 for(unsigned i=0;i<32;i++)rom[anim+NT*32+i]=rnd();
 ptr(rom+d+8,anim);wr32(rom+e+8,0);wr32(rom+e+12,0);wr32(rom+e+16,0);
 ptr(rom+0xd5ce4,d);ptr(rom+0xd5ce8,e);
 memcpy(vram+(NT-1)*32,rom+anim+NT*32,32);
 int x=248,y=264;native(x,y);assert(!dmPrepare(&gba));assert(dmTableFound&&dmCount==1);
 native(x+=8,y);assert(!dmPrepare(&gba));native(x+=8,y+=8);assert(dmPrepare(&gba));
 unsigned changed=0;
 for(int yy=-40;yy<200;yy++)for(int xx=-40;xx<280;xx++)if(xx<0||xx>=240||yy<0||yy>=160){
  int wx=x+xx,wy=y+yy;unsigned raw=oracle(0,wx,wy),px=wx&7,py=wy&7;
  px^=(raw&0x400)?7:0;py^=(raw&0x800)?7:0;
  unsigned val=vram[(raw&1023)*32+py*4+px/2]>>(4*(px&1))&15;
  assert(azDimpsWorldIndex(0,xx,yy,x%256,y%256)==(val?(int)((raw>>12)*16+val):0));
  changed+=azDimpsWorldIndex(0,xx,yy,x%256,y%256)!=expected(wx,wy);count++;
 }
 assert(changed>0);
 printf("Relocated descriptors, actual pointer-table shape, inherited art and %u animated-pixel differences passed.\n",changed);
 printf("%u independently checked exterior pixels; both layout variants, ring wrap, non-mutating, bad descriptor/visible map and stale scroll rejection passed\n",count);
}
