/* One static RG DS companion card per OpenGL N64 session. No second DRM master. */
#define _GNU_SOURCE
#include <SDL.h>
#ifdef AZEEZ_HOST_SDL_NO_X11
#undef SDL_VIDEO_DRIVER_X11
#endif
#include <SDL_syswm.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm.h>
#include <drm_mode.h>
#include "companion-font.h"
#include "output-filter.inc"

static SDL_Window *owner;
static int fd = -1;
static unsigned card_attempts;
static uint32_t next_card_attempt;
static int menu_flag(void);
static void card_mask(void);
static void draw_mike_filter(void);
#include <errno.h>
#include <strings.h>
static uint32_t fb, crtc, handle;
static uint32_t *pixels;
static size_t bytes;
static uint32_t pitch;
#include "bottom-panel-kms.inc"

static void reset_card(void)
{
    if (fd < 0) return;
    end_bottom_route();
    if (fb) drmModeRmFB(fd, fb);
    if (pixels) munmap(pixels, bytes);
    if (handle) {
        struct drm_mode_destroy_dumb d = {.handle = handle};
        drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
    }
    fd = -1;
    crtc = fb = handle = bottom_connector = 0;
    memset(&previous_bottom,0,sizeof previous_bottom);
    pixels = NULL;
    owner = NULL;
}

static void rect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t c)
{
    for (unsigned j = y; j < y+h && j < 480; ++j) {
        uint32_t *row = (uint32_t *)((char *)pixels + j*pitch);
        for (unsigned i = x; i < x+w && i < 640; ++i) row[i] = c;
    }
}
static void label(unsigned x,unsigned y,const char *s,unsigned scale,uint32_t c)
{
    for(; *s && x+8*scale<=616; ++s,x+=8*scale) {
        unsigned char ch = (unsigned char)*s;
        if(ch<32 || ch>126) ch='?';
        for(unsigned j=0;j<8;++j)
            for(unsigned i=0;i<8;++i)
                if(font8x8_basic[ch][j] & (1u<<i))
                    rect(x+i*scale,y+j*scale,scale,scale,c);
    }
}
static void draw_card(void)
{
    const uint32_t ink=0xf3f7ff, accent=0x72dcff, muted=0xadc8de;
    const char *title=getenv("AZEEZ_N64_CARD_TITLE");
    const char *mode=getenv("AZEEZ_N64_CARD_MODE");
    rect(0,0,640,480,0x090f1b);
    rect(0,0,640,54,0x14243b);
    rect(0,54,640,2,accent);
    label(24,18,"N64 / GAME SETTINGS",3,ink);
    label(24,84,title?title:"NINTENDO 64",3,ink);
    rect(24,130,592,174,0x111f32);
    label(42,151,"RENDERER",2,accent);
    label(240,151,"OPENGL ES",2,ink);
    label(42,192,"RENDER MODE",2,accent);
    label(240,192,mode?mode:"DEFAULT",2,ink);
    label(42,233,"PANEL OUTPUT",2,accent);
    label(240,233,"640 X 480",2,ink);
    label(42,274,"MULTISAMPLE",2,accent);
    label(240,274,"OFF",2,ink);
    label(24,333,"SETTINGS APPLY ON NEXT LAUNCH",2,muted);
    label(24,367,"F + START TO RETURN TO LIBRARY",2,ink);
    label(24,415,"SETTINGS > OTHER SYSTEMS > NINTENDO 64",1,muted);
}
static void draw_idle_card(void)
{
    if(getenv("AZEEZ_N64_CARD_TITLE")) { draw_card();card_mask();draw_mike_filter();return; }
    rect(0,0,640,480,0x090f1b);
    label(24,23,"MICHAEL64",3,0xffe2a0);
    label(24,70,"PRESS MENU FOR QUICK SETTINGS",2,0xd5ddeb);
    draw_mike_filter();
}
static int start_card(SDL_Window *w)
{
    if(!getenv("AZEEZ_N64_CARD_TITLE") && !menu_flag())return 0;
    const char *stage="SDL KMSDRM window";
    const char *driver=SDL_GetCurrentVideoDriver();
    if(!driver || strcasecmp(driver,"KMSDRM"))goto fail;
    SDL_SysWMinfo info={0};
    SDL_VERSION(&info.version);
    if(!SDL_GetWindowWMInfo(w,&info) || info.subsystem!=SDL_SYSWM_KMSDRM || info.info.kmsdrm.drm_fd<0)goto fail;
    fd=info.info.kmsdrm.drm_fd;
    stage="distinct DSI-2 top and 640x480 DSI-1 bottom routes";
    const char *top_name=getenv("SDL_KMSDRM_FIRST");
    if(!top_name || strcmp(top_name,"DSI-2"))goto fail;
    struct n64_panel_output output[32]={0};
    struct n64_panel_crtc state[32]={0};
    drmModeCrtc snapshots[32]={0};
    drmModeModeInfo mode={0};
    size_t n=0,m=0;
    uint32_t top=0,bottom=0;
    if(!bottom_plan(fd,output,&n,state,snapshots,&m,&top,&bottom,&mode))goto fail;
    int next=n64_panel_route(output,n,state,m,top,bottom,0);
    if(next<0)goto fail;
    stage="create XRGB8888 bottom scanout";
    struct drm_mode_create_dumb d={.width=640,.height=480,.bpp=32};
    if(drmIoctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)goto fail;
    handle=d.handle; pitch=d.pitch; bytes=d.size;
    if(pitch<640*4 || bytes<(size_t)pitch*480)goto fail;
    uint32_t handles[4]={handle}, pitches[4]={pitch}, offsets[4]={0};
    if(drmModeAddFB2(fd,640,480,DRM_FORMAT_XRGB8888,handles,pitches,offsets,&fb,0)<0 &&
       drmModeAddFB(fd,640,480,24,32,pitch,handle,&fb)<0)goto fail;
    struct drm_mode_map_dumb map={.handle=handle};
    if(drmIoctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&map)<0)goto fail;
    void *mem=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,map.offset);
    if(mem==MAP_FAILED)goto fail;
    pixels=mem;
    draw_idle_card();
    stage="mode-set bottom CRTC only";
    uint32_t rejected=0;
    while(next>=0){
        drmModeCrtc *old=snapshots+next;
        drmModeModeInfo actual_mode=mode;
        if(old->mode_valid && old->mode.hdisplay==640 && old->mode.vdisplay==480)actual_mode=old->mode;
        if(drmModeSetCrtc(fd,old->crtc_id,fb,0,0,&bottom,1,&actual_mode)==0){
            crtc=old->crtc_id;bottom_connector=bottom;previous_bottom=*old;owner=w;
            fprintf(stderr,"AZN64 bottom: DSI-1 active (CRTC %u, previous fb %u)\n",crtc,old->buffer_id);
            return 1;
        }
        rejected|=1u<<next;
        next=n64_panel_route(output,n,state,m,top,bottom,rejected);
    }
