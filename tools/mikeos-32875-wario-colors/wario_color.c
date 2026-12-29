#include "wario_color.h"
#include "wario_color_catalog.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
GB_gameboy_t *wc_game;
static unsigned kind;
static struct wc_tile loaded_profile[1024];
static size_t loaded_count;
static unsigned slow_checked[40];
static const uint8_t *slow_mask[40];
static uint32_t material_rgb[8];
static bool material_ready;
static const uint8_t *cached_mask[40];
static uint64_t cached_hash[40];
static unsigned cached_kind[40];
static uint64_t fingerprint(const uint8_t *bytes,size_t count){
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<count;i++)h=(h^bytes[i])*UINT64_C(1099511628211);return h;
}
void wc_detach(void){wc_game=NULL;kind=0;loaded_count=0;material_ready=false;memset(cached_kind,0,sizeof cached_kind);}
static uint64_t get_le(const uint8_t *p,unsigned n){
    uint64_t r=0;for(unsigned i=0;i<n;i++)r|=(uint64_t)p[i]<<(i*8);return r;
}
static void load_profile(unsigned k){
    const char *dir=getenv("MIKEOS_WARIO_COLOR_DIR");
    if(!dir||!*dir)dir="/data/banana/visual-packs/v1/gb";
    const char *name=k==2?"wl2-40f366ccd5bd6a9643dc317db63a286f9104f164f9fc46ff037e548d5e83ed52.wcp":"wl3-b625ed03e7553cc29ebc4203d919838312fc9f9f85915f5d2eddfe14aec77406.wcp";
    char path[4096];int len=snprintf(path,sizeof path,"%s/%s",dir,name);
    if(len<0||len>=(int)sizeof path)return;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return;
    struct stat st;uint8_t h[32];uint8_t buf[72*1024];
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<32||st.st_size>(off_t)(32+sizeof buf))goto done;
    FILE *f=fdopen(fd,"rb");if(!f)goto done;
    if(fread(h,1,32,f)!=32||memcmp(h,"MKWCP001",8)||get_le(h+8,8)!=(k==2?WC_ROM2:WC_ROM3)||get_le(h+20,4)!=1)goto closefile;
    size_t n=get_le(h+16,4);if(!n||n>1024||st.st_size!=(off_t)(32+n*72)||fread(buf,72,n,f)!=n||fgetc(f)!=EOF||fingerprint(buf,n*72)!=get_le(h+24,8))goto closefile;
    uint64_t last=0;
    for(size_t i=0;i<n;i++){
        uint64_t key=get_le(buf+i*72,8);
        if(!key||(i&&key<=last))goto closefile;last=key;
        for(unsigned j=0;j<64;j++){uint8_t v=buf[i*72+8+j];if((v&15)>7||(v>>4)>7)goto closefile;}
        loaded_profile[i].hash=key;memcpy(loaded_profile[i].material,buf+i*72+8,64);
    }
    loaded_count=n;
closefile: fclose(f);return;
done: close(fd);
}
bool wc_external_loaded(void){return loaded_count!=0;}
void wc_prepare_line(void){memset(slow_checked,0,sizeof slow_checked);}
void wc_attach(GB_gameboy_t *g){
    wc_detach();if(!g||!g->rom||g->rom_size!=0x200000)return;
    unsigned k=0;
    if(!memcmp(g->rom+0x134,"CGBWARIOLAND2",13))k=2;
    else if(!memcmp(g->rom+0x134,"WARIOLAND3",10))k=3;
    if(!k||fingerprint(g->rom,g->rom_size)!=(k==2?WC_ROM2:WC_ROM3))return;
    wc_game=g;kind=k;load_profile(k);
}
static unsigned word(const uint8_t *p){return (p[0]|p[1]<<8)&0x7fff;}
static bool default_palette(const GB_gameboy_t *g){
    unsigned off=kind==2?16:0;const uint8_t *p=g->object_palettes_data+off;
    return word(p+2)==(kind==2?0x3bff:0x7fff)&&word(p+4)==0x29ff&&word(p+6)==(kind==2?0x1402:0);
}
const uint8_t *wc_object(GB_gameboy_t *g,unsigned index){
    if(g!=wc_game||!kind||!g->cgb_mode||g->sgb||index>=40||!(g->io_registers[GB_IO_LCDC]&GB_LCDC_OBJ_SIZE)||!default_palette(g))return NULL;
    const uint8_t *o=g->oam+4*index;
    if(!o[0]||!o[1]||(o[3]&15)!=(kind==2?2:0))return NULL;
    if(kind==2){if(index<34)return NULL;}
    else {
        if(o[2]>=128||!g->ram||g->ram_size<=0xa88)return NULL;
        unsigned st=g->ram[0xa83];
        if(st>=0x52||g->ram[0xa79]!=0x48||g->ram[0xa7a]!=0)return NULL;
        int y=g->ram[0xa87],x=g->ram[0xa88];
        if((int)o[0]<y-45||(int)o[0]>y+6||(int)o[1]<x-25||(int)o[1]>x+25)return NULL;
    }
    uint64_t h=fingerprint(g->vram+16*(o[2]&254),32);
    unsigned old=cached_kind[index];
    if(old==kind&&cached_hash[index]==h)return cached_mask[index];
    const struct wc_tile *a=loaded_count?loaded_profile:kind==2?wc_tiles2:wc_tiles3;
    size_t lo=0,hi=loaded_count?loaded_count:kind==2?sizeof wc_tiles2/sizeof wc_tiles2[0]:sizeof wc_tiles3/sizeof wc_tiles3[0];
    size_t n=hi;
    while(lo<hi){size_t m=lo+(hi-lo)/2;if(a[m].hash<h)lo=m+1;else hi=m;}
    const uint8_t*m=lo<n&&a[lo].hash==h?a[lo].material:NULL;
    cached_kind[index]=kind;cached_hash[index]=h;cached_mask[index]=m;return m;
}
uint32_t wc_rgb(GB_gameboy_t *g,unsigned material,uint32_t original){
    if(!material||material==3||material>=8)return original;
    if(!material_ready){
        static const uint8_t c[8][3]={{0},{255,255,255},{246,175,132},{0},{148,74,187},{70,151,49},{255,209,35},{240,115,143}};
        for(unsigned i=0;i<8;i++)material_rgb[i]=g->rgb_encode_callback(g,c[i][0],c[i][1],c[i][2]);
        material_ready=true;
    }
    return material_rgb[material];
}
uint32_t wc_slow_pixel(GB_gameboy_t*g,unsigned index,unsigned x,unsigned y,uint32_t original){
    if(index>=40)return original;
    if(!slow_checked[index]){slow_mask[index]=wc_object(g,index);slow_checked[index]=1;}
    const uint8_t *m=slow_mask[index];if(!m)return original;
    const uint8_t *o=g->oam+4*index;
    int sx=(int)x-((int)o[1]-8),sy=(int)y-((int)o[0]-16);
    if(sx<0||sx>=8||sy<0||sy>=16)return original;
    if(o[3]&32)sx=7-sx;if(o[3]&64)sy=15-sy;
    return wc_rgb(g,wc_material(m,sx,sy),original);
}
