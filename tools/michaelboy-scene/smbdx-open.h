#ifndef GAMEMAN_SMBDX_OPEN_H
#define GAMEMAN_SMBDX_OPEN_H
static bool dx_enabled;
static inline bool dx_key(const char *key){return !strcmp(key,"MARIO_DELUXAHYE-00-af5a78f29f7e5e70bfe4d0122bdb99d5d0e38a3e8912ff49c2630c7d6be7db67.layers")||!strcmp(key,"MARIO_DELUXAHYE-00-208861a211666695ca12e5a25d73892b913d42de351365c389d567f2c10997e0.layers");}
static inline bool dx_active(GB_gameboy_t *g){return dx_enabled&&g->cgb_mode&&g->ram_size>=0x8000&&g->rom_size==0x100000&&g->hram[0x35]==0x0b&&g->ram[0x161]<32;}
static inline int dx_u16(const uint8_t *p){return p[0]+256*p[1];}
static inline int dx_scanx(GB_gameboy_t *g,uint8_t scx){int x=dx_u16(g->hram+0x38);return x+(int8_t)(scx-(uint8_t)x);}
static inline int dx_scany(GB_gameboy_t *g,uint8_t scy){int y=(int16_t)dx_u16(g->hram+0x3a);return y+(int8_t)(scy-(uint8_t)y);}
static inline bool dx_metatile(GB_gameboy_t*g,int x,int y,unsigned *tile,unsigned *attr){if(x<0||y<0||y>=256||x>=((int)g->ram[0x161]+1)*256)return false;unsigned mid=g->ram[0x6000+(x>>8)*256+(y>>4)*16+((x>>4)&15)];if(mid==0x3f&&g->ram[0x1b3])mid=3;unsigned p=0x48000+8*mid+4*((y>>3)&1)+2*((x>>3)&1);*attr=g->rom[p];*tile=g->rom[p+1];return true;}
static struct exterior_pixel dx_bg(GB_gameboy_t*g,int x,int y){unsigned tile,attr;if(!dx_metatile(g,x,y,&tile,&attr))return azgb_backdrop(g);unsigned addr=(g->io_registers[GB_IO_LCDC]&GB_LCDC_TILE_SEL)?tile*16:0x1000+(int8_t)tile*16;if(attr&8)addr+=0x2000;addr+=2*((y&7)^((attr&0x40)?7:0));unsigned bit=(x&7)^((attr&0x20)?0:7);unsigned raw=((g->vram[addr]>>bit)&1)|(((g->vram[addr+1]>>bit)&1)<<1);return (struct exterior_pixel){g->background_palettes_rgb[raw+4*(attr&7)],raw,!!(attr&0x80)};}
static unsigned dx_validate(GB_gameboy_t*g,int cx,int cy,uint8_t sx,uint8_t sy,unsigned *total){unsigned hits=0;*total=0;for(int y=32;y<144;y+=8)for(int x=0;x<160;x+=8){unsigned t,a;if(!dx_metatile(g,cx+x,cy+y,&t,&a))continue;unsigned map=(g->io_registers[GB_IO_LCDC]&GB_LCDC_BG_MAP)?0x1c00:0x1800;unsigned p=map+(((sy+y)&255)>>3)*32+(((sx+x)&255)>>3);hits+=(g->vram[p]==t&&g->vram[0x2000+p]==a);++*total;}return hits;}
static void dx_bg_span(GB_gameboy_t*g,uint32_t *out,int cx,int cy,int y,int first,int end) {
    int wy=cy+y;
    uint32_t fallback=azgb_backdrop(g).rgb;
    for(int x=first;x<end;){
        int wx=cx+x,span=8-(wx&7);if(span>end-x)span=end-x;
        unsigned tile,attr;uint32_t *dest=out+(y+48)*320+x+80;
        if(!dx_metatile(g,wx,wy,&tile,&attr)){for(int j=0;j<span;j++)dest[j]=fallback;}
        else{
            unsigned addr=(g->io_registers[GB_IO_LCDC]&GB_LCDC_TILE_SEL)?tile*16:0x1000+(int8_t)tile*16;
            if(attr&8)addr+=0x2000;
            addr+=2*((wy&7)^((attr&0x40)?7:0));unsigned lo=g->vram[addr],hi=g->vram[addr+1];
            const uint32_t *pal=g->background_palettes_rgb+4*(attr&7);
            for(int j=0;j<span;j++){unsigned bit=((wx+j)&7)^((attr&0x20)?0:7);dest[j]=pal[((lo>>bit)&1)|(((hi>>bit)&1)<<1)];}
        }
        x+=span;
    }
}
static bool dx_overlay_bg(GB_gameboy_t*g,struct gb_layers l,uint32_t *out,uint8_t scx,uint8_t scy){
    if(!dx_active(g)||l.state[LAYER_BG]<LAYER_EXTEND||l.state[LAYER_WIN]==LAYER_EXTEND)return false;
    int cx=dx_scanx(g,scx),cy=dx_scany(g,scy);if(cy!=64)return false;unsigned n;unsigned hits=dx_validate(g,cx,cy,scx,scy,&n);
    if(n<100||hits*100<n*90)return false;
    for(int y=-48;y<192;y++){if(y>=0&&y<144){dx_bg_span(g,out,cx,cy,y,-80,0);dx_bg_span(g,out,cx,cy,y,160,240);}else dx_bg_span(g,out,cx,cy,y,-80,240);}
    return true;
}
struct dx_obj{int16_t x,y;uint8_t tile,attr;};
static struct dx_obj dx_build[128],dx_render[128];static unsigned dx_bn,dx_rn;static bool dx_overflow;static uint64_t dx_dmas,dx_emitted,dx_pixels,dx_left,dx_right;
static inline bool dx_byte(GB_gameboy_t*g,unsigned a,uint8_t*out){if(a<0x8000){unsigned off=(a&0x3fff)+0x4000*(a<0x4000?g->mbc_rom0_bank:g->mbc_rom_bank);if(off>=g->rom_size)return false;*out=g->rom[off];return true;}if(a>=0xc000&&a<0xe000){unsigned off=a<0xd000?a-0xc000:((g->cgb_ram_bank?g->cgb_ram_bank:1)*0x1000+a-0xd000);if(off>=g->ram_size)return false;*out=g->ram[off];return true;}return false;}
static void dx_append(int x,int y,uint8_t t,uint8_t a){if(x+8<=-80||x>=240||y+16<=-48||y>=192)return;if(dx_bn>=128){dx_overflow=true;return;}dx_build[dx_bn++]=(struct dx_obj){x,y,t,a};}
static void dx_exec(GB_gameboy_t*g,uint16_t pc,uint8_t op){if(pc==0xff80){dx_rn=dx_overflow||!dx_active(g)?0:dx_bn;if(dx_rn)memcpy(dx_render,dx_build,dx_rn*sizeof(*dx_render));dx_bn=0;dx_overflow=false;dx_dmas++;return;}
 if(pc!=0x27bd&&pc!=0x2769&&pc!=0x2861&&pc!=0x2893)return;if(op!=0x2a||!dx_active(g))return;unsigned slot=g->bc;int cx=dx_u16(g->hram+0x38),cy=(int16_t)dx_u16(g->hram+0x3a),x=0,y=0,n=(pc==0x27bd||pc==0x2769)?4:2;uint8_t a[4];for(int j=0;j<n;j++)if(!dx_byte(g,g->hl+j,&a[j]))return;
 if(pc==0x27bd||pc==0x2893){if(slot>=15||!g->ram[0x1000+slot])return;uint8_t id=g->ram[0x100f+slot];x=g->ram[0x101e + slot]+256*g->ram[0x102d+slot]-(id==0x1e?0:cx);y=g->ram[0x103c+slot]+256*g->ram[0x104b+slot]-cy;if(pc==0x27bd)y+=g->ram[0x12b2+slot]>>4;}
 else if(pc==0x2769){if(slot>=15||!g->ram[0x1000+slot])return;x=dx_u16(g->hram+0x18)-cx;y=(int16_t)(g->hram[0x17]+256*g->hram[0x1b])-cy+(g->ram[0x12b2+slot]>>4);}
 else{x=dx_u16(g->hram+0x18)-cx;y=(int16_t)(g->hram[0x17]+256*g->hram[0x26])-cy;}
 dx_append(x,y,a[0],a[1]);if(n==4)dx_append(x+8,y,a[2],a[3]);}
