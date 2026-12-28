#define GB_INTERNAL
#include "Core/gb.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct exterior_pixel{uint32_t rgb;uint8_t raw,priority;};
#include "wario13-runtime.h"
#include "layers.h"
static struct exterior_pixel azgb_backdrop(GB_gameboy_t*g){return(struct exterior_pixel){g->background_palettes_rgb[0],0,0};}
static bool azgb_obj_native_overlap(GB_gameboy_t*g,unsigned y){(void)g;(void)y;return false;}
#include "wario-scene-frame.h"
#include "wl1-overworld.h"
#include "wl1-re-scene.h"
/* Entirely synthetic memory fixture, no ROM, graphical assets or music. */
static GB_gameboy_t g;
static uint8_t ram[0x8000],sram[0x2000],vram[0x4000];
static uint32_t lcd[160*144],out[320*240];
static uint8_t mask[144][320];static bool valid[144];
static void be(uint8_t*p,unsigned n){p[0]=n>>8;p[1]=n;}
static unsigned raw_block(unsigned col,unsigned row){
 if(row<15)return col==0?6:127;
 if(row==15)return 2;
 if(row==18&&col==9)return 30;
 if(row==19&&col==10)return 31;
 if(row==20&&col==14)return 29;
 return 8+(row+col)%40;
}
static unsigned expected_block(unsigned col,unsigned row){
 if((row&15)==2&&raw_block(col,row)==30)return 0xa0|(col&15); /* $FF periodic remap */
 if((row&15)==3&&raw_block(col,row)==31)return 43;   /* indexed secondary remap */
 if(row==20&&col==14)return 0x84; /* bank6 alternate block */
 return raw_block(col,row);
}
static void expected_cell(int x,int y,uint8_t*t,uint8_t*a){
 unsigned c=expected_block(x/16,y/16),k=(y&8?2:0)+(x&8?1:0);
 if(c>=128){*t=0x20+(c-128)*4+k;*a=0x08|(c&3);}
 else if(c==127){*t=0x0d;*a=2;}
 else{*t=(c*4+k)%251;*a=c==2?8:((c&3)|8);}
}
static void init(void){
 memset(&g,0,sizeof g);memset(ram,0,sizeof ram);memset(sram,0,sizeof sram);memset(vram,0,sizeof vram);
 g.ram=ram;g.ram_size=sizeof ram;g.mbc_ram=sram;g.mbc_ram_size=sizeof sram;g.vram=vram;g.vram_size=sizeof vram;g.cgb_mode=true;g.hram[0x1a]=0x46;
 wl1_re=true; /* production identification is independently hash-gated */
 sram[0x8c3]=3;sram[0x804]=7;be(sram+0x902,96+80);be(sram+0x900,240+72);
 g.io_registers[GB_IO_LCDC]=0xe3;g.io_registers[GB_IO_SCX]=96;g.io_registers[GB_IO_SCY]=240;g.io_registers[GB_IO_WY]=136;g.io_registers[GB_IO_WX]=7;
 for(unsigned i=0;i<32;i++)g.background_palettes_rgb[i]=0xff7ab000|i;
 for(unsigned row=0;row<32;row++)for(unsigned col=0;col<256;col++)ram[row*256+col]=raw_block(col,row);
 for(unsigned i=0;i<2048;i++)ram[0x7800+i]=i&127;
 /* $D800 table uses row parity in upper bit. Override deliberately distinct. */
 ram[0x7800+((18&15)>>1)*256+30]=0xff;
 ram[0x7800+((19&15)>>1)*256+128+31]=0xc0;
 for(unsigned i=0;i<16;i++)ram[0x7700+0x40+i]=43;
 ram[0x6800+(20-17)*256+14]=0x84;
 for(unsigned c=0;c<128;c++)for(unsigned k=0;k<4;k++){
  sram[0xd00+c*4+k]=c==127?0x0d:(c*4+k)%251;
  ram[0x7000+c*4+k]=c==127?2:c==2?8:((c&3)|8);
 }
 for(unsigned c=128;c<192;c++)for(unsigned k=0;k<4;k++){
  ram[0x7300+(c-128)*4+k]=0x20+(c-128)*4+k;ram[0x7600+(c-128)*4+k]=8|(c&3);
 }
 /* Bank zero tile 0D is genuinely blank; bank one uses simple patterns,
  * its top-row sky tile IDs 8-11 are blank with palette 0 raw 0. */
 for(unsigned t=0;t<256;t++){
  unsigned addr=0x2000+0x1000+(int8_t)t*16;
  for(unsigned q=0;q<16;q++)vram[addr+q]=(t>=8&&t<=11)?0:(uint8_t)(t*7+q*17);
 }
 /* Independent source oracle writes exact visible tile+attribute data. */
 memset(vram+0x1800,0xfe,1024);memset(vram+0x3800,0xfe,1024);
 for(int yy=0;yy<136;yy+=8)for(int xx=0;xx<160;xx+=8){
  uint8_t t,a;expected_cell(96+xx,240+yy,&t,&a);
  unsigned p=w13_vp(0xe3,96+xx,240+yy);vram[p]=t;vram[p+0x2000]=a;
 }
 for(unsigned x=0;x<20;x++){vram[0x1c00+x]=x==1?0x31:0x30;vram[0x3c00+x]=0;}
 memset(vram+0x1300,0,32);vram[0x1310]=0x80;
 for(unsigned i=0;i<160*136;i++)lcd[i]=0xff923400|i;
 for(unsigned i=160*136;i<160*144;i++)lcd[i]=g.background_palettes_rgb[0];
 lcd[136*160+8]=g.background_palettes_rgb[1];
 memset(valid,1,sizeof valid);
}
static void map_fixture(struct gb_layers l){
 memset(vram,0,sizeof vram);sram[0x8c3]=1;sram[0x79c]=2;g.io_registers[GB_IO_LCDC]=0xc3;g.io_registers[GB_IO_SCX]=96;g.io_registers[GB_IO_SCY]=112;
 static const unsigned k[]={0,31,64,160,480,960,992,1007,1023,13};
 static const uint8_t t[]={0x80,0x85,0x89,0xb9,0x88,0x73,0x76,0x7e,0x75,0xaa};
 static const uint8_t a[]={8,8,8,8,8,0,0,0,0,0};
 for(unsigned i=0;i<sizeof k/sizeof*k;i++){vram[0x1800+k[i]]=t[i];vram[0x3800+k[i]]=a[i];}
 for(unsigned i=0;i<144;i++)wl1_overworld_observe(&g,i,true);
 assert(wl1_map.valid&&wl1_map.complete&&wl1_map.water==0xaa);
 assert(wl1_overworld_compose_from(l,out,lcd,96,112));
 for(unsigned y=0;y<144;y++)assert(!memcmp(out+(y+96)*320+128,lcd+y*160,160*sizeof(uint32_t)));
 assert(out[0]==g.background_palettes_rgb[0]);
 assert(!wl1_overworld_compose(l,out,96,112)); /* explicit native source required */
 vram[0x180d]^=1;wl1_overworld_observe(&g,0,true);assert(!wl1_map.valid);
}
int main(void){
 init();
 unsigned n=0;
 for(int y=160;y<480;y+=8)for(int x=0;x<512;x+=8){
  uint8_t t,a,et,ea;expected_cell(x,y,&et,&ea);assert(wl1_re_cell(&g,x,y,&t,&a));if(t!=et||a!=ea){fprintf(stderr,"mismatch %d,%d got %u/%u expected %u/%u\n",x,y,t,a,et,ea);return 2;}n++;
 }
 assert(wl1_re_frame_build(&g));assert(w13_frame.re&&w13_frame.hud==8&&w13_frame.world_rows==136);
 /* Native viewport position remains x=80,y=72 for centered 320x240. */
 assert(w13_frame.nx==80&&w13_frame.ny==72);
 /* The blank authored upper tile uses witnessed native sky palette. */
 assert(w13_frame.pixels[0]==g.background_palettes_rgb[0]);
 for(unsigned y=0;y<144;y++)w13_frame_observe(&g,y);
 assert(w13_frame.valid&&w13_frame.hud_seen);
 struct gb_layers l=layers_auto_default();l.layout=1;
 assert(w13_frame_compose_from(l,out,out,lcd,mask,valid));
 for(unsigned y=0;y<136;y++)assert(!memcmp(out+(y+72)*320+80,lcd+y*160,160*sizeof(uint32_t)));
 assert(out[8*320+8]==g.background_palettes_rgb[1]);
 assert(out[7*320+7]==0xff000000);
 /* Exact native proof rejects a changed tile/attribute and a 16-row pause. */
 unsigned p=w13_vp(0xe3,104,248);vram[p]^=1;assert(!wl1_re_frame_build(&g));vram[p]^=1;
 vram[p+0x2000]^=1;assert(!wl1_re_frame_build(&g));vram[p+0x2000]^=1;
 assert(wl1_re_frame_build(&g));g.io_registers[GB_IO_WY]=128;w13_frame_observe(&g,136);assert(!w13_frame.valid);
 map_fixture(l);
 printf("RE synthetic: %u exact remapped tiles, 21760 untouched world pixels, transparent HUD and atlas/fallback guards PASS\n",n);
 return 0;
}
