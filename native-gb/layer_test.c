#include "Core/gb.h"
#include "exterior.h"
#include "layer_profile.h"
#include <assert.h>
#include <time.h>
unsigned azgb_hide_flags;
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
void azgb_test_line(GB_gameboy_t*);
void azgb_test_pixel(GB_gameboy_t*,bool);
static uint32_t frame[160*144];
static void setup(GB_gameboy_t*g,bool cgb){
 GB_init(g,cgb?GB_MODEL_CGB_E:GB_MODEL_DMG_B);g->cgb_mode=cgb;
 GB_set_pixels_output(g,frame);g->current_line=8;g->window_y=-1;g->wy_triggered=1;
 g->io_registers[GB_IO_LCDC]=GB_LCDC_ENABLE|GB_LCDC_TILE_SEL|GB_LCDC_BG_EN|GB_LCDC_WIN_ENABLE|GB_LCDC_WIN_MAP|GB_LCDC_OBJ_EN;
 g->io_registers[GB_IO_WX]=87;g->io_registers[GB_IO_WY]=8;
 g->io_registers[GB_IO_BGP]=g->io_registers[GB_IO_OBP0]=0xe4;
 for(unsigned i=0;i<8;i++) {g->vram[2*i]=0xff;g->vram[16+2*i]=0xff;g->vram[16+2*i+1]=0xff;g->vram[32+2*i+1]=0xff;}
 memset(g->vram+0x1800,0,1024);memset(g->vram+0x1c00,1,1024);
 for(unsigned i=0;i<32;i++){g->background_palettes_rgb[i]=0xff000000|i;g->object_palettes_rgb[i]=0xff000100|i;}
}
static void sprite(GB_gameboy_t*g){
 g->oam[0]=24;g->oam[1]=20;g->oam[2]=2;g->oam[3]=0;
 g->n_visible_objs=1;g->visible_objs[0]=0;
 g->current_line=8;g->window_y=-1;g->wy_triggered=1;
}
static void tests(bool cgb){
 GB_gameboy_t g;setup(&g,cgb);
 #define R(x) frame[8*160+(x)]
 azgb_hide_flags=0;sprite(&g);azgb_test_line(&g);
 assert(R(0)==0xff000001&&R(80)==0xff000003&&R(12)==0xff000102);
 azgb_hide_flags=1;sprite(&g);azgb_test_line(&g);
 assert(R(0)==0xff000000&&R(80)==0xff000003&&R(12)==0xff000102);
 azgb_hide_flags=2;sprite(&g);azgb_test_line(&g);
 assert(R(0)==0xff000001&&R(80)==0xff000001&&R(12)==0xff000102);
 azgb_hide_flags=4;sprite(&g);azgb_test_line(&g);
 assert(R(0)==0xff000001&&R(80)==0xff000003&&R(12)==0xff000001);
 azgb_hide_flags=7;sprite(&g);azgb_test_line(&g);
 assert(R(0)==0xff000000&&R(80)==0xff000000&&R(12)==0xff000000);
 /* Pixel FIFO: object visible, then object hidden lets BG/window through. */
 g.n_visible_objs=0;azgb_hide_flags=0;azgb_test_pixel(&g,true);assert(R(0)==0xff000102);
 azgb_hide_flags=4;azgb_test_pixel(&g,true);assert(R(0)==0xff000003);
 azgb_hide_flags=5;azgb_test_pixel(&g,true);assert(R(0)==0xff000003);
 azgb_hide_flags=6;azgb_test_pixel(&g,true);assert(R(0)==0xff000001);
 azgb_hide_flags=7;azgb_test_pixel(&g,true);assert(R(0)==0xff000000);
 /* Exterior is independently controllable; no native pixel overwritten. */
 struct gb_layers l=layers_default();uint32_t row[320];
 for(unsigned i=0;i<320;i++)row[i]=0x12345678;
 g.window_y=-1;g.oam[1]=172;
 azgb_exterior_row(&g,l,8,8,row);
 assert(row[0]==0xff000000&&row[32]==0xff000001);
 assert(row[80]==0x12345678&&row[239]==0x12345678);
 assert(row[240]==0xff000003&&row[244]==0xff000102&&row[319]==0xff000003);
 l.state[LAYER_OBJ]=LAYER_ON;azgb_exterior_row(&g,l,8,8,row);assert(row[244]==0xff000003);
 l.state[LAYER_WIN]=LAYER_ON;azgb_exterior_row(&g,l,8,8,row);assert(row[244]==0xff000001&&row[319]==0xff000000);
 l.state[LAYER_BG]=LAYER_ON;azgb_exterior_row(&g,l,8,8,row);assert(row[32]==0xff000000&&row[244]==0xff000000);
 l=layers_default();azgb_exterior_row(&g,l,-1,0,row);assert(row[80]==0xff000001);
 assert(g.io_registers[GB_IO_LCDC]==(GB_LCDC_ENABLE|GB_LCDC_TILE_SEL|GB_LCDC_BG_EN|GB_LCDC_WIN_ENABLE|GB_LCDC_WIN_MAP|GB_LCDC_OBJ_EN));
 GB_free(&g);
}
static void profiles(void){
 struct layer_sha s={{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19},{0},0,0};char hash[65];
 sha_update(&s,(uint8_t*)"abc",3);sha_finish(&s,hash);assert(!strcmp(hash,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 char tmp[]="/tmp/gb-layers-test-XXXXXX";assert(mkdtemp(tmp));char save[4096],path[4096],path2[4096],a[128],b[128];
 FILE*f=tmpfile();assert(f);uint8_t rom[0x4000]={0};memcpy(rom+0x134,"LAYER TEST",10);rom[0x14c]=1;
 assert(fwrite(rom,1,sizeof rom,f)==sizeof rom);assert(profile_key(f,a));
 assert(profile_key(f,b)&&!strcmp(a,b));assert(!fseek(f,0x200,SEEK_SET));fputc(0x80,f);assert(profile_key(f,b)&&strcmp(a,b));fclose(f);
 snprintf(save,sizeof save,"%s/one.sav",tmp);assert(profile_path(save,a,path));
 snprintf(save,sizeof save,"%s/renamed.sav",tmp);assert(profile_path(save,a,path2)&&!strcmp(path,path2));
 struct gb_layers l=layers_default(),m=layers_default();assert(layers_signature(l)==42);layers_cycle(&l,0);layers_cycle(&l,1);layers_cycle(&l,1);
 assert(profile_save(path,l)&&profile_load(path,&m)&&layers_signature(l)==layers_signature(m));
 assert(!layers_parse(&m,"MichaelGB-layers-v1 3 2 1")&&layers_signature(l)==layers_signature(m));
 assert(!layers_parse(&m,"MichaelGB-layers-v1 1 2 1 extra"));
 unlink(path);snprintf(save,sizeof save,"%s/.michaelgb-layers",tmp);rmdir(save);rmdir(tmp);
}
int main(void){tests(false);tests(true);profiles();puts("PASS: DMG/CGB actual native line and FIFO mixer, true tile/window/OAM exterior, stable SHA256 profiles");return 0;}