static bool dx_patch_activation(GB_gameboy_t*g){const unsigned s[]={0x2ad1,0x2c8e,0x22067};const unsigned d[]={0x2834,0x28e1};for(unsigned i=0;i<3;i++)if(g->rom[s[i]]!=0xb0&&g->rom[s[i]]!=0xe0)return false;for(unsigned i=0;i<2;i++)if(g->rom[d[i]]!=0xb8&&g->rom[d[i]]!=0xf8)return false;for(unsigned i=0;i<3;i++)g->rom[s[i]]=0xf0;for(unsigned i=0;i<2;i++)g->rom[d[i]]=0xb8;unsigned sum=0;for(unsigned i=0;i<g->rom_size;i++)if(i!=0x14e&&i!=0x14f)sum+=g->rom[i];g->rom[0x14e]=sum>>8;g->rom[0x14f]=sum;return true;}
static uint8_t dx_occupied[320*240];
static void dx_draw_obj(GB_gameboy_t*g,uint32_t*out,struct dx_obj o,int cx,int cy,bool shadow){unsigned h=(g->io_registers[GB_IO_LCDC]&GB_LCDC_OBJ_SIZE)?16:8;unsigned t=h==16?(o.tile&0xfe):o.tile;for(unsigned j=0;j<h;j++){int y=o.y+j;if(y<-48||y>=192)continue;unsigned row=(o.attr&0x40)?h-1-j:j;unsigned addr=t*16+2*row+((o.attr&8)?0x2000:0);unsigned lo=g->vram[addr],hi=g->vram[addr+1];for(int i=0;i<8;i++){int x=o.x+i;if(x<-80||x>=240||(x>=0&&x<160&&y>=0&&y<144))continue;unsigned bit=(o.attr&0x20)?i:7-i,p=((lo>>bit)&1)|(((hi>>bit)&1)<<1);unsigned k=(y+48)*320+x+80;if(!p||dx_occupied[k])continue;dx_occupied[k]=1;struct exterior_pixel bg=dx_bg(g,cx+x,cy+y);if(bg.raw&&(g->io_registers[GB_IO_LCDC]&GB_LCDC_BG_EN)&&((o.attr&0x80)||bg.priority))continue;out[k]=g->object_palettes_rgb[4*(o.attr&7)+p];if(shadow){dx_pixels++;if(x<-8)dx_left++;if(x>=208)dx_right++;}}}}
static unsigned dx_overlay_objects(GB_gameboy_t*g,struct gb_layers l,uint32_t*out,uint8_t sx,uint8_t sy){if(l.state[LAYER_OBJ]!=LAYER_EXTEND||!(g->io_registers[GB_IO_LCDC]&GB_LCDC_OBJ_EN))return 0;int cx=dx_scanx(g,sx),cy=dx_scany(g,sy);memset(dx_occupied,0,sizeof dx_occupied);unsigned drawn=0;for(unsigned i=0;i<40;i++){const uint8_t*p=g->oam+4*i;if(!p[0]||!p[1])continue;dx_draw_obj(g,out,(struct dx_obj){(int)p[1]-8,(int)p[0]-16,p[2],p[3]},cx,cy,false);}for(unsigned i=0;i<dx_rn;i++){struct dx_obj o=dx_render[i];bool duplicate=false;for(unsigned j=0;j<40;j++){const uint8_t*p=g->oam+4*j;if(p[0]&&p[1]&&o.x==(int)p[1]-8&&o.y==(int)p[0]-16&&o.tile==p[2]&&o.attr==p[3]){duplicate=true;break;}}if(!duplicate){dx_draw_obj(g,out,o,cx,cy,true);drawn++;dx_emitted++;}}return drawn;}
/* The checked ROM variant is modified only in memory, and all original
 * bytes can be restored when returning to the native 144-pixel mode. */
