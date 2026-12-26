/* Synthetic data only, no retail ROM or asset. */
#include "Core/gb.h"
#include <assert.h>
#include <stdio.h>
#include "dkc-world.h"
static uint8_t rom[0x400000],ram[32768],vram[16384];
static unsigned rng=0xb16dee;static uint8_t rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void put(unsigned adr,const uint8_t*d){for(unsigned i=0;i<4096;i+=32){rom[adr++]=0xa0;memcpy(rom+adr,d+i,32);adr+=32;}rom[adr]=0;}
int main(void){
 GB_gameboy_t g={0};g.cgb_mode=true;g.rom=rom;g.rom_size=sizeof rom;g.ram=ram;g.ram_size=sizeof ram;g.vram=vram;g.vram_size=sizeof vram;
 memcpy(rom+0x134,"DK COUNTRY",10);const struct dkc_meta*m=&dkc_levels[0];
 rom[m->ptr]=1;rom[m->ptr+1]=0;rom[m->ptr+2]=0;rom[m->ptr+3]=0;rom[m->ptr+4]=0x20; 
 for(unsigned i=0;i<8192;i++)ram[4096+i]=rnd();
 /* keep val even and alternate low so the fake table does not collide with external bank allocations */
 for(unsigned i=0;i<4096;i++){ram[4096+i]=rnd()&0xfe;ram[8192+i]=rnd()&3;}
 put(0x4000,ram+4096);put(0x6000,ram+8192);
 for(unsigned i=0;i<0x4000;i++)rom[m->bank*0x4000+i]=rnd();
 for(unsigned i=0;i<8192;i++)rom[m->art+i]=rnd();
 for(unsigned b=0;b<2;b++)for(unsigned t=0;t<256;t++)memcpy(vram+b*8192+4096+(int8_t)t*16,rom+m->art+b*4096+t*16,16);
 unsigned x=425,y=151;g.io_registers[GB_IO_SCX]=x&255;g.io_registers[GB_IO_SCY]=y;g.io_registers[GB_IO_LCDC]=0x87;
 for(int dy=0;dy<19;dy++)for(int dx=0;dx<21;dx++){
  uint8_t t,a;assert(dkc_tile(m,ram+4096,rom,sizeof rom,x+dx*8,y+dy*8,&t,&a));unsigned off=0x1800+(((y/8+dy)&31)*32)+((x/8+dx)&31);vram[off]=t;vram[8192+off]=a;
 }
 for(unsigned i=0;i<32;i++)g.background_palettes_rgb[i]=0xff334400|i;
 dkc_observe(&g);assert(dkc_valid&&dkc_x==x&&dkc_y==y);
 static uint32_t canvas[320*240];static uint8_t mask[144][320];static bool valid[144];memset(valid,1,sizeof valid);for(unsigned j=0;j<320*240;j++)canvas[j]=0xdeadbeef;
 mask[1][1]=1;assert(dkc_draw(&g,canvas,mask,valid));assert(canvas[49*320+1]==0xdeadbeef);assert(dkc_pixels>53000);
 for(int yy=0;yy<144;yy++)for(int xx=80;xx<240;xx++)assert(canvas[(yy+48)*320+xx]==0xdeadbeef);
 ram[4096+9]^=1;assert(!dkc_draw(&g,canvas,mask,valid));dkc_observe(&g);assert(!dkc_valid);ram[4096+9]^=1;
 dkc_observe(&g);assert(dkc_valid);vram[4096]^=1;dkc_observe(&g);assert(!dkc_valid);
 uint8_t out[4096];assert(!dkc_decode(rom,sizeof rom,sizeof rom-1,out));puts("PASS decoded map camera and native-preserving exterior, mutation and art mismatch rejected");
}
