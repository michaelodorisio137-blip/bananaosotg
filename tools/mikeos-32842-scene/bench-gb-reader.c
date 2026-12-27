/* Synthetic deterministic renderer proof; no retail content. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
static uint64_t stamp(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;}
static uint64_t elapsed[3];
#include <exterior.h>
bool GB_is_cgb(const GB_gameboy_t*g){return g->model>=GB_MODEL_CGB_0;}
static uint32_t rng=1;
static uint32_t next(void){rng=rng*1664525u+1013904223u;return rng;}
static uint64_t hash(uint64_t h,const void*p,size_t n){const uint8_t*b=p;while(n--){h^=*b++;h*=1099511628211ULL;}return h;}
int main(void){
 static struct wc_cache c;GB_gameboy_t g={0};g.vram=malloc(16384);assert(g.vram);g.vram_size=16384;
 uint64_t h=1469598103934665603ULL;
 for(unsigned mode=0;mode<3;mode++){
  g.model=mode==0?GB_MODEL_DMG_B:GB_MODEL_CGB_E;g.cgb_mode=mode==2;
  for(unsigned trial=0;trial<240;trial++){
   for(unsigned i=0;i<16384;i++)g.vram[i]=(uint8_t)(next()>>24);
   for(unsigned i=0;i<32;i++){g.background_palettes_rgb[i]=0xff000000u|(next()>>8);g.object_palettes_rgb[i]=0xff000000u|(next()>>8);}
   for(unsigned i=0;i<sizeof g.oam;i++)g.oam[i]=(uint8_t)(next()>>24);
   g.object_priority=(trial&1)?GB_OBJECT_PRIORITY_X:GB_OBJECT_PRIORITY_INDEX;
   g.io_registers[GB_IO_LCDC]=0x83|(trial&1?0x10:0)|(trial&2?0x0c:0)|(trial&4?0x60:0);
   g.io_registers[GB_IO_BGP]=next()>>24;
   g.io_registers[GB_IO_OBP0]=next()>>24;g.io_registers[GB_IO_OBP1]=next()>>24;
   g.io_registers[GB_IO_WX]=trial*17;g.io_registers[GB_IO_WY]=trial*3;
   g.wy_triggered=true;
   g.io_registers[GB_IO_SCX]=250+trial;g.io_registers[GB_IO_SCY]=250+trial;
   uint32_t fill=azgb_clean_begin(&g,&c);
   struct gb_layers l=layers_auto_default();l.layout=trial&1;l.state[LAYER_BG]=(trial%3==0?LAYER_AUTO:trial%3==1?LAYER_CLEAN:LAYER_EXTEND);l.state[LAYER_WIN]=LAYER_EXTEND;
   for(int y=-48;y<192;y++){
    int cap=y<0?0:y>=144?143:y;g.window_y=(uint8_t)cap;
    if(y>=0&&y<144){if(layers_auto(l))azgb_auto_capture(&g,&c,y);else azgb_clean_capture(&g,&c,y);}
    uint32_t row[320]={0};uint64_t t=stamp();azgb_exterior_row_clean(&g,l,y,cap,row,&c,fill);elapsed[trial%3]+=stamp()-t;h=hash(h,row,sizeof row);
    if(l.layout)h=hash(h,azgb_exterior_obj_mask,sizeof azgb_exterior_obj_mask);
   }

  }
 }
 printf("%016llx auto %.3f clean %.3f extend %.3f ms/frame\n",(unsigned long long)h,elapsed[0]/240.0/1e6,elapsed[1]/240.0/1e6,elapsed[2]/240.0/1e6);free(g.vram);return 0;
}
