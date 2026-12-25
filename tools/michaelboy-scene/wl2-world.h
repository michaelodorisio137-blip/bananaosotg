#ifndef MICHAELBOY_WL2_WORLD_H
#define MICHAELBOY_WL2_WORLD_H
struct wl_scene { int x,y,w,h; unsigned valid; uint8_t ctrl,sx,sy; };
static struct wl_scene wl_current;
static int wl_be(const uint8_t*p){ return ((int)p[0]<<8)|p[1]; }
static bool wl_tile(GB_gameboy_t*g,const struct wl_scene*s,int wx,int wy,uint8_t*t,uint8_t*a){
 if(wx<0||wy<0||wx>=s->w||wy>=s->h)return false;
 unsigned i=0x2000u+((unsigned)wy>>4)*256u+((unsigned)wx>>4);
 if(i>=g->mbc_ram_size)return false;
 unsigned q=(((unsigned)wy>>3)&1u)*2u+(((unsigned)wx>>3)&1u),k=0x400u+4u*g->mbc_ram[i]+q;
 if(k>=g->ram_size||(g->cgb_mode&&0x4000u+k>=g->ram_size))return false;
 *t=g->ram[k];*a=g->cgb_mode?g->ram[0x4000u+k]:0;return true;
}
static bool wl_begin(GB_gameboy_t*g,struct wl_scene*s){
 s->valid=0;if(!g->ram||!g->mbc_ram||g->mbc_ram_size<0x8000||g->ram_size<0x2000||g->ram[0x752]>1)return false;
 unsigned ctrl=g->io_registers[GB_IO_LCDC];if(!(ctrl&0x80)||(!g->cgb_mode&&!(ctrl&1)))return false;
 s->w=g->ram[0x752]?1280:2560;s->h=g->ram[0x752]?1536:768;
 s->x=wl_be(g->hram+0x2f);s->y=wl_be(g->hram+0x2d);
 s->sx=g->io_registers[GB_IO_SCX];s->sy=g->io_registers[GB_IO_SCY];s->ctrl=ctrl;
 s->x+=(int8_t)(s->sx-s->x);s->y+=(int8_t)(s->sy-s->y);
 unsigned map=(ctrl&8)?0x1c00:0x1800,ok=0,total=0;
 for(int y=4;y<144;y+=8)for(int x=4;x<160;x+=8){uint8_t t,a;if(!wl_tile(g,s,s->x+x,s->y+y,&t,&a))continue;
 unsigned j=map+(((s->y+y)&255)>>3)*32+(((s->x+x)&255)>>3);total++;ok+=g->vram[j]==t&&(!g->cgb_mode||g->vram[0x2000+j]==a);}
 return s->valid=total>=320&&ok*100>=total*96;
}
static bool wl_sample(GB_gameboy_t*g,const struct wl_scene*s,int x,int y,struct exterior_pixel*p){
 if(!s->valid||s->sx!=g->io_registers[GB_IO_SCX]||s->sy!=g->io_registers[GB_IO_SCY]||s->ctrl!=g->io_registers[GB_IO_LCDC])return false;
 uint8_t t,a;if(!wl_tile(g,s,s->x+x,s->y+y,&t,&a)){*p=azgb_backdrop(g);return true;}
 unsigned ctrl=g->io_registers[GB_IO_LCDC],addr=(ctrl&0x10)?t*16u:0x1000+(int8_t)t*16;
 if(a&8)addr+=0x2000;addr+=2*(((s->y+y)&7)^((a&0x40)?7:0));
 if(addr+1>=g->vram_size)return false;unsigned bit=((s->x+x)&7)^((a&0x20)?0:7);
 unsigned raw=((g->vram[addr]>>bit)&1u)|(((g->vram[addr+1]>>bit)&1u)<<1);unsigned col=g->cgb_mode?raw:((g->io_registers[GB_IO_BGP]>>(raw*2))&3);
 *p=(struct exterior_pixel){g->background_palettes_rgb[col+4*(a&7)],raw,!!(a&0x80)};return true;
}
static bool wl_key(const char*key){
 const char *s=strrchr(key,'-');
 /* Only the exact user-authorized original revision; any revision or
  * mod not yet runtime validated uses the generic renderer unchanged. */
 return s&&!strcmp(s,"-40f366ccd5bd6a9643dc317db63a286f9104f164f9fc46ff037e548d5e83ed52.layers");
}
static bool wl_bg(GB_gameboy_t*g,int x,int y,struct exterior_pixel*p){return wl_sample(g,&wl_current,x,y,p);}
#endif
