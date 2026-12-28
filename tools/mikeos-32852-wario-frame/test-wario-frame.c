#define GB_INTERNAL
#include "Core/gb.h"
#include <assert.h>
#include <stdio.h>
#ifndef W13_ENTRY_FIXTURE
struct exterior_pixel{uint32_t rgb;uint8_t raw,priority;};
#include "wario13-runtime.h"
#include "layers.h"
static struct exterior_pixel azgb_backdrop(GB_gameboy_t*g){return (struct exterior_pixel){g->background_palettes_rgb[g->cgb_mode?0:g->io_registers[GB_IO_BGP]&3],0,0};}
#include "wario-scene-frame.h"
#endif
static uint8_t rom[0x80000],ram[0x8000],sram[0x8000],vram[0x4000];
static void be(uint8_t*p,int n){p[0]=n>>8;p[1]=n;}
static unsigned key(int kind,int x,int y){
 unsigned index=(y/16)*256+x/16;
 unsigned block=(kind==3?sram[0x2000+index]:ram[index])&127;
 return block*4+(y/8%2)*2+x/8%2;
}
static void setpos(GB_gameboy_t*g,int kind,int x,int y,int table){
 if(kind==1){be(sram+0x902,x+80);be(sram+0x900,y+72);/* raw header origins intentionally remain stale */}
 else{be(ram+0xac6,x);be(ram+0xac4,y);}
 g->io_registers[GB_IO_SCX]=x;g->io_registers[GB_IO_SCY]=y;
 memset(vram+0x1800,0xfe,1024);memset(vram+0x3800,0xfe,1024);
 for(int yy=0;yy<144;yy+=8)for(int xx=0;xx<160;xx+=8){
  unsigned k=key(kind,x+xx,y+yy),p=0x1800+((y+yy)&255)/8*32+((x+xx)&255)/8;
  vram[p]=kind==3?ram[table+k]:sram[0xd00+k];
  if(g->cgb_mode)vram[p+0x2000]=kind==3?ram[0x3300+k]:((k*13)^0xab);
 }
}
static void init(GB_gameboy_t*g,int kind,bool cgb,int table){
 memset(g,0,sizeof *g);memset(rom,0,sizeof rom);memset(ram,0,sizeof ram);memset(sram,0,sizeof sram);
 memcpy(rom+0x134,kind==3?"WARIOLAND3":"WARIOLAND",kind==3?10:9);
 g->rom=rom;g->rom_size=sizeof rom;
 g->ram=ram;g->ram_size=cgb?sizeof ram:0x2000;g->mbc_ram=sram;g->mbc_ram_size=kind==3?sizeof sram:0x2000;
 g->vram=vram;g->vram_size=cgb?sizeof vram:0x2000;g->cgb_ram_bank=1;g->cgb_mode=cgb;
 g->io_registers[GB_IO_LCDC]=0xe3;g->io_registers[GB_IO_BGP]=0xe4;g->io_registers[GB_IO_WY]=128;g->io_registers[GB_IO_WX]=7;
 for(unsigned i=0;i<32;i++)g->background_palettes_rgb[i]=0xffca0000|i;
 for(unsigned i=0;i<0x1800;i++){vram[i]=i*19;vram[0x2000+i]=i*23;}
 for(unsigned i=0;i<0x2000;i++)ram[i]=(i*11+(i/256)*19)&0x8f;
 for(unsigned i=0;i<0x3000;i++)sram[0x2000+i]=((i*7+(i/256)*11)&31)|((i&1)?128:0);
 for(unsigned i=0;i<512;i++){
  sram[0xd00+i]=(i*11+i/4)%251;
  if(kind==3){ram[table+i]=(i*11+i/4)%251;ram[0x3300+i]=(i*13)^0xab;}
 }
 sram[0x8c3]=3;sram[0x804]=7;be(sram+0x953,512);be(sram+0x951,0);ram[0x9b]=2;ram[0x9c]=3;ram[0xb7]=0;ram[0xb6]=3;ram[0xb8]=1;ram[0xb9]=9;ram[0xc8]=3;ram[0xc9]=8;w13_reset(&w13_current);
}
static unsigned verify(GB_gameboy_t*g,int kind,int x,int y,int table){
 unsigned n=0;for(int yy=-48;yy<192;yy++)for(int xx=-80;xx<240;xx++){
  int wx=x+xx,wy=y+yy;struct exterior_pixel p;bool ok=w13_bg(g,xx,yy,&p);
  if(wx<w13_current.left||wx>=w13_current.right||wy<w13_current.top||wy>=w13_current.bottom){assert(!ok);continue;}
  unsigned k=key(kind,wx,wy);
  if(kind==1&&g->cgb_mode&&(!w13_current.other[k]||w13_current.votes[k]<3)){assert(!ok);continue;}
  unsigned at=kind==3?ram[0x3300+k]:g->cgb_mode?((k*13)^0xab)&255:0;
  uint8_t tile=kind==3?ram[table+k]:sram[0xd00+k];
  unsigned a=0x1000+(int8_t)tile*16+((at&8)?8192:0)+2*((wy&7)^((at&64)?7:0));
  unsigned bit=(wx&7)^((at&32)?0:7),raw=((vram[a]>>bit)&1)|(((vram[a+1]>>bit)&1)<<1);
  assert(ok&&p.raw==raw&&p.rgb==g->background_palettes_rgb[4*(at&7)+raw]&&p.priority==!!(at&128));n++;
 }return n;
}
int main(void){
 GB_gameboy_t g;
 for(int kind=1;kind<=3;kind+=2){
  int t=0x641,x=540,y=kind==1?240:64;
  init(&g,kind,kind==3,t);
  if(kind==1)g.io_registers[GB_IO_WY]=136;
  for(int i=0;i<4;i++){setpos(&g,kind,x+2*i,y,t);w13_begin(&g,&w13_current,kind);}
  assert(w13_current.valid);
  w13_frame_build(&g,&w13_current);assert(w13_frame.valid);
  for(int yy=0;yy<240;yy++)for(int xx=0;xx<320;xx++){
   struct exterior_pixel p;
   int rx=xx+w13_frame.x-w13_current.x,ry=yy+w13_frame.y-w13_current.y;
   assert(w13_bg(&g,rx,ry,&p));assert(w13_frame.pixels[yy*320+xx]==p.rgb);
  }
  static uint32_t scene[320*240],lcd[160*144];static bool valid[144];static uint8_t mask[144][320];
  for(int k=0;k<160*144;k++)lcd[k]=0xff123456+k;
  memset(valid,1,sizeof valid);
  for(int i=0;i<144;i++){g.wy_triggered=i>=136;w13_frame_observe(&g,i);}
  struct gb_layers layers=layers_auto_default();layers.layout=1;assert(w13_frame_compose(layers,scene,lcd,mask,valid));
  for(int i=0;i<w13_frame.world_rows;i++)assert(!memcmp(scene+(w13_frame.ny+i)*320+w13_frame.nx,lcd+i*160,160*4));
  for(int i=0;i<w13_frame.hud;i++)assert(!memcmp(scene+(240-w13_frame.hud+i)*320+80,lcd+(w13_frame.world_rows+i)*160,160*4));
  printf("WL%d frame compositor: 76800 pixels and native placement exact\n",kind);
 }
 return 0;
}
