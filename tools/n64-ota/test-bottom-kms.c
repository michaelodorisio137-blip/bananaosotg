/* Real LD_PRELOAD SDL swap and destroy entrypoints with deterministic KMS
 * data. The framebuffer is a real mapped memfd; no display device required. */
#define _GNU_SOURCE
#include <SDL.h>
#undef SDL_VIDEO_DRIVER_X11
#include <SDL_syswm.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm.h>
#include <drm_fourcc.h>
#include <drm_mode.h>
#include <assert.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define TOP_C 102u
#define BOTTOM_C 101u
#define TOP 12u
#define BOTTOM 13u
#define OLD_FB 113u
#define MENU_FB 999u

static int device=-1, top_touches, modesets, frees, swaps, unavailable, shared, restored, active;
static unsigned fail_sets;
static uint32_t shown;

void fake_prepare(int mode)
{
    device=memfd_create("fake-kms",MFD_CLOEXEC);
    assert(device>=0 && ftruncate(device, 640*480*4)==0);
    active=mode!=0;
    shared=mode==2;
    unavailable=mode==3;
    fail_sets=mode==4;
    shown=active?OLD_FB:0;
    top_touches=modesets=frees=swaps=restored=0;
}

void fake_finish(int mode)
{
    assert(swaps>=1 && top_touches==0);
    if (getenv("EXPECT_OLD_REJECT")){assert(mode==1 && modesets==0 && shown==OLD_FB);close(device);return;}
    if (mode==2 || mode==3) assert(modesets==0&&frees==0);
    else {
        assert(frees==1 && modesets>=1);
        if(mode==4)assert(modesets==1 && !restored && shown==OLD_FB);
        else {
            assert(modesets==2);
            if(mode==1)assert(restored && shown==OLD_FB);
            else assert(!shown);
        }
    }
    close(device);
}

const char *SDL_GetCurrentVideoDriver(void){return unavailable?"dummy":"KMSDRM";}
SDL_bool SDL_GetWindowWMInfo(SDL_Window *w,SDL_SysWMinfo *i)
{
    (void)w;i->subsystem=SDL_SYSWM_KMSDRM;i->info.kmsdrm.drm_fd=device;
    return SDL_TRUE;
}
void SDL_GL_SwapWindow(SDL_Window *w){(void)w;swaps++;}
void SDL_DestroyWindow(SDL_Window *w){(void)w;}

drmModeResPtr drmModeGetResources(int fd)
{
    assert(fd==device);
    drmModeResPtr r=calloc(1,sizeof(*r));
    r->count_crtcs=2;r->count_connectors=2;
    const uint32_t ids[2]={TOP,BOTTOM};
    const uint32_t outs[2]={TOP_C,BOTTOM_C};
    r->crtcs=malloc(sizeof ids);memcpy(r->crtcs,ids,sizeof ids);
    r->connectors=malloc(sizeof outs);memcpy(r->connectors,outs,sizeof outs);
    return r;
}
void drmModeFreeResources(drmModeResPtr r){free(r->crtcs);free(r->connectors);free(r);}
drmModeCrtcPtr drmModeGetCrtc(int fd,uint32_t id)
{
    assert(fd==device && (id==TOP||id==BOTTOM));
    drmModeCrtcPtr c=calloc(1,sizeof(*c));
    c->crtc_id=id;c->buffer_id=id==TOP?555:shown;
    c->mode_valid=id==TOP||active||shown;
    c->mode.hdisplay=640;c->mode.vdisplay=480;
    return c;
}
void drmModeFreeCrtc(drmModeCrtcPtr c){free(c);}
drmModeConnectorPtr drmModeGetConnector(int fd,uint32_t id)
{
    assert(fd==device);
    drmModeConnectorPtr c=calloc(1,sizeof(*c));
    c->connector_id=id;c->connector_type=DRM_MODE_CONNECTOR_DSI;
    c->connector_type_id=id==TOP_C?2:1;c->connection=DRM_MODE_CONNECTED;
    c->encoder_id=id+100;c->count_encoders=1;
    c->encoders=malloc(sizeof(uint32_t));c->encoders[0]=c->encoder_id;
    c->count_modes=1;c->modes=calloc(1,sizeof(*c->modes));
    c->modes[0].hdisplay=640;c->modes[0].vdisplay=480;
    return c;
}
void drmModeFreeConnector(drmModeConnectorPtr c){free(c->modes);free(c->encoders);free(c);}
drmModeEncoderPtr drmModeGetEncoder(int fd,uint32_t id)
{
    assert(fd==device);
    drmModeEncoderPtr e=calloc(1,sizeof(*e));
    e->encoder_id=id;
    e->crtc_id=id==TOP_C+100 || shared?TOP:active?BOTTOM:0;
    e->possible_crtcs=id==TOP_C+100?1:3;
    return e;
}
void drmModeFreeEncoder(drmModeEncoderPtr e){free(e);}
drmModeObjectPropertiesPtr drmModeObjectGetProperties(int fd,uint32_t id,uint32_t type)
{ (void)fd;(void)id;(void)type;return NULL; }
int drmIoctl(int fd,unsigned long request,void *arg)
{
    assert(fd==device);
    if(request==DRM_IOCTL_MODE_CREATE_DUMB){
        struct drm_mode_create_dumb *d=arg;
        assert(d->width==640&&d->height==480&&d->bpp==32);
        d->handle=200;d->pitch=640*4;d->size=640*480*4;return 0;
    }
    if(request==DRM_IOCTL_MODE_MAP_DUMB){((struct drm_mode_map_dumb *)arg)->offset=0;return 0;}
    assert(request==DRM_IOCTL_MODE_DESTROY_DUMB);return 0;
}
int drmModeAddFB2(int fd,uint32_t w,uint32_t h,uint32_t fmt,
    const uint32_t handles[4],const uint32_t pitches[4],
    const uint32_t offsets[4],uint32_t *fb,uint32_t flags)
{
    assert(fd==device && w==640 && h==480 && fmt==DRM_FORMAT_XRGB8888);
    assert(handles[0]==200 && pitches[0]==w*4 && offsets[0]==0 && flags==0);
    *fb=MENU_FB;return 0;
}
int drmModeRmFB(int fd,uint32_t f){assert(fd==device&&f==MENU_FB);frees++;return 0;}
int drmModeSetCrtc(int fd,uint32_t c,uint32_t f,uint32_t x,uint32_t y,
    uint32_t *connectors,int n,drmModeModeInfoPtr mode)
{
    (void)x;(void)y;
    assert(fd==device);
    if(c!=BOTTOM){top_touches++;return -1;}
    modesets++;
    if(f){
        assert(n==1 && connectors[0]==BOTTOM_C && mode->hdisplay==640 && mode->vdisplay==480);
        if(f==MENU_FB){
            uint32_t px=0;
            assert(pread(fd,&px,sizeof px,0)==sizeof px && px);
            if(fail_sets){errno=EBUSY;return -1;}
        }
        else {assert(f==OLD_FB);restored=1;}
    }else assert(!n&&!connectors&&!mode);
    shown=f;return 0;
}

