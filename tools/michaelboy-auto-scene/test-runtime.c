#include "Core/gb.h"
#include "Core/memory.h"
#include "exterior.h"
#include "auto-scene-runtime.h"
#include <assert.h>
#include <stdio.h>
unsigned azgb_hide_flags;
void azgb_invalidate_observation(void){}
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
static uint8_t rom[32768];
int main(void){
 assert(!SDL_Init(SDL_INIT_TIMER));GB_gameboy_t g;GB_init(&g,GB_MODEL_CGB_E);
 GB_load_rom_from_buffer(&g,rom,sizeof rom);g.cgb_mode=true;ad_mode(&g,true);assert(ad_enabled&&azgb_committed_write);
 GB_write_memory(&g,0xc123,0x79);assert(g.ram[0x123]==0x79&&ad_tags_mem[0][0x123]&&ad_times_mem[0][0x123]);
 g.cgb_ram_bank=3;GB_write_memory(&g,0xd456,0x51);assert(g.ram[0x3456]==0x51&&ad_tags_mem[0][0x3456]);
 uint32_t old=ad_epoch;ad_start(&g,0,0,0x91);assert(ad_pending);ad_reset(true);assert(ad_epoch!=old&&!ad_tags_mem[0][0x123]&&!ad_cache.ready);
 for(unsigned i=0;ad_pending&&i<2000;i++){SDL_Delay(1);ad_poll();}assert(!ad_pending&&!ad_nlive);
 ad_mode(&g,false);assert(!ad_enabled&&!azgb_committed_write);
 GB_write_memory(&g,0xc123,0x42);assert(g.ram[0x123]==0x42&&!ad_tags_mem[0][0x123]);
 ad_mode(&g,true);ad_start(&g,0,0,0x91);assert(ad_pending);ad_finish();assert(!ad_pending&&!azgb_committed_write);
 GB_free(&g);SDL_Quit();puts("PASS actual committed WRAM writes, optional probe, immutable worker cancellation and safe teardown");
}
