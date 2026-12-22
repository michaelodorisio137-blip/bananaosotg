#ifndef GAMEMAN_EXTERIOR_H
#define GAMEMAN_EXTERIOR_H
#include "Core/gb.h"
#include "layers.h"
/* Render only exterior pixels from live PPU tile, window, and OAM data.
 * Guest screen, original FIFO priorities, timings and VRAM remain intact.
 * Background exposes one unique 256-pixel map across [-48,207].
 * Window is anchored to actual WY/WX activation and only its addressable
 * tile map is shown. Sprite projection uses live OAM and the original
 * 10-object-per-row selection, with native DMG/CGB priority. */
struct exterior_pixel { uint32_t rgb; uint8_t raw,priority; };
static struct exterior_pixel azgb_backdrop(GB_gameboy_t*gb){
    return (struct exterior_pixel){gb->background_palettes_rgb[gb->cgb_mode?0:gb->io_registers[GB_IO_BGP]&3],0,0};
}
static struct exterior_pixel azgb_tile_sample(GB_gameboy_t*gb,int px,int py,unsigned map){
    uint8_t x=(uint8_t)px,y=(uint8_t)py;
    unsigned i=map+(y>>3)*32+(x>>3);
    uint8_t tile=gb->vram[i],attr=GB_is_cgb(gb)?gb->vram[0x2000+i]:0;
    unsigned addr=(gb->io_registers[GB_IO_LCDC]&GB_LCDC_TILE_SEL)?tile*16:0x1000+(int8_t)tile*16;
    if(attr&8)addr+=0x2000;
    addr+=2*((y&7)^((attr&0x40)?7:0));
    unsigned bit=(x&7)^((attr&0x20)?0:7);
    unsigned raw=((gb->vram[addr]>>bit)&1)|(((gb->vram[addr+1]>>bit)&1)<<1);
    unsigned color=gb->cgb_mode?raw:(gb->io_registers[GB_IO_BGP]>>(raw*2))&3;
    return (struct exterior_pixel){gb->background_palettes_rgb[color+4*(attr&7)],raw,!!(attr&0x80)};
}
/* y is screen-space, including exterior. cap_line is the actual observed
 * scanline (0 or 143 for the vertical extension, otherwise y). */
static void azgb_exterior_row(GB_gameboy_t*gb,struct gb_layers layers,int y,int cap_line,uint32_t*row){
    uint8_t ctrl=gb->io_registers[GB_IO_LCDC];
    bool native=y>=0&&y<144,enabled=(ctrl&GB_LCDC_ENABLE)!=0;
    bool bg_enabled=enabled&&(gb->cgb_mode||(ctrl&GB_LCDC_BG_EN));
    bool draw_bg=bg_enabled&&layers.state[LAYER_BG]==LAYER_EXTEND;
    bool draw_win=bg_enabled&&layers.state[LAYER_WIN]==LAYER_EXTEND&&gb->wy_triggered&&(ctrl&GB_LCDC_WIN_ENABLE)&&gb->io_registers[GB_IO_WX]<=166;
    int wx=(int)gb->io_registers[GB_IO_WX]-7;
    int wy=(uint8_t)(gb->window_y+1) + y-cap_line;
    if(y<0||wy<0||wy>=256)draw_win=false;
    struct exterior_pixel base=azgb_backdrop(gb);
    uint8_t raw[320]={0},priority[320]={0};
    for(int x=-80;x<240;x++){
        if(native&&x>=0&&x<160)continue;
        struct exterior_pixel p=base;
        if(draw_win&&x>=wx&&x>=0&&x-wx<256)
            p=azgb_tile_sample(gb,x-wx,wy,(ctrl&GB_LCDC_WIN_MAP)?0x1c00:0x1800);
        else if(draw_bg&&x>=-48&&x<208)
            p=azgb_tile_sample(gb,x+gb->io_registers[GB_IO_SCX],y+gb->io_registers[GB_IO_SCY],(ctrl&GB_LCDC_BG_MAP)?0x1c00:0x1800);
        row[x+80]=p.rgb;raw[x+80]=p.raw;priority[x+80]=p.priority;
    }
    if(!enabled||!(ctrl&GB_LCDC_OBJ_EN)||layers.state[LAYER_OBJ]!=LAYER_EXTEND)return;
    unsigned order[10],count=0,height=(ctrl&GB_LCDC_OBJ_SIZE)?16:8;
    for(unsigned i=0;i<40&&count<10;i++){
        const uint8_t *o=gb->oam+4*i;int sy=(int)o[0]-16;
        if(y>=sy&&y<sy+(int)height)order[count++]=i;
    }
    /* Select winning opaque object first. If its BG priority hides it,
     * lower-priority objects remain hidden too, matching the hardware mixer. */
    bool occupied[320]={0};
    if(gb->object_priority==GB_OBJECT_PRIORITY_X){
        for(unsigned i=1;i<count;i++){unsigned t=order[i],j=i;while(j&&gb->oam[4*order[j-1]+1]>gb->oam[4*t+1]){order[j]=order[j-1];j--;}order[j]=t;}
    }
    for(unsigned n=0;n<count;n++){
        const uint8_t*o=gb->oam+4*order[n];
        /* x/y zero are conventional deliberately hidden object coordinates. */
        if(!o[0]||!o[1])continue;
        int x=(int)o[1]-8;
        if(native&&x>=0&&x+8<=160)continue;
        unsigned line=y-((int)o[0]-16);
        if(o[3]&0x40)line=height-1-line;
        unsigned tile=height==16?(o[2]&0xfe):o[2];
        unsigned addr=16*tile+2*line+(GB_is_cgb(gb)&&(o[3]&8)?0x2000:0);
        uint8_t lo=gb->vram[addr],hi=gb->vram[addr+1];
        for(unsigned i=0;i<8;i++){
            int sx=x+(int)i,ix=sx+80;
            if(ix<0||ix>=320||(native&&sx>=0&&sx<160)||occupied[ix])continue;
            unsigned bit=(o[3]&0x20)?i:7-i;
            unsigned p=((lo>>bit)&1)|(((hi>>bit)&1)<<1);
            if(!p)continue;
            occupied[ix]=true;
            if(raw[ix]&&(ctrl&GB_LCDC_BG_EN)&&((o[3]&0x80)||priority[ix]))continue;
            unsigned pal=gb->cgb_mode?(o[3]&7):((o[3]&0x10)>>4);
            unsigned color=gb->cgb_mode?p:(gb->io_registers[pal?GB_IO_OBP1:GB_IO_OBP0]>>(p*2))&3;
            row[ix]=gb->object_palettes_rgb[pal*4+color];
        }
    }
}
#endif
