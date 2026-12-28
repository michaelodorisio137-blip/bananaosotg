#ifndef GB_INTERNAL
#define GB_INTERNAL
#endif
#include "cheat-db.h"
#include <assert.h>
unsigned azgb_hide_flags;
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;}
void azgb_invalidate_observation(void){}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
static struct mb_db d;
int main(int argc,char**argv){
 if(argc==4){mb_db_open(&d,argv[1],argv[2],atoi(argv[3]));printf("Actual DB: %u supported entries for %s\n",d.count,argv[2]);return d.count?0:1;}
 char dir[]="/tmp/mb-db-XXXXXX";assert(mkdtemp(dir));char folder[4096];snprintf(folder,sizeof folder,"%s/Nintendo - Game Boy",dir);assert(!mkdir(folder,0700));
 char path[4096];snprintf(path,sizeof path,"%s/Example (World).cht",folder);
 const char *data="cheats = 5\ncheat0_desc = \"Life\"\ncheat0_code = \"019923C1+017724C1\"\ncheat1_desc = \"Genie\"\ncheat1_code = \"422+34E\"\ncheat2_code = \"01ZZ23C1\"\ncheat3_code = \"019923C1\"\ncheat3_handler = \"1\"\ncheat4_code = \"\"\n";
 assert(mb_write(path,data,strlen(data)));mb_db_open(&d,dir,"Example (World).gb",0);assert(d.count==2&&d.rows[0].count==2&&d.rows[1].count==1);
 GB_gameboy_t g;GB_init(&g,GB_MODEL_DMG_B);uint8_t rom[32768]={0};GB_load_rom_from_buffer(&g,rom,sizeof rom);g.boot_rom_finished=true;
 struct mb_tools t;char profile[4096];snprintf(profile,sizeof profile,"%s/test.layers",dir);assert(mb_init(&t,&g,profile));
 GB_write_memory(&g,0xc123,0x12);GB_write_memory(&g,0xc124,0x34);
 assert(!GB_cheats_enabled(&g)&&GB_read_memory(&g,0xc123)==0x12);
 assert(mb_db_add(&t,&g,&d.rows[0])&&t.count==2&&GB_read_memory(&g,0xc123)==0x99&&GB_read_memory(&g,0xc124)==0x77);
 assert(mb_db_add(&t,&g,&d.rows[1])&&GB_read_memory(&g,0x1234)==0x42);
 assert(mb_init(&t,&g,profile)&&t.count==3&&GB_read_memory(&g,0xc123)==0x99);
 memset(&d,0,sizeof d);mb_db_open(&d,dir,"Example (World).gb",1);assert(!d.count);
 memset(&d,0,sizeof d);mb_db_open(&d,dir,"Example (USA).gb",0);assert(!d.count);
 char pref[4096];assert(mb_path(&t,"cheats",pref));unlink(pref);unlink(path);rmdir(folder);rmdir(dir);GB_free(&g);
 puts("PASS exact filename/revision, named DB rows, Game Genie, multi-code GameShark, unsupported handler rejection and persisted explicit activation");
}
