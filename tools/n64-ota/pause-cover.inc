/* Exact local box art, loaded only on first pause, preblurred/dimmed once. */
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

enum { COVER_W=160,COVER_H=120 };
static uint32_t *gui_cover;
static unsigned gui_cover_checked;

static unsigned cover_sample(const unsigned char *rgb,int w,int h,int x,int y,int c)
{
    if(x<0)x=0;
    if(x>=w)x=w-1;
    if(y<0)y=0;
    if(y>=h)y=h-1;
    return rgb[((size_t)y*(unsigned)w+(unsigned)x)*3+(unsigned)c];
}
static void gui_cover_load(void)
{
    if(gui_cover_checked++)return;
    const char *file=getenv("AZEEZ_N64_LOCAL_BOX_ART");
    if(!file || !*file)return;
    int w=0,h=0,c=0;
    if(!stbi_info(file,&w,&h,&c) || w<1 || h<1 || (size_t)w*(size_t)h>6000000u) return;
    unsigned char *original=stbi_load(file,&w,&h,&c,3);
    if(!original)return;
    /* Center-cover crop; retain aspect ratio. Low-res prefilter and
       keep about a quarter of original light behind text. */
    const int wide=w*COVER_H>=h*COVER_W;
    int sw=wide?h*COVER_W/COVER_H:w, sh=wide?h:w*COVER_H/COVER_W;
    if(sw<1)sw=1;
    if(sh<1)sh=1;
    const int left=(w-sw)/2,top=(h-sh)/2;
    unsigned char *tmp=malloc(COVER_W*COVER_H*3);
    gui_cover=malloc(640u*480u*sizeof(*gui_cover));
    if(!tmp || !gui_cover){free(tmp);free(gui_cover);gui_cover=NULL;stbi_image_free(original);return;}
    for(int y=0;y<COVER_H;y++)for(int x=0;x<COVER_W;x++)for(int ch=0;ch<3;ch++) {
        unsigned sum=0;
        for(int dy=-2;dy<=2;dy++) for(int dx=-2;dx<=2;dx++) {
            const int sx=left+(x+dx)*sw/COVER_W,sy=top+(y+dy)*sh/COVER_H;
            sum+=cover_sample(original,w,h,sx,sy,ch);
        }
        tmp[(y*COVER_W+x)*3+ch]=(unsigned char)(sum/100+8);
    }
    stbi_image_free(original);
    for(unsigned y=0;y<480;y++) {
        const unsigned yy=y/4,y2=yy+1<COVER_H?yy+1:yy,fy=y%4;
        for(unsigned x=0;x<640;x++) {
            const unsigned xx=x/4,x2=xx+1<COVER_W?xx+1:xx,fx=x%4;
            uint32_t px=0;
            for(unsigned c2=0;c2<3;c2++) {
                const unsigned a=tmp[(yy*COVER_W+xx)*3+c2]*(4-fx)+tmp[(yy*COVER_W+x2)*3+c2]*fx;
                const unsigned b=tmp[(y2*COVER_W+xx)*3+c2]*(4-fx)+tmp[(y2*COVER_W+x2)*3+c2]*fx;
                px=px<<8 | ((a*(4-fy)+b*fy)/16);
            }
            gui_cover[y*640+x]=px;
        }
    }
    free(tmp);
}
static int gui_cover_available(void)
{
    return gui_cover!=NULL;
}
static void gui_cover_blit(void)
{
    if(!gui_cover)return;
    for(size_t y=0;y<480;y++)
        memcpy((char*)pixels+y*pitch,gui_cover+y*640,640*sizeof(*gui_cover));
}
