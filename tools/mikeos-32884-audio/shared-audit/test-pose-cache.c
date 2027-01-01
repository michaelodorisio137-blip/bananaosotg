#include <assert.h>
#include <stdio.h>
#include "wario_color.c"
GB_gameboy_t *dx_blue_game;uint32_t dx_blue_rgb;
static void put16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}
int main(void){
 GB_gameboy_t g; static uint8_t vram[0x4000],ram[0x8000];
 for(unsigned k=2;k<=3;k++){
  memset(&g,0,sizeof g);memset(vram,0,sizeof vram);memset(ram,0,sizeof ram);
  wc_detach();wc_game=&g;kind=k;g.cgb_mode=true;g.vram=vram;g.vram_size=sizeof vram;g.ram=ram;g.ram_size=sizeof ram;
  g.io_registers[GB_IO_LCDC]=GB_LCDC_OBJ_SIZE;
  unsigned index=k==2?34:0,off=k==2?16:0;uint8_t*o=g.oam+4*index;o[0]=40;o[1]=40;o[2]=0;o[3]=k==2?2:0;
  put16(g.object_palettes_data+off+2,k==2?0x3bff:0x7fff);put16(g.object_palettes_data+off+4,0x29ff);put16(g.object_palettes_data+off+6,k==2?0x1402:0);
  ram[0xa79]=0x48;ram[0xa87]=40;ram[0xa88]=40;
  for(unsigned j=0;j<32;j++)vram[j]=(uint8_t)(j*7+k);
  loaded_count=1;loaded_profile[0].hash=fingerprint(vram,32);memset(loaded_profile[0].material,0x11,64);
  for(unsigned i=0;i<100000;i++)assert(wc_object(&g,index)==loaded_profile[0].material);
  vram[17]^=1;assert(!wc_object(&g,index));assert(!wc_object(&g,index));
  vram[17]^=1;assert(wc_object(&g,index)==loaded_profile[0].material);
  g.object_palettes_data[off+2]^=1;assert(!wc_object(&g,index));g.object_palettes_data[off+2]^=1;
  if(k==3){ram[0xa83]=0x83;assert(!wc_object(&g,index));ram[0xa83]=0;}
  assert(wc_object(&g,index)==loaded_profile[0].material);
 }
 puts("PASS WL2/WL3 unchanged-pose cache, live mutations and special-palette guards");
}
