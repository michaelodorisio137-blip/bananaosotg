#ifndef MICHAELBOY_AUTO_SCENE_RUNTIME_H
#define MICHAELBOY_AUTO_SCENE_RUNTIME_H
#include <SDL2/SDL.h>
#include "auto-scene-discovery.h"
#include "auto-scene-cache.h"
/* Only the emulator thread touches live guest data; a worker receives an
 * immutable snapshot. A worker never modifies or observes live emulation. */
extern void (*azgb_committed_write)(GB_gameboy_t*,bool,unsigned);
struct adjob{
 SDL_Thread *th;SDL_atomic_t done,cancel;uint64_t deadline;
 uint32_t epoch;int ax,ay;uint8_t sx,sy,lcdc;bool cgb,ok;
 size_t rn,sn,vn,romn;uint8_t*rom;
 uint8_t ram[32768],sram[32768],vram[16384];
 uint32_t tags[2][32768],times[2][32768];
 struct adtrack tracks[AD_MAX];unsigned n;
};
static struct adjob *ad_pending,*ad_working;
static struct adtrack ad_live[AD_MAX];static unsigned ad_nlive;
static struct adcache ad_cache;
static uint32_t ad_tags_mem[2][32768],ad_times_mem[2][32768],ad_epoch=1,ad_frame=1,ad_retry;
static int ad_ax,ad_ay,ad_src_x,ad_src_y;static uint8_t ad_lastx,ad_lasty;
static bool ad_enabled,ad_have_scroll;
static bool ad_should_cancel(void){return ad_working&&(SDL_AtomicGet(&ad_working->cancel)||SDL_GetTicks64()>ad_working->deadline);}
static int ad_worker(void*arg){
 struct adjob*j=arg;SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);ad_working=j;ad_cancelled=ad_should_cancel;j->deadline=SDL_GetTicks64()+10000;
 struct admem m[3]={{j->ram,j->rn},{j->sram,j->sn},{j->rom,j->romn}};
 struct adtags t[2]={{j->tags[0],j->times[0],j->rn},{j->tags[1],j->times[1],j->sn}};
 j->ok=ad_discover_all(j->tracks,&j->n,m,t,j->vram,j->lcdc,j->sx,j->sy,j->cgb);
 ad_cancelled=NULL;ad_working=NULL;SDL_AtomicSet(&j->done,1);return 0;
}
static void ad_job_free(struct adjob*j){if(!j)return;free(j->rom);free(j);}
static void ad_reset(bool erase){
 ++ad_epoch;ad_cache.ready=false;ad_nlive=0;ad_have_scroll=false;ad_ax=ad_ay=0;
 if(ad_pending)SDL_AtomicSet(&ad_pending->cancel,1);
 if(erase){memset(ad_tags_mem,0,sizeof ad_tags_mem);memset(ad_times_mem,0,sizeof ad_times_mem);}
 ad_retry=ad_frame+30;
}
static void ad_store(GB_gameboy_t*g,bool sram,unsigned off){
 if(!ad_enabled||off>=32768)return;unsigned r=sram?1:0;
 unsigned bank=g->pc<0x4000?g->mbc_rom0_bank:g->mbc_rom_bank;
 ad_tags_mem[r][off]=((bank&0x1ff)<<16|g->pc)+1u;ad_times_mem[r][off]=ad_frame;
 if(ad_cache.ready&&ad_write_hits(ad_live,ad_nlive,r,off))ad_cache.ready=false;
}
static bool ad_sizes(GB_gameboy_t*g){
 return g->ram&&g->vram&&g->rom&&g->ram_size<=32768&&g->mbc_ram_size<=32768&&g->vram_size<=16384&&g->rom_size<=8*1024*1024&&(!g->mbc_ram_size||g->mbc_ram);
}
static void ad_mem(GB_gameboy_t*g,struct admem m[3],struct adtags t[2]){
 m[0]=(struct admem){g->ram,g->ram_size};m[1]=(struct admem){g->mbc_ram,g->mbc_ram_size};m[2]=(struct admem){g->rom,g->rom_size};
 t[0]=(struct adtags){ad_tags_mem[0],ad_times_mem[0],g->ram_size};t[1]=(struct adtags){ad_tags_mem[1],ad_times_mem[1],g->mbc_ram_size};
}
static void ad_start(GB_gameboy_t*g,uint8_t sx,uint8_t sy,uint8_t ctrl){
 if(ad_pending||!ad_sizes(g))return;struct adjob*j=calloc(1,sizeof *j);if(!j)return;
 j->rom=malloc(g->rom_size);if(!j->rom){ad_job_free(j);return;}
 j->epoch=ad_epoch;j->ax=ad_ax;j->ay=ad_ay;j->sx=sx;j->sy=sy;j->lcdc=ctrl;j->cgb=g->cgb_mode;
 j->rn=g->ram_size;j->sn=g->mbc_ram_size;j->vn=g->vram_size;j->romn=g->rom_size;
 memcpy(j->ram,g->ram,j->rn);if(j->sn)memcpy(j->sram,g->mbc_ram,j->sn);memcpy(j->vram,g->vram,j->vn);
 memcpy(j->rom,g->rom,j->romn);memcpy(j->tags,ad_tags_mem,sizeof j->tags);memcpy(j->times,ad_times_mem,sizeof j->times);
 SDL_AtomicSet(&j->done,0);SDL_AtomicSet(&j->cancel,0);
 j->th=SDL_CreateThread(ad_worker,"MichaelBoy Scene",j);if(!j->th){ad_job_free(j);return;}ad_pending=j;
}
static void ad_poll(void){
 struct adjob*j=ad_pending;if(!j||!SDL_AtomicGet(&j->done))return;
 SDL_WaitThread(j->th,NULL);ad_pending=NULL;
 if(ad_enabled&&j->ok&&j->epoch==ad_epoch&&j->n<=8){
  memcpy(ad_live,j->tracks,j->n*sizeof *ad_live);ad_nlive=j->n;ad_src_x=j->ax;ad_src_y=j->ay;
 }
 ad_retry=ad_frame+120;ad_job_free(j);
}
static void ad_mode(GB_gameboy_t*g,bool enable){
 enable=enable&&ad_sizes(g);if(enable==ad_enabled)return;
 ad_enabled=enable;azgb_committed_write=enable?ad_store:NULL;ad_reset(true);
}
static void ad_finish(void){
 azgb_committed_write=NULL;ad_enabled=false;ad_reset(true);
 if(ad_pending){SDL_WaitThread(ad_pending->th,NULL);ad_job_free(ad_pending);ad_pending=NULL;}
}
static void ad_prepare(GB_gameboy_t*g){
 ad_frame++;ad_cache.ready=false;ad_poll();if(!ad_enabled||!ad_sizes(g))return;
 uint8_t ctrl=g->io_registers[GB_IO_LCDC],sx=g->io_registers[GB_IO_SCX],sy=g->io_registers[GB_IO_SCY];
 if(!(ctrl&GB_LCDC_ENABLE)||(!g->cgb_mode&&!(ctrl&GB_LCDC_BG_EN))){if(ad_nlive||ad_pending)ad_reset(false);return;}
 if(ad_have_scroll){int dx=(int8_t)(sx-ad_lastx),dy=(int8_t)(sy-ad_lasty);
  if(abs(dx)>32||abs(dy)>32||abs(ad_ax)>1000000||abs(ad_ay)>1000000)ad_reset(false);else{ad_ax+=dx;ad_ay+=dy;}}
 ad_have_scroll=true;ad_lastx=sx;ad_lasty=sy;
 struct admem m[3];struct adtags t[2];ad_mem(g,m,t);
 if(ad_nlive){
   unsigned keep=0;bool high=false;int ax=ad_ax-ad_src_x,ay=ad_ay-ad_src_y;
   for(unsigned k=0;k<ad_nlive;k++){struct adtrack h=ad_live[k];struct adgrid grid;ad_grid(&grid,g->vram,ctrl,sx,sy,g->cgb_mode?8:4,h.h.px,h.h.py);
     if(ad_track_frame(&h,&grid,m,g->cgb_mode,ax,ay)){ad_live[keep++]=h;if((uint64_t)h.h.hit*100>=(uint64_t)h.h.total*98)high=true;}}
   ad_nlive=keep;
   if(!keep){ad_reset(false);return;}
   if(high&&abs(ax)+abs(ay)>=16)ad_cached(&ad_cache,ad_live,ad_nlive,m,t,g->cgb_mode,ax,ay,sx,sy,ctrl,ad_epoch);
 }else if(ad_frame>=ad_retry&&!ad_pending){ad_start(g,sx,sy,ctrl);ad_retry=ad_frame+120;}
}
static bool ad_live_sample(GB_gameboy_t*g,int x,int y,struct exterior_pixel*p){
 uint8_t sx=g->io_registers[GB_IO_SCX],sy=g->io_registers[GB_IO_SCY],ctrl=g->io_registers[GB_IO_LCDC],t,a;
 if(!ad_enabled||!ad_cached_q(&ad_cache,ad_epoch,sx,sy,ctrl,g->cgb_mode,x,y,&t,&a))return false;
 unsigned addr=(ctrl&0x10)?t*16u:0x1000+(int8_t)t*16;if(a&8)addr+=0x2000;
 addr+=2*(((y+sy)&7)^((a&0x40)?7:0));if(addr+1>=g->vram_size)return false;unsigned bit=((x+sx)&7)^((a&0x20)?0:7);
 unsigned raw=((g->vram[addr]>>bit)&1u)|(((g->vram[addr+1]>>bit)&1u)<<1);unsigned col=g->cgb_mode?raw:((g->io_registers[GB_IO_BGP]>>(raw*2))&3);
 *p=(struct exterior_pixel){g->background_palettes_rgb[col+4*(a&7)],raw,!!(a&0x80)};return true;
}
#endif
