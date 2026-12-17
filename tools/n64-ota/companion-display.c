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
static int fd = -1, tried;
static int menu_flag(void);
static void card_mask(void);
static uint32_t fb, crtc, handle;
static uint32_t *pixels;
static size_t bytes;
static uint32_t pitch;

static void reset_card(void)
{
    if (fd < 0) return;
    /* Only a previously inactive CRTC was selected. Leave the top panel alone. */
    if (crtc) drmModeSetCrtc(fd, crtc, 0, 0, 0, NULL, 0, NULL);
    if (fb) drmModeRmFB(fd, fb);
    if (pixels) munmap(pixels, bytes);
    if (handle) {
        struct drm_mode_destroy_dumb d = {.handle = handle};
        drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
    }
    fd = -1;
    crtc = fb = handle = 0;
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
static int compatible(drmModeConnector *c, drmModeRes *r, unsigned i)
{
    if(i>=32)return 0;
    for(int j=0;j<c->count_encoders;++j) {
        drmModeEncoder *e=drmModeGetEncoder(fd,c->encoders[j]);
        int ok=e && (e->possible_crtcs & (1u<<i));
        if(e)drmModeFreeEncoder(e);
        if(ok) {
            drmModeCrtc *d=drmModeGetCrtc(fd,r->crtcs[i]);
            const int spare=d && !d->mode_valid && !d->buffer_id;
            if(d)drmModeFreeCrtc(d);
            if(spare)return 1;
        }
    }
    return 0;
}
static void start_card(SDL_Window *w)
{
    if((!getenv("AZEEZ_N64_CARD_TITLE") && !menu_flag()) || strcmp(SDL_GetCurrentVideoDriver()?SDL_GetCurrentVideoDriver():"","KMSDRM"))return;
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if(!SDL_GetWindowWMInfo(w,&info) || info.subsystem!=SDL_SYSWM_KMSDRM || info.info.kmsdrm.drm_fd<0)return;
    fd=info.info.kmsdrm.drm_fd;
    const char *top=getenv("SDL_KMSDRM_FIRST");
    if(!top || strcmp(top,"DSI-2"))goto fail;
    drmModeRes *r=drmModeGetResources(fd);
    if(!r)goto fail;
    uint32_t conn=0, spare=0;
    drmModeModeInfo mode;
    for(int i=0;i<r->count_connectors && !spare;++i) {
        drmModeConnector *c=drmModeGetConnector(fd,r->connectors[i]);
        if(!c)continue;
        if(c->connector_type==DRM_MODE_CONNECTOR_DSI && c->connector_type_id==1 &&
           c->connection==DRM_MODE_CONNECTED)
            for(int m=0;m<c->count_modes && !spare;++m)
                if(c->modes[m].hdisplay==640 && c->modes[m].vdisplay==480)
                    for(int j=0;j<r->count_crtcs;++j)
                        if(compatible(c,r,(unsigned)j)) {
                            conn=c->connector_id;
                            mode=c->modes[m];
                            spare=r->crtcs[j];
                            break;
                        }
        drmModeFreeConnector(c);
    }
    drmModeFreeResources(r);
    if(!spare)goto fail;
    struct drm_mode_create_dumb d={.width=640,.height=480,.bpp=32};
    if(drmIoctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)goto fail;
    handle=d.handle; pitch=d.pitch; bytes=d.size;
    if(pitch<640*4 || bytes<(size_t)pitch*480 ||
       drmModeAddFB(fd,640,480,24,32,pitch,handle,&fb)<0)goto fail;
    struct drm_mode_map_dumb m={.handle=handle};
    if(drmIoctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&m)<0)goto fail;
    void *mem=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,m.offset);
    if(mem==MAP_FAILED)goto fail;
    pixels=mem;
    if(getenv("AZEEZ_N64_CARD_TITLE")) { draw_card();card_mask(); }
    else rect(0,0,640,480,0);
    if(drmModeSetCrtc(fd,spare,fb,0,0,&conn,1,&mode)<0)goto fail;
    crtc=spare; owner=w;
    fprintf(stderr,"AZN64 bottom: OpenGL spare panel active\n");
    return;
fail:
    reset_card();
    fprintf(stderr,"AZN64 bottom: no safe spare 640x480 DSI-1 scanout; unchanged\n");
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
    if(!tried) {
        tried=1;start_card(w);
        if(owner==w && menu_flag())
            atomic_store_explicit(&menu_scanout_ready,1,memory_order_release);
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