/* Real epoll/read event flow with a nonblocking pipe standing in for just the
 * physical evdev node. Open, cap and filter behave like the native input. */
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdarg.h>
#include <sys/ioctl.h>
static int evpipe[2]={-1,-1};
static char inputdir[]="/tmp/n64-kms-input.XXXXXX";

void fake_input_begin(void)
{
    assert(pipe2(evpipe,O_NONBLOCK|O_CLOEXEC)==0);
    assert(mkdtemp(inputdir));
    char node[128];
    assert(snprintf(node,sizeof node,"%s/event0",inputdir)>0);
    int f=creat(node,0600);assert(f>=0);close(f);
}
void fake_input_end(void)
{
    char node[128];
    assert(snprintf(node,sizeof node,"%s/event0",inputdir)>0);
    unlink(node);rmdir(inputdir);
    close(evpipe[0]);close(evpipe[1]);
}
void fake_button(unsigned code,int value)
{
    struct input_event e={.type=EV_KEY,.code=code,.value=value};
    assert(write(evpipe[1],&e,sizeof e)==sizeof e);
}
DIR *opendir(const char *p)
{
    DIR *(*real_open)(const char *)=dlsym(RTLD_NEXT,"opendir");
    return real_open(!strcmp(p,"/dev/input")?inputdir:p);
}
int openat(int fd,const char *p,int flags,...)
{
    if(!strcmp(p,"event0"))return dup(evpipe[0]);
    int (*op)(int,const char *,int,...)=dlsym(RTLD_NEXT,"openat");
    if(flags&O_CREAT){
        va_list a;va_start(a,flags);int mode=va_arg(a,int);va_end(a);
        return op(fd,p,flags,mode);
    }
    return op(fd,p,flags);
}
int ioctl(int fd,unsigned long request,...)
{
    va_list a;va_start(a,request);void *arg=va_arg(a,void *);va_end(a);
    if(_IOC_TYPE(request)=='E'){
        if(_IOC_NR(request)==(0x20+EV_KEY)){
            unsigned long *bits=arg;unsigned codes[]={BTN_MODE,BTN_EAST,BTN_SOUTH,BTN_DPAD_DOWN};
            for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++)
                bits[codes[i]/(sizeof(long)*8)]|=1ul<<(codes[i]%(sizeof(long)*8));
        }
        return 0;
    }
    int (*real_ioctl)(int,unsigned long,...)=dlsym(RTLD_NEXT,"ioctl");
    return real_ioctl(fd,request,arg);
}
uint32_t fake_menu_pixel(void)
{
    uint32_t p=0;assert(pread(device,&p,sizeof p,0)==sizeof p);return p;
}

void fake_write_menu_pixel(uint32_t pixel)
{
    assert(pwrite(device,&pixel,sizeof pixel,0)==sizeof pixel);
}
