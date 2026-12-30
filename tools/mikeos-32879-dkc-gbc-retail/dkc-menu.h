#ifndef DKC_MENU_H
#define DKC_MENU_H
/*
 * DKC USA/Europe GBC presentation routes. Original CGB title is a scrolling
 * 20-tile-wide image with a dynamically streamed lower panel; unused map
 * columns and rows are NOT authored artwork. Do not treat them as an atlas.
 * Main menu has repeated character art in the unused columns; draw only the
 * explicitly selected character-free background strips. No ROM bytes or
 * copied assets are stored here. Native framebuffer/guest state never change.
 */
enum dkcm_kind { DKCM_NONE, DKCM_LOGO, DKCM_LANGUAGE, DKCM_TITLE, DKCM_MAIN };
static enum dkcm_kind dkcm_route;
static const uint8_t*dkcm_rom;
static bool dkcm_verified,dkcm_complete;
static unsigned dkcm_rows;
static uint32_t dkcm_pixels[240][320];
static uint32_t dkcm_title_sky,dkcm_title_floor;
static uint32_t dkcm_title_cache[288][320];
static bool dkcm_title_known[288];
static unsigned dkcm_title_scroll;
static bool dkcm_title_daylight;
static uint8_t dkcm_art_masks[36][20];
static uint32_t dkcm_art_data[36][20][64];
static uint16_t dkcm_art_tiles[96];
static unsigned dkcm_art_count;

