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

static uint8_t iw[0x8000];
static void stream(int x,int y){
 for(unsigned l=0;l<2;l++){
  unsigned a=0x200+0x90*l,bc=0x1e00+l*0x100+l+1;
  gba.memory.io[5+l]=bc;gba.memory.io[10+2*l]=x&7;gba.memory.io[11+2*l]=y&7;
  ptr(iw+a,mt);wr16(iw+a+4,TW);wr16(iw+a+6,TH);wr16(iw+a+0x24,x);wr16(iw+a+0x26,y);
  ptr(iw+a+0x28,l?bg:fg);wr16(iw+a+0x2c,W);wr16(iw+a+0x2e,H);
  for(int ty=y/8;ty<=(y+159)/8;ty++)for(int tx=x/8;tx<=(x+239)/8;tx++)
   wr16(vram+((bc>>8)&31)*2048+2*((ty-y/8)*32+tx-x/8),oracle(l,tx*8,ty*8));
 }
}
int main(void){
 fixture(2);memcpy(rom+0xac,"B3SE",4);gba.memory.romSize=sizeof rom;gba.memory.iwram=(uint32_t*)iw;
 ptr(rom+0xd0624,p);ptr(rom+0xd0628,p+36);
 gba.memory.io[0]=0x1f40;gba.memory.io[4]=0x1b0f;gba.memory.io[7]=0x1d0b;
 memset(iw,0,sizeof iw);
 for(unsigned i=0;i<128;i++)gba.video.oam.raw[4*i]=0x200;
 // Recognized ordinary HUD geometry: original grouping remains intact.
 unsigned at=0;uint16_t *o=gba.video.oam.raw;
 #define OBJ(A,B,C) do{o[at*4]=(A);o[at*4+1]=(B);o[at*4+2]=(C);at++;}while(0)
 OBJ(0x4000,0xc1fd,0x6200);OBJ(0x0008,0x4007,0x6220);
 for(unsigned x=28;x<=44;x+=8)OBJ(0x8000,x,0x71e4);
 for(unsigned x=28;x<=68;x+=8)OBJ(0x800e,x,0x61e4);
 OBJ(0x8000,92,0x61e4);OBJ(0x008e,0x4006,508);OBJ(0x808c,30,0x61e4);
 int x=403,y=267;stream(x,y);assert(!dmPrepare(&gba));stream(x+=8,y);assert(!dmPrepare(&gba));stream(x+=8,y+=8);assert(dmPrepare(&gba)&&dmStreamActive);
 assert(!dmHudReady()&&!azDimpsHudReady()); /* SA3 HUD identity not yet observed */
 int dx,dy;assert(!azDimpsHudShift(0,o[0],o[1],o[2],&dx,&dy));
 assert(!azDimpsHudShift(2,o[8],o[9],o[10],&dx,&dy));
 assert(!azDimpsHudShift(2,0x8000,28,0x65e4,&dx,&dy));
 unsigned checks=0;
 for(unsigned l=0;l<2;l++)for(int yy=-40;yy<200;yy++)for(int xx=-40;xx<280;xx++){
  int wx=x+xx,wy=y+yy;unsigned raw=oracle(l,wx,wy),px=(wx&7)^((raw&1024)?7:0),py=(wy&7)^((raw&2048)?7:0);
  unsigned n=rom[tile+32*(raw&1023)+py*4+px/2]>>(4*(px&1))&15;
  assert(azDimpsWorldIndex(l+1,xx,yy,x&7,y&7)==(n?(int)((raw>>12)*16+n):0));checks++;
 }
 // One native tile mismatch removes the streamed pair and HUD together.
 vram[0x1e*2048]^=1;assert(!dmStreamPrepare(&gba)&&!azDimpsHudReady());
 printf("%u exact SA3-shaped streamed scene pixels; original HUD retained; corrupted tile proof rejected.\n",checks);
}
