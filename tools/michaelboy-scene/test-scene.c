/* Synthetic diagnostic, no retail ROM bytes. Tests exact coordinate and
 * palette paths, protected native center, mode switches and unknown titles. */
#include "Core/gb.h"
#include "exterior.h"
#include "layer_profile.h"
#include "scene-adapter.h"
#include <assert.h>
#include <stdio.h>
unsigned azgb_hide_flags;
void azgb_invalidate_observation(void){}
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
static uint32_t out[320*240];
int main(void){
    GB_gameboy_t g;GB_init(&g,GB_MODEL_CGB_E);
    uint8_t *rom=calloc(1,0x100000);assert(rom);rom[0x143]=0x80;rom[0x148]=5;
    GB_load_rom_from_buffer(&g,rom,0x100000);free(rom);g.cgb_mode=true;
    for(unsigned i=0;i<8;i++)g.rom[dx_cam_offsets[i]]=dx_cam_expected[i];
    for(unsigned i=0;i<5;i++)g.rom[dx_act_offsets[i]]=i<3?0xb0:0xb8;
    dx_checksum(&g);uint8_t a=g.rom[0x14e],b=g.rom[0x14f];
    scene_detect(&g,"unknown");scene_mode(&g,240);assert(scene_current==SCENE_NONE&&!dx_enabled);
    /* The exact SHA is simulated here only; production obtains it from
     * profile_key on the user's actual file, before any in-memory patch. */
    scene_detect(&g,"MARIO_DELUXAHYE-00-af5a78f29f7e5e70bfe4d0122bdb99d5d0e38a3e8912ff49c2630c7d6be7db67.layers");assert(scene_current==SCENE_SMBDX);
    scene_mode(&g,240);assert(dx_enabled&&g.rom[dx_cam_offsets[0]]==64&&g.rom[dx_act_offsets[0]]==0xf0);
    g.hram[0x35]=0x0b;g.hram[0x38]=128;g.hram[0x39]=0;g.hram[0x3a]=64;g.hram[0x3b]=0;g.ram[0x161]=3;
    g.io_registers[GB_IO_LCDC]=GB_LCDC_ENABLE|GB_LCDC_TILE_SEL|GB_LCDC_BG_EN|GB_LCDC_OBJ_EN|GB_LCDC_OBJ_SIZE;
    g.io_registers[GB_IO_SCX]=128;g.io_registers[GB_IO_SCY]=64;
    for(unsigned i=0;i<32;i++){g.background_palettes_rgb[i]=0xff000000|i;g.object_palettes_rgb[i]=0xff123400|i;}
    for(unsigned t=0;t<256;t++){for(unsigned q=0;q<4;q++){g.rom[0x48000+8*t+2*q]=(t+q)&7;g.rom[0x48000+8*t+2*q+1]=(t+q)&15;}}
    for(unsigned i=0;i<1024;i++)g.ram[0x6000+i]=i&31;
    memset(g.vram,0xff,0x1800);memset(g.vram+0x2000,0xff,0x1800);
    for(int y=0;y<256;y+=8)for(int x=0;x<256;x+=8){unsigned t,attr;assert(dx_metatile(&g,128+x,64+y<256?64+y:255,&t,&attr));unsigned p=0x1800+(((64+y)&255)>>3)*32+(((128+x)&255)>>3);g.vram[p]=t;g.vram[0x2000+p]=attr;}
    for(unsigned i=0;i<320*240;i++)out[i]=0x12345678;
    struct gb_layers l=layers_auto_default();
    unsigned n;unsigned matched=dx_validate(&g,128,64,128,64,&n);assert(matched==n&&n==280);
    assert(dx_overlay_bg(&g,l,out,128,64));
    unsigned exterior=0,center=0;
    for(int y=-48;y<192;y++)for(int x=-80;x<240;x++){
        uint32_t v=out[(y+48)*320+x+80];
        if(x>=0&&x<160&&y>=0&&y<144){assert(v==0x12345678);center++;}
        else{assert(v==dx_bg(&g,128+x,64+y).rgb);exterior++;}
    }
    assert(center==23040&&exterior==53760);
    dx_append(-40,150,2,0);dx_append(220,150,4,0);dx_exec(&g,0xff80,0);
    assert(dx_overlay_objects(&g,l,out,128,64)==2&&dx_left>0&&dx_right>0);
    assert(out[(150+48)*320+40]==g.object_palettes_rgb[3]);
    assert(out[(150+48)*320+300]==g.object_palettes_rgb[3]);
    for(int y=48;y<192;y++)for(int x=80;x<240;x++)assert(out[y*320+x]==0x12345678);
    scene_mode(&g,144);assert(!dx_enabled&&dx_returning);
    g.hram[0x3a]=112;g.io_registers[GB_IO_SCY]=112;scene_after_frame(&g);
    assert(!dx_returning&&g.rom[0x14e]==a&&g.rom[0x14f]==b);
    for(unsigned i=0;i<8;i++)assert(g.rom[dx_cam_offsets[i]]==dx_cam_expected[i]);
    for(unsigned i=0;i<5;i++)assert(g.rom[dx_act_offsets[i]]==dx_act_original[i]);
    scene_mode(&g,480);assert(dx_enabled);
    GB_free(&g);
    puts("PASS unknown title fallback, exact center, 53,760 validated exterior pixels, signed shadow objects, reversible 144/240/480");
    return 0;
}
