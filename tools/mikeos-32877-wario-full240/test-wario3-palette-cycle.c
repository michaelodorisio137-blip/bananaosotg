/* The render-only palette index plane preserves each original palette entry
 * even if two entries share RGB before the transition. */
#define main base_frame_test
#include "test-wario-frame.c"
#undef main
int main(void){
 GB_gameboy_t g;init(&g,3,true,0x641);
 for(int i=0;i<4;i++){setpos(&g,3,546,64,0x641);w13_begin(&g,&w13_current,3);}
 assert(w13_current.valid);w13_frame_build(&g,&w13_current);assert(w13_frame.valid);
 uint32_t old[320*240];memcpy(old,w13_frame.pixels,sizeof old);
 for(unsigned i=0;i<32;i++)g.background_palettes_rgb[i]^=0x0000ff00;
 w13_frame_observe(&g,48);assert(w13_frame.valid);
 unsigned first=(w13_frame.ny+48)*320;
 for(unsigned i=0;i<first;i++)assert(w13_frame.pixels[i]==old[i]);
 for(unsigned i=first;i<320*240;i++)assert(w13_frame.pixels[i]==g.background_palettes_rgb[w13_frame.wl3_palette_index[i]]);
 g.io_registers[GB_IO_SCX]++;w13_frame_observe(&g,56);assert(!w13_frame.valid);
 puts("WL3 indexed palette cycle preserves previous scanlines, updates exact future indices, rejects stale scroll");return 0;
}