fail:
    fprintf(stderr,"AZN64 bottom unavailable: %s (errno=%d, SDL=%s)\n",stage,errno,SDL_GetError());
    reset_card();
    return 0;
}
static void card_mask(void)
{
    const int look=mask_style();
    if(look) for(unsigned y=0;y<480;++y) {
        uint32_t *row=(uint32_t*)((char*)pixels+(size_t)y*pitch);
        for(unsigned x=0;x<640;++x) if(look==1?((x|y)&1):(y&1)) {
            const uint32_t p=row[x],gain=look==1?7:6;
            row[x]=(p&0xff000000u)|(((p&0x00ff0000u)*gain>>3)&0x00ff0000u)|
                (((p&0x0000ff00u)*gain>>3)&0x0000ff00u)|((p&255u)*gain>>3);
        }
    }
}
#include "pause-menu-input.inc"
void SDL_GL_SwapWindow(SDL_Window *w)
{
    static void (*real_swap)(SDL_Window *);
    if(!real_swap) real_swap=dlsym(RTLD_NEXT,"SDL_GL_SwapWindow");
    if(real_swap){draw_mask(w);real_swap(w);}
    if(!owner && card_attempts<5 && (menu_flag()||getenv("AZEEZ_N64_CARD_TITLE"))) {
        const uint32_t now=SDL_GetTicks();
        if(!card_attempts || (int32_t)(now-next_card_attempt)>=0){
            ++card_attempts;next_card_attempt=now+1000;
            if(start_card(w) && menu_flag())
                atomic_store_explicit(&menu_scanout_ready,1,memory_order_release);
        }
    }
}
void SDL_DestroyWindow(SDL_Window *w)
{
    void (*real_destroy)(SDL_Window *)=dlsym(RTLD_NEXT,"SDL_DestroyWindow");
    if(owner==w) {
        atomic_store_explicit(&menu_scanout_ready,0,memory_order_release);
        reset_card();
    }
    if(SDL_GL_GetCurrentWindow()==w){mask_context=NULL;mask_program=mask_vao=0;}
    if(real_destroy)real_destroy(w);
}