static bool dkcm_exact(GB_gameboy_t*g) {
    if(!dkc_family(g)||g->rom_size!=0x400000||g->rom[0x14e]!=0xd4||g->rom[0x14f]!=0x39)
        return false;
    if(dkcm_rom!=g->rom){
        uint64_t h=UINT64_C(1469598103934665603);
        for(size_t i=0;i<g->rom_size;i++)h=(h^g->rom[i])*UINT64_C(1099511628211);
        dkcm_verified=h==UINT64_C(0x197be27366d84e25);
        dkcm_rom=g->rom;
    }
    return dkcm_verified;
}
static enum dkcm_kind dkcm_identify(GB_gameboy_t*g){
    if(!dkcm_exact(g)||g->ram_size<0x1100||g->vram_size<0x4000)return DKCM_NONE;
    const uint8_t*r=g->ram;
    if(r[0x32e]==0x86&&r[0x331]==0x4b&&r[0x334]==0&&
       r[0x303]>=0x5a&&r[0x303]<=0x84)return DKCM_LOGO;
    if(r[0x303]==0x87&&r[0x32e]==0xfb&&r[0x331]==0xda&&r[0x800]==0x58)return DKCM_LANGUAGE;
    if(r[0x303]==0x8b&&r[0x32e]==0&&r[0x331]==0x1d&&r[0x800]==1)return DKCM_TITLE;
    if(r[0x303]==0x8c&&r[0x32e]==0xba&&r[0x331]==0x47&&r[0x80d]==2)return DKCM_MAIN;
    return DKCM_NONE;
}
static bool dkcm_active(struct gb_layers layers){
    return layers.layout&&layers.state[LAYER_BG]>=LAYER_EXTEND&&layers.state[LAYER_WIN]!=LAYER_OFF;
}
static void dkcm_begin(GB_gameboy_t*g,struct gb_layers layers){
    enum dkcm_kind last=dkcm_route;
    dkcm_route=dkcm_active(layers)?dkcm_identify(g):DKCM_NONE;
    if(last!=dkcm_route&&dkcm_route==DKCM_TITLE){
        memset(dkcm_title_known,0,sizeof dkcm_title_known);
        memset(dkcm_art_masks,0,sizeof dkcm_art_masks);
        dkcm_art_count=0;
    }
    dkcm_title_scroll=g->io_registers[GB_IO_SCY];
    dkcm_title_daylight=false;
    dkcm_rows=0;dkcm_complete=dkcm_route!=DKCM_NONE;
}
static inline uint32_t dkcm_src(GB_gameboy_t*g,struct azgb_row_tile*cache,int x,int y){
    uint8_t c=g->io_registers[GB_IO_LCDC];
    return azgb_row_sample(g,cache,x+g->io_registers[GB_IO_SCX],y+g->io_registers[GB_IO_SCY],
       (c&GB_LCDC_BG_MAP)?0x1c00:0x1800,c,true,true,0).rgb;
}
static inline bool dkcm_blue(uint32_t c){
    unsigned r=(c>>16)&255,gg=(c>>8)&255,b=c&255;
    return b>=r+8&&b>=gg+8;
}
static inline bool dkcm_foliage(uint32_t c){
    unsigned r=(c>>16)&255,g=(c>>8)&255,b=c&255;
    return (r==0&&g==0&&b==0)||dkcm_blue(c)||(g>=r&&g>=b&&r<=49);
}
static inline unsigned dkcm_attr(GB_gameboy_t*g,int x,int y){
    unsigned xx=(uint8_t)(x+g->io_registers[GB_IO_SCX]),yy=(uint8_t)(y+g->io_registers[GB_IO_SCY]);
    unsigned i=(g->io_registers[GB_IO_LCDC]&GB_LCDC_BG_MAP?0x3c00:0x3800)+(yy>>3)*32+(xx>>3);
    return g->vram[i]&7;
}
static void dkcm_record_art(GB_gameboy_t*g,struct azgb_row_tile*cache,int y,int wy){
    if(wy<224||wy>=288||!dkcm_title_daylight)return;
    const unsigned ry=(unsigned)wy>>3,sy=(unsigned)wy&7;
    for(unsigned tx=0;tx<20;tx++){
        uint8_t*mask=&dkcm_art_masks[ry][tx];
        if(*mask==255||dkcm_attr(g,(int)tx*8,y)!=6)continue;
        for(unsigned i=0;i<8;i++)dkcm_art_data[ry][tx][sy*8+i]=dkcm_src(g,cache,(int)(tx*8+i),y);
        *mask|=1u<<sy;
        if(*mask==255&&dkcm_art_count<96){
            unsigned n=0;
            for(;n<dkcm_art_count;n++){
                unsigned k=dkcm_art_tiles[n];
                if(!memcmp(dkcm_art_data[k/20][k%20],dkcm_art_data[ry][tx],64*sizeof(uint32_t)))break;
            }
            if(n==dkcm_art_count)dkcm_art_tiles[dkcm_art_count++]=(uint16_t)(ry*20+tx);
        }
    }
}
static uint32_t dkcm_art_pixel(int x,int wy,uint32_t fallback){
    if(dkcm_art_count<8||!dkcm_title_daylight)return fallback;
    unsigned hash=(uint32_t)(x>>3)*0x9e3779b1u^(uint32_t)(wy>>3)*0x85ebca77u;
    hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;
    unsigned k=dkcm_art_tiles[hash%8];
    return dkcm_art_data[k/20][k%20][((unsigned)wy&7)*8+((unsigned)x&7)];
}
static uint32_t dkcm_title_backdrop(GB_gameboy_t*g,int x,int wy,uint32_t sky){
    if(!dkcm_title_daylight)return sky;
    /* Dither between the two actual night-sky palette levels; this avoids
     * stripes from alternating edge-pixel samples and continues the
     * original halftone distance treatment into the unused canvas. */
    static const uint8_t bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    int level=wy<152?0:(wy-152)*16/24;
    if(level>16)level=16;
    uint32_t hi=UINT32_C(0xff10106b),lo=UINT32_C(0xff000042);
    if(wy>=214)return g->background_palettes_rgb[0];
    return bayer[((unsigned)wy&3)*4+((unsigned)x&3)]<level?lo:hi;
}
static uint32_t dkcm_sky(GB_gameboy_t*g,struct azgb_row_tile*cache,int y){
    /* Sample the game's own nighttime sky, not a fixed external color.
     * Logo raster palette can change, so prefer actual edge sky pixels. */
    for(int x=0;x<8;x++){
        uint32_t c=dkcm_src(g,cache,x,y);
        if(dkcm_blue(c))return c;
    }
    for(int x=159;x>=152;x--){
        uint32_t c=dkcm_src(g,cache,x,y);
        if(dkcm_blue(c))return c;
    }
    for(int q=3;q>=0;q--)if(dkcm_blue(g->background_palettes_rgb[q]))
        return g->background_palettes_rgb[q];
    return g->background_palettes_rgb[0];
}
static void dkcm_language_row(GB_gameboy_t*g,int y,int output){
    struct azgb_row_tile cache={0};
    for(int x=0;x<320;x++)dkcm_pixels[output][x]=dkcm_src(g,&cache,x-80,y);
}
static bool dkcm_capture(GB_gameboy_t*g,unsigned y){
    if(dkcm_route==DKCM_NONE)return false;
    if(y>=144||!dkcm_complete)return true;
    if(dkcm_identify(g)!=dkcm_route||!(g->io_registers[GB_IO_LCDC]&GB_LCDC_ENABLE)||
       ((g->io_registers[GB_IO_LCDC]&GB_LCDC_WIN_ENABLE)&&g->wy_triggered)){
        dkcm_complete=false;return true;
    }
    if(y!=dkcm_rows){dkcm_complete=false;return true;}dkcm_rows++;
    uint32_t*row=dkcm_pixels[y+48];struct azgb_row_tile cache={0};
    if(dkcm_route==DKCM_LANGUAGE){
        /* The only complete 256x256 tilemap in this menu sequence: the
         * original leaf wallpaper is periodic and has no UI baked into it. */
        dkcm_language_row(g,(int)y,(int)y+48);
        if(y==0)for(int z=0;z<48;z++)dkcm_language_row(g,z-48,z);
        if(y==143)for(int z=192;z<240;z++)dkcm_language_row(g,z-48,z);
    }else if(dkcm_route==DKCM_LOGO){
        uint32_t color=dkcm_src(g,&cache,0,(int)y);
        /* Logos use black native backgrounds; fully faded frames remain
         * the actual palette colour, including the initial boot fade. */
        for(int x=0;x<320;x++)row[x]=color;
        if(y==0)for(int z=0;z<48;z++)for(int x=0;x<320;x++)dkcm_pixels[z][x]=color;
        if(y==143)for(int z=192;z<240;z++)for(int x=0;x<320;x++)dkcm_pixels[z][x]=color;
    }else if(dkcm_route==DKCM_MAIN){
        /* The real left/right authored scenery flanks the central Diddy
         * and barrel. Continue the character-free 40px strips outward to
         * maintain scene palette, per-line sunset gradient, and texture.
         * Never expose the duplicate Diddy from offscreen tilemap columns. */
        /* The changing menu labels are baked into BG rows 0..15.
         * They are not grass or trees and must never repeat outside LCD. */
        if(y<16){
            uint32_t sky=dkcm_src(g,&cache,0,(int)y);
            for(int x=0;x<80;x++)row[x]=sky;
            for(int x=240;x<320;x++)row[x]=sky;
        }else{
            for(int x=0;x<80;x++)row[x]=dkcm_src(g,&cache,x<40?x:120+x-40,(int)y);
            for(int x=240;x<320;x++)row[x]=dkcm_src(g,&cache,x<280?x-240:120+x-280,(int)y);
        }
        if(y==0){
            uint32_t color=dkcm_src(g,&cache,0,0);
            for(int z=0;z<48;z++)for(int x=0;x<320;x++)dkcm_pixels[z][x]=color;
        }
        if(y==143){
            /* The bottom texture band is all grass outside x=40..119.
             * Retain native pixel dimensions and repeat authored grass,
             * not a vertical streak, stale map, or extra Diddy. */
            for(int z=192;z<240;z++){
                struct azgb_row_tile ground={0};
                int yy=112+((z-192)&31);
                for(int x=0;x<320;x++){
                    int q=(x+((z-192)/8)*8)%80;
                    int p=q<40?q:120+q-40;
                    dkcm_pixels[z][x]=dkcm_src(g,&ground,p,yy);
                }
            }
        }
    }else{
        /* Title art has no valid extra horizontal cells. Continue only
         * observed night sky/foliage hues from native edge tiles. The
         * scrolling hero art stays in the LCD, with no extra copies. */
        const int wy=(int)g->io_registers[GB_IO_SCY]+(int)y;
        uint32_t sky=dkcm_sky(g,&cache,(int)y);
        uint32_t base=wy>=214?g->background_palettes_rgb[0]:sky;
        if(y==0){
            dkcm_title_sky=sky;
            dkcm_title_daylight=(sky&0xffffff)==0x10106b||(sky&0xffffff)==0x000042;
        }
        if(y==143)dkcm_title_floor=base;
        const bool art=wy>=128;
        for(int x=0;x<80;x++){
            int p=(79-x)%24;
            uint32_t c=dkcm_src(g,&cache,p,(int)y);
            row[x]=art&&dkcm_attr(g,p,(int)y)==6&&dkcm_foliage(c)?c:dkcm_title_backdrop(g,x,wy,base);
        }
        for(int x=240;x<320;x++){
            int p=159-(x-240)%24;
            uint32_t c=dkcm_src(g,&cache,p,(int)y);
            row[x]=art&&dkcm_attr(g,p,(int)y)==6&&dkcm_foliage(c)?c:dkcm_title_backdrop(g,x,wy,base);
        }
        if(dkcm_title_daylight&&wy>=0&&wy<288){
            dkcm_record_art(g,&cache,(int)y,wy);
            /* Record the static, actual title BG in world coordinates. The
             * game streams 288 rows across its small LCD; rows previously
             * seen may be exposed above/below the viewport at their
             * authentic scroll positions. No sprite or unused VRAM row
             * is sampled; clear on new title entry and suppress on fades. */
            for(int x=0;x<160;x++)row[x+80]=dkcm_src(g,&cache,x,(int)y);
            memcpy(dkcm_title_cache[wy],row,320*sizeof(uint32_t));
            dkcm_title_known[wy]=true;
        }
        if(y==0)for(int z=0;z<48;z++)for(int x=0;x<320;x++)dkcm_pixels[z][x]=dkcm_title_sky;
        if(y==143){
            if(wy<214){
                for(int z=192;z<240;z++)for(int x=0;x<320;x++)dkcm_pixels[z][x]=dkcm_title_floor;
            }else{
                for(int z=192;z<240;z++)for(int x=0;x<320;x++)dkcm_pixels[z][x]=base;
            }
        }
    }
    return true;
}
static bool dkcm_compose(GB_gameboy_t*g,struct gb_layers layers,const uint32_t*lcd,uint32_t*out){
    if(dkcm_route==DKCM_NONE||!dkcm_active(layers))return false;
    const bool ok=dkcm_complete&&dkcm_rows==144;
    const uint32_t logo_fill=lcd[0];
    bool logo_flat=dkcm_route==DKCM_LOGO;
    if(logo_flat)for(int i=1;i<160*144;i++)if(lcd[i]!=logo_fill){logo_flat=false;break;}
    for(int y=0;y<240;y++){
        uint32_t*row=out+y*320;
        if(logo_flat){for(int x=0;x<320;x++)row[x]=logo_fill;}
        else if(ok){
            const int wy=(int)dkcm_title_scroll+y-48;
            bool seen=dkcm_route==DKCM_TITLE&&dkcm_title_daylight&&(y<48||y>=192)&&
                wy>=0&&wy<288&&dkcm_title_known[wy];
            memcpy(row,seen?dkcm_title_cache[wy]:dkcm_pixels[y],320*sizeof(uint32_t));
            if(dkcm_route==DKCM_TITLE&&dkcm_title_daylight&&wy>=224){
                /* Texture continuity uses the static source tile atlas in
                 * world coordinates, not repeated edge columns. Keep the
                 * immediate LCD edge, finish the far left/right. */
                for(int x=0;x<64;x++)row[x]=dkcm_art_pixel(x,wy,row[x]);
                for(int x=256;x<320;x++)row[x]=dkcm_art_pixel(x,wy,row[x]);
                if(!seen&&y>=192&&wy>=288)
                    for(int x=64;x<256;x++)row[x]=dkcm_art_pixel(x,wy,row[x]);
            }
        }
        else for(int x=0;x<320;x++)row[x]=g->background_palettes_rgb[0];
        if(y>=48&&y<192)memcpy(row+80,lcd+(y-48)*160,160*sizeof(uint32_t));
    }
    return true;
}
#endif
