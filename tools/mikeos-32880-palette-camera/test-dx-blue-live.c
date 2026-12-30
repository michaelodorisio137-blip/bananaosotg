#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <time.h>
#include "Core/gb.h"
#include "Core/random.h"
#include "Core/dx-blue.h"
unsigned azgb_hide_flags;
void azgb_capture_line(GB_gameboy_t *g,unsigned y){}
void azgb_invalidate_observation(void){}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*out){return false;}
static uint32_t lcd0[160*144],lcd1[160*144];
static uint32_t rgb(GB_gameboy_t*g,uint8_t r,uint8_t g0,uint8_t b){return 0xff000000u|r<<16|g0<<8|b;}
static void boot(GB_gameboy_t *g,GB_boot_rom_t t){assert(!GB_load_boot_rom(g,t==GB_BOOT_ROM_DMG?"../wario1-full240/base/SameBoy/build/bin/BootROMs/dmg_boot.bin":"../wario1-full240/base/SameBoy/build/bin/BootROMs/cgb_boot.bin"));}
static void init(GB_gameboy_t*g,const char*path,uint32_t*pix){GB_random_set_enabled(false);GB_random_seed(12345);GB_init(g,GB_MODEL_CGB_E);GB_set_boot_rom_load_callback(g,boot);assert(!GB_load_rom(g,path));GB_set_pixels_output(g,pix);GB_set_rgb_encode_callback(g,rgb);GB_set_color_correction_mode(g,GB_COLOR_CORRECTION_DISABLED);}
static void run(GB_gameboy_t*g,int i,int route){GB_set_key_state(g,GB_KEY_START,i%80<4&&i<1400);GB_set_key_state(g,GB_KEY_A,(i%70<5&&i<1400)||(i>=1400&&i%130<22));GB_set_key_state(g,GB_KEY_RIGHT,i>=1450&&i%600<470);GB_set_key_state(g,GB_KEY_B,i>=1450&&i%130<40);GB_set_key_state(g,GB_KEY_SELECT,route&&i==552);GB_run_frame(g);}
static double t(void){struct timespec q;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&q);return q.tv_sec+q.tv_nsec*1e-9;}
static void dump(const char*p,uint32_t*a){FILE*f=fopen(p,"wb");fprintf(f,"P6\n160 144\n255\n");for(unsigned i=0;i<160*144;i++){fputc(a[i]>>16,f);fputc(a[i]>>8,f);fputc(a[i],f);}fclose(f);}
int main(int argc,char**argv){GB_gameboy_t a,b;init(&a,argv[1],lcd0);init(&b,argv[1],lcd1);dx_blue_attach(&b);assert(dx_blue_game==&b);
 /* Synthetic guards independent of visible frames. */
 b.cgb_mode=true;uint8_t *p=b.object_palettes_data+32;uint8_t old[8];memcpy(old,p,8);p[2]=0xdf;p[3]=0x0a;p[4]=0xae;p[5]=1;p[6]=0x1b;p[7]=0;
 assert(dx_blue_match(&b,0,12)&&dx_blue_match(&b,7,0x6c)&&!dx_blue_match(&b,8,12)&&!dx_blue_match(&b,0,11)&&!dx_blue_match(&b,0,4)&&!dx_blue_match(&a,0,12));p[7]=1;assert(!dx_blue_match(&b,0,12));memcpy(p,old,8);
 unsigned changed=0,frames=0,game=0,big=0,menu=0,fails=0;uint64_t total=0;double ta=0,tb=0;int route=argc>2?atoi(argv[2]):0;int n=argc>3?atoi(argv[3]):2400;
 for(int i=0;i<n;i++){double s=t();run(&a,i,route);ta+=t()-s;s=t();run(&b,i,route);tb+=t()-s;
 assert(a.ram_size==b.ram_size&&a.mbc_ram_size==b.mbc_ram_size);assert(!memcmp(a.ram,b.ram,a.ram_size));assert(!memcmp(a.hram,b.hram,sizeof a.hram));assert(!memcmp(a.mbc_ram,b.mbc_ram,a.mbc_ram_size));assert(!memcmp(a.vram,b.vram,a.vram_size));assert(!memcmp(a.oam,b.oam,sizeof a.oam));assert(!memcmp(a.object_palettes_data,b.object_palettes_data,sizeof a.object_palettes_data));assert(!memcmp(a.background_palettes_data,b.background_palettes_data,sizeof a.background_palettes_data));
 unsigned count=0;
 for(int j=0;j<160*144;j++)if(lcd0[j]!=lcd1[j]){if(lcd0[j]!=0xff736b00||lcd1[j]!=0xff102184){fprintf(stderr,"unexpected delta %d %d %08x -> %08x blue %08x\n",i,j,lcd0[j],lcd1[j],dx_blue_rgb);return 4;}count++;}
 if(count){changed+=count;frames++;if(a.hram[0x35]==0xb)game++;else menu++;if(a.hram[0x35]==0x17)big++;}
 if(i==600||i==1560||i==1590||i==300){char f[64];snprintf(f,sizeof f,"before-%d-%d.ppm",route,i);dump(f,lcd0);snprintf(f,sizeof f,"after-%d-%d.ppm",route,i);dump(f,lcd1);}
 }
 printf("%u/%d frames changed, %u pixels all exact olive->blue; gameplay %u, menu/map %u, big-menu %u, guest-state mismatches 0; baseline core %.4f ms, candidate %.4f ms\n",frames,n,changed,game,menu,big,ta*1000/n,tb*1000/n);
 assert(changed>0);GB_free(&a);GB_free(&b);return 0;
}
