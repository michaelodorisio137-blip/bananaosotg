/* Optional native Vulkan bitmap validation; the ordinary mGBA raster remains
 * authoritative for every unsupported scanline and any mismatch. */
#include <stdlib.h>
extern int azgba_render(const uint32_t*,const uint32_t*,const uint32_t*,uint32_t*,int);
static uint32_t azraw[240*160],azpal[256*160],azrows[160*4],azout[240*160];
static int azenabled=-1,azcount=0;
static void azCapture(struct GBAVideoSoftwareRenderer* r,int y){
    if(azenabled<0){const char* s=getenv("AZEEZ_GBA_VULKAN");azenabled=s&&s[0]=='1'&&s[1]==0;}
    if(!azenabled)return;
    if(y==0){memset(azrows,0,sizeof azrows);azcount=0;}
    unsigned mode=GBARegisterDISPCNTGetMode(r->dispcnt);
    unsigned dc=r->dispcnt;
    if(mode<3||mode>5||(dc&0xf880u)||!(dc&0x400u)||r->bg[2].enabled!=ENABLED_MAX||
       r->bg[2].mosaic||r->bg[2].highlight||r->stereo||r->blendEffect!=BLEND_NONE||
       r->bg[2].dx!=256||r->bg[2].dy!=0||r->bg[2].sx!=0||(r->bg[2].sy&255)||
       r->bg[2].offsetX||r->bg[2].offsetY)return;
    int sy=r->bg[2].sy/256;
    unsigned w=mode==5?160:240,h=mode==5?128:160;
    unsigned base=(mode!=3&&(dc&16u))?0xa000u:0;
    azrows[y*4]=mode;azrows[y*4+1]=(sy>=0&&(unsigned)sy<h)?w:0;
    for(unsigned x=0;x<256;x++)azpal[y*256+x]=r->d.palette[x]&0x7fff;
    if(azrows[y*4+1])for(unsigned x=0;x<w;x++){
        unsigned off=(unsigned)sy*w+x;
        azraw[y*240+x]=mode==4?((const uint8_t*)r->d.vram)[base+off]:r->d.vram[base/2+off];
    }
    azcount++;
}
static void azFinish(struct GBAVideoSoftwareRenderer* r){
    if(!azcount||!azenabled||!r->outputBuffer)return;
    if(!azgba_render(azraw,azpal,azrows,azout,0)){azenabled=0;return;}
    unsigned bad=0,good=0;
    for(unsigned y=0;y<160;y++)if(azrows[y*4]){
        mColor* dst=r->outputBuffer+y*r->outputBufferStride;
        int parity=1;
        for(unsigned x=0;x<240;x++)if(dst[x]!=mColorFrom555(azout[y*240+x])){parity=0;break;}
        if(parity){for(unsigned x=0;x<240;x++)dst[x]=mColorFrom555(azout[y*240+x]);good++;}else bad++;
    }
    static unsigned frames=0;
    if(++frames<=4||frames%300==0||bad)fprintf(stderr,"[az-gba-vulkan] bitmap scanlines: %u exact, %u CPU retained\n",good,bad);
    if(bad)azenabled=0;
    azcount=0;
}