static const unsigned dx_cam_offsets[]={0x0de19,0x0de1d,0x0de24,0x0de27,0x0e0c9,0x0e0d0,0x0e0d6,0x0e0d9};
static const uint8_t dx_cam_expected[]={0x38,0x38,0x70,0x70,0x38,0x38,0x70,0x70};
static const unsigned dx_act_offsets[]={0x2ad1,0x2c8e,0x22067,0x2834,0x28e1};
static uint8_t dx_act_original[5],dx_ck_original[2];
static bool dx_eligible,dx_returning;
static unsigned dx_return_frames;
static uint8_t dx_native_camera=112;
static void dx_checksum(GB_gameboy_t*g){unsigned sum=0;for(unsigned i=0;i<g->rom_size;i++)if(i!=0x14e&&i!=0x14f)sum+=g->rom[i];g->rom[0x14e]=sum>>8;g->rom[0x14f]=sum;}
static bool dx_configure(GB_gameboy_t*g,const char *key){
    if(!dx_key(key)||g->rom_size!=0x100000||!g->cgb_mode)return false;
    for(unsigned i=0;i<8;i++)if(g->rom[dx_cam_offsets[i]]!=dx_cam_expected[i])return false;
    for(unsigned i=0;i<5;i++){uint8_t v=g->rom[dx_act_offsets[i]];if(i<3?(v!=0xb0&&v!=0xe0):(v!=0xb8&&v!=0xf8))return false;dx_act_original[i]=v;}
    dx_ck_original[0]=g->rom[0x14e];dx_ck_original[1]=g->rom[0x14f];
    return dx_eligible=true;
}
static void dx_restore(GB_gameboy_t*g){
    for(unsigned i=0;i<8;i++)g->rom[dx_cam_offsets[i]]=dx_cam_expected[i];
    for(unsigned i=0;i<5;i++)g->rom[dx_act_offsets[i]]=dx_act_original[i];
    g->rom[0x14e]=dx_ck_original[0];g->rom[0x14f]=dx_ck_original[1];dx_returning=false;
}
static void dx_set_mode(GB_gameboy_t*g,int mode){
    if(!dx_eligible)return;
    if(mode==144){
        if(!dx_enabled)return;
        bool active=dx_active(g);
        dx_enabled=false;GB_set_execution_callback(g,NULL);dx_bn=dx_rn=0;dx_overflow=false;
        dx_restore(g);
        if(active){
            /* Let the guest's own camera routine repopulate tile rows and
             * return to its previous native camera, rather than mutate SCY. */
            for(unsigned i=0;i<8;i++)g->rom[dx_cam_offsets[i]]=dx_native_camera;
            dx_checksum(g);dx_return_frames=0;dx_returning=true;
        }
    }else{
        if(dx_enabled)return;
        if(dx_returning)dx_restore(g);
        if(g->hram[0x35]==0x0b){unsigned y=dx_u16(g->hram+0x3a);if(y>=56&&y<=112)dx_native_camera=y;}
        for(unsigned i=0;i<8;i++)g->rom[dx_cam_offsets[i]]=64;
        if(!dx_patch_activation(g)){dx_restore(g);return;}
        dx_enabled=true;dx_bn=dx_rn=0;dx_overflow=false;GB_set_execution_callback(g,dx_exec);
    }
}
static void dx_post_frame(GB_gameboy_t*g){
    if(dx_returning&&(g->hram[0x35]!=0x0b||
       (dx_u16(g->hram+0x3a)==dx_native_camera&&g->io_registers[GB_IO_SCY]==dx_native_camera)||++dx_return_frames>=16))dx_restore(g);
}
#endif
