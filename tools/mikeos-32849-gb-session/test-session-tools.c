#ifndef GB_INTERNAL
#define GB_INTERNAL
#endif
#include "session-tools.h"
#include <assert.h>
static unsigned lines;
unsigned azgb_hide_flags;
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;lines++;}
void azgb_invalidate_observation(void){}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
static void check(GB_model_t model){
 GB_gameboy_t g;GB_init(&g,model);
 uint8_t rom[32768]={0};rom[0x143]=model==GB_MODEL_CGB_E?0x80:0;rom[0x147]=0;rom[0x148]=0;rom[0x149]=0;
 GB_load_rom_from_buffer(&g,rom,sizeof rom);g.boot_rom_finished=true;
 char dir[]="/tmp/mb-session-XXXXXX";assert(mkdtemp(dir));char profile[4096];snprintf(profile,sizeof profile,"%s/ROM-1.layers",dir);
 struct mb_tools t;assert(mb_init(&t,&g,profile));
 GB_write_memory(&g,0xc123,0x42);assert(GB_read_memory(&g,0xc123)==0x42);
 assert(mb_add(&t,&g,"019923C1"));assert(GB_read_memory(&g,0xc123)==0x99);
 assert(!mb_add(&t,&g,"01ZZ23C1"));assert(!mb_add(&t,&g,"019923C1"));
 assert(mb_toggle(&t,&g,0));assert(GB_read_memory(&g,0xc123)==0x42);
 assert(mb_toggle(&t,&g,0));assert(GB_read_memory(&g,0xc123)==0x99);
 assert(mb_toggle(&t,&g,-1));assert(GB_read_memory(&g,0xc123)==0x42);
 assert(mb_add(&t,&g,"422-34E"));assert(t.count==2);assert(GB_read_memory(&g,0x1234)==0x42);
 assert(mb_remove(&t,&g,1));assert(t.count==1&&GB_read_memory(&g,0x1234)==0);
 assert(mb_init(&t,&g,profile));assert(t.count==1&&t.enabled&&GB_read_memory(&g,0xc123)==0x99);
 assert(mb_toggle(&t,&g,-1));
 assert(mb_save_state(&t,&g));GB_write_memory(&g,0xc123,0x17);assert(GB_read_memory(&g,0xc123)==0x17);
 assert(mb_load_state(&t,&g));assert(GB_read_memory(&g,0xc123)==0x42&&!GB_cheats_enabled(&g));
 t.slot=3;assert(!mb_load_state(&t,&g));GB_write_memory(&g,0xc123,0x52);assert(mb_save_state(&t,&g));
 GB_write_memory(&g,0xc123,0x33);assert(mb_load_state(&t,&g));assert(GB_read_memory(&g,0xc123)==0x52);
 t.slot=0;assert(mb_load_state(&t,&g));assert(GB_read_memory(&g,0xc123)==0x42);
 char path[4096];assert(mb_state_path(&t,path));assert(mb_write(path,"broken",6));
 assert(!mb_load_state(&t,&g));assert(GB_read_memory(&g,0xc123)==0x42);
 assert(mb_remove(&t,&g,0));assert(mb_init(&t,&g,profile)&&!t.count);
 assert(mb_path(&t,"cheats",path));unlink(path);assert(mb_state_path(&t,path));unlink(path);t.slot=3;assert(mb_state_path(&t,path));unlink(path);rmdir(dir);
 GB_free(&g);printf("PASS %s GameShark and Game Genie import, persist toggle delete, slot restore, corrupt state rollback\n",model==GB_MODEL_CGB_E?"CGB":"DMG");
}
int main(void){check(GB_MODEL_DMG_B);check(GB_MODEL_CGB_E);}
