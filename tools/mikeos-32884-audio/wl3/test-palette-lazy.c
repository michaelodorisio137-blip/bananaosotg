#define main base_frame_test
#include "test-wario-frame.c"
#undef main
#include <time.h>
static uint32_t oracle[320*240];
static double now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec/1e6;}
int main(void){
 GB_gameboy_t g;init(&g,3,true,0x641);
 for(int i=0;i<4;i++){setpos(&g,3,546,64,0x641);w13_begin(&g,&w13_current,3);}
 assert(w13_current.valid);
 double old_ms=0,new_ms=0;unsigned changes=0;
 for(unsigned f=0;f<30;f++){
  w13_frame_build(&g,&w13_current);assert(w13_frame.valid);
  memcpy(oracle,w13_frame.pixels,sizeof oracle);
  for(unsigned y=0;y<144;y++){
   for(unsigned i=0;i<32;i++)g.background_palettes_rgb[i]=(0xff000000u|((y*113+i*933+f*17)&0xffffffu));
   unsigned first=(w13_frame.ny+y)*320;
   double t=now_ms();for(unsigned i=first;i<320*240;i++)oracle[i]=g.background_palettes_rgb[w13_frame.wl3_palette_index[i]];old_ms+=now_ms()-t;
   t=now_ms();w13_frame_observe(&g,y);new_ms+=now_ms()-t;changes++;
  }
  double t=now_ms();w13_frame_materialize_palette();new_ms+=now_ms()-t;
  assert(w13_frame.valid&&!memcmp(oracle,w13_frame.pixels,sizeof oracle));
 }
 printf("PASS WL3 %u palette boundaries; %u exact RGB pixels; eager %.2f ms, disjoint %.2f ms (%.2fx)\n",changes,30*320*240,old_ms,new_ms,old_ms/new_ms);
 g.io_registers[GB_IO_SCX]++;w13_frame_observe(&g,143);assert(!w13_frame.valid);
}
