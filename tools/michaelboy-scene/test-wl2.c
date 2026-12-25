#include "Core/gb.h"
#include "exterior.h"
#include "layer_profile.h"
#include "scene-adapter.h"
#include <assert.h>
#include <stdio.h>
unsigned azgb_hide_flags;void azgb_invalidate_observation(void){}
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
static void test(bool cgb){
 GB_gameboy_t g;GB_init(&g,cgb?GB_MODEL_CGB_E:GB_MODEL_DMG_B);
 uint8_t *rom=calloc(1,0x8000);assert(rom);rom[0x143]=0x80;rom[0x147]=0x1b;rom[0x149]=3;GB_load_rom_from_buffer(&g,rom,0x8000);free(rom);
 g.cgb_mode=cgb;assert(g.mbc_ram_size==0x8000);g.ram[0x752]=0;
 g.hram[0x2d]=0;g.hram[0x2e]=104;g.hram[0x2f]=1;g.hram[0x30]=0x88;
 g.io_registers[GB_IO_SCX]=0x88;g.io_registers[GB_IO_SCY]=104;g.io_registers[GB_IO_LCDC]=0x91;g.io_registers[GB_IO_BGP]=0xe4;
 for(unsigned i=0;i<32;i++)g.background_palettes_rgb[i]=0xff550000|i;
 for(unsigned i=0x2000;i<0x8000;i++)g.mbc_ram[i]=i&31;
 for(unsigned i=0;i<1024;i++){g.ram[0x400+i]=i&15;if(cgb)g.ram[0x4400+i]=i&7;}
 g.ram[0x752]=0;memset(g.vram,0xff,0x1800);if(cgb)memset(g.vram+0x2000,0xff,0x1800);
 struct wl_scene ws={.x=392,.y=104,.w=2560,.h=768};
 for(int y=0;y<256;y+=8)for(int x=0;x<256;x+=8){uint8_t t,a;assert(wl_tile(&g,&ws,ws.x+x,ws.y+y,&t,&a));unsigned p=0x1800+(((ws.y+y)&255)>>3)*32+(((ws.x+x)&255)>>3);g.vram[p]=t;if(cgb)g.vram[0x2000+p]=a;}
 scene_detect(&g,"wrong-key");assert(scene_current==SCENE_NONE&&!azgb_scene_bg);
 scene_detect(&g,"WARIOLAND2-00-40f366ccd5bd6a9643dc317db63a286f9104f164f9fc46ff037e548d5e83ed52.layers");
 assert(scene_current==SCENE_WL2&&azgb_scene_bg);
 scene_prepare_line(&g,0);assert(wl_current.valid);
 struct gb_layers l=layers_auto_default();l.state[LAYER_BG]=LAYER_EXTEND;
 unsigned center=0,exterior=0;for(int y=-48;y<192;y++){uint32_t row[320];for(int x=0;x<320;x++)row[x]=0x12345678;azgb_exterior_row(&g,l,y,y<0?0:y>143?143:y,row);for(int x=-80;x<240;x++){struct exterior_pixel p;if(y>=0&&y<144&&x>=0&&x<160){assert(row[x+80]==0x12345678);center++;}else{assert(wl_sample(&g,&wl_current,x,y,&p));assert(row[x+80]==p.rgb);exterior++;}}}
 assert(center==23040&&exterior==53760);
 g.io_registers[GB_IO_SCX]++;struct exterior_pixel p;assert(!wl_sample(&g,&wl_current,0,0,&p));
 memset(g.vram+0x1800,0xfe,1024);scene_prepare_line(&g,0);assert(!wl_current.valid);
 GB_free(&g);puts(cgb?"PASS Wario CGB real map provider + color priority and fail-closed gate":"PASS Wario DMG real map provider + grayscale and fail-closed gate");
}
int main(void){test(false);test(true);}
